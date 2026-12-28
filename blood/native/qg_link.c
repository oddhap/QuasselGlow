// TCP + OpenSSL link to a Quassel core, or a plain TCP link to a DCC CHAT peer. Name lookup, connect, the Quassel probe and the TLS
// handshake run on one short-lived thread; afterwards the socket is non-blocking and is only
// touched by the caller's thread.
#define _GNU_SOURCE
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <openssl/err.h>
#include <openssl/ssl.h>
#include <openssl/x509v3.h>
#include <poll.h>
#include <pthread.h>
#include <signal.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
#include "qg_wake.h"
#ifdef __APPLE__
#include "qg_mac.h"
#define MSG_NOSIGNAL 0 // SIGPIPE is ignored throughout; see `start`
#endif

enum { CONNECTING = 0, READY = 1, FAILED = 2 };
enum { TIMEOUT_MS = 15000 };

typedef struct {
    atomic_int refs, state, cancelled;
    int sock, ev[2], trust, plain;
    uint16_t port;
    char host[256];
    char error[256];
    SSL_CTX *ctx;
    SSL *ssl;
} Link;

static void link_release(Link *l) {
    if (atomic_fetch_sub(&l->refs, 1) != 1) return;
    if (l->ssl) SSL_free(l->ssl);
    if (l->ctx) SSL_CTX_free(l->ctx);
    if (l->sock >= 0) close(l->sock);
    wake_close(l->ev);
    free(l);
}

static int fail(Link *l, const char *why) {
    snprintf(l->error, sizeof l->error, "%s", why);
    return 0;
}

static int fail_ssl(Link *l) {
    long verify = l->ssl ? SSL_get_verify_result(l->ssl) : X509_V_OK;
    if (verify != X509_V_OK) {
        snprintf(l->error, sizeof l->error, "Certificate not trusted: %s",
                 X509_verify_cert_error_string(verify));
        return 0;
    }
    unsigned long code = ERR_get_error();
    const char *why = code ? ERR_reason_error_string(code) : NULL;
    snprintf(l->error, sizeof l->error, "TLS handshake failed%s%s", why ? ": " : "", why ? why : "");
    return 0;
}

static int dial(Link *l) {
    char port[8];
    snprintf(port, sizeof port, "%u", l->port);
    struct addrinfo hints = {.ai_socktype = SOCK_STREAM, .ai_flags = l->plain ? AI_NUMERICHOST : 0}, *list = NULL;
    int rc = getaddrinfo(l->host, port, &hints, &list);
    if (rc != 0) return fail(l, gai_strerror(rc));
    int last = ECONNREFUSED;
    for (struct addrinfo *a = list; a && l->sock < 0 && !atomic_load(&l->cancelled); a = a->ai_next) {
        int s = socket(a->ai_family, a->ai_socktype, a->ai_protocol);
        if (s < 0) { last = errno; continue; }
        fcntl(s, F_SETFD, FD_CLOEXEC);
        fcntl(s, F_SETFL, fcntl(s, F_GETFL) | O_NONBLOCK);
        int err = 0;
        if (connect(s, a->ai_addr, a->ai_addrlen) != 0) {
            err = errno;
            if (err == EINPROGRESS) {
                struct pollfd p = {.fd = s, .events = POLLOUT};
                socklen_t n = sizeof err;
                if (poll(&p, 1, TIMEOUT_MS) != 1) err = ETIMEDOUT;
                else if (getsockopt(s, SOL_SOCKET, SO_ERROR, &err, &n) != 0) err = errno;
            }
        }
        if (err) { last = err; close(s); continue; }
        l->sock = s;
    }
    freeaddrinfo(list);
    if (l->sock < 0) return fail(l, strerror(last));
    int on = 1;
    setsockopt(l->sock, IPPROTO_TCP, TCP_NODELAY, &on, sizeof on);
    struct timeval tv = {.tv_sec = TIMEOUT_MS / 1000};
    setsockopt(l->sock, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
    setsockopt(l->sock, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof tv);
    fcntl(l->sock, F_SETFL, fcntl(l->sock, F_GETFL) & ~O_NONBLOCK);
    return 1;
}

static int probe(Link *l) {
    // Magic 0x42b33f00 with the encryption bit, then DataStream as the only (last) protocol.
    static const uint8_t hello[8] = {0x42, 0xb3, 0x3f, 0x01, 0x80, 0x00, 0x00, 0x02};
    uint8_t reply[4];
    if (send(l->sock, hello, sizeof hello, MSG_NOSIGNAL) != (ssize_t)sizeof hello)
        return fail(l, "The core closed the connection during negotiation");
    for (size_t got = 0; got < sizeof reply;) {
        ssize_t n = recv(l->sock, reply + got, sizeof reply - got, 0);
        if (n <= 0) return fail(l, "The core did not answer the Quassel probe");
        got += (size_t)n;
    }
    if (reply[3] != 2) return fail(l, "The core does not support the DataStream protocol");
    // The password follows this step, so never continue in the clear.
    if (!(reply[0] & 1)) return fail(l, "The core does not offer encryption");
    return 1;
}

#ifdef __APPLE__
// The certificates to trust are the Keychain's, not a file of OpenSSL's.
static int ask_system(X509_STORE_CTX *store, void *arg) {
    Link *l = arg;
    enum { MOST = 16 };
    uint8_t *der[MOST];
    size_t len[MOST], n = 0;
    STACK_OF(X509) *rest = X509_STORE_CTX_get0_untrusted(store);
    for (int i = -1; i < sk_X509_num(rest) && n < MOST; i++) {
        X509 *one = i < 0 ? X509_STORE_CTX_get0_cert(store) : sk_X509_value(rest, i);
        der[n] = NULL;
        int size = one ? i2d_X509(one, &der[n]) : -1;
        if (size > 0) len[n++] = (size_t)size;
        else if (i < 0) break;
    }
    int ok = n > 0 && qg_mac_trusted((const uint8_t *const *)der, len, n, l->host);
    for (size_t i = 0; i < n; i++) OPENSSL_free(der[i]);
    X509_STORE_CTX_set_error(store, ok ? X509_V_OK : X509_V_ERR_CERT_UNTRUSTED);
    return ok;
}
#endif

static int secure(Link *l) {
    ERR_clear_error();
    if (!(l->ctx = SSL_CTX_new(TLS_client_method()))) return fail_ssl(l);
    SSL_CTX_set_min_proto_version(l->ctx, TLS1_2_VERSION);
    SSL_CTX_set_mode(l->ctx, SSL_MODE_ENABLE_PARTIAL_WRITE | SSL_MODE_ACCEPT_MOVING_WRITE_BUFFER |
                                 SSL_MODE_RELEASE_BUFFERS);
#ifdef __APPLE__
    if (!l->trust) SSL_CTX_set_cert_verify_callback(l->ctx, ask_system, l);
#else
    SSL_CTX_set_default_verify_paths(l->ctx);
#endif
    SSL_CTX_set_verify(l->ctx, l->trust ? SSL_VERIFY_NONE : SSL_VERIFY_PEER, NULL);
    if (!(l->ssl = SSL_new(l->ctx))) return fail_ssl(l);
    struct in6_addr ip;
    if (inet_pton(AF_INET, l->host, &ip) == 1 || inet_pton(AF_INET6, l->host, &ip) == 1) {
        if (!X509_VERIFY_PARAM_set1_ip_asc(SSL_get0_param(l->ssl), l->host)) return fail_ssl(l);
    } else {
        if (!SSL_set1_host(l->ssl, l->host) || !SSL_set_tlsext_host_name(l->ssl, l->host)) return fail_ssl(l);
    }
    if (!SSL_set_fd(l->ssl, l->sock) || SSL_connect(l->ssl) != 1) {
        // With the check switched off, a leftover verify result is not the reason it failed.
        if (l->trust) return fail(l, "TLS handshake failed");
        return fail_ssl(l);
    }
    return 1;
}

static void *run(void *arg) {
    Link *l = arg;
    // OpenSSL writes with write(2); keep a vanished peer from raising SIGPIPE on this thread.
    sigset_t pipe_only;
    sigemptyset(&pipe_only);
    sigaddset(&pipe_only, SIGPIPE);
    pthread_sigmask(SIG_BLOCK, &pipe_only, NULL);
    int ok = dial(l) && (l->plain || (probe(l) && secure(l)));
    if (ok) fcntl(l->sock, F_SETFL, fcntl(l->sock, F_GETFL) | O_NONBLOCK);
    atomic_store(&l->state, ok ? READY : FAILED);
    wake_ring(l->ev);
    link_release(l);
    return NULL;
}

static uint64_t start(const uint8_t *host, size_t len, uint16_t port, int trust, int plain) {
    if (len == 0 || len >= sizeof((Link *)0)->host || memchr(host, 0, len)) return 0;
    signal(SIGPIPE, SIG_IGN);
    Link *l = calloc(1, sizeof *l);
    if (!l) return 0;
    memcpy(l->host, host, len);
    l->port = port;
    l->trust = trust;
    l->plain = plain;
    l->sock = -1;
    int awake = wake_open(l->ev);
    atomic_init(&l->refs, 2);
    pthread_t t;
    if (!awake || pthread_create(&t, NULL, run, l) != 0) {
        atomic_store(&l->refs, 1);
        link_release(l);
        return 0;
    }
    pthread_detach(t);
    return (uint64_t)(uintptr_t)l;
}

uint64_t qg_link_open(const uint8_t *host, size_t len, uint16_t port, uint32_t trust) {
    return start(host, len, port, trust != 0, 0);
}

/// A plain connection to a numeric address, for DCC CHAT.
uint64_t qg_link_dial(const uint8_t *address, size_t len, uint16_t port) {
    return start(address, len, port, 0, 1);
}

uint32_t qg_link_state(uint64_t h) { return (uint32_t)atomic_load(&((Link *)(uintptr_t)h)->state); }

/// The descriptor whose readability means there is something to do.
int32_t qg_link_fd(uint64_t h) {
    Link *l = (Link *)(uintptr_t)h;
    return atomic_load(&l->state) == READY ? l->sock : l->ev[0];
}

uint64_t qg_link_error(uint64_t h, uint8_t *out, size_t cap) {
    Link *l = (Link *)(uintptr_t)h;
    size_t n = strnlen(l->error, sizeof l->error);
    if (n > cap) n = cap;
    memcpy(out, l->error, n);
    return n;
}

static int64_t plain_result(ssize_t n) {
    if (n > 0) return n;
    return n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR) ? 0 : -1;
}

static int64_t io_result(Link *l, int n) {
    if (n > 0) return n;
    int why = SSL_get_error(l->ssl, n);
    return why == SSL_ERROR_WANT_READ || why == SSL_ERROR_WANT_WRITE ? 0 : -1;
}

/// Bytes read, 0 when nothing is waiting, -1 once the link is gone.
int64_t qg_link_read(uint64_t h, uint8_t *out, size_t cap) {
    Link *l = (Link *)(uintptr_t)h;
    if (l->plain) return plain_result(recv(l->sock, out, cap, 0));
    ERR_clear_error();
    return io_result(l, SSL_read(l->ssl, out, cap > 1 << 20 ? 1 << 20 : (int)cap));
}

int64_t qg_link_write(uint64_t h, const uint8_t *data, size_t len) {
    Link *l = (Link *)(uintptr_t)h;
    if (len == 0) return 0;
    if (l->plain) return plain_result(send(l->sock, data, len, MSG_NOSIGNAL));
    ERR_clear_error();
    return io_result(l, SSL_write(l->ssl, data, len > 1 << 20 ? 1 << 20 : (int)len));
}

void qg_link_close(uint64_t h) {
    Link *l = (Link *)(uintptr_t)h;
    atomic_store(&l->cancelled, 1);
    if (atomic_load(&l->state) == READY && l->ssl) SSL_shutdown(l->ssl);
    link_release(l);
}
