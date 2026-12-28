// Three desktop services: opening a web address in the user's browser, showing notifications,
// and keeping the login password in the desktop keyring. On Linux libnotify and libsecret are
// loaded only when they are used, so the app neither links to them nor needs them; macOS's
// versions are in qg_mac.m. Keyring calls can wait on an unlock prompt, so each runs on its own
// thread.
#define _GNU_SOURCE
#define __STDC_WANT_LIB_EXT1__ 1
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
#include <sys/wait.h>
#include <unistd.h>
#include "qg_wake.h"
#ifdef __APPLE__
#include "qg_mac.h"
#define OPENER "/usr/bin/open"
#define explicit_bzero(at, n) memset_s(at, n, 0, n)
#else
#define OPENER "xdg-open"
enum { FIND = 1, KEEP = 2, FORGET = 3 };
#endif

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
    char *argv[] = {OPENER, text, NULL};
    pid_t pid;
    int rc = posix_spawnp(&pid, OPENER, &files, NULL, argv, environ);
    posix_spawn_file_actions_destroy(&files);
    if (rc != 0) return 0;
    pthread_t t;
    if (pthread_create(&t, NULL, reap, (void *)(intptr_t)pid) == 0) pthread_detach(t);
    return 1;
}

// One notification at a time: a new one takes the place of the last, and those that come while
// the desktop is still busy with one are passed over for the newest.
static struct {
    pthread_mutex_t lock;
    int busy, waiting;
    char title[256], body[1024];
} note = {.lock = PTHREAD_MUTEX_INITIALIZER};

// Copies up to `cap - 1` bytes, never ending inside a character.
static void copy_text(char *to, size_t cap, const uint8_t *from, size_t len) {
    if (len >= cap) for (len = cap - 1; len > 0 && (from[len] & 0xC0) == 0x80;) len--;
    memcpy(to, from, len);
    to[len] = 0;
}

#ifdef __APPLE__
#define show_note qg_mac_note
#else
typedef struct List { void *data; struct List *next, *prev; } List;

static void escape(char *to, size_t cap, const char *from) {
    size_t n = 0;
    for (; *from && n + 6 < cap; from++) {
        const char *as = *from == '&' ? "&amp;" : *from == '<' ? "&lt;" : *from == '>' ? "&gt;" : NULL;
        if (as) n += (size_t)sprintf(to + n, "%s", as);
        else to[n++] = *from;
    }
    to[n] = 0;
}

// Only ever run by one thread at a time.
static void show_note(const char *title, const char *body) {
    static void *lib, *shown;
    static int markup;
    static void *(*make)(const char *, const char *, const char *);
    static int (*update)(void *, const char *, const char *, const char *);
    static int (*show)(void *, void **);
    if (!lib) {
        if (!(lib = dlopen("libnotify.so.4", RTLD_NOW | RTLD_LOCAL))) return;
        int (*init)(const char *) = dlsym(lib, "notify_init");
        List *(*caps)(void) = dlsym(lib, "notify_get_server_caps");
        make = dlsym(lib, "notify_notification_new");
        update = dlsym(lib, "notify_notification_update");
        show = dlsym(lib, "notify_notification_show");
        if (!init || !caps || !make || !update || !show || !init("Quassel Glow")) { make = NULL; return; }
        for (List *c = caps(); c; c = c->next) if (strcmp(c->data, "body-markup") == 0) markup = 1;
    }
    if (!make) return;
    char safe[6 * sizeof note.body];
    if (markup) { escape(safe, sizeof safe, body); body = safe; }
    if (shown) update(shown, title, body, NULL);
    else shown = make(title, body, NULL);
    if (shown) show(shown, NULL);
}
#endif

static void *note_work(void *arg) {
    (void)arg;
    char title[sizeof note.title], body[sizeof note.body];
    pthread_mutex_lock(&note.lock);
    while (note.waiting) {
        note.waiting = 0;
        memcpy(title, note.title, sizeof title);
        memcpy(body, note.body, sizeof body);
        pthread_mutex_unlock(&note.lock);
        show_note(title, body);
        pthread_mutex_lock(&note.lock);
    }
    note.busy = 0;
    pthread_mutex_unlock(&note.lock);
    return NULL;
}

void qg_desk_notify(const uint8_t *title, size_t title_len, const uint8_t *body, size_t body_len) {
    pthread_mutex_lock(&note.lock);
    copy_text(note.title, sizeof note.title, title, title_len);
    copy_text(note.body, sizeof note.body, body, body_len);
    note.waiting = 1;
    pthread_t t;
    if (!note.busy && pthread_create(&t, NULL, note_work, NULL) == 0) { note.busy = 1; pthread_detach(t); }
    pthread_mutex_unlock(&note.lock);
}

enum { BUSY = 0, DONE = 1, FAILED = 2 };

typedef struct {
    atomic_int refs, state;
    int ev[2];
    uint32_t op;
    char account[512];
    char text[1024]; // the password, or after a failure the reason
} Job;

static void job_release(Job *j) {
    if (atomic_fetch_sub(&j->refs, 1) != 1) return;
    wake_close(j->ev);
    explicit_bzero(j->text, sizeof j->text);
    free(j);
}

#ifdef __APPLE__
static int keyring(Job *j) { return qg_mac_keyring(j->op, j->account, j->text, sizeof j->text); }
#else
/// macOS only: here the environment says which language to use.
uint64_t qg_desk_language(uint8_t *out, size_t cap) { (void)out; (void)cap; return 0; }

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

#endif

static void *work(void *arg) {
    Job *j = arg;
    int ok = keyring(j);
    atomic_store(&j->state, ok ? DONE : FAILED);
    wake_ring(j->ev);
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
    int awake = wake_open(j->ev);
    atomic_init(&j->refs, 2);
    pthread_t t;
    if (!awake || pthread_create(&t, NULL, work, j) != 0) {
        atomic_store(&j->refs, 1);
        job_release(j);
        return 0;
    }
    pthread_detach(t);
    return (uint64_t)(uintptr_t)j;
}

uint32_t qg_desk_state(uint64_t h) { return (uint32_t)atomic_load(&((Job *)(uintptr_t)h)->state); }
int32_t qg_desk_fd(uint64_t h) { return ((Job *)(uintptr_t)h)->ev[0]; }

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
