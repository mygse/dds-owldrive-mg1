/* headlight_hsfz.c — in-process FLM2 LWR control over HSFZ.
 * Folds the old headlight-worker-qnx into a library unit so the NBT plugin can run it on a thread
 * instead of spawning a QNX executable. The HSFZ transport now lives in the shared hsfz_core
 * (extracted verbatim from this file's original core). FLM2 UDS encodings are byte-identical to
 * headlight_worker.c (validated by tools/test_flm2_gateway.py), so the host test still applies.
 *
 * REALITY unchanged: the commanded LWR move is TRANSIENT (FLM re-levels from ride-height sensors);
 * this is a test tool, not an aim fix. Standstill-gated; LWR must be referenced.
 * ANY on-car actuation is GATED (car present, standstill, user confirm).
 */
#include "headlight_hsfz.h"
#include "hsfz_core.h"
#include <stdlib.h>   /* abs */
#include <string.h>   /* strcmp */
#include <unistd.h>   /* close */

enum { FLM2_LEFT = 0x43, FLM2_RIGHT = 0x44, DME = 0x12 };
enum { TENTHS_MIN = -100, TENTHS_MAX = 100 };

static int req(int fd, unsigned ecu, const unsigned char *r, unsigned n,
               const unsigned char *ack, unsigned an, unsigned char *rep, unsigned cap, unsigned *nrc) {
    return hsfz_exchange(fd, ecu, r, n, ack, an, rep, cap, 2500, nrc);
}

/* ---- FLM2 LWR ops (encodings identical to headlight_worker.c) ---- */
static int stationary(int fd) {
    const unsigned char r[] = {0x01, 0x0D}, a[] = {0x41, 0x0D};
    unsigned char rep[16]; unsigned nrc;
    int n = req(fd, DME, r, sizeof r, a, sizeof a, rep, sizeof rep, &nrc);
    return n == 3 && rep[2] == 0;
}
/* 22 D9 FB -> [62 D9 FB ref pos_hi pos_lo]; tenths = raw*2 - 400. */
static int read_lwr(int fd, unsigned ecu, int *referenced, int *tenths) {
    const unsigned char r[] = {0x22, 0xD9, 0xFB}, a[] = {0x62, 0xD9, 0xFB};
    unsigned char rep[32]; unsigned nrc;
    int n = req(fd, ecu, r, sizeof r, a, sizeof a, rep, sizeof rep, &nrc);
    if (n < 6) return -1;
    if (referenced) *referenced = rep[3];
    { unsigned raw = (unsigned)(rep[4] << 8) | rep[5]; if (tenths) *tenths = (int)raw * 2 - 400; }
    return 0;
}
/* 31 01 A5 4F pos_hi pos_lo speed time ; pos raw = tenths*10 + 2000 ; ack 71 01 A5 4F. */
static void set_lwr(int fd, unsigned ecu, int tenths, unsigned char speed, unsigned char hold,
                    char *out, unsigned cap, unsigned *pos) {
    if (tenths < TENTHS_MIN) tenths = TENTHS_MIN;
    if (tenths > TENTHS_MAX) tenths = TENTHS_MAX;
    unsigned raw = (unsigned)(tenths * 10 + 2000);
    const unsigned char r[] = {0x31, 0x01, 0xA5, 0x4F, (unsigned char)(raw >> 8), (unsigned char)raw, speed, hold};
    const unsigned char a[] = {0x71, 0x01, 0xA5, 0x4F};
    unsigned char rep[32]; unsigned nrc;
    int n = req(fd, ecu, r, sizeof r, a, sizeof a, rep, sizeof rep, &nrc);
    if (n >= (int)sizeof a) hsfz_emit(out, cap, pos, "FLM2 %02X: LWR -> %+d.%d deg (raw %04X) accepted.\n", ecu, tenths/10, abs(tenths%10), raw);
    else if (n == -2)      hsfz_emit(out, cap, pos, "FLM2 %02X: refused (NRC %02X).\n", ecu, nrc);
    else                   hsfz_emit(out, cap, pos, "FLM2 %02X: no confirmation (r=%d).\n", ecu, n);
}
static void reference(int fd, unsigned ecu, char *out, unsigned cap, unsigned *pos) {
    const unsigned char r[] = {0x2E, 0xD9, 0xFD, 0x02, 0x00}, a[] = {0x6E, 0xD9, 0xFD};
    unsigned char rep[16]; unsigned nrc;
    int n = req(fd, ecu, r, sizeof r, a, sizeof a, rep, sizeof rep, &nrc);
    hsfz_emit(out, cap, pos, "FLM2 %02X: %s\n", ecu, n >= 3 ? "LWR reference/home requested." : "LWR reference not confirmed.");
}
static void stop_routine(int fd, unsigned ecu, char *out, unsigned cap, unsigned *pos) {
    const unsigned char r[] = {0x31, 0x02, 0xA5, 0x4F}, a[] = {0x71, 0x02, 0xA5, 0x4F};
    unsigned char rep[16]; unsigned nrc;
    req(fd, ecu, r, sizeof r, a, sizeof a, rep, sizeof rep, &nrc);
    hsfz_emit(out, cap, pos, "FLM2 %02X: routine stopped (handed back to auto-leveling).\n", ecu);
}
static void do_read(int fd, unsigned ecu, char *out, unsigned cap, unsigned *pos) {
    int ref = -1, t = 0;
    if (read_lwr(fd, ecu, &ref, &t) == 0) hsfz_emit(out, cap, pos, "FLM2 %02X: referenced=%d, LWR angle=%+d.%d deg\n", ecu, ref, t/10, abs(t%10));
    else hsfz_emit(out, cap, pos, "FLM2 %02X: LWR read failed.\n", ecu);
}
static void do_move(int fd, unsigned ecu, const char *cmd, int value, char *out, unsigned cap, unsigned *pos) {
    int ref = -1, cur = 0;
    if (!stationary(fd)) { hsfz_emit(out, cap, pos, "Blocked: vehicle must be stationary (ignition on).\n"); return; }
    if (read_lwr(fd, ecu, &ref, &cur) != 0) { hsfz_emit(out, cap, pos, "FLM2 %02X: cannot read LWR; aborting.\n", ecu); return; }
    if (!ref) { hsfz_emit(out, cap, pos, "FLM2 %02X: LWR not referenced; run 'reference' first.\n", ecu); return; }
    int target = !strcmp(cmd, "set") ? value : !strcmp(cmd, "up") ? cur + value : cur - value;
    set_lwr(fd, ecu, target, 0x14, 0x0A, out, cap, pos);
}
static unsigned pick(const char *s) {
    if (!strcmp(s, "43") || !strcmp(s, "left"))  return FLM2_LEFT;
    if (!strcmp(s, "44") || !strcmp(s, "right")) return FLM2_RIGHT;
    return 0;
}

int headlight_hsfz_run(const char *host, unsigned port, const char *ecu_s, const char *cmd,
                       int value, char *out, unsigned outcap, volatile sig_atomic_t *running) {
    unsigned pos = 0;
    if (out && outcap) out[0] = 0;
    hsfz_set_cancel(running);
    if (!host) { hsfz_emit(out, outcap, &pos, "No gateway host.\n"); return -1; }
    int fd = hsfz_connect_cable(host, port);
    if (fd < 0) { hsfz_emit(out, outcap, &pos, "Diagnostic gateway unavailable.\n"); return -1; }
    unsigned ecu = pick(ecu_s), both[2] = {FLM2_LEFT, FLM2_RIGHT}, k;
    for (k = 0; k < 2; ++k) {
        unsigned e = ecu ? ecu : both[k];
        if      (!strcmp(cmd, "read"))      do_read(fd, e, out, outcap, &pos);
        else if (!strcmp(cmd, "reference")) reference(fd, e, out, outcap, &pos);
        else if (!strcmp(cmd, "stop"))      stop_routine(fd, e, out, outcap, &pos);
        else                                do_move(fd, e, cmd, value, out, outcap, &pos);
        if (ecu) break;
    }
    close(fd);
    if (!pos) hsfz_emit(out, outcap, &pos, "No result.\n");
    return 0;
}
