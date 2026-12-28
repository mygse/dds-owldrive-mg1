/* diagbridge — cable-free diagnostic bridge for the NBT Evo apps (the project notes).
 *
 * Owns ONE DSI client to MOSTSubSystem.DSYSMOSTServer and tunnels UDS through the head unit's own
 * diagnostic route (Diagnosis FBlock 06.F0, FktID 050, RoutineControl 0F0B <ecu> <len> <uds>) — the same
 * frame BMW's NBTCarHU sends — so nothing has to be plugged into OBD. It serves that tunnel to the apps
 * as a plain HSFZ server on 127.0.0.1:PORT, so every app keeps its existing hsfz_core exchange code:
 *
 *     app (in HmiMain3D)  --HSFZ/TCP loopback-->  diagbridge  --DSI-->  DSYSMOSTServer --> gateway --> ECU
 *
 * Why a separate process: HmiMain3D is itself a DSI application; a second DSI client inside it is
 * untested, and a fault here must never take the HMI down. One bridge serves all apps (single DSI client).
 *
 * Lifecycle: bind PORT (single-instance lock) -> open tunnel -> listen only once the tunnel is UP ->
 * serve -> exit when the tunnel drops or after 180 s (--idle) without clients. hsfz_core respawns it.
 *
 * Service policy (safety rail): read services go to any ECU; actuator/write services only to the DME
 * (0x12), the class upstream runs over this tunnel, plus the xDrive switch and Light Owl's listed lamp test requests
 * (light_policy.h: 0x43 / 0x44, exact identifiers, lengths and value ranges). Everything else is refused with NRC 0x22 so the app
 * reports a clean failure instead of half-running a write sequence on an unproven route.
 * Clearing fault memories (package 34): service 14 passes ONLY as 14 FF FF FF, to a unit Health Owl knows, and only on a
 * connection that has itself just been told "speed 0" and "Park" by the car (health_policy.h). Every clear is logged.
 * Own control word 4F57 on the loopback connection: "which build are you" and Health Owl's run notes for this log.
 * While the apps are paused after repeated iDrive restarts (owl_pause.h) this program does not run.
 *
 * `diagbridge --probe` = read-only self test for the car (prints what each ECU answers through the tunnel).
 * The MOST/DSI code in most/ is vendored unchanged from inotbarnacle/ID6_apps_prerelease (MIT). */
#define _POSIX_C_SOURCE 200809L
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <signal.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include "most/most_link.h"
#include "most/dsi_client.h"
#include "light_policy.h"
#include "health_policy.h"
#include "owl_pause.h"
#include "bridge_version.h"   /* BRIDGE_BUILD, generated from build/deploy/versions.json */
#ifdef DIAGBRIDGE_DEMO
#include "light_sim.h"
#endif

enum {
    DEFAULT_PORT   = 42880,
    MAX_CLIENTS    = 8,
    OPEN_MS        = 3000,   /* each open phase (client, then target) */
    REQ_WAIT_MS    = 2000,   /* first reply; a pending reply extends to 5 s inside most_link */
    SCAN_WAIT_MS   = 6000,   /* fault-memory reads (19 ..): Health Owl asks units the car may not have; waiting longer
                                lets the head unit's own late refusal end THAT request, not the next one */
    CLEAR_WAIT_MS  = 5000,   /* clearing a fault memory: the unit may take its time before the first answer */
    LOOP_ALARM_S   = 60,     /* a DSI send has no timeout: SIGALRM's default action bounds every loop */
    STOP_ALARM_S   = 15,
    UDS_MAX        = 16,     /* most_link REQ_MAX */
    INNER_MAX      = 512,    /* MOST_INNER_MAX */
    LOG_MAX_BYTES  = 96 * 1024
};

static volatile sig_atomic_t g_run = 1;
static FILE *g_log;
static int g_verbose;
static const char *g_log_path = "/tmp/diagbridge.log";
static unsigned g_idle_s = 180;   /* no client for this long -> release the DSI client and exit */

static uint64_t mono_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000u + (uint64_t)(ts.tv_nsec / 1000000);
}

static void logf_(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
static void logf_(const char *fmt, ...)
{
    va_list ap;
    FILE *out = g_log ? g_log : stderr;
    if (g_log && ftell(g_log) > LOG_MAX_BYTES) {          /* capped: start over rather than grow */
        g_log = freopen(g_log_path, "w", g_log);
        out = g_log ? g_log : stderr;
    }
    fprintf(out, "[%lu.%03u] ", (unsigned long)(mono_ms() / 1000u), (unsigned)(mono_ms() % 1000u));
    va_start(ap, fmt);
    vfprintf(out, fmt, ap);
    va_end(ap);
    fputc('\n', out);
    fflush(out);
}

static void hex(char *out, size_t cap, const uint8_t *b, size_t n)
{
    size_t i, o = 0;
    out[0] = 0;
    for (i = 0; i < n && o + 3 < cap; i++) o += (size_t)snprintf(out + o, cap - o, "%02X", b[i]);
    if (i < n && o + 3 < cap) snprintf(out + o, cap - o, "..");
}

#ifdef DIAGBRIDGE_DEMO
/* EMULATOR-ONLY build (qcc -DDIAGBRIDGE_DEMO -> diagbridge-demo; never staged for the car): no DSI, no
 * tunnel. Every read is answered with synthetic, slowly changing bytes so app pages in the head-unit
 * emulator show populated values for layout review. Writes/actuators are acknowledged without effect. */
static size_t demo_uds(unsigned ecu, const uint8_t *uds, size_t n, uint8_t *resp)
{
    unsigned t = (unsigned)(mono_ms() / 700u), i;
    {   /* Light Owl: two simulated lamps + body controller; while they are asked, the car "stands in Park" */
        static light_sim sim; static int up; static uint64_t last;
        if (!up) { ls_init(&sim); up = 1; }
        if (ecu == 0x40 || ecu == 0x43 || ecu == 0x44) last = mono_ms();
        if (ecu == 0x40 || ecu == 0x43 || ecu == 0x44 || (last && mono_ms() - last < 15000u && ((uds[0] == 0x01 && uds[1] == 0x0D) || (n >= 3 && uds[0] == 0x22 && ((uds[1] == 0x55 && uds[2] == 0x42) || (uds[1] == 0xDA && uds[2] == 0x2E))))))
            return (size_t)ls_request(&sim, (uint32_t)mono_ms(), ecu, uds, (unsigned)n, resp);
    }
    {   /* Health Owl: stands in Park while the gearbox is being asked for it; clearing works, three units behave differently */
        static uint64_t guard_at; static uint8_t cleared[256]; const uint64_t now = mono_ms();
        if (n == 3 && uds[0] == 0x22 && uds[1] == 0xDA && uds[2] == 0x2E) { guard_at = now; resp[0] = 0x62; resp[1] = 0xDA; resp[2] = 0x2E; resp[3] = resp[4] = 0; return 5; }
        if (n == 3 && uds[0] == 0x22 && uds[1] == 0x55 && uds[2] == 0x42) { resp[0] = 0x62; resp[1] = 0x55; resp[2] = 0x42; resp[3] = 4; return 4; }
        if (n == 2 && uds[0] == 0x01 && uds[1] == 0x0D && guard_at && now - guard_at < 15000u) { resp[0] = 0x41; resp[1] = 0x0D; resp[2] = 0; return 3; }
        if (uds[0] == 0x14) {
            struct timespec ts = {0, 400000000}; nanosleep(&ts, 0);
            if (ecu == 0x44) { resp[0] = 0x7F; resp[1] = 0x14; resp[2] = 0x22; return 3; }
            if (ecu == 0x61) { resp[0] = 0x7F; resp[1] = 0x14; resp[2] = 0x25; return 3; }
            cleared[ecu & 0xFF] = 1; resp[0] = 0x54; return 1;
        }
        if (uds[0] == 0x19 && n >= 2 && cleared[ecu & 0xFF]) { resp[0] = 0x59; resp[1] = uds[1]; resp[2] = 0xFF; if (ecu != 0x29) return 3;
                                                               resp[3] = 0x48; resp[4] = 0x07; resp[5] = 0x7C; resp[6] = 0x6D; return 7; }
    }
    if (uds[0] == 0x22 && n >= 3) {
        unsigned did = ((unsigned)uds[1] << 8) | uds[2], len = 2;
        if (did == 0x4000 || did == 0x402D || did == 0xF0D0 || did == 0xF02C || did == 0xF075) len = 100;
        if (did == 0xF150) len = 3;
        if (did == 0xF190) len = 17;
        resp[0] = 0x62; resp[1] = uds[1]; resp[2] = uds[2];
        for (i = 0; i < len; i++) resp[3 + i] = (uint8_t)(0x30 + ((did >> 3) + i * 7 + (i < 2 ? t : t / 4)) % 0x50);
        if (did == 0xF190) memcpy(resp + 3, "WBADEMO0000000000", 17);
        return 3 + len;
    }
    if (uds[0] == 0x01 && n >= 2) { resp[0] = 0x41; resp[1] = uds[1]; resp[2] = (uint8_t)(0x10 + t % 0x30); resp[3] = (uint8_t)(t * 9); resp[4] = 0; resp[5] = 0; return 6; }
    if (uds[0] == 0x19 && n >= 2) {
        static const uint8_t dtc[] = {0xCD,0xBB,0x92,0x27, 0xCD,0x97,0x11,0xAF, 0x48,0x07,0x7C,0x6D, 0x12,0x34,0x56,0x08, 0x80,0x10,0x20,0x2F};
        unsigned k = (ecu == 0x12) ? 5 : (ecu % 3);
        resp[0] = 0x59; resp[1] = uds[1]; resp[2] = 0xFF;
        memcpy(resp + 3, dtc, 4 * k);
        return 3 + 4 * k;
    }
    if (uds[0] == 0x09 && n >= 2) { resp[0] = 0x49; resp[1] = uds[1]; resp[2] = 1; memcpy(resp + 3, "WBADEMO0000000000", 17); return 20; }
    resp[0] = (uint8_t)(uds[0] + 0x40);
    for (i = 1; i < n && i < 4; i++) resp[i] = uds[i];
    return i;
}
#define most_is_up() 1
#endif

static void on_signal(int s) { (void)s; g_run = 0; alarm(STOP_ALARM_S); }

/* ---- service policy ---- */
static int service_allowed(unsigned ecu, const uint8_t *uds, size_t n)
{
    unsigned sid = uds[0];
    if (hp_never(uds, (unsigned)n)) return 0;
    if (sid == 0x14) return hp_clear_ok(ecu, uds, (unsigned)n);     /* before everything else: the engine unit used to get any service 14 */
    switch (sid) {
    case 0x01: case 0x02: case 0x03: case 0x06: case 0x07: case 0x09: case 0x0A:   /* OBD reads */
    case 0x19: case 0x22: case 0x3E:                                               /* UDS reads, tester present */
        return 1;
    case 0x2C: case 0x2E: case 0x2F: case 0x31: case 0x23: case 0x3D: case 0x10:
        if (ecu == 0x29 && n == 4 && uds[0] == 0x2E && uds[1] == 0xDB && uds[2] == 0xE1 && uds[3] <= 1)
            return 1;                       /* ONE exception (user 2026-12-09): the xDrive switch, 2E DB E1 00 / 01 to the stability control */
        if (lp_is_lamp(ecu)) return light_policy_ok(ecu, uds, (unsigned)n);   /* Light Owl (2026-12-25): only what light_policy.h lists */
        return ecu == 0x12;                 /* DME only: the class proven over this tunnel upstream */
    default:
        return 0;
    }
}

/* One UDS request through the tunnel. Returns the reply length (>0) in resp, which is always a UDS reply:
 * the ECU's own (positive or negative), or a synthesized 7F <sid> <nrc> describing the tunnel result
 * (0x25 no response, 0x21 gateway busy/refused, 0x22 refused by policy, 0x13 too long).
 * *closed is set when the tunnel is gone and the bridge must exit. */
static size_t tunnel_uds(unsigned ecu, const uint8_t *uds, size_t n, uint8_t *resp, int *closed, hp_guard *guard)
{
    size_t rlen = 0;
    enum most_rc rc;
    uint8_t nrc;
    *closed = 0;
    if (n == 0) return 0;
    if (n > UDS_MAX) nrc = 0x13;
    else if (!service_allowed(ecu, uds, n)) {
        nrc = uds[0] == 0x14 ? HP_NRC_POLICY : 0x22;
        if (uds[0] == 0x14) logf_("REFUSED by the allow list, not sent: service 14 to ecu %02X, %u bytes", ecu, (unsigned)n);
    }
    else if (uds[0] == 0x14 && !(guard && hp_guard_ok(guard, (unsigned long)mono_ms()))) {
        nrc = HP_NRC_GUARD;
        logf_("REFUSED, not sent: clear for ecu %02X without a fresh answer 'speed 0' and 'Park' on this connection", ecu);
    }
    else if (lp_is_lamp(ecu) && light_is_act(uds, (unsigned)n) && !(guard && hp_lamp_ok(guard, (unsigned long)mono_ms()))) {
        nrc = HP_NRC_GUARD;                 /* package 35: reads and stop commands always pass; a command that moves or dims a lamp needs the car standing in Park */
        logf_("REFUSED, not sent: lamp command for ecu %02X without a recent answer 'speed 0' and 'Park' on this connection", ecu);
    }
    else {
#ifdef DIAGBRIDGE_DEMO
        (void)rc; (void)rlen;
        if (uds[0] == 0x14 && guard) hp_guard_clear(guard);
        return demo_uds(ecu, uds, n, resp);
#endif
        alarm(LOOP_ALARM_S);
        if (uds[0] == 0x14 && guard) hp_guard_clear(guard);          /* one standstill check, one clear */
        rc = most_request_wait((uint8_t)ecu, uds, n, resp, INNER_MAX, &rlen, uds[0] == 0x19 ? SCAN_WAIT_MS : uds[0] == 0x14 ? CLEAR_WAIT_MS : REQ_WAIT_MS);
        alarm(0);
        { static unsigned seen_r, seen_p; unsigned lr = 0, lp = 0;
          most_late_counts(&lr, &lp);
          if (lr != seen_r || lp != seen_p) { logf_("late answers dropped so far: %u refusals, %u replies (last unanswered request before ecu %02X)", lr, lp, ecu); seen_r = lr; seen_p = lp; } }
        if (rc == MOST_REPLY && rlen > 0) return rlen;
        if (rc == MOST_CLOSED) { *closed = 1; return 0; }
        nrc = rc == MOST_NOROUTE ? 0x21 : 0x25;
#ifndef DIAGBRIDGE_DEMO
        if (rc == MOST_NOROUTE) logf_("next line: refused by the head unit's link (code %02X), NOT by ecu %02X", (unsigned)most_refusal_code() & 0xFFu, ecu);
#endif
    }
    resp[0] = 0x7F; resp[1] = uds[0]; resp[2] = nrc;
    return 3;
}

static const char *open_name(enum most_open_rc rc)
{
    return rc == MOST_UP ? "up" : rc == MOST_NO_TARGET ? "no target (06.F0 not in the registry)" :
           rc == MOST_NO_LIBRARY ? "no DSI library" : "no server";
}

static int tunnel_open(void)
{
    enum most_open_rc rc;
#ifdef DIAGBRIDGE_DEMO
    logf_("DEMO build: synthetic ECU data, no tunnel");
    return 0;
#endif
    dsi_client_set_name("diagbridge");
    if (g_verbose) most_log_level(MOST_LOG_I);
    most_set_running(&g_run);
    alarm(LOOP_ALARM_S);
    rc = most_open(OPEN_MS);
    alarm(0);
    logf_("tunnel open: %s", open_name(rc));
    return rc == MOST_UP ? 0 : (int)rc;
}

static void tunnel_close(void)
{
#ifdef DIAGBRIDGE_DEMO
    return;
#endif
    alarm(STOP_ALARM_S);
    if (most_close() != 0) logf_("tunnel close: DSI thread did not stop");
    alarm(0);
}

/* ---- loopback single-instance lock / server ---- */
static int bind_loopback(unsigned port)
{
    struct sockaddr_in a;
    int fd = socket(AF_INET, SOCK_STREAM, 0), on = 1;
    if (fd < 0) return -1;
    setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &on, sizeof on);
    memset(&a, 0, sizeof a);
    a.sin_family = AF_INET;
    a.sin_addr.s_addr = htonl(0x7f000001u);
    a.sin_port = htons((uint16_t)port);
    if (bind(fd, (struct sockaddr *)&a, sizeof a) < 0) { int e = errno; close(fd); errno = e; return -1; }
    return fd;
}

struct client { int fd; uint8_t buf[6 + 2 + 64]; size_t have; hp_guard guard; };
static struct client g_cl[MAX_CLIENTS];
static void car_moved(void) { int i; for (i = 0; i < MAX_CLIENTS; i++) hp_guard_moved(&g_cl[i].guard); }      /* whoever saw it: no clear for anybody */

/* own control word: 1 = build number, 2 = a note of Health Owl for this log (numbers only, never text) */
static int own_word(struct client *c, const uint8_t *b, uint32_t len);

static int send_all(int fd, const uint8_t *b, size_t n)
{
    uint64_t dl = mono_ms() + 1500;
    while (n) {
        ssize_t k = send(fd, b, n, 0);
        if (k > 0) { b += k; n -= (size_t)k; continue; }
        if (k < 0 && (errno == EINTR)) continue;
        if (k < 0 && (errno == EAGAIN || errno == EWOULDBLOCK) && mono_ms() < dl) {
            struct pollfd p; p.fd = fd; p.events = POLLOUT; p.revents = 0;
            poll(&p, 1, 50);
            continue;
        }
        return -1;
    }
    return 0;
}

/* Handles every complete HSFZ frame in c->buf. Returns -1 to drop the client, -2 when the tunnel closed. */
static int client_frames(struct client *c, unsigned long *n_ok, unsigned long *n_fail)
{
    for (;;) {
        uint32_t len;
        unsigned ctrl;
        size_t total;
        if (c->have < 6) return 0;
        len = ((uint32_t)c->buf[0] << 24) | ((uint32_t)c->buf[1] << 16) | ((uint32_t)c->buf[2] << 8) | c->buf[3];
        ctrl = ((unsigned)c->buf[4] << 8) | c->buf[5];
        if (len > sizeof c->buf - 6) return -1;            /* not one of our clients */
        total = 6 + (size_t)len;
        if (c->have < total) return 0;
        if (ctrl == 1 && len >= 3) {
            uint8_t out[6 + 2 + INNER_MAX], *resp = out + 8;
            unsigned src = c->buf[6], ecu = c->buf[7];
            const uint8_t *uds = c->buf + 8;
            size_t un = (size_t)len - 2, rn;
            int closed;
            uint64_t t0 = mono_ms();
            int moved = 0;
            rn = tunnel_uds(ecu, uds, un, resp, &closed, &c->guard);
            if (closed) return -2;
            hp_guard_see(&c->guard, (unsigned long)mono_ms(), ecu, uds, (unsigned)un, resp, (unsigned)rn, &moved);
            if (moved) car_moved();
            if (un && uds[0] == 0x14 && !(resp[0] == 0x7F && (resp[2] == HP_NRC_POLICY || resp[2] == HP_NRC_GUARD)))
                logf_("CLEAR ecu %02X: 14 FF FF FF -> %s%02X (%u ms)", ecu, resp[0] == 0x7F ? "refused / no answer, number " : "accepted ", resp[0] == 0x7F ? resp[2] : resp[0], (unsigned)(mono_ms() - t0));
            if (rn) {
                uint32_t ol = (uint32_t)rn + 2;
                out[0] = (uint8_t)(ol >> 24); out[1] = (uint8_t)(ol >> 16); out[2] = (uint8_t)(ol >> 8); out[3] = (uint8_t)ol;
                out[4] = 0; out[5] = 1; out[6] = (uint8_t)ecu; out[7] = (uint8_t)src;
                if (resp[0] == 0x7F) ++*n_fail; else ++*n_ok;
                if (g_verbose || (resp[0] == 0x7F && *n_fail <= 40) || *n_ok <= 12) {
                    char rq[40], rs[40];
                    int vin = un >= 3 && uds[0] == 0x22 && uds[1] == 0xF1 && uds[2] == 0x90;
                    hex(rq, sizeof rq, uds, un);
                    hex(rs, sizeof rs, resp, vin && resp[0] != 0x7F ? 3 : rn);   /* never log the VIN */
                    logf_("ecu %02X  %s -> %s (%u bytes)", ecu, rq, rs, (unsigned)rn);
                }
                if (send_all(c->fd, out, 8 + rn) != 0) return -1;
            }
        }
        else if (ctrl == HP_CTRL) { if (own_word(c, c->buf + 6, len) != 0) return -1; }
        /* any other control word (alive check etc.) is ignored */
        memmove(c->buf, c->buf + total, c->have - total);
        c->have -= total;
    }
}

static int own_word(struct client *c, const uint8_t *b, uint32_t len)
{
    static const char *const END[] = {"?", "all units done", "stopped by the user", "car moved", "car left Park", "speed or gear not readable", "link busy three times", "link lost",
                                      "old link program", "refused by the link program", "no link"};
    if (len == 1 && b[0] == HP_Q_BUILD) {
        const uint8_t r[9] = {0, 0, 0, 3, HP_CTRL >> 8, HP_CTRL & 0xFF, HP_Q_BUILD, (uint8_t)(BRIDGE_BUILD >> 8), (uint8_t)BRIDGE_BUILD};
        return send_all(c->fd, r, sizeof r);
    }
    if (len == 7 && b[0] == HP_NOTE && b[1] == 1) logf_("Health Owl: clear run, %u units%s%s", b[2], b[3] ? ", not started: " : "", b[3] ? END[b[3] < 11 ? b[3] : 0] : "");
    else if (len == 7 && b[0] == HP_NOTE && b[1] == 2) logf_("Health Owl: clear run ended (%s): %u accepted, %u refused, %u no answer, %u not sent", END[b[2] < 11 ? b[2] : 0], b[3], b[4], b[5], b[6]);
    return 0;
}

static int serve(int lfd)
{
    struct client *const cl = g_cl;
    uint64_t pause_at = mono_ms() + 2000;
    unsigned long n_ok = 0, n_fail = 0;
    uint64_t idle_since = mono_ms();
    int i, n_cl = 0, rc = 0;
    for (i = 0; i < MAX_CLIENTS; i++) cl[i].fd = -1;
    if (listen(lfd, 8) < 0) { logf_("listen failed: %d", errno); return 1; }
    fcntl(lfd, F_SETFL, O_NONBLOCK);
    logf_("serving");
    while (g_run) {
        struct pollfd p[MAX_CLIENTS + 1];
        int np = 0, k;
        p[np].fd = lfd; p[np].events = POLLIN; p[np].revents = 0; np++;
        for (i = 0; i < MAX_CLIENTS; i++)
            if (cl[i].fd >= 0) { p[np].fd = cl[i].fd; p[np].events = POLLIN; p[np].revents = 0; np++; }
        k = poll(p, (nfds_t)np, 500);
        if (k < 0 && errno != EINTR) break;
        if (mono_ms() >= pause_at) {
            pause_at = mono_ms() + 2000;
            if (owl_paused()) { logf_("the apps are paused after repeated iDrive restarts, exiting"); break; }
        }
        if (!most_is_up()) { logf_("tunnel lost, exiting"); rc = 2; break; }   /* HU diag service gone: don't linger */
        if (n_cl) idle_since = mono_ms();
        else if (mono_ms() - idle_since > (uint64_t)g_idle_s * 1000u) { logf_("idle, exiting"); break; }
        if (k <= 0) continue;
        if (p[0].revents & POLLIN) {
            int fd = accept(lfd, 0, 0);
            if (fd >= 0) {
                int on = 1;
                for (i = 0; i < MAX_CLIENTS && cl[i].fd >= 0; i++) ;
                if (i == MAX_CLIENTS) close(fd);
                else {
                    setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &on, sizeof on);
                    fcntl(fd, F_SETFL, O_NONBLOCK);
                    cl[i].fd = fd; cl[i].have = 0; hp_guard_moved(&cl[i].guard); n_cl++;
                    logf_("client +%d (%d)", i, n_cl);
                }
            }
        }
        for (k = 1; k < np; k++) {
            struct client *c = 0;
            ssize_t got;
            int r;
            if (!(p[k].revents & (POLLIN | POLLHUP | POLLERR))) continue;
            for (i = 0; i < MAX_CLIENTS; i++) if (cl[i].fd == p[k].fd) c = &cl[i];
            if (!c) continue;
            got = recv(c->fd, c->buf + c->have, sizeof c->buf - c->have, 0);
            if (got < 0 && (errno == EINTR || errno == EAGAIN || errno == EWOULDBLOCK)) continue;
            r = got <= 0 ? -1 : (c->have += (size_t)got, client_frames(c, &n_ok, &n_fail));
            if (r == -2) { logf_("tunnel closed, exiting"); rc = 2; g_run = 0; break; }
            if (r == -1) {
                close(c->fd); c->fd = -1; n_cl--;
                logf_("client -%d (%d)  ok=%lu fail=%lu", (int)(c - cl), n_cl, n_ok, n_fail);
            }
        }
    }
    for (i = 0; i < MAX_CLIENTS; i++) if (cl[i].fd >= 0) close(cl[i].fd);
    logf_("stop  ok=%lu fail=%lu", n_ok, n_fail);
    return rc;
}

/* ---- --probe: read-only self test, printed to stdout ---- */
static int probe(void)
{
    static const struct { unsigned ecu; const char *name; uint8_t uds[3]; unsigned n; } t[] = {
        {0x10, "BDC gateway  22 100B (I-step, BMW's own request)", {0x22, 0x10, 0x0B}, 3},
        {0x12, "DME          22 F150 (SGBD index)",                {0x22, 0xF1, 0x50}, 3},
        {0x12, "DME          01 0C   (OBD rpm)",                   {0x01, 0x0C, 0x00}, 2},
        {0x12, "DME          22 4000 (live block)",                {0x22, 0x40, 0x00}, 3},
        {0x12, "DME          19 02 0C (DTCs)",                     {0x19, 0x02, 0x0C}, 3},
        {0x18, "EGS          22 F150",                             {0x22, 0xF1, 0x50}, 3},
        {0x29, "DSC          22 F150",                             {0x22, 0xF1, 0x50}, 3},
        {0x19, "LMV/VTG      22 F150",                             {0x22, 0xF1, 0x50}, 3},
        {0x60, "KOMBI        22 F150",                             {0x22, 0xF1, 0x50}, 3},
        {0x40, "BDC body     22 F150",                             {0x22, 0xF1, 0x50}, 3},
        {0x30, "EPS          22 F150",                             {0x22, 0xF1, 0x50}, 3},
    };
    unsigned i, ok = 0;
    int rc = tunnel_open();
    printf("diagbridge build %d\ntunnel: %s\n", BRIDGE_BUILD, rc == 0 ? "UP" : open_name((enum most_open_rc)rc));
    if (rc != 0) { tunnel_close(); return 3; }
    for (i = 0; i < sizeof t / sizeof t[0] && g_run; i++) {
        uint8_t resp[INNER_MAX];
        char rs[80];
        int closed;
        uint64_t t0 = mono_ms();
        size_t n = tunnel_uds(t[i].ecu, t[i].uds, t[i].n, resp, &closed, 0);
        if (closed) { printf("%02X %-48s : TUNNEL CLOSED\n", t[i].ecu, t[i].name); break; }
        hex(rs, sizeof rs, resp, n);
        printf("%02X %-48s : %s  %s (%u bytes, %u ms)\n", t[i].ecu, t[i].name,
               resp[0] == 0x7F ? "NEG" : "OK ", rs, (unsigned)n, (unsigned)(mono_ms() - t0));
        if (resp[0] != 0x7F) ok++;
    }
    printf("result: %u/%u answered\n", ok, (unsigned)(sizeof t / sizeof t[0]));
    tunnel_close();
    return ok ? 0 : 4;
}

int main(int argc, char **argv)
{
    unsigned port = DEFAULT_PORT;
    int do_probe = 0, i, lfd, rc;
    struct sigaction sa;
    for (i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--port") && i + 1 < argc) port = (unsigned)atoi(argv[++i]);
        else if (!strcmp(argv[i], "--log") && i + 1 < argc) g_log_path = argv[++i];
        else if (!strcmp(argv[i], "--idle") && i + 1 < argc) g_idle_s = (unsigned)atoi(argv[++i]);
        else if (!strcmp(argv[i], "--probe")) do_probe = 1;
        else if (!strcmp(argv[i], "--verbose")) g_verbose = 1;
        else { fprintf(stderr, "usage: diagbridge [--port N] [--log FILE] [--idle S] [--verbose] [--probe]\n"); return 64; }
    }
    memset(&sa, 0, sizeof sa);
    sa.sa_handler = on_signal;
    sigaction(SIGTERM, &sa, 0); sigaction(SIGINT, &sa, 0); sigaction(SIGHUP, &sa, 0);
    signal(SIGPIPE, SIG_IGN);

    lfd = bind_loopback(port);                      /* the single-instance lock, held before any DSI use */
    if (lfd < 0) {
        if (do_probe) printf("a diagbridge is already serving on port %u (apps are using the tunnel); "
                             "close the apps' pages for %d s and retry\n", port, (int)g_idle_s);
        if (!do_probe) {
            int e = errno;
            g_log = fopen(g_log_path, "a");
            logf_("port %u busy (errno %d): another diagbridge is serving, exiting", port, e);
        }
        return do_probe ? 5 : 0;
    }
    if (do_probe) { rc = probe(); close(lfd); return rc; }

    g_log = fopen(g_log_path, "a");
    logf_("diagbridge start, build %d, port %u, pid %d", BRIDGE_BUILD, port, (int)getpid());
    if (owl_paused()) { logf_("the apps are paused after repeated iDrive restarts, not starting"); close(lfd); return 0; }
    rc = tunnel_open();
    if (rc == 0) rc = serve(lfd);
    else rc = 3;
    close(lfd);
    tunnel_close();
    logf_("exit %d", rc);
    return rc;
}
