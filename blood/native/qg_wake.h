// Lets a worker thread tell the window's thread that it is done: `w[0]` becomes readable.
#ifndef QG_WAKE_H
#define QG_WAKE_H
#include <fcntl.h>
#include <unistd.h>
#ifdef __linux__
#include <sys/eventfd.h>
static int wake_open(int w[2]) {
    w[0] = w[1] = eventfd(0, EFD_CLOEXEC | EFD_NONBLOCK);
    return w[0] >= 0;
}
#else
static int wake_open(int w[2]) {
    if (pipe(w) != 0) { w[0] = w[1] = -1; return 0; }
    for (int i = 0; i < 2; i++) {
        fcntl(w[i], F_SETFD, FD_CLOEXEC);
        fcntl(w[i], F_SETFL, O_NONBLOCK);
    }
    return 1;
}
#endif
static void wake_ring(const int w[2]) {
    unsigned long long one = 1;
    if (write(w[1], &one, sizeof one) < 0) { /* rung once only, so there is room */ }
}
static void wake_close(const int w[2]) {
    if (w[0] >= 0) close(w[0]);
    if (w[1] >= 0 && w[1] != w[0]) close(w[1]);
}
#endif
