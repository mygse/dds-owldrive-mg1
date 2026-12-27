/* owl_read.c — one shared, demand-driven live-data reader (see owl_read.h). 2026-12-20, package 29.
 *
 * Every decode formula, timing constant and the connection / lease / reconnect pattern is taken from the
 * existing readers (tuning_data.c, trackdeck_data.c, sport_data.c, engine_data.c, xdrive_live.c); the source
 * line of each formula is named beside it. READ-ONLY: this file sends requests only through hsfz_read_did,
 * hsfz_read_obd and hsfz_read_group (services 0x22 and 0x01); it builds no request bytes itself.
 * Integer only; every division is by a literal constant (the car's C library has no __aeabi_idiv). */
#define _POSIX_C_SOURCE 200112L
#include "owl_read.h"
#include "hsfz_core.h"
#include "gw_session.h"
#include "minmax.h"
#include "gearbox_temp.h"
#include <poll.h>
#include <stdint.h>
#include <string.h>
#include <unistd.h>

enum { DME = 0x12, DME2 = 0x13 };                                 /* tuning_data.c:15 */
enum { TICK_MS = 120, FAST_MS = 3000, SLOW_MS = 20000, DEAD_MS = 4000,   /* tuning_data.c:16, :247 */
       G_WINDOW_MS = 250,                                         /* sport_data.c:14 */
       HOLD_MS = 8000,                                            /* a value keeps its last reading this long (trackdeck_data.c STALE_MS); FAST_MS with OWL_X_STRICT */
       FB_RETRY_MS = 15000,                                       /* a source that worked before is tried again this often */
       QUIET_MS = 1000,                                           /* an unanswered group that took longer: no single requests this round */
       FB_AFTER = 2,                                              /* primary failed twice in a row -> OBD fallback */
       AMB_ASSUME_MS = 3000, AMB_ASSUMED_HPA = 1013 };            /* ambient silent 3 s -> boost against 1013 hPa (package 29, C3) */

#define B(id) (1u << (id))
#define ALL_VALS ((1u << OV_COUNT) - 1u)

static unsigned u16(const unsigned char *p, unsigned o) { return ((unsigned)p[o] << 8) | p[o + 1]; }
static int      s16(const unsigned char *p, unsigned o) { int v = (int)u16(p, o); return v >= 0x8000 ? v - 0x10000 : v; }
static unsigned u32(const unsigned char *p, unsigned o) {
    return ((unsigned)p[o] << 24) | ((unsigned)p[o + 1] << 16) | ((unsigned)p[o + 2] << 8) | p[o + 3];
}

/* ---- plain engine-unit values (service 22), the ones that may share one request ---- */
enum { D_BOOST, D_BOOST_T, D_AFR, D_AFR_T, D_RAIL, D_RAIL_T, D_TIM_T, D_KR, D_TQ, D_COOL_T,
       D_OILT, D_OILT2, D_OILP, D_OILP2, D_GEAR, D_MAF, D_ACCL, D_ACCQ, D_PEDAL, D_N };
static const hsfz_item DIDS[D_N] = {
    {0x4205, 2}, {0x4AB0, 2}, {0x5640, 2}, {0x4704, 2}, {0x5658, 2}, {0x56C1, 2}, {0x59FD, 1}, {0x554A, 2},
    {0x5717, 2}, {0x4310, 2}, {0x5822, 1}, {0x4402, 2}, {0x586F, 2}, {0x4436, 2}, {0x564F, 1}, {0x4ABC, 2},
    {0x5532, 2}, {0x4812, 2},
    {0x5814, 2} };   /* accelerator pedal: DME8FF_R SG_FUNKTIONEN FAHRPEDWINKEL_NORM 0x5814 STAT_FAHRPEDWINKEL_NORM_WERT,
                      * signed int, x 0.01220703 % (= 100/8192), APP_r, service 22 (2026-12-21) */

/* ---- standard OBD (service 01) ---- */
enum { O_RPM, O_SPEED, O_IAT, O_MAF, O_TPS, O_LOAD, O_BARO, O_LAM, O_RAIL, O_STFT, O_LTFT, O_TIM, O_COOL, O_PEDAL, O_N };
static const hsfz_item OBDS[O_N] = {   /* answer bytes as trackdeck_data.c:108 / engine_data.c:30 */
    {0x0C, 2}, {0x0D, 1}, {0x0F, 1}, {0x10, 2}, {0x11, 1}, {0x04, 1}, {0x33, 1}, {0x34, 4}, {0x23, 2},
    {0x06, 1}, {0x07, 1}, {0x0E, 1}, {0x05, 1},
    {0x49, 1} };     /* SAE J1979 PID 49 accelerator pedal position D, A x 100 / 255 % */
static const unsigned char OBD_MIN[O_N] = { 2, 1, 1, 2, 1, 1, 1, 2, 2, 1, 1, 1, 1, 1 };   /* single read: bytes needed */

static const unsigned MIS_DID[8] = { 0x4B23, 0x4B24, 0x4B25, 0x4B30, 0x4B31, 0x4B32, 0x4B33, 0x4B34 };   /* tuning_data.c:44 */

/* values whose engine-unit source has an OBD (or second engine-unit) fallback */
#define BLOCK_FB  (B(OV_RPM) | B(OV_IAT) | B(OV_THROTTLE) | B(OV_TIMING) | B(OV_COOLANT))
#define HAS_FB    (BLOCK_FB | B(OV_MAF) | B(OV_AFR) | B(OV_LAMBDA) | B(OV_RAIL) | B(OV_OIL_TEMP) | B(OV_OIL_PRESS) | B(OV_ACC_LONG) | B(OV_PEDAL))
/* values that take turns (one slot per round) and stay fresh for 20 s (tuning_data.c:135, :247) */
#define TEMP_VALS (B(OV_COOLANT) | B(OV_IAT))      /* read every round, but slow by nature: may stay for 20 s as well */
/* raw FFFF = 'not available' for these unsigned values (car 2026-12-25: 22 5640 -> FFFF with the engine off) */
#define NA_SLOTS ((1u << D_BOOST) | (1u << D_BOOST_T) | (1u << D_AFR) | (1u << D_AFR_T) | (1u << D_RAIL) | (1u << D_RAIL_T) | (1u << D_MAF) | (1u << D_OILT2) | (1u << D_OILP2))
#define SLOW_VALS (B(OV_OIL_TEMP) | B(OV_OIL_PRESS) | B(OV_AMBIENT) | B(OV_TRANS))
enum { SL_OILT, SL_OILP, SL_COOLT, SL_AMB, SL_TRANS, SL_N };

/* ======================= requests: plain DIDs, grouped like tuning_data speed mode 3 ======================= */
/* Reads the slots in `want` into v (4 bytes per slot). Groups of *multi_n identifiers (7 -> 5 -> 3 -> singles; the
 * cable-free link carries at most 16 request bytes = 7 identifiers, tuning_data.c:104). A group that is not answered
 * whole is read again one by one; when those single reads all answer, the group form itself was the problem: two such
 * rounds step the size down (tuning_data.c:202). A value that also fails alone is a bad value, not a bad group: the
 * size stays. First round of a connection: single requests only (tuning_data.c:46-51 / sport_data.c:67).
 * A value that fails alone while another one of its group answers is asked alone from then on (*alone), so it cannot
 * spoil the group of the others again. A group that ran into a time-out is not followed by single requests the first
 * time (*quiet), and later only until a value that is known to exist fails as well: the link is silent, and each of
 * them would cost another time-out (package 33). */
static unsigned fetch_dids(int fd, unsigned want, unsigned char *v, int *multi_n, int *multi_fail, unsigned *alone, int *quiet, int grouped_ok, int *any) {
    unsigned idx[D_N], n = 0, ng, i, first = 0, got = 0;
    unsigned char b[16];
    for (i = 0; i < (unsigned)D_N; ++i) if (want & ~*alone & (1u << i)) idx[n++] = i;
    ng = n;                                                               /* these may share a request */
    for (i = 0; i < (unsigned)D_N; ++i) if (want & *alone & (1u << i)) idx[n++] = i;
    while (first < n && hsfz_run_ok()) {
        unsigned cnt = first < ng ? ng - first : 1u, k, m = 0, refused = 0, singles_ok = 1, tried_group = 0, bad = 0, okn = 0;
        if (grouped_ok && *multi_n > 1 && cnt > 1u) {
            hsfz_item it[7]; unsigned char gv[7 * 4];
            if (cnt > (unsigned)*multi_n) cnt = (unsigned)*multi_n;
            for (k = 0; k < cnt; ++k) it[k] = DIDS[idx[first + k]];
            { const uint64_t t0 = hsfz_mono_ms();
              m = hsfz_read_group(fd, DME, 0, it, cnt, gv, &refused);
              if (m || refused) *quiet = 0;
              else if (hsfz_mono_ms() - t0 >= (uint64_t)QUIET_MS && (!(*quiet & 1) || (*quiet & 4))) { *quiet |= 1; break; } }
            tried_group = 1;
            if (refused) m = 0;                                   /* reply of the wrong shape: do not build on it */
            for (k = 0; k < cnt; ++k) if (m & (1u << k)) { memcpy(v + 4 * idx[first + k], gv + 4 * k, it[k].len); got |= 1u << idx[first + k]; }
            if (m == (1u << cnt) - 1u) { *multi_fail = 0; *any = 1; first += cnt; continue; }
            if (m) *any = 1;
        } else cnt = 1;
        for (k = 0; k < cnt; ++k) {
            const unsigned s = idx[first + k];
            if (got & (1u << s)) continue;
            { int r = hsfz_read_did(fd, DME, DIDS[s].id, b, sizeof b);
              if (r >= (int)DIDS[s].len) { memcpy(v + 4 * s, b, DIDS[s].len); got |= 1u << s; *any = 1; ++okn; *alone &= ~(1u << s); }
              else { singles_ok = 0; bad |= 1u << s; if (hsfz_unit_quiet(DME)) { if (okn) *alone |= bad; return got; } } }
        }
        if (tried_group && (okn || m)) *alone |= bad;
        if (tried_group && singles_ok && ++*multi_fail >= 2) {
            *multi_n = *multi_n == 7 ? 5 : *multi_n == 5 ? 3 : 0; *multi_fail = 0;
        }
        first += cnt;
    }
    return got;
}

/* ======================= requests: OBD, grouped like trackdeck_data.c:149-173 ======================= */
/* First round single; then up to six PIDs per request; a refusal (or a partial answer) switches groups off for the
 * rest of this reader run, two unanswered groups in a row switch them off for this connection. */
static unsigned fetch_obd(int fd, unsigned want, unsigned char *v, int *group_off, int *obd_fail, int *quiet, int grouped_ok, int *any) {
    unsigned idx[O_N], n = 0, i, first = 0, got = 0;
    unsigned char b[8];
    for (i = 0; i < (unsigned)O_N; ++i) if (want & (1u << i)) idx[n++] = i;
    while (first < n && hsfz_run_ok()) {
        unsigned cnt = n - first, k, m = 0, refused = 0, unanswered = 0;
        if (grouped_ok && !*group_off && *obd_fail < 2 && cnt > 1u) {
            hsfz_item it[6]; unsigned char gv[6 * 4];
            if (cnt > 6u) cnt = 6u;
            for (k = 0; k < cnt; ++k) it[k] = OBDS[idx[first + k]];
            { const uint64_t t0 = hsfz_mono_ms();
              m = hsfz_read_group(fd, DME, 1, it, cnt, gv, &refused);
              if (m || refused) *quiet = 0;
              else if (hsfz_mono_ms() - t0 >= (uint64_t)QUIET_MS && (!(*quiet & 2) || (*quiet & 4))) { *quiet |= 2; break; } }   /* the link is silent: next round */
            if (m == (1u << cnt) - 1u && !refused) {
                for (k = 0; k < cnt; ++k) { memcpy(v + 4 * idx[first + k], gv + 4 * k, it[k].len); got |= 1u << idx[first + k]; }
                *obd_fail = 0; *any = 1; first += cnt; continue;
            }
            if (refused || m) *group_off = 1; else unanswered = 1;   /* counted below, only when single requests do work */
        } else cnt = 1;
        for (k = 0; k < cnt; ++k) {
            const unsigned s = idx[first + k];
            int r = hsfz_read_obd(fd, DME, OBDS[s].id, b, 4);
            if (r >= (int)OBD_MIN[s]) { memset(v + 4 * s, 0, 4); memcpy(v + 4 * s, b, (unsigned)r > 4u ? 4u : (unsigned)r); got |= 1u << s; *any = 1;
                                          if (unanswered) { ++*obd_fail; unanswered = 0; } }
            else if (hsfz_unit_quiet(DME)) return got;                /* silent link: next round */
        }
        first += cnt;
    }
    return got;
}

/* ======================= publishing (seqlock, odd = write in progress) ======================= */
static void publish(owl_frame *F, const owl_frame *L) {
    unsigned i;
    F->seq++;
    F->connected = L->connected; F->dme_verified = L->dme_verified;
    F->fresh = L->fresh; F->tfresh = L->tfresh; F->seen = L->seen; F->rate_x10 = L->rate_x10;
    for (i = 0; i < (unsigned)OV_COUNT; ++i) { F->val[i] = L->val[i]; F->tgt[i] = L->tgt[i]; F->mn[i] = L->mn[i]; F->mx[i] = L->mx[i]; }
    F->ncyl = L->ncyl; F->cyl_absent = L->cyl_absent;
    for (i = 0; i < 8u; ++i) { F->knock_mVms[i] = L->knock_mVms[i]; F->knock_mn[i] = L->knock_mn[i]; F->knock_mx[i] = L->knock_mx[i]; F->misfire[i] = L->misfire[i]; }
    F->knock_fresh = L->knock_fresh; F->misfire_fresh = L->misfire_fresh;
    F->seq++;
}
static void publish_connected(owl_frame *F, int c) { F->seq++; F->connected = c; F->seq++; }

int owl_read_run(const char *host, unsigned port, owl_frame *frame, volatile sig_atomic_t *running,
                 volatile unsigned *want, volatile unsigned *want_tgt, volatile unsigned *extras,
                 volatile sig_atomic_t *reset_req) {
    owl_frame L;
    uint64_t vms[OV_COUNT], tms[OV_COUNT], kms[8], mms[8], rate_t0 = 0;
    unsigned i, tgt_mask = 0, rate_n = 0, slow_i = 0, mis_seen = 0, mis_rot = 0;
    int multi_n = 7, multi_fail = 0, obd_group_off = 0, mis_fail[8];   /* reader-run scope, as tuning_data.c:104-105 */
    int baro_hpa = 0;                         /* ambient pressure, 0 = not read yet (trackdeck_data.c:21) */
    mm_t kmm[8];
    sig_atomic_t last_reset = reset_req ? *reset_req : 0;
    gw_session S; int fd, yielded = 0;

    memset(&L, 0, sizeof L);
    for (i = 0; i < 8u; ++i) { L.knock_mVms[i] = -1; L.misfire[i] = -1; L.knock_mn[i] = -1; L.knock_mx[i] = -1; mis_fail[i] = 0; kms[i] = 0; mms[i] = 0; }
    mm_reset(kmm, 8);
    for (i = 0; i < (unsigned)OV_COUNT; ++i) { vms[i] = 0; tms[i] = 0; if (OV_DEF[i].has_tgt) tgt_mask |= B(i); }
    hsfz_set_cancel(running);

    while (hsfz_run_ok()) {
        unsigned fb = 0, prim_ok = 0, alone = 0, rounds = 0; uint64_t fb_retry = 0; int fail[OV_COUNT], obd_fail = 0, quiet = 0, dry = 0, have_g = 0, g_speed = 0; uint64_t g_at = 0; unsigned round_ms = 0;
        uint64_t amb_t0 = 0;          /* first ask for the ambient pressure on this connection while it was never read (0 = not asked) */
        L.connected = 0; publish_connected(frame, 0);
        fd = gw_session_open(&S, host, port);                         /* tuning_data.c:121 */
        if (fd < 0) return 0;
        hsfz_note_dme(fd);                                            /* engine-unit identification at connect */
        L.connected = 1; L.dme_verified = hsfz_dme_verified();
        for (i = 0; i < (unsigned)OV_COUNT; ++i) fail[i] = 0;
        /* an engine unit answered but its type is not in the list: the block layout is confirmed only for known types,
         * so block values with an OBD fallback start on it (user brief 2026-12-20) */
        if (L.dme_verified == 0) fb |= BLOCK_FB;

        { uint64_t last_ok = hsfz_mono_ms();
          while (hsfz_run_ok()) {
            const uint64_t now = hsfz_mono_ms();
            const unsigned w  = want ? (*want & ALL_VALS) : 0u;
            unsigned wt = want_tgt ? (*want_tgt & tgt_mask) : 0u;
            const unsigned x  = extras ? *extras : 0u;
            unsigned need, rd, att, na = 0, dm = 0, om = 0, gotv = 0, gott = 0, dgot = 0, ogot = 0;
            unsigned char blk[128], dv[D_N * 4], ov[O_N * 4], b[64];
            /* ambient never answered, asked for AMB_ASSUME_MS: boost and its target are computed against 1013 hPa; the
             * ambient value itself is NOT published (stays not fresh) and is asked again in its slow slot */
            const int amb_assumed = !baro_hpa && amb_t0 && now - amb_t0 >= (uint64_t)AMB_ASSUME_MS;
            int any = 0, asked = 0, blk_ok = 0, nblk = 0, need_blk = 0, abs_hpa = 0, have_abs = 0, tgt_hpa = 0, have_tgt_abs = 0;

            memset(dv, 0, sizeof dv); memset(ov, 0, sizeof ov);
            if (reset_req && *reset_req != last_reset) {                /* clear min/max and the peak */
                L.seen = 0; for (i = 0; i < (unsigned)OV_COUNT; ++i) { L.mn[i] = 0; L.mx[i] = 0; }
                L.val[OV_PEAK_BOOST] = 0; vms[OV_PEAK_BOOST] = 0;
                mm_reset(kmm, 8); for (i = 0; i < 8u; ++i) { L.knock_mn[i] = -1; L.knock_mx[i] = -1; }
                last_reset = *reset_req;
            }
            if (!rate_t0) rate_t0 = now;
            if (now - rate_t0 >= 2000u) { L.rate_x10 = (int)(rate_n * 5u); rate_n = 0; rate_t0 = now; }   /* tuning_data.c:139 */
            ++rate_n;

            /* ---- what this round needs: the wanted values plus what they are made from ---- */
            need = w;
            if (need & B(OV_PEAK_BOOST)) need |= B(OV_BOOST);
            if (need & B(OV_POWER)) need |= B(OV_TORQUE) | B(OV_RPM);
            if (wt & B(OV_POWER)) { wt |= B(OV_TORQUE); need |= B(OV_RPM); }
            if ((need | wt) & B(OV_BOOST)) need |= B(OV_AMBIENT);
            if ((need & B(OV_ACC_LONG)) && (fb & B(OV_ACC_LONG))) need |= B(OV_SPEED);   /* speed-derived fallback */

            /* ---- slow values take turns: one slot per round, only the wanted ones take a slot (tuning_data.c:135-137);
             *      every wanted one in the first round of a connection, ambient at once while it was never read ---- */
            { unsigned list[SL_N], sn = 0, take = 0;
              if (need & B(OV_OIL_TEMP))  list[sn++] = SL_OILT;
              if (need & B(OV_OIL_PRESS)) list[sn++] = SL_OILP;
              if (wt & B(OV_COOLANT))     list[sn++] = SL_COOLT;
              if (need & B(OV_AMBIENT))   list[sn++] = SL_AMB;
              if (need & B(OV_TRANS))     list[sn++] = SL_TRANS;
              if (!rounds) { for (i = 0; i < sn; ++i) take |= 1u << list[i]; }
              else if (sn) { if (slow_i >= sn) slow_i = 0; take = 1u << list[slow_i]; slow_i = slow_i + 1u >= sn ? 0u : slow_i + 1u; }
              if ((need & B(OV_AMBIENT)) && !baro_hpa && !amb_assumed) take |= 1u << SL_AMB;   /* assumed: back to its turn */
              rd = need & ~SLOW_VALS;
              if (take & (1u << SL_OILT))  rd |= B(OV_OIL_TEMP);
              if (take & (1u << SL_OILP))  rd |= B(OV_OIL_PRESS);
              if (take & (1u << SL_AMB))   rd |= B(OV_AMBIENT);
              if (take & (1u << SL_TRANS)) rd |= B(OV_TRANS);
              if (!(take & (1u << SL_COOLT))) wt &= ~B(OV_COOLANT); }

            /* a source that has worked on this connection and was left for its fallback gets another chance now and then:
             * one failure sends the value back to the fallback (package 33; before, the change lasted until a reconnect) */
            if ((fb & prim_ok) && now >= fb_retry) {
                for (i = 0; i < (unsigned)OV_COUNT; ++i) if (fb & prim_ok & B(i)) fail[i] = FB_AFTER - 1;
                fb &= ~prim_ok; fb_retry = now + FB_RETRY_MS;
            }
            /* ---- sources: engine unit first, the OBD fallback once switched ---- */
#define PRIM(id) ((rd & B(id)) && !(fb & B(id)))
#define FALL(id) ((rd & B(id)) && (fb & B(id)))
            if (PRIM(OV_RPM) || PRIM(OV_IAT) || PRIM(OV_THROTTLE) || PRIM(OV_TIMING) || PRIM(OV_COOLANT) ||
                (rd & (B(OV_BATTERY) | B(OV_CAM_IN) | B(OV_CAM_EX))) || (wt & B(OV_TORQUE)) || (x & OWL_X_KNOCK)) need_blk = 1;
            if (FALL(OV_RPM)) om |= 1u << O_RPM;
            if (rd & B(OV_SPEED)) om |= 1u << O_SPEED;
            if (rd & B(OV_GEAR)) dm |= 1u << D_GEAR;
            if (rd & B(OV_BOOST)) dm |= 1u << D_BOOST;
            if (wt & B(OV_BOOST)) dm |= 1u << D_BOOST_T;
            if (rd & B(OV_AMBIENT)) { om |= 1u << O_BARO; if (!baro_hpa && !amb_t0) amb_t0 = now; }
            if (FALL(OV_IAT)) om |= 1u << O_IAT;
            if (PRIM(OV_MAF)) dm |= 1u << D_MAF;      else if (FALL(OV_MAF)) om |= 1u << O_MAF;
            if (FALL(OV_THROTTLE)) om |= 1u << O_TPS;
            if (rd & B(OV_LOAD)) om |= 1u << O_LOAD;
            if (PRIM(OV_AFR) || PRIM(OV_LAMBDA)) dm |= 1u << D_AFR;
            if (FALL(OV_AFR) || FALL(OV_LAMBDA)) om |= 1u << O_LAM;
            if (wt & (B(OV_AFR) | B(OV_LAMBDA))) dm |= 1u << D_AFR_T;
            if (PRIM(OV_RAIL)) dm |= 1u << D_RAIL;    else if (FALL(OV_RAIL)) om |= 1u << O_RAIL;
            if (wt & B(OV_RAIL)) dm |= 1u << D_RAIL_T;
            if (rd & B(OV_STFT)) om |= 1u << O_STFT;
            if (rd & B(OV_LTFT)) om |= 1u << O_LTFT;
            if (FALL(OV_TIMING)) om |= 1u << O_TIM;
            if (wt & B(OV_TIMING)) dm |= 1u << D_TIM_T;
            if (rd & B(OV_KNOCK_RETARD)) dm |= 1u << D_KR;
            if (rd & B(OV_TORQUE)) dm |= 1u << D_TQ;
            if (FALL(OV_COOLANT)) om |= 1u << O_COOL;
            if (wt & B(OV_COOLANT)) dm |= 1u << D_COOL_T;
            if (PRIM(OV_OIL_TEMP)) dm |= 1u << D_OILT;   else if (FALL(OV_OIL_TEMP)) dm |= 1u << D_OILT2;
            if (PRIM(OV_OIL_PRESS)) dm |= 1u << D_OILP;  else if (FALL(OV_OIL_PRESS)) dm |= 1u << D_OILP2;
            if (PRIM(OV_ACC_LONG)) dm |= 1u << D_ACCL;
            if (rd & B(OV_ACC_LAT)) dm |= 1u << D_ACCQ;
            if (PRIM(OV_PEDAL)) dm |= 1u << D_PEDAL;     else if (FALL(OV_PEDAL)) om |= 1u << O_PEDAL;
            att = rd & ~fb & HAS_FB;                    /* values whose engine-unit source is asked this round */

            /* ---- 22 4000 block: rpm, cams, intake, coolant, timing, throttle, torque request, battery, knock ---- */
            if (need_blk) {
                const uint64_t t0 = hsfz_mono_ms();
                asked = 1;
                nblk = hsfz_read_did(fd, DME, 0x4000, blk, sizeof blk);
                /* the round before brought nothing and this request ran into a time-out too: the link is still silent, so
                 * leave the rest of the round out and publish (the ages of the values stay honest during an outage) */
                if (nblk < 0 && dry && hsfz_mono_ms() - t0 >= (uint64_t)QUIET_MS) { dm = 0; om = 0; rd &= ~B(OV_TRANS); }
                if (nblk >= 27) { blk_ok = 1; any = 1; }                    /* tuning_data.c:145 */
            }
            if (blk_ok) {
                if (PRIM(OV_RPM) && u16(blk, 6) != 0xFFFFu) {   /* FFFF = not available: counts as not read */
                                         L.val[OV_RPM]      = (long)(u16(blk, 6) >> 1);            gotv |= B(OV_RPM); }       /* tuning_data.c:146 */
                if (PRIM(OV_IAT))      { L.val[OV_IAT]      = (long)blk[14] * 75 / 10 - 480;       gotv |= B(OV_IAT); }       /* tuning_data.c:147 */
                if (PRIM(OV_COOLANT))  { L.val[OV_COOLANT]  = s16(blk, 15) - 2731;                 gotv |= B(OV_COOLANT); }   /* tuning_data.c:148 */
                if (PRIM(OV_TIMING))   { L.val[OV_TIMING]   = s16(blk, 17);                        gotv |= B(OV_TIMING); }    /* tuning_data.c:149 */
                if (PRIM(OV_THROTTLE)) { L.val[OV_THROTTLE] = (long)s16(blk, 19) * 5 / 64;         gotv |= B(OV_THROTTLE); }  /* engine_data.c:72 */
                if (rd & B(OV_CAM_IN)) { L.val[OV_CAM_IN]   = (long)s16(blk, 10) * 25 / 16;        gotv |= B(OV_CAM_IN); }    /* engine_data.c:67 */
                if (rd & B(OV_CAM_EX)) { L.val[OV_CAM_EX]   = (long)s16(blk, 12) * 25 / 16;        gotv |= B(OV_CAM_EX); }    /* engine_data.c:68 */
                if (rd & B(OV_BATTERY)){ L.val[OV_BATTERY]  = (long)s16(blk, 25) * 2;              gotv |= B(OV_BATTERY); }   /* tuning_data.c:151 */
                if (wt & B(OV_TORQUE)) { L.tgt[OV_TORQUE]   = (long)s16(blk, 23) * 5;              gott |= B(OV_TORQUE); }    /* tuning_data.c:150 */
            }

            /* ---- plain engine-unit values ---- */
            if (dry && !any) quiet |= 4;                                 /* nothing at all since the last round: one time-out per round is enough */
            if (dm) { asked = 1; dgot = fetch_dids(fd, dm, dv, &multi_n, &multi_fail, &alone, &quiet, rounds > 0u, &any); }
            for (i = 0; i < (unsigned)D_N; ++i)                          /* answered, but 'not available': no value, and no reason for a fallback */
                if ((dgot & NA_SLOTS & (1u << i)) && u16(dv, 4 * i) == 0xFFFFu) {
                    dgot &= ~(1u << i);
                    na |= i == D_AFR ? B(OV_AFR) | B(OV_LAMBDA) : i == D_RAIL ? B(OV_RAIL) : i == D_MAF ? B(OV_MAF) : 0u;
                }
#define DG(s) (dgot & (1u << (s)))
            if (DG(D_GEAR)) { int g = dv[4 * D_GEAR]; if (g >= 1 && g <= 8) { L.val[OV_GEAR] = g; gotv |= B(OV_GEAR); } }   /* xdrive_live.c:111 */
            if (DG(D_BOOST))   { abs_hpa = (int)(u16(dv, 4 * D_BOOST) * 20u / 256u); have_abs = 1; }                  /* trackdeck_data.c:28, tuning_data.c:62 */
            if (DG(D_BOOST_T)) { tgt_hpa = (int)(u16(dv, 4 * D_BOOST_T) * 10u / 256u); have_tgt_abs = 1; }             /* tuning_data.c:67 */
            if (DG(D_MAF))     { L.val[OV_MAF] = (long)u16(dv, 4 * D_MAF); gotv |= B(OV_MAF); }                         /* engine_data.c:109 */
            if (DG(D_AFR)) {   const long r = (long)u16(dv, 4 * D_AFR);
                if (rd & B(OV_AFR))    { L.val[OV_AFR]    = r * 1470 / 4096; gotv |= B(OV_AFR); }                       /* tuning_data.c:63 */
                if (rd & B(OV_LAMBDA)) { L.val[OV_LAMBDA] = r * 125 / 512;   gotv |= B(OV_LAMBDA); } }                  /* raw/4096 = lambda -> x1000 */
            if (DG(D_AFR_T)) { const long r = (long)u16(dv, 4 * D_AFR_T);
                if (wt & B(OV_AFR))    { L.tgt[OV_AFR]    = r * 1470 / 4096; gott |= B(OV_AFR); }                       /* tuning_data.c:69 */
                if (wt & B(OV_LAMBDA)) { L.tgt[OV_LAMBDA] = r * 125 / 512;   gott |= B(OV_LAMBDA); } }
            if (DG(D_RAIL))    { L.val[OV_RAIL] = (long)u16(dv, 4 * D_RAIL) / 5;     gotv |= B(OV_RAIL); }              /* tuning_data.c:64 */
            if (DG(D_RAIL_T))  { L.tgt[OV_RAIL] = (long)u16(dv, 4 * D_RAIL_T) / 5;   gott |= B(OV_RAIL); }              /* tuning_data.c:68 */
            if (DG(D_TIM_T))   { L.tgt[OV_TIMING] = (long)(signed char)dv[4 * D_TIM_T] * 15 / 2; gott |= B(OV_TIMING); }  /* tuning_data.c:70, :57-58 */
            if (DG(D_KR))      { L.val[OV_KNOCK_RETARD] = s16(dv, 4 * D_KR);         gotv |= B(OV_KNOCK_RETARD); }      /* tuning_data.c:65 */
            if (DG(D_TQ))      { L.val[OV_TORQUE] = s16(dv, 4 * D_TQ);               gotv |= B(OV_TORQUE); }            /* tuning_data.c:66 */
            if (DG(D_COOL_T))  { L.tgt[OV_COOLANT] = s16(dv, 4 * D_COOL_T) / 10;     gott |= B(OV_COOLANT); }           /* tuning_data.c:210 */
            if (DG(D_OILT))    { L.val[OV_OIL_TEMP] = ((long)dv[4 * D_OILT] - 60) * 10;             gotv |= B(OV_OIL_TEMP); }   /* tuning_data.c:179 (deci) */
            if (DG(D_OILT2))   { L.val[OV_OIL_TEMP] = (long)u16(dv, 4 * D_OILT2) * 15 / 2 - 480;    gotv |= B(OV_OIL_TEMP); }   /* tuning_data.c:181 *0.75-48, deci */
            if (DG(D_OILP))    { L.val[OV_OIL_PRESS] = s16(dv, 4 * D_OILP) / 10;                   gotv |= B(OV_OIL_PRESS); }  /* tuning_data.c:183 */
            if (DG(D_OILP2))   { L.val[OV_OIL_PRESS] = ((long)u16(dv, 4 * D_OILP2) - 1013) / 10;   gotv |= B(OV_OIL_PRESS); }  /* tuning_data.c:185 */
            if (DG(D_ACCL))    { L.val[OV_ACC_LONG] = (long)s16(dv, 4 * D_ACCL) * 102 / 1000;       gotv |= B(OV_ACC_LONG); }   /* sport_data.c:88 */
            if (DG(D_ACCQ))    { L.val[OV_ACC_LAT]  = (long)s16(dv, 4 * D_ACCQ) * 51 / 320;         gotv |= B(OV_ACC_LAT); }    /* sport_data.c:90 */
            if (DG(D_PEDAL))   { L.val[OV_PEDAL] = (long)s16(dv, 4 * D_PEDAL) * 125 / 1024;         gotv |= B(OV_PEDAL); }      /* raw*100/8192 % -> deci-%, NOT normalised */

            /* ---- OBD ---- */
            if (dry && !any && hsfz_unit_quiet(DME)) { om = 0; rd &= ~B(OV_TRANS); }     /* still silent: publish now */
            if (om) { asked = 1; ogot = fetch_obd(fd, om, ov, &obd_group_off, &obd_fail, &quiet, rounds > 0u, &any); }
#define OG(s) (ogot & (1u << (s)))
            if (OG(O_RPM))   { L.val[OV_RPM]   = (long)(u16(ov, 4 * O_RPM) >> 2);           gotv |= B(OV_RPM); }       /* tuning_data.c:233 */
            if (OG(O_SPEED)) { L.val[OV_SPEED] = ov[4 * O_SPEED];                           gotv |= B(OV_SPEED); }     /* trackdeck_data.c:169 */
            if (OG(O_BARO))  { baro_hpa = (int)ov[4 * O_BARO] * 10; L.val[OV_AMBIENT] = baro_hpa; gotv |= B(OV_AMBIENT); }   /* tuning_data.c:224 */
            if (OG(O_IAT))   { L.val[OV_IAT]   = ((long)ov[4 * O_IAT] - 40) * 10;           gotv |= B(OV_IAT); }       /* trackdeck_data.c:49 */
            if (OG(O_MAF))   { L.val[OV_MAF]   = (long)u16(ov, 4 * O_MAF) * 9 / 25;         gotv |= B(OV_MAF); }       /* g/s x100 -> deci-kg/h (x3.6/10) */
            if (OG(O_TPS))   { L.val[OV_THROTTLE] = (long)ov[4 * O_TPS] * 1000 / 255;       gotv |= B(OV_THROTTLE); }  /* trackdeck_data.c:55 */
            if (OG(O_LOAD))  { L.val[OV_LOAD]  = (long)ov[4 * O_LOAD] * 1000 / 255;         gotv |= B(OV_LOAD); }      /* trackdeck_data.c:54 */
            if (OG(O_LAM)) { const long r = (long)u16(ov, 4 * O_LAM);
                if (rd & B(OV_AFR))    { L.val[OV_AFR]    = r * 1470 / 32768; gotv |= B(OV_AFR); }                       /* trackdeck_data.c:52 */
                if (rd & B(OV_LAMBDA)) { L.val[OV_LAMBDA] = (r * 1000) >> 15; gotv |= B(OV_LAMBDA); } }                  /* engine_data.c:129 */
            if (OG(O_RAIL))  { L.val[OV_RAIL]  = (long)u16(ov, 4 * O_RAIL);                 gotv |= B(OV_RAIL); }      /* trackdeck_data.c:53: x10 kPa = deci-bar */
            if (OG(O_STFT))  { L.val[OV_STFT]  = (long)ov[4 * O_STFT] * 1000 / 128 - 1000;  gotv |= B(OV_STFT); }      /* trackdeck_data.c:57 */
            if (OG(O_LTFT))  { L.val[OV_LTFT]  = (long)ov[4 * O_LTFT] * 1000 / 128 - 1000;  gotv |= B(OV_LTFT); }      /* trackdeck_data.c:58 */
            if (OG(O_TIM))   { L.val[OV_TIMING] = ((long)ov[4 * O_TIM] - 128) * 5;          gotv |= B(OV_TIMING); }    /* trackdeck_data.c:50 */
            if (OG(O_COOL))  { L.val[OV_COOLANT] = ((long)ov[4 * O_COOL] - 40) * 10;        gotv |= B(OV_COOLANT); }   /* trackdeck_data.c:48 */
            if (OG(O_PEDAL)) { L.val[OV_PEDAL] = (long)ov[4 * O_PEDAL] * 1000 / 255;        gotv |= B(OV_PEDAL); }     /* PID 49: A*100/255 % -> deci-% */

            /* ---- gearbox oil temperature: sources and their order in gearbox_temp.h ---- */
            if ((rd & B(OV_TRANS)) && !quiet) { int tv = 0;              /* not while the link is silent */
                asked = 1;
                if (gearbox_temp_read(fd, &tv)) { L.val[OV_TRANS] = tv; gotv |= B(OV_TRANS); any = 1; } }

            /* ---- derived values ---- */
            { const int bz = baro_hpa ? baro_hpa : amb_assumed ? (int)AMB_ASSUMED_HPA : 0;   /* gauge zero */
              if (have_abs && bz) { L.val[OV_BOOST] = (long)(abs_hpa - bz) * 29 / 20; gotv |= B(OV_BOOST); }   /* trackdeck_data.c:25-29 */
              if (have_tgt_abs && bz) { L.tgt[OV_BOOST] = (long)(tgt_hpa - bz) * 29 / 20; gott |= B(OV_BOOST); } }
            if ((rd & B(OV_POWER)) && (gotv & B(OV_TORQUE)) && (gotv & B(OV_RPM))) {             /* tuning_data.c:235-238 */
                L.val[OV_POWER] = L.val[OV_TORQUE] * L.val[OV_RPM] / 71210; gotv |= B(OV_POWER); }
            if ((wt & B(OV_POWER)) && (gott & B(OV_TORQUE)) && (gotv & B(OV_RPM))) {
                L.tgt[OV_POWER] = L.tgt[OV_TORQUE] * L.val[OV_RPM] / 71210; gott |= B(OV_POWER); }
            if (FALL(OV_ACC_LONG) && (gotv & B(OV_SPEED))) {                                     /* sport_data.c:109-115 */
                const int sp = (int)L.val[OV_SPEED];
                if (!have_g) { g_speed = sp; g_at = now; have_g = 1; }
                else if (now - g_at >= G_WINDOW_MS) { L.val[OV_ACC_LONG] = (long)(sp - g_speed) * 28316 / 250; g_speed = sp; g_at = now; gotv |= B(OV_ACC_LONG); }
            }
            if (gotv & B(OV_BOOST)) {              /* trackdeck_data.c:204: the peak starts at 0 and only rises */
                if (L.val[OV_BOOST] > L.val[OV_PEAK_BOOST]) L.val[OV_PEAK_BOOST] = L.val[OV_BOOST];
                gotv |= B(OV_PEAK_BOOST);
            }

            /* ======================= extras: Tuning Owl's knock page (tuning_data.c, page == 1) ======================= */
            if (x & OWL_X_KNOCK) {
                const int v8 = hsfz_dme_cylinders() == 8;                                       /* tuning_data.c:133-134 */
                const unsigned ncyl = v8 ? 8u : 6u, kn_n = v8 ? 4u : 6u;
                int n, k;
                mis_rot = mis_rot + 1u >= (v8 ? 4u : 3u) ? 0u : mis_rot + 1u;                  /* tuning_data.c:141 */
                if (blk_ok) {                                                                   /* tuning_data.c:152-157 */
                    for (i = 0; i < kn_n; ++i) {
                        L.knock_mVms[i] = ((unsigned)nblk >= 35 + 4 * i) ? (int)(u32(blk, 31 + 4 * i) / 1311) : -1;
                        if (L.knock_mVms[i] >= 0) { mm_update(&kmm[i], L.knock_mVms[i]); kms[i] = now; }
                    }
                    if (!v8) { L.knock_mVms[6] = -1; L.knock_mVms[7] = -1; }
                }
                if (v8) {                                                                       /* tuning_data.c:162-171 (UNPROVEN ON A CAR) */
                    asked = 1;
                    n = hsfz_read_did(fd, DME2, 0x4000, blk, sizeof blk);
                    if (n >= 35) {
                        for (i = 0; i < 4u; ++i) {
                            L.knock_mVms[4 + i] = ((unsigned)n >= 35 + 4 * i) ? (int)(u32(blk, 31 + 4 * i) / 1311) : -1;
                            if (L.knock_mVms[4 + i] >= 0) { mm_update(&kmm[4 + i], L.knock_mVms[4 + i]); kms[4 + i] = now; }
                        }
                        any = 1;
                    }
                }
                for (i = 0; i < ncyl; ++i) {                                                    /* tuning_data.c:213-220 */
                    if (i / 2u != mis_rot) continue;                                            /* two counters per round */
                    asked = 1;
                    n = hsfz_read_did(fd, DME, MIS_DID[i], b, sizeof b);
                    if (n >= 2) { L.misfire[i] = (int)u16(b, 0); mms[i] = now; any = 1;
                                  mis_seen |= 1u << i; mis_fail[i] = 0; L.cyl_absent &= ~(1u << i); }
                    else if (i < 6u && blk_ok && !(mis_seen & (1u << i)) && mis_seen && ++mis_fail[i] >= 5) L.cyl_absent |= 1u << i;
                }
                for (k = 0; k < 8; ++k) { L.knock_mn[k] = kmm[k].seen ? kmm[k].lo : -1; L.knock_mx[k] = kmm[k].seen ? kmm[k].hi : -1; }
            }
            L.knock_fresh = 0; L.misfire_fresh = 0;
            for (i = 0; i < 8u; ++i) {
                if (kms[i] && now - kms[i] < FAST_MS) L.knock_fresh |= 1u << i;
                if (mms[i] && now - mms[i] < SLOW_MS) L.misfire_fresh |= 1u << i;              /* counters take turns: 20 s */
            }
            { int c = hsfz_dme_cylinders(); unsigned k;                                        /* tuning_data.c:269-272 */
              L.ncyl = c;
              if (c > 0) { for (k = 0; k < 8u; ++k) if ((int)k >= c) L.cyl_absent |= 1u << k; }
              else L.cyl_absent |= 0xC0u; }

            /* ---- link alive / dead (tuning_data.c:242-243); an idle round (nothing wanted) keeps the link ---- */
            if (any || !asked) last_ok = now;
            dry = asked && !any;
            /* ---- primary failed twice in a row while the link itself is alive -> its fallback for this connection.
             *      "alive" = something answered this round, or the link helper does not call it dead ---- */
            if (att) {
                const int alive = any || !hsfz_link_dead(hsfz_mono_ms(), last_ok, DEAD_MS);
                for (i = 0; i < (unsigned)OV_COUNT; ++i) {
                    if (!(att & B(i))) continue;
                    if (gotv & B(i)) { fail[i] = 0; prim_ok |= B(i); }
                    else if (na & B(i)) fail[i] = 0;
                    else if ((prim_ok & B(i)) && !any) continue;                          /* nothing answered at all: the link, not this source */
                    else if (alive && ++fail[i] >= FB_AFTER) {
                        fb |= B(i); fb_retry = now + FB_RETRY_MS;
                        if (i == OV_AFR || i == OV_LAMBDA) fb |= B(OV_AFR) | B(OV_LAMBDA);    /* one read for both */
                    }
                }
            }
            if (!any && asked && hsfz_link_dead(now, last_ok, DEAD_MS)) break;

            /* ---- timestamps, min/max, freshness: all at the END of the round, a round can take seconds ---- */
            { const uint64_t tnow = hsfz_mono_ms();
            unsigned hold = HOLD_MS;
            if (any) round_ms = (unsigned)(tnow - now);
            if (2u * round_ms > hold) hold = 2u * round_ms < (unsigned)SLOW_MS ? 2u * round_ms : (unsigned)SLOW_MS;   /* slow link: two rounds */
            for (i = 0; i < (unsigned)OV_COUNT; ++i) {
                if (gotv & B(i)) {
                    vms[i] = tnow;
                    if (i != OV_PEAK_BOOST) {
                        if (!(L.seen & B(i))) { L.mn[i] = L.mx[i] = L.val[i]; L.seen |= B(i); }
                        else { if (L.val[i] < L.mn[i]) L.mn[i] = L.val[i]; if (L.val[i] > L.mx[i]) L.mx[i] = L.val[i]; }
                    }
                }
                if (gott & B(i)) tms[i] = tnow;
            }
            L.fresh = 0; L.tfresh = 0;
            for (i = 0; i < (unsigned)OV_COUNT; ++i) {
                const unsigned fast = (x & OWL_X_STRICT) ? (unsigned)FAST_MS : hold;
                const unsigned lim  = ((SLOW_VALS | ((x & OWL_X_STRICT) ? 0u : TEMP_VALS)) & B(i)) ? (unsigned)SLOW_MS : fast;
                const unsigned tlim = i == OV_COOLANT ? (unsigned)SLOW_MS : fast;   /* coolant target takes turns */
                if (vms[i] && tnow - vms[i] < lim)  L.fresh  |= B(i);
                if (tms[i] && tnow - tms[i] < tlim) L.tfresh |= B(i);
            } }
            ++rounds;

            if (!hsfz_run_ok()) break;
            publish(frame, &L);

            if (gw_session_pinged(&S)) { yielded = 1; break; }                                 /* tuning_data.c:276 */
            { uint64_t el = hsfz_mono_ms() - now; int idle = el < TICK_MS ? (int)(TICK_MS - el) : 2; poll(0, 0, idle); }
#undef PRIM
#undef FALL
#undef DG
#undef OG
          }
        }
        gw_session_close(&S);
        if (!hsfz_run_ok()) return 0;
        L.connected = 0; publish_connected(frame, 0);
        if (yielded) { yielded = 0; gw_session_backoff(); }
    }
    return 0;
}
