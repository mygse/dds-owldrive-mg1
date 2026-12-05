/* Contains code from ID6 Apps (github.com/inotbarnacle/ID6_apps_prerelease), MIT licence, Copyright (c) 2026 ID6 Apps contributors.
 * Full notice: THIRD-PARTY-NOTICES.md. Adapted for OwlDrive. */
#ifndef GW_SESSION_H
#define GW_SESSION_H
/* Session-mode diagnostic link for the CONTINUOUS NBT-Evo pollers (EngineDeck/TyreDeck/SignalScout/
 * HealthOwl). Holds the 127.0.0.1:42861 gateway lease (gw_lease.h) TOGETHER with the HSFZ fd so our
 * apps coexist with the inotbarnacle gauge workers on the single diagnostic gateway — one client at a time.
 *
 * Policy = HOLD-UNTIL-PINGED (a refinement of their session mode): acquire the lease once, hold it and the
 * connection, and step aside ONLY when a waiter sends the 1-byte nudge (which gw_reserve() emits on every
 * failed acquire). This is wire-compatible with their diagnostic_lease.h (same bind + nudge), gives correct
 * round-robin (each failed re-acquire re-pings the new holder), and — unlike their unconditional 500 ms
 * recycle — is fully TRANSPARENT when nothing else contends: the poller just binds 42861 and keeps polling,
 * so there is no solo-refresh stutter and no behaviour change for standalone use.
 *
 * Usage inside a poll loop:
 *     gw_session S;
 *     int fd = gw_session_open(&S, host, port);   // lease+connect, retrying until held or cancelled
 *     if (fd < 0) return 0;                        // cancelled
 *     ...poll on fd...
 *     if (gw_session_pinged(&S)) { gw_session_close(&S); gw_session_backoff(); continue; }  // yield to a waiter
 *     ...on gateway drop: gw_session_close(&S); continue;  // reopen reacquires the lease...
 *     gw_session_close(&S);                        // on stop
 * Header-only (static inline); integer-only; depends on hsfz_core (connect/cancel/mono_ms) + gw_lease. */
#include "hsfz_core.h"
#include "gw_lease.h"
#include <poll.h>
#include <unistd.h>

typedef struct { int fd; int lock; } gw_session;

/* Acquire the lease then connect HSFZ, retrying ~GW_LEASE_RETRY_MS while another client holds the lease or
 * the gateway is down. Returns fd (>=0) with the lease held in s->lock, or -1 if cancelled (hsfz_run_ok==0). */
static inline int gw_session_open(gw_session *s, const char *host, unsigned port) {
    s->fd = -1; s->lock = -1;
    while (hsfz_run_ok()) {
        s->lock = gw_reserve();                       /* EADDRINUSE path already nudged the current holder */
        if (s->lock >= 0) {
            s->fd = hsfz_connect(host, port);
            if (s->fd >= 0) return s->fd;             /* lease + connection both held */
            close(s->lock); s->lock = -1;             /* gateway down: drop the lease, back off, retry */
        }
        { int w; for (w = 0; w < 3 && hsfz_run_ok(); ++w) poll(0, 0, 100); }  /* ~GW_LEASE_RETRY_MS */
    }
    return -1;
}

/* 1 iff another client is waiting for the gateway (sent the nudge ping) — the holder should step aside. */
static inline int gw_session_pinged(gw_session *s) {
    char w;
    return s->lock >= 0 && recv(s->lock, &w, sizeof w, 0) > 0;
}

/* Back off after yielding so the waiter can grab the lease before we try to reacquire it. */
static inline void gw_session_backoff(void) {
    int w; for (w = 0; w < 2 && hsfz_run_ok(); ++w) poll(0, 0, GW_LEASE_YIELD_MS / 2 + 1);
}

static inline void gw_session_close(gw_session *s) {
    if (s->fd >= 0) close(s->fd);
    if (s->lock >= 0) close(s->lock);
    s->fd = s->lock = -1;
}

#endif
