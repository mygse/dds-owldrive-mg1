/* Contains code from ID6 Apps (github.com/inotbarnacle/ID6_apps_prerelease), MIT licence, Copyright (c) 2026 ID6 Apps contributors.
 * Full notice: THIRD-PARTY-NOTICES.md. Adapted for OwlDrive. */
#ifndef GW_LEASE_H
#define GW_LEASE_H
/* Gateway lease — the diagnostic-gateway mutex used by the inotbarnacle ID6 apps, reimplemented so OUR apps
 * COEXIST with theirs (one diagnostic client at a time). Wire-compatible: a non-blocking UDP bind on
 * 127.0.0.1:42861 is the lock; if it's held we nudge the holder with a 1-byte ping and back off. Matches
 * their diagnostic_lease.h (MIT) port + semantics so cross-app mutual exclusion actually works.
 * One-shot use: lock=gw_reserve(); if(lock<0) "busy, try again"; ...do work...; gw_release(&conn,&lock). */
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <string.h>
#include <stdint.h>
#include <sys/socket.h>
#include <unistd.h>

enum { GW_LEASE_PORT = 42861, GW_LEASE_MS = 500, GW_LEASE_MIN_MS = 140, GW_LEASE_YIELD_MS = 165, GW_LEASE_RETRY_MS = 300 };

/* Acquire the loopback lock. Returns the lock fd (hold it until done), or -1 if another client holds it
 * (errno==EADDRINUSE; a nudge ping was sent so the holder yields sooner — retry after GW_LEASE_RETRY_MS). */
static inline int gw_reserve(void) {
    struct sockaddr_in a; int fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (fd < 0) return -1;
    memset(&a, 0, sizeof a); a.sin_family = AF_INET;
    inet_pton(AF_INET, "127.0.0.1", &a.sin_addr); a.sin_port = htons(GW_LEASE_PORT);
    if (fcntl(fd, F_SETFL, O_NONBLOCK) < 0) { close(fd); return -1; }
    if (bind(fd, (struct sockaddr *)&a, sizeof a) < 0) {
        int saved = errno;
        if (saved == EADDRINUSE) { const char ping = 1; sendto(fd, &ping, 1, 0, (struct sockaddr *)&a, sizeof a); }
        close(fd); errno = saved; return -1;
    }
    return fd;
}

/* For continuous holders: yield when the lease elapsed, or a waiter pinged within the yield window. */
static inline int gw_should_yield(int lock, uint64_t now, uint64_t until) {
    char w;
    if (now >= until) return 1;
    return until - now <= (uint64_t)(GW_LEASE_MS - GW_LEASE_MIN_MS) && recv(lock, &w, sizeof w, 0) > 0;
}

static inline void gw_release(int *connection, int *lock) {
    if (connection && *connection >= 0) { close(*connection); *connection = -1; }
    if (lock && *lock >= 0) { close(*lock); *lock = -1; }
}

#endif
