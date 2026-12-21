/* tuning_data.c — in-process DME poller for TuningOwl (live-tuning monitor). Reads the MG1 DME's
 * target/actual tuning signals over UDS 0x22 (+ OBD 0x01 baro/rpm), decodes big-endian with CONSTANT
 * divisors (no __aeabi_idiv / soft-FP), tracks session min/max on the actuals, publishes the shared
 * frame via a seqlock. READ-ONLY. Signal map + scalings: the project notes.
 * Coexists with the inotbarnacle apps via the 127.0.0.1:42861 gateway lease (gw_session.h). */
#define _POSIX_C_SOURCE 200112L
#include "tuning_data.h"
#include "hsfz_core.h"
#include "gw_session.h"
#include <poll.h>
#include <stdint.h>
#include <string.h>
#include <unistd.h>

enum { DME = 0x12, DME2 = 0x13, EGS = 0x18 };   /* DME2: the second engine unit of a V8 (one unit per bank) */
enum { TICK_MS = 120, STALE_MS = 3000, DEAD_MS = 4000 };

static unsigned u16(const unsigned char *p, unsigned o) { return ((unsigned)p[o] << 8) | p[o + 1]; }
static int      s16(const unsigned char *p, unsigned o) { int v = (int)u16(p, o); return v >= 0x8000 ? v - 0x10000 : v; }
static unsigned u32(const unsigned char *p, unsigned o) {
    return ((unsigned)p[o] << 24) | ((unsigned)p[o + 1] << 16) | ((unsigned)p[o + 2] << 8) | p[o + 3];
}
static int iabs(int v) { return v < 0 ? -v : v; }

/* one single-value UDS 0x22 DID -> u16 raw (big-endian). returns 1 on a >=2-byte reply. */
static int rd16(int fd, unsigned did, int *raw) {
    unsigned char b[16];
    int n = hsfz_read_did(fd, DME, did, b, sizeof b);
    if (n < 2) return 0;
    *raw = (int)u16(b, 0);
    return 1;
}
static int rds16(int fd, unsigned did, int *raw) {
    int v; if (!rd16(fd, did, &v)) return 0;
    *raw = v >= 0x8000 ? v - 0x10000 : v; return 1;
}
static int rds8(int fd, unsigned did, int *raw) {
    unsigned char b[16];
    int n = hsfz_read_did(fd, DME, did, b, sizeof b);
    if (n < 1) return 0;
    *raw = b[0] >= 0x80 ? (int)b[0] - 256 : (int)b[0]; return 1;
}

static const unsigned MIS_DID[8] = { 0x4B23, 0x4B24, 0x4B25, 0x4B30, 0x4B31, 0x4B32, 0x4B33, 0x4B34 };

/* ---- speed modes (user 2026-12-06: one round took about a second) ----
 * 0 everything every round. 1 fast values every round; oil, coolant target, air pressure, the OBD cross-check and the
 * six misfire counters take turns, one per round. 2 as 1, but only what the page shows: no misfire counters on the
 * live page, only the block + misfire counters on the knock page; targets every second round. 3 as 2, with the nine
 * fast values asked in two requests (22 with 7 + 2 identifiers; the cable-free link carries at most 16 request bytes);
 * steps down to 5, 3 per request, then singles when refused. */
static volatile int g_speed = 1, g_page = 0;
void tuning_set_mode(int speed, int page) { g_speed = speed < 0 ? 0 : speed > 3 ? 3 : speed; g_page = page; }

enum { FAST_N = 9 };
static const unsigned FAST_DID[FAST_N] = { 0x4205, 0x5640, 0x5658, 0x554A, 0x5717, 0x4AB0, 0x56C1, 0x4704, 0x59FD };
static const unsigned char FAST_LEN[FAST_N] = { 2, 2, 2, 2, 2, 2, 2, 2, 1 };
static const unsigned char FAST_SIGNED[FAST_N] = { 0, 0, 0, 1, 1, 0, 0, 0, 1 };

static void fast_apply(tuning_frame *L, uint64_t *last_ms, uint64_t now, unsigned k, int raw, int *tqa_fresh) {
    switch (k) {
    case 0: L->boost_act_hpa = raw * 20 / 256;    mm_update(&L->mm[MM_BOOST], L->boost_act_hpa);  last_ms[TS_4205] = now; break;
    case 1: L->afr_act_x100 = raw * 1470 / 4096;  mm_update(&L->mm[MM_AFR], L->afr_act_x100);     last_ms[TS_5640] = now; break;
    case 2: L->rail_act_dbar = raw / 5;           mm_update(&L->mm[MM_RAIL], L->rail_act_dbar);   last_ms[TS_5658] = now; break;
    case 3: L->retard_ddeg = raw;                 mm_update(&L->mm[MM_RETARD], L->retard_ddeg);   last_ms[TS_554A] = now; break;
    case 4: L->torque_act_dNm = raw;              mm_update(&L->mm[MM_TORQUE], L->torque_act_dNm); last_ms[TS_5717] = now; *tqa_fresh = 1; break;
    case 5: L->boost_tgt_hpa = raw * 10 / 256;    last_ms[TS_4AB0] = now; break;
    case 6: L->rail_tgt_dbar = raw / 5;           last_ms[TS_56C1] = now; break;
    case 7: L->afr_tgt_x100 = raw * 1470 / 4096;  last_ms[TS_4704] = now; break;
    default: L->timing_tgt_ddeg = raw * 15 / 2;   last_ms[TS_59FD] = now; break;
    }
}
static int fast_single(int fd, unsigned k, int *raw) {
    unsigned char b[8];
    int n = hsfz_read_did(fd, DME, FAST_DID[k], b, sizeof b);
    if (n < (int)FAST_LEN[k]) return 0;
    if (FAST_LEN[k] == 1) *raw = FAST_SIGNED[k] ? (int)(signed char)b[0] : (int)b[0];
    else { int v = (int)(((unsigned)b[0] << 8) | b[1]); *raw = FAST_SIGNED[k] && v >= 0x8000 ? v - 0x10000 : v; }
    return 1;
}
/* One request for the identifiers first..first+cnt-1 of the fast list. 1 = every value came back and was applied. */
static int fast_multi(int fd, unsigned first, unsigned cnt, tuning_frame *L, uint64_t *last_ms, uint64_t now, int *tqa_fresh) {
    unsigned char req[1 + 2 * FAST_N], pre[3], rep[96];
    unsigned nrc = 0, i, pos = 1; int n, raw[FAST_N];
    req[0] = 0x22;
    for (i = 0; i < cnt; ++i) { req[1 + 2 * i] = (unsigned char)(FAST_DID[first + i] >> 8); req[2 + 2 * i] = (unsigned char)FAST_DID[first + i]; }
    pre[0] = 0x62; pre[1] = req[1]; pre[2] = req[2];
    n = hsfz_exchange(fd, DME, req, 1 + 2 * cnt, pre, 3, rep, sizeof rep, 600, &nrc);
    if (n < 3) return 0;
    for (i = 0; i < cnt; ++i) {                             /* every value must carry its own identifier, in order */
        unsigned k = first + i, len = FAST_LEN[k];
        if (pos + 2 + len > (unsigned)n || rep[pos] != (unsigned char)(FAST_DID[k] >> 8) || rep[pos + 1] != (unsigned char)FAST_DID[k]) return 0;
        if (len == 1) raw[i] = FAST_SIGNED[k] ? (int)(signed char)rep[pos + 2] : (int)rep[pos + 2];
        else { int v = (int)(((unsigned)rep[pos + 2] << 8) | rep[pos + 3]); raw[i] = FAST_SIGNED[k] && v >= 0x8000 ? v - 0x10000 : v; }
        pos += 2 + len;
    }
    for (i = 0; i < cnt; ++i) fast_apply(L, last_ms, now, first + i, raw[i], tqa_fresh);
    return 1;
}

int tuning_poll_run(const char *host, unsigned port, tuning_frame *frame,
                    volatile sig_atomic_t *running, volatile sig_atomic_t *reset) {
    unsigned round = 0, rate_n = 0, slow_i = 0; uint64_t rate_t0 = 0;
    int multi_n = 7, multi_fail = 0;          /* mode 3: identifiers per request in use (the cable-free link carries 16 request bytes = 7), failures at that size */
    unsigned mis_seen = 0, mis_rot = 0; int mis_fail[8], egs_fail = 0;   /* which misfire counters ever answered / rounds without an answer; knock-page turn */
    tuning_frame L;
    uint64_t last_ms[TS_N];
    sig_atomic_t last_reset = reset ? *reset : 0;
    unsigned i;
    int fd, yielded = 0;
    gw_session S;

    memset(&L, 0, sizeof L);
    for (i = 0; i < 8; ++i) { L.knock_mVms[i] = -1; L.misfire[i] = -1; }
    { unsigned k; for (k = 0; k < 8; ++k) mis_fail[k] = 0; }
    for (i = 0; i < TS_N; ++i) last_ms[i] = 0;
    hsfz_set_cancel(running);

    while (hsfz_run_ok()) {
        L.connected = 0; frame->seq++; frame->connected = 0; frame->seq++;
        fd = gw_session_open(&S, host, port);
        if (fd < 0) return 0;
        L.connected = 1; hsfz_note_dme(fd);

        { uint64_t last_ok = hsfz_mono_ms();
          while (hsfz_run_ok()) {
            uint64_t now = hsfz_mono_ms();
            unsigned char b[128];
            int n, raw, any = 0, rpm_fresh = 0, tqa_fresh = 0;

            if (reset && *reset != last_reset) { mm_reset(L.mm, MM_N); last_reset = *reset; }
            const int sp = g_speed, knockpg = g_speed >= 2 && g_page == 1;
            const int v8 = hsfz_dme_cylinders() == 8;
            const unsigned ncyl = v8 ? 8u : 6u, kn_n = v8 ? 4u : 6u;      /* counters to ask; knock slots of one unit */
            const unsigned slow_n = (sp >= 2 && !knockpg) ? 4u : 4u + ncyl, slow = slow_i < slow_n ? slow_i : 0u;   /* 0 oil, 1 coolant target, 2 air pressure, 3 OBD rpm, 4.. misfire */
            ++round; slow_i = slow + 1u >= slow_n ? 0u : slow + 1u;      /* no division by a variable: the car's C library has no unsigned divide helper */
#define SLOW(k) (sp == 0 || (!knockpg && slow == (unsigned)(k)))
            if (!rate_t0) rate_t0 = now;
            if (now - rate_t0 >= 2000u) { L.rate_x10 = rate_n * 5u; rate_n = 0; rate_t0 = now; }   /* rounds in a 2 s window -> per second x 10 */
            ++rate_n; L.speed = sp; L.multi = sp >= 3 ? multi_n : 0;
            mis_rot = mis_rot + 1u >= (v8 ? 4u : 3u) ? 0u : mis_rot + 1u;

            /* ---- 0x4000 omnibus: rpm, IAT, coolant(act), timing(act), torque(tgt), batt, knock x6 ---- */
            n = hsfz_read_did(fd, DME, 0x4000, b, sizeof b);
            if (n >= 27) {
                L.rpm             = u16(b, 6) >> 1;
                L.iat_dC          = (int)b[14] * 75 / 10 - 480;
                L.cool_act_dC     = s16(b, 15) - 2731;
                L.timing_act_ddeg = s16(b, 17);
                L.torque_tgt_dNm  = s16(b, 23) * 5;            /* *0.5 Nm -> deci-Nm */
                L.batt_cV         = s16(b, 25) * 2;
                for (i = 0; i < kn_n; ++i)
                    L.knock_mVms[i] = ((unsigned)n >= 35 + 4 * i) ? (int)(u32(b, 31 + 4 * i) / 1311) : -1;
                if (!v8) { L.knock_mVms[6] = -1; L.knock_mVms[7] = -1; }
                mm_update(&L.mm[MM_IAT], L.iat_dC);     mm_update(&L.mm[MM_COOL], L.cool_act_dC);
                mm_update(&L.mm[MM_TIMING], L.timing_act_ddeg); mm_update(&L.mm[MM_RPM], (int)L.rpm);
                for (i = 0; i < kn_n; ++i) if (L.knock_mVms[i] >= 0) mm_update(&L.mm[MM_KN1 + i], L.knock_mVms[i]);
                last_ms[TS_4000] = now; any = 1; rpm_fresh = 1;
            }
            /* ---- V8 only: the second engine unit runs the other bank; its knock slots 1-4 = cylinders 5-8.
             *      Asked on the knock page (and in speed mode 0). UNPROVEN ON A CAR (files only). ---- */
            if (v8 && (g_page == 1 || sp == 0)) {
                n = hsfz_read_did(fd, DME2, 0x4000, b, sizeof b);
                if (n >= 35) {
                    for (i = 0; i < 4; ++i) {
                        L.knock_mVms[4 + i] = ((unsigned)n >= 35 + 4 * i) ? (int)(u32(b, 31 + 4 * i) / 1311) : -1;
                        if (L.knock_mVms[4 + i] >= 0) mm_update(&L.mm[TUNING_MM_KN(4 + i)], L.knock_mVms[4 + i]);
                    }
                    last_ms[TS_4000B] = now; any = 1;
                }
            }

            /* ---- oil, single-value reads (car 2026-12-04: F02C and F075 are service-31 test ROUTINES in the
             *      SGBD function table, not 22 reads, so the DME never answered them). SG_FUNKTIONEN, service 22:
             *      0x5822 TEMP_OEL u8 raw-60 degC (else 0x4402 ITOEL u16 *0.75-48); 0x586F OELDRUCK s16 hPa
             *      (else 0x4436 absolute u16 hPa, minus ~1 bar). Marked fresh in the TS_F075 slot. ---- */
            if (SLOW(0)) { int okT = 0, okP = 0;
              n = hsfz_read_did(fd, DME, 0x5822, b, sizeof b);
              if (n >= 1) { L.oilt_C = (int)b[0] - 60; okT = 1; }
              else { n = hsfz_read_did(fd, DME, 0x4402, b, sizeof b);
                     if (n >= 2) { L.oilt_C = (int)u16(b, 0) * 3 / 4 - 48; okT = 1; } }
              n = hsfz_read_did(fd, DME, 0x586F, b, sizeof b);
              if (n >= 2) { L.oilp_act_cbar = s16(b, 0) / 10; okP = 1; }
              else { n = hsfz_read_did(fd, DME, 0x4436, b, sizeof b);
                     if (n >= 2) { L.oilp_act_cbar = ((int)u16(b, 0) - 1013) / 10; okP = 1; } }
              if (okT) mm_update(&L.mm[MM_OILT], L.oilt_C);
              if (okP) mm_update(&L.mm[MM_OILP], L.oilp_act_cbar);
              if (okT && okP) { last_ms[TS_F075] = now; any = 1; } }

            /* ---- single-value target/actual DIDs ---- */
            if (!knockpg) {                              /* the nine fast values: actuals 0..4, targets 5..8 */
                const int want_tgt = sp < 2 || (round & 1u) == 0u;
                unsigned k; int done = 0;
                if (sp >= 3 && multi_n > 0) {
                    unsigned first = 0; done = 1;
                    while (first < (unsigned)FAST_N && done) {
                        unsigned cnt = (unsigned)FAST_N - first; if (cnt > (unsigned)multi_n) cnt = (unsigned)multi_n;
                        if (!fast_multi(fd, first, cnt, &L, last_ms, now, &tqa_fresh)) done = 0;
                        first += cnt;
                    }
                    if (done) { multi_fail = 0; any = 1; }
                    else if (++multi_fail >= 2) { multi_n = multi_n == 7 ? 5 : multi_n == 5 ? 3 : 0; multi_fail = 0; }   /* refused: smaller, then singles */
                }
                if (!done)
                    for (k = 0; k < (unsigned)FAST_N; ++k) {
                        if (k >= 5u && !want_tgt) continue;
                        if (fast_single(fd, k, &raw)) { fast_apply(&L, last_ms, now, k, raw, &tqa_fresh); any = 1; }
                    }
            }
            if (SLOW(1) && rds16(fd, 0x4310, &raw)) { L.cool_tgt_dC   = raw / 10;       last_ms[TS_4310] = now; any = 1; }

            /* ---- per-cylinder misfire counters ---- */
            for (i = 0; i < ncyl; ++i) {
                if (!(SLOW(4 + i) || (knockpg && i / 2u == mis_rot))) continue;      /* knock page: two counters per round */
                if (rd16(fd, MIS_DID[i], &raw)) { L.misfire[i] = raw; mm_update(&L.mm[TUNING_MM_MIS(i)], raw); last_ms[TUNING_TS_MIS(i)] = now; any = 1;
                                                  mis_seen |= 1u << i; mis_fail[i] = 0; L.cyl_absent &= ~(1u << i); }
                /* never answered, while the engine unit answers everything else and another cylinder's counter:
                 * after 5 rounds the cylinder is taken as not existing (a four-cylinder engine) */
                else if (i < 6u && rpm_fresh && !(mis_seen & (1u << i)) && mis_seen && ++mis_fail[i] >= 5) L.cyl_absent |= 1u << i;
            }

            /* ---- OBD: barometric (boost gauge zero) + rpm cross-check ---- */
            n = SLOW(2) ? hsfz_read_obd(fd, DME, 0x33, b, 1) : -1;
            if (n >= 1) { L.baro_hpa = (int)b[0] * 10; last_ms[TS_BARO] = now; any = 1; }
            /* ---- gearbox oil temperature, in the turn of the air pressure: the gearbox unit, else (some refuse it) the engine unit ---- */
            if (SLOW(2)) { int tv = 0, ok = 0;
              if (egs_fail < 3) { n = hsfz_read_did(fd, EGS, 0xD9D0, b, sizeof b);
                                  if (n >= 1 && b[0]) { tv = ((int)b[0] - 40) * 10; ok = 1; egs_fail = 0; } else ++egs_fail; }
              if (!ok) { n = hsfz_read_did(fd, DME, 0x4150, b, sizeof b);
                         if (n >= 22) { tv = s16(b, 20) - 2731; ok = tv > -390; } }          /* -40 C = "no value" */
              if (ok) { L.trans_dC = tv; mm_update(&L.mm[MM_TRANS], tv); last_ms[TS_TRANS] = now; any = 1; } }
            n = SLOW(3) ? hsfz_read_obd(fd, DME, 0x0C, b, 2) : -1;
            if (n >= 2) { L.rpm_obd = u16(b, 0) >> 2; last_ms[TS_RPMOBD] = now; any = 1; }

            /* horsepower (crank, est): Nm*rpm/7121 == deci-Nm*rpm/71210 */
            if (rpm_fresh && L.rpm > 0) {
                L.hp_tgt = L.torque_tgt_dNm * (int)L.rpm / 71210;
                L.hp_act = L.torque_act_dNm * (int)L.rpm / 71210;
                if (tqa_fresh) mm_update(&L.mm[MM_HP], L.hp_act);
            }

            if (any) last_ok = now;
            else if (hsfz_link_dead(now, last_ok, DEAD_MS)) break;

            L.valid = 0;
            for (i = 0; i < TS_N; ++i) {                 /* values that take turns stay valid for longer */
                const unsigned lim = (sp >= 1 && (i == TS_TRANS || i == TS_F075 || i == TS_4310 || i == TS_BARO || i == TS_RPMOBD || i == TS_MIS7 || i == TS_MIS8 || (i >= TS_MIS1 && i < TS_MIS1 + 6u))) ? 20000u : STALE_MS;
                if (last_ms[i] && now - last_ms[i] < lim) L.valid |= 1u << i;
            }
            { int batt_ok = (L.batt_cV >= 800 && L.batt_cV <= 1600);
              int rpm_ok  = !(L.valid & (1u << TS_RPMOBD)) ? 1 : (iabs((int)L.rpm - (int)L.rpm_obd) <= 400);
              L.layout_ok = ((L.valid & (1u << TS_4000)) && batt_ok && rpm_ok) ? 1 : 0; }

            if (!hsfz_run_ok()) break;
            frame->seq++;
            { tuning_frame *F = frame;
              F->boost_tgt_hpa = L.boost_tgt_hpa; F->boost_act_hpa = L.boost_act_hpa; F->baro_hpa = L.baro_hpa;
              F->iat_dC = L.iat_dC; F->afr_tgt_x100 = L.afr_tgt_x100; F->afr_act_x100 = L.afr_act_x100;
              F->rail_tgt_dbar = L.rail_tgt_dbar; F->rail_act_dbar = L.rail_act_dbar;
              F->timing_tgt_ddeg = L.timing_tgt_ddeg; F->timing_act_ddeg = L.timing_act_ddeg;
              F->retard_ddeg = L.retard_ddeg; F->torque_tgt_dNm = L.torque_tgt_dNm; F->torque_act_dNm = L.torque_act_dNm;
              F->rpm = L.rpm; F->hp_tgt = L.hp_tgt; F->hp_act = L.hp_act;
              F->cool_tgt_dC = L.cool_tgt_dC; F->cool_act_dC = L.cool_act_dC;
              F->oilp_tgt_cbar = L.oilp_tgt_cbar; F->oilp_act_cbar = L.oilp_act_cbar; F->oilt_C = L.oilt_C; F->trans_dC = L.trans_dC;
              for (i = 0; i < 8; ++i) { F->knock_mVms[i] = L.knock_mVms[i]; F->misfire[i] = L.misfire[i]; }
              F->batt_cV = L.batt_cV; F->rpm_obd = L.rpm_obd;
              F->valid = L.valid; F->layout_ok = L.layout_ok; F->connected = L.connected; F->cyl_absent = L.cyl_absent;
              F->rate_x10 = L.rate_x10; F->speed = L.speed; F->multi = L.multi;
              { int c = hsfz_dme_cylinders(); unsigned k;     /* known engine: its cylinder count decides, whatever the counters answer */
                F->cylinders = c;
                if (c > 0) { for (k = 0; k < 8u; ++k) if ((int)k >= c) F->cyl_absent |= 1u << k; }
                else F->cyl_absent |= 0xC0u; }                 /* unknown engine: never more than six */
              for (i = 0; i < MM_N; ++i) F->mm[i] = L.mm[i]; }
            frame->seq++;

            if (gw_session_pinged(&S)) { yielded = 1; break; }
            { uint64_t el = hsfz_mono_ms() - now; int idle = el < TICK_MS ? (int)(TICK_MS - el) : 2; poll(0, 0, idle); }
          }
        }
        gw_session_close(&S);
        if (!hsfz_run_ok()) return 0;
        L.connected = 0; frame->seq++; frame->connected = 0; frame->seq++;
        if (yielded) { yielded = 0; gw_session_backoff(); }
    }
    return 0;
}

/* ============================================================================================
 *  One-shot DID probe (diagnostic) — READ-ONLY. Mirrors HealthOwl's scan: fire each DID/PID once
 *  with an NRC-capturing exchange and report the raw reply / NRC / no-reply, so a blank channel
 *  shows WHY at the car. Integer/format-only (no division, no soft-FP).
 * ============================================================================================ */
static const char *dbg_nrc(unsigned c) {
    switch (c) {
        case 0x10: return "generalReject";
        case 0x11: return "svcNotSupported";
        case 0x12: return "subFnNotSupp";
        case 0x13: return "wrongLength";
        case 0x22: return "condsNotCorrect";
        case 0x31: return "requestOutOfRange";
        case 0x33: return "securityDenied";
        case 0x35: return "invalidKey";
        case 0x7E: return "subFnNotSupp(sess)";
        case 0x7F: return "svcNotSupp(sess)";
        default:   return "nrc";
    }
}

static unsigned dbg_ecu = DME;   /* the unit dbg_one asks (the second unit for the V8 lines) */
/* probe one channel: obd==0 -> UDS "22 hi lo"; obd==1 -> OBD "01 pid". Append one report line. */
static void dbg_one(int fd, int obd, unsigned id, const char *label, char *out, unsigned cap, unsigned *pos) {
    unsigned char req[3], pre[3], rep[80];
    unsigned nrc = 0, rl, pl; int hdr, n, j; uint64_t t0 = hsfz_mono_ms();   /* time per request: where a slow page loses it */
    if (obd) { req[0] = 0x01; req[1] = (unsigned char)id;                       rl = 2;
               pre[0] = 0x41; pre[1] = (unsigned char)id;                       pl = 2; hdr = 2;
               hsfz_emit(out, cap, pos, "%-8s 01 %02X ", label, id & 0xFFu); }
    else     { req[0] = 0x22; req[1] = (unsigned char)(id >> 8); req[2] = (unsigned char)id; rl = 3;
               pre[0] = 0x62; pre[1] = req[1]; pre[2] = req[2];                  pl = 3; hdr = 3;
               hsfz_emit(out, cap, pos, "%-8s 22 %04X ", label, id & 0xFFFFu); }
    n = hsfz_exchange(fd, dbg_ecu, req, rl, pre, pl, rep, sizeof rep, 1000, &nrc);
    { unsigned ms = (unsigned)(hsfz_mono_ms() - t0);
      if (n == -2)      hsfz_emit(out, cap, pos, "NRC %02X %ums\n", nrc, ms);
      else if (n < 0)   hsfz_emit(out, cap, pos, "no reply %ums\n", ms);
      else if (n < hdr) hsfz_emit(out, cap, pos, "short(%d)\n", n);
      else { hsfz_emit(out, cap, pos, "OK");
             for (j = hdr; j < n && j < hdr + 6; ++j) hsfz_emit(out, cap, pos, " %02X", rep[j]);
             hsfz_emit(out, cap, pos, " %ums\n", ms); } }
}

static void dbg_multi(int fd, unsigned cnt, const char *label, char *out, unsigned cap, unsigned *pos) {
    unsigned char req[1 + 2 * FAST_N], pre[3], rep[96];
    unsigned nrc = 0, i; int n, j;
    req[0] = 0x22;
    for (i = 0; i < cnt; ++i) { req[1 + 2 * i] = (unsigned char)(FAST_DID[i] >> 8); req[2 + 2 * i] = (unsigned char)FAST_DID[i]; }
    pre[0] = 0x62; pre[1] = req[1]; pre[2] = req[2];
    hsfz_emit(out, cap, pos, "%-8s 22 x%u ", label, cnt);
    n = hsfz_exchange(fd, DME, req, 1 + 2 * cnt, pre, 3, rep, sizeof rep, 1000, &nrc);
    if (n == -2)    hsfz_emit(out, cap, pos, "NRC %02X %s\n", nrc, dbg_nrc(nrc));
    else if (n < 0) hsfz_emit(out, cap, pos, "no reply\n");
    else { hsfz_emit(out, cap, pos, "OK %d bytes", n);
           for (j = 1; j < n && j < 9; ++j) hsfz_emit(out, cap, pos, " %02X", rep[j]);
           hsfz_emit(out, cap, pos, "\n"); }
}

/* one grouped request exactly as an app sends it: reply length, first bytes, time */
static void dbg_raw(int fd, const unsigned char *req, unsigned rl, const char *label, char *out, unsigned cap, unsigned *pos) {
    unsigned char pre[1], rep[96]; unsigned nrc = 0; int n, j; uint64_t t0 = hsfz_mono_ms();
    pre[0] = (unsigned char)(req[0] + 0x40);
    hsfz_emit(out, cap, pos, "%-8s %02X x%u ", label, req[0], req[0] == 0x01 ? rl - 1u : (rl - 1u) >> 1);
    n = hsfz_exchange(fd, DME, req, rl, pre, 1, rep, sizeof rep, 1000, &nrc);
    { unsigned ms = (unsigned)(hsfz_mono_ms() - t0);
      if (n == -2)    hsfz_emit(out, cap, pos, "NRC %02X %ums\n", nrc, ms);
      else if (n < 0) hsfz_emit(out, cap, pos, "no reply %ums\n", ms);
      else { hsfz_emit(out, cap, pos, "OK %d bytes", n);
             for (j = 1; j < n && j < 7; ++j) hsfz_emit(out, cap, pos, " %02X", rep[j]);
             hsfz_emit(out, cap, pos, " %ums\n", ms); } }
}

int tuning_debug_report(const char *host, unsigned port, char *out, unsigned cap,
                        volatile sig_atomic_t *running) {
    int fd; unsigned pos = 0;
    hsfz_set_cancel(running);
    if (out && cap) out[0] = 0;
    fd = hsfz_connect(host, port);
    if (fd < 0) { hsfz_emit(out, cap, &pos, "Gateway unavailable.\n"); return -1; }
    hsfz_emit(out, cap, &pos, "DID probe (read-only) - reply / NRC per channel:\n");
    hsfz_note_dme(fd);
    hsfz_emit(out, cap, &pos, "engine unit id %06X %s\n", hsfz_dme_index(), hsfz_dme_verified() == 1 ? "(verified)" : hsfz_dme_verified() == 2 ? "(file-checked)" : hsfz_dme_verified() == 0 ? "(NOT verified)" : "(no answer)");
    dbg_one(fd, 0, 0x4000, "blk-4000", out, cap, &pos);
    if (hsfz_dme_cylinders() == 8 || hsfz_dme_verified() == 0) {   /* V8 or an engine unit not in the list: is there a second unit? */
        dbg_ecu = DME2;
        dbg_one(fd, 0, 0xF150, "u2-id", out, cap, &pos);
        dbg_one(fd, 0, 0x4000, "u2-blk", out, cap, &pos);
        dbg_one(fd, 0, 0x4B23, "u2-misf1", out, cap, &pos);
        dbg_one(fd, 0, 0x4B33, "u2-misf7", out, cap, &pos);
        dbg_ecu = DME;
        dbg_one(fd, 0, 0x4B33, "misf-7", out, cap, &pos);
        dbg_one(fd, 0, 0x4B34, "misf-8", out, cap, &pos);
    }
    dbg_multi(fd, 2, "multi-2", out, cap, &pos);   /* speed mode 3: several identifiers in one request */
    dbg_multi(fd, 7, "multi-7", out, cap, &pos);
    { static const unsigned char gs[] = {0x22, 0x42,0x05, 0x57,0x17, 0x55,0x32, 0x48,0x12, 0x58,0x22};   /* Sport Owl */
      static const unsigned char ge[] = {0x22, 0x4A,0xBC, 0x58,0x22, 0x58,0x6F};                          /* Engine Owl */
      static const unsigned char go[] = {0x01, 0x0C, 0x0B, 0x34};                                          /* Engine Owl, OBD */
      static const unsigned char gt[] = {0x01, 0x0C, 0x0D, 0x05, 0x0F, 0x0E, 0x0B};                        /* Track Owl, OBD */
      dbg_raw(fd, gs, sizeof gs, "grp-sprt", out, cap, &pos);
      dbg_raw(fd, ge, sizeof ge, "grp-eng", out, cap, &pos);
      dbg_raw(fd, go, sizeof go, "obd-x3", out, cap, &pos);
      dbg_raw(fd, gt, sizeof gt, "obd-x6", out, cap, &pos); }
    dbg_one(fd, 0, 0x5532, "acc-long", out, cap, &pos);   /* Sport Owl: g-meter, longitudinal */
    dbg_one(fd, 0, 0x4812, "acc-lat", out, cap, &pos);    /* Sport Owl: g-meter, lateral */
    dbg_one(fd, 1, 0x0D, "speed-obd", out, cap, &pos);    /* Sport / Launch Owl: road speed */
    dbg_one(fd, 0, 0xF150, "unit-id", out, cap, &pos);   /* rpm/iat/cool/timing/tq/batt/knock block */
    dbg_one(fd, 0, 0x5822, "oilT-5822", out, cap, &pos);  /* oil temp u8 raw-60 */
    dbg_one(fd, 0, 0x4402, "oilT-4402", out, cap, &pos);  /* oil temp u16 *0.75-48 */
    dbg_one(fd, 0, 0x4425, "oilT-sump", out, cap, &pos);  /* sump temp s16 /10 */
    dbg_one(fd, 0, 0x586F, "oilP-586F", out, cap, &pos);  /* oil pressure s16 hPa */
    dbg_one(fd, 0, 0x4436, "oilP-abs",  out, cap, &pos);  /* oil pressure absolute u16 hPa */
    dbg_one(fd, 0, 0x564F, "gear-564F", out, cap, &pos);  /* gear incl. N and R */
    dbg_one(fd, 0, 0x5542, "gear-5542", out, cap, &pos);  /* gear as sent on the bus */
    dbg_one(fd, 0, 0x4ABC, "maf-4ABC",  out, cap, &pos);  /* air mass u16 *0.1 kg/h */
    dbg_one(fd, 0, 0x5511, "maf-5511",  out, cap, &pos);  /* modelled air mass s16 *0.1 kg/h */
    dbg_one(fd, 0, 0x4AB0, "boost-t",  out, cap, &pos);
    dbg_one(fd, 0, 0x4205, "boost-a",  out, cap, &pos);
    dbg_one(fd, 0, 0x56C1, "rail-t",   out, cap, &pos);
    dbg_one(fd, 0, 0x5658, "rail-a",   out, cap, &pos);
    dbg_one(fd, 0, 0x4704, "afr-t",    out, cap, &pos);
    dbg_one(fd, 0, 0x5640, "afr-a",    out, cap, &pos);
    dbg_one(fd, 0, 0x59FD, "timing-t", out, cap, &pos);
    dbg_one(fd, 0, 0x554A, "retard",   out, cap, &pos);
    dbg_one(fd, 0, 0x5717, "torque-a", out, cap, &pos);
    dbg_one(fd, 0, 0x4310, "cool-t",   out, cap, &pos);
    dbg_ecu = EGS; dbg_one(fd, 0, 0xD9D0, "trans-egs", out, cap, &pos); dbg_ecu = DME;
    dbg_one(fd, 0, 0x4150, "trans-dme", out, cap, &pos);
    dbg_one(fd, 0, 0x4B23, "misf-1",   out, cap, &pos);
    dbg_one(fd, 0, 0x4B30, "misf-4",   out, cap, &pos);
    /* package 29: standard OBD sources the shared reader (owl_read.c) uses for the added rows and as fallbacks */
    dbg_one(fd, 1, 0x04,   "load-obd", out, cap, &pos);   /* engine load */
    dbg_one(fd, 1, 0x06,   "stft-obd", out, cap, &pos);   /* fuel trim short */
    dbg_one(fd, 1, 0x07,   "ltft-obd", out, cap, &pos);   /* fuel trim long */
    dbg_one(fd, 1, 0x10,   "maf-obd",  out, cap, &pos);   /* air mass (fallback of 22 4ABC) */
    dbg_one(fd, 1, 0x11,   "tps-obd",  out, cap, &pos);   /* throttle (fallback of the block) */
    dbg_one(fd, 1, 0x0F,   "iat-obd",  out, cap, &pos);   /* intake temp (fallback of the block) */
    dbg_one(fd, 1, 0x05,   "cool-obd", out, cap, &pos);   /* coolant (fallback of the block) */
    dbg_one(fd, 1, 0x0E,   "tim-obd",  out, cap, &pos);   /* timing (fallback of the block) */
    dbg_one(fd, 1, 0x23,   "rail-obd", out, cap, &pos);   /* rail pressure (fallback of 22 5658) */
    dbg_one(fd, 1, 0x34,   "lam-obd",  out, cap, &pos);   /* lambda / AFR (fallback of 22 5640) */
    dbg_one(fd, 1, 0x33,   "baro",     out, cap, &pos);
    dbg_one(fd, 1, 0x0C,   "rpm-obd",  out, cap, &pos);
    close(fd);
    hsfz_emit(out, cap, &pos, "OK=positive reply+bytes. NRC=refused. Read-only probe.\n");
    return 0;
}
