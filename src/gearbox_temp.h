#ifndef GEARBOX_TEMP_H
#define GEARBOX_TEMP_H
/* gearbox_temp.h -- gearbox oil temperature, one place for every reader (2026-12-27, package 33).
 *
 * WHY THE VALUE WAS MISSING: the readers asked the gearbox unit for 22 D9D0. That identifier exists only in the
 * description of the 2018 gearbox unit (GSZFBCE, identification 0F25D0). The development car's unit identifies as
 * 0F21D0 = GSZFB1, whose description has no D9D0 but 22 DA12; the unit refuses D9D0 (NRC 31, car log 2026-12-25).
 * The fallback 22 4150 of the engine unit is the block of a MANUAL gearbox' gear sensor: all zero on an automatic.
 *
 * Sources, in this order (the first one that gives a value is kept for the rest of the session):
 *   gearbox unit 22 DA12  GETRIEBEOELTMEPERATUR (sic), signed int, x 1, -48 degC   (GSZFB1)
 *   gearbox unit 22 D9D0  EGS_SENSOREN, byte 0, -40 degC                           (GSZFBCE)
 *   engine unit  22 4650  TEMP_GETRIEBE (tget_msg, received from the gearbox), unsigned char, x 0.75, -48 degC   (DME8FF_R)
 *   engine unit  22 4150  gear sensor block, bytes 20-21, x 0.1, -273.14 degC      (DME8FF_R, manual gearbox)
 * READ-ONLY (service 22). A refusal costs one short request, once: a source that gave nothing is not asked again until
 * the whole list was tried and GBT_RETRY_MS passed. A source that is silent (slow failure) ends the turn, so one turn
 * never pays two time-outs. A source that has worked is dropped only after GBT_DROP failures in a row.
 * Integer only, literal divisors. Header-only; the choice lives per app (static). */
#include "hsfz_core.h"

enum { GBT_N = 4, GBT_DROP = 5, GBT_RETRY_MS = 60000, GBT_SLOW_MS = 1500, GBT_LO = -390, GBT_HI = 2000 };

/* 1 = *deci holds a value in deci-degC, 0 = nothing this time. Call it once per turn of the value. */
static int gearbox_temp_read(int fd, int *deci) {
    static const struct { unsigned char ecu; unsigned short did; unsigned char need; } SRC[GBT_N] = {
        {0x18, 0xDA12, 2}, {0x18, 0xD9D0, 1}, {0x12, 0x4650, 1}, {0x12, 0x4150, 22} };
    static unsigned at, fails; static int works; static uint64_t retry_at;
    const uint64_t t0 = hsfz_mono_ms();
    if (at >= (unsigned)GBT_N) { if (t0 < retry_at) return 0; at = 0; }
    while (at < (unsigned)GBT_N && hsfz_run_ok()) {
        unsigned char b[40]; int v = -10000;
        const int n = hsfz_read_did(fd, SRC[at].ecu, SRC[at].did, b, sizeof b);
        if (n >= (int)SRC[at].need) switch (at) {
            case 0:  v = (int)(((unsigned)b[0] << 8) | b[1]); if (v >= 0x8000) v -= 0x10000; v = v > -100 && v < 400 ? (v - 48) * 10 : -10000; break;
            case 1:  if (b[0] && b[0] != 0xFF) v = ((int)b[0] - 40) * 10; break;       /* raw 0 = empty reply (car 2026-12-04) */
            case 2:  if (b[0] != 0xFF) v = (int)b[0] * 15 / 2 - 480; break;
            default: v = (int)(((unsigned)b[20] << 8) | b[21]) - 2731; break;          /* 0 or 233.1 K = no value */
        }
        if (v > GBT_LO && v < GBT_HI) { *deci = v; works = 1; fails = 0; return 1; }
        if (works && ++fails < (unsigned)GBT_DROP) return 0;                            /* a hiccup of the working source */
        works = 0; fails = 0; ++at;
        if (hsfz_mono_ms() - t0 >= (uint64_t)GBT_SLOW_MS) break;
    }
    if (at >= (unsigned)GBT_N) retry_at = hsfz_mono_ms() + GBT_RETRY_MS;
    return 0;
}
#endif
