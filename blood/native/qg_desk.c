// Two desktop services: opening a web address in the user's browser, and keeping the login
// password in the desktop keyring. libsecret is loaded only when a password is kept, so the
// app neither links to it nor needs it. Keyring calls can wait on an unlock prompt, so each
// runs on its own thread and reports through an eventfd.
#define _GNU_SOURCE
#include <dlfcn.h>
#include <fcntl.h>
#include <pthread.h>
#include <spawn.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/eventfd.h>
#include <sys/wait.h>
#include <unistd.h>

extern char **environ;

static void *reap(void *arg) {
    int status;
    waitpid((pid_t)(intptr_t)arg, &status, 0);
    return NULL;
}

/// 1 when the browser was asked to open `url`, which must be http or https.
uint32_t qg_desk_browse(const uint8_t *url, size_t len) {
    char text[4096];
    if (len >= sizeof text) return 0;
    for (size_t i = 0; i < len; i++) if (url[i] <= ' ' || url[i] == 127) return 0;
    memcpy(text, url, len);
    text[len] = 0;
    if (strncasecmp(text, "https://", 8) != 0 && strncasecmp(text, "http://", 7) != 0) return 0;
    posix_spawn_file_actions_t files;
    if (posix_spawn_file_actions_init(&files) != 0) return 0;
    for (int fd = 0; fd < 3; fd++) posix_spawn_file_actions_addopen(&files, fd, "/dev/null", O_RDWR, 0);
    char *argv[] = {"xdg-open", text, NULL};
    pid_t pid;
    int rc = posix_spawnp(&pid, "xdg-open", &files, NULL, argv, environ);
    posix_spawn_file_actions_destroy(&files);
    if (rc != 0) return 0;
    pthread_t t;
    if (pthread_create(&t, NULL, reap, (void *)(intptr_t)pid) == 0) pthread_detach(t);
    return 1;
}

enum { FIND = 1, KEEP = 2, FORGET = 3 };
enum { BUSY = 0, DONE = 1, FAILED = 2 };

typedef struct {
    atomic_int refs, state;
    int ev;
    uint32_t op;
    char account[512];
    char text[1024]; // the password, or after a failure the reason
} Job;

// As in libsecret's secret-schema.h.
typedef struct {
    const char *name;
    int flags;
    struct { const char *name; int type; } attributes[32];
    int reserved;
    void *reserved_ptr[7];
} Schema;
typedef struct { uint32_t domain; int code; char *message; } Error;

static const Schema SCHEMA = {.name = "QuasselGlow.Core", .attributes = {{"account", 0}}};

static void job_release(Job *j) {
    if (atomic_fetch_sub(&j->refs, 1) != 1) return;
    if (j->ev >= 0) close(j->ev);
    explicit_bzero(j->text, sizeof j->text);
    free(j);
}

static int keyring(Job *j) {
    void *lib = dlopen("libsecret-1.so.0", RTLD_NOW | RTLD_LOCAL);
    if (!lib) { snprintf(j->text, sizeof j->text, "libsecret is not installed"); return 0; }
    char *(*find)(const Schema *, void *, Error **, ...) = dlsym(lib, "secret_password_lookup_sync");
    int (*keep)(const Schema *, const char *, const char *, const char *, void *, Error **, ...) = dlsym(lib, "secret_password_store_sync");
    int (*forget)(const Schema *, void *, Error **, ...) = dlsym(lib, "secret_password_clear_sync");
    void (*release)(char *) = dlsym(lib, "secret_password_free");
    if (!find || !keep || !forget || !release) { snprintf(j->text, sizeof j->text, "libsecret is too old"); return 0; }
    Error *err = NULL;
    int ok = 1;
    if (j->op == KEEP) {
        char label[600];
        snprintf(label, sizeof label, "QuasselGlow: %s", j->account);
        ok = keep(&SCHEMA, NULL, label, j->text, NULL, &err, "account", j->account, NULL);
        explicit_bzero(j->text, sizeof j->text);
    } else if (j->op == FORGET) {
        forget(&SCHEMA, NULL, &err, "account", j->account, NULL);
        ok = err == NULL;
    } else {
        char *found = find(&SCHEMA, NULL, &err, "account", j->account, NULL);
        ok = found != NULL && strlen(found) < sizeof j->text;
        if (ok) strcpy(j->text, found);
        if (found) release(found);
    }
    if (!ok) snprintf(j->text, sizeof j->text, "%s", err && err->message ? err->message : "no password is stored for this login");
    return ok;
}

static void *work(void *arg) {
    Job *j = arg;
    int ok = keyring(j);
    atomic_store(&j->state, ok ? DONE : FAILED);
    uint64_t one = 1;
    if (write(j->ev, &one, sizeof one) < 0) { /* the counter cannot be full */ }
    job_release(j);
    return NULL;
}

uint64_t qg_desk_start(uint32_t op, const uint8_t *account, size_t account_len, const uint8_t *secret, size_t secret_len) {
    if (account_len == 0 || account_len >= sizeof((Job *)0)->account || secret_len >= sizeof((Job *)0)->text) return 0;
    if (memchr(account, 0, account_len) || (secret_len && memchr(secret, 0, secret_len))) return 0;
    Job *j = calloc(1, sizeof *j);
    if (!j) return 0;
    j->op = op;
    memcpy(j->account, account, account_len);
    if (secret_len) memcpy(j->text, secret, secret_len);
    j->ev = eventfd(0, EFD_CLOEXEC | EFD_NONBLOCK);
    atomic_init(&j->refs, 2);
    pthread_t t;
    if (j->ev < 0 || pthread_create(&t, NULL, work, j) != 0) {
        atomic_store(&j->refs, 1);
        job_release(j);
        return 0;
    }
    pthread_detach(t);
    return (uint64_t)(uintptr_t)j;
}

uint32_t qg_desk_state(uint64_t h) { return (uint32_t)atomic_load(&((Job *)(uintptr_t)h)->state); }
int32_t qg_desk_fd(uint64_t h) { return ((Job *)(uintptr_t)h)->ev; }

/// The password found, or the reason a job failed. Only once the job is over.
uint64_t qg_desk_text(uint64_t h, uint8_t *out, size_t cap) {
    Job *j = (Job *)(uintptr_t)h;
    if (atomic_load(&j->state) == BUSY) return 0;
    size_t n = strnlen(j->text, sizeof j->text);
    if (n > cap) n = cap;
    memcpy(out, j->text, n);
    return n;
}

void qg_desk_close(uint64_t h) { job_release((Job *)(uintptr_t)h); }
