/* LD_PRELOAD shim: lets two Basilisk II instances bind the same UDP port
 * (udptunnel), by setting SO_REUSEADDR and SO_REUSEPORT before bind(). */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <stdlib.h>
int bind(int fd, const struct sockaddr *a, socklen_t l)
{
    static int (*real)(int, const struct sockaddr *, socklen_t);
    int one = 1;
    if (!real) real = dlsym(RTLD_NEXT, "bind");
    setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
    setsockopt(fd, SOL_SOCKET, SO_REUSEPORT, &one, sizeof one);
    if (getenv("XPP_MACID") && a && a->sa_family == AF_INET) {
        struct sockaddr_in s = *(const struct sockaddr_in *)a;
        s.sin_addr.s_addr = htonl(0x7f000100 + atoi(getenv("XPP_MACID")));
        return real(fd, (struct sockaddr *)&s, sizeof s);
    }
    return real(fd, a, l);
}

/* Logging half: set XPP_NETLOG=path to see what udptunnel sends and receives. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <arpa/inet.h>
#include <netinet/in.h>
#include <unistd.h>
static void lg(const char *w, const struct sockaddr *a, long n, const unsigned char *b)
{
    const char *p = getenv("XPP_NETLOG");
    char ip[64] = "-"; int port = 0; FILE *f;
    if (!p) return;
    if (a && a->sa_family == AF_INET) {
        const struct sockaddr_in *s = (const struct sockaddr_in *)a;
        inet_ntop(AF_INET, &s->sin_addr, ip, sizeof ip); port = ntohs(s->sin_port);
    }
    f = fopen(p, "a"); if (!f) return;
    fprintf(f, "%d %s %s:%d len %ld", getpid(), w, ip, port, n);
    if (b && n >= 14) { int i; fprintf(f, " "); for (i = 0; i < (n <= 70 && getenv("XPP_FULL") ? n : 14); i++) fprintf(f, "%02x", b[i]); }
    fprintf(f, "\n"); fclose(f);
}
/* replace the 6-byte address 42:32:7f:00:01:FROM by ...:TO wherever it occurs */
static void swapmac(unsigned char *p, long n, unsigned char from, unsigned char to)
{
    static const unsigned char m[5] = {0x42, 0x32, 0x7f, 0x00, 0x01};
    long i;
    for (i = 0; i + 6 <= n; i++)
        if (!memcmp(p + i, m, 5) && p[i + 5] == from) p[i + 5] = to;
}
ssize_t sendto(int fd, const void *b, size_t l, int fl, const struct sockaddr *a, socklen_t al)
{
    static ssize_t (*real)(int, const void *, size_t, int, const struct sockaddr *, socklen_t);
    ssize_t r;
    unsigned char fix[2048];
    const char *id = getenv("XPP_MACID"), *peers = getenv("XPP_PEERS");
    if (!real) real = dlsym(RTLD_NEXT, "sendto");
    /* every instance sends the same source MAC (42:32:7f:00:01:01); give
     * each its own last byte so the other does not drop its frames. */
    if (id && l >= 14 && l <= sizeof fix) {
        memcpy(fix, b, l); swapmac(fix, l, 0x01, (unsigned char)atoi(id)); b = fix;
    }
    if (id && peers && a && a->sa_family == AF_INET
        && ((const struct sockaddr_in *)a)->sin_addr.s_addr == htonl(INADDR_BROADCAST)) {
        /* a broadcast reaches every instance's own address, not self */
        char pl[64], *t; struct sockaddr_in d = *(const struct sockaddr_in *)a;
        strncpy(pl, peers, sizeof pl - 1); pl[sizeof pl - 1] = 0;
        r = l;
        for (t = strtok(pl, ","); t; t = strtok(0, ",")) {
            if (atoi(t) == atoi(id)) continue;
            d.sin_addr.s_addr = htonl(0x7f000100 + atoi(t));
            r = real(fd, b, l, fl, (struct sockaddr *)&d, sizeof d);
        }
        lg("sendto", a, r, b);
        return r;
    }
    r = real(fd, b, l, fl, a, al);
    if (a && a->sa_family == AF_INET) lg("sendto", a, r, b);
    return r;
}
ssize_t recvfrom(int fd, void *b, size_t l, int fl, struct sockaddr *a, socklen_t *al)
{
    static ssize_t (*real)(int, void *, size_t, int, struct sockaddr *, socklen_t *);
    ssize_t r;
    if (!real) real = dlsym(RTLD_NEXT, "recvfrom");
    r = real(fd, b, l, fl, a, al);
    if (r > 0) lg("recvfrom", a, r, b);
    if (r > 0 && getenv("XPP_MACID")) swapmac(b, r, (unsigned char)atoi(getenv("XPP_MACID")), 0x01);
    return r;
}
