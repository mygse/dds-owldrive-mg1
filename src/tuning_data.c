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

enum { DME = 0x12 };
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

static const unsigned MIS_DID[6] = { 0x4B23, 0x4B24, 0x4B25, 0x4B30, 0x4B31, 0x4B32 };

int tuning_poll_run(const char *host, unsigned port, tuning_frame *frame,
                    volatile sig_atomic_t *running, volatile sig_atomic_t *reset) {
    unsigned mis_seen = 0; int mis_fail[6];   /* which misfire counters ever answered / rounds without an answer */
    tuning_frame L;
    uint64_t last_ms[TS_N];
    sig_atomic_t last_reset = reset ? *reset : 0;
    unsigned i;
    int fd, yielded = 0;
    gw_session S;

    memset(&L, 0, sizeof L);
    for (i = 0; i < 6; ++i) { L.knock_mVms[i] = -1; L.misfire[i] = -1; }
    { unsigned k; for (k = 0; k < 6; ++k) mis_fail[k] = 0; }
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

            /* ---- 0x4000 omnibus: rpm, IAT, coolant(act), timing(act), torque(tgt), batt, knock x6 ---- */
            n = hsfz_read_did(fd, DME, 0x4000, b, sizeof b);
            if (n >= 27) {
                L.rpm             = u16(b, 6) >> 1;
                L.iat_dC          = (int)b[14] * 75 / 10 - 480;
                L.cool_act_dC     = s16(b, 15) - 2731;
                L.timing_act_ddeg = s16(b, 17);
                L.torque_tgt_dNm  = s16(b, 23) * 5;            /* *0.5 Nm -> deci-Nm */
                L.batt_cV         = s16(b, 25) * 2;
                for (i = 0; i < 6; ++i)
                    L.knock_mVms[i] = ((unsigned)n >= 35 + 4 * i) ? (int)(u32(b, 31 + 4 * i) / 1311) : -1;
                mm_update(&L.mm[MM_IAT], L.iat_dC);     mm_update(&L.mm[MM_COOL], L.cool_act_dC);
                mm_update(&L.mm[MM_TIMING], L.timing_act_ddeg); mm_update(&L.mm[MM_RPM], (int)L.rpm);
                for (i = 0; i < 6; ++i) if (L.knock_mVms[i] >= 0) mm_update(&L.mm[MM_KN1 + i], L.knock_mVms[i]);
                last_ms[TS_4000] = now; any = 1; rpm_fresh = 1;
            }

            /* ---- 0xF02C: oil temp + oil pressure target/actual (FALLBACK; this MG1 often doesn't answer it) ---- */
            n = hsfz_read_did(fd, DME, 0xF02C, b, sizeof b);
            if (n >= 8) {
                L.oilt_C        = (int)u16(b, 2) - 60;
                L.oilp_tgt_cbar = (int)u16(b, 4) / 10;         /* *0.1 kPa -> centi-bar */
                L.oilp_act_cbar = s16(b, 6) / 10;              /* hPa -> centi-bar */
                mm_update(&L.mm[MM_OILT], L.oilt_C); mm_update(&L.mm[MM_OILP], L.oilp_act_cbar);
                last_ms[TS_F02C] = now; any = 1;
            }

            /* ---- 0xF075: live oil block (PRIMARY) — off5 oil temp, off3 oil pressure actual.
             *      STAT_OEL_TEMP_WERT s16 (raw-2731)/10 K->degC ; STAT_OEL_DRK_WERT s16 hPa -> centi-bar (raw/10).
             *      Overrides the F02C actuals when present (oil-press TARGET stays F02C-only). CAR-VERIFY: byte
             *      offsets are SGBD-authoritative but unproven on this DME -> the DID probe confirms at the car. */
            n = hsfz_read_did(fd, DME, 0xF075, b, sizeof b);
            if (n >= 7) {
                L.oilt_C        = (s16(b, 5) - 2731) / 10;     /* deci-Kelvin -> degC (literal /10) */
                L.oilp_act_cbar = s16(b, 3) / 10;              /* hPa -> centi-bar */
                mm_update(&L.mm[MM_OILT], L.oilt_C); mm_update(&L.mm[MM_OILP], L.oilp_act_cbar);
                last_ms[TS_F075] = now; any = 1;
            }

            /* ---- oil, single-value reads (car 2026-12-04: F02C and F075 are service-31 test ROUTINES in the
             *      SGBD function table, not 22 reads, so the DME never answered them). SG_FUNKTIONEN, service 22:
             *      0x5822 TEMP_OEL u8 raw-60 degC (else 0x4402 ITOEL u16 *0.75-48); 0x586F OELDRUCK s16 hPa
             *      (else 0x4436 absolute u16 hPa, minus ~1 bar). Marked fresh in the TS_F075 slot. ---- */
            { int okT = 0, okP = 0;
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
            if (rd16(fd, 0x4AB0, &raw)) { L.boost_tgt_hpa = raw * 10 / 256;  last_ms[TS_4AB0] = now; any = 1; }
            if (rd16(fd, 0x4205, &raw)) { L.boost_act_hpa = raw * 20 / 256;  mm_update(&L.mm[MM_BOOST], L.boost_act_hpa); last_ms[TS_4205] = now; any = 1; }
            if (rd16(fd, 0x56C1, &raw)) { L.rail_tgt_dbar = raw / 5;         last_ms[TS_56C1] = now; any = 1; }
            if (rd16(fd, 0x5658, &raw)) { L.rail_act_dbar = raw / 5;         mm_update(&L.mm[MM_RAIL], L.rail_act_dbar); last_ms[TS_5658] = now; any = 1; }
            if (rd16(fd, 0x4704, &raw)) { L.afr_tgt_x100  = raw * 1470 / 4096; last_ms[TS_4704] = now; any = 1; }
            if (rd16(fd, 0x5640, &raw)) { L.afr_act_x100  = raw * 1470 / 4096; mm_update(&L.mm[MM_AFR], L.afr_act_x100); last_ms[TS_5640] = now; any = 1; }
            if (rds8 (fd, 0x59FD, &raw)) { L.timing_tgt_ddeg = raw * 15 / 2;  last_ms[TS_59FD] = now; any = 1; }
            if (rds16(fd, 0x554A, &raw)) { L.retard_ddeg   = raw;            mm_update(&L.mm[MM_RETARD], L.retard_ddeg); last_ms[TS_554A] = now; any = 1; }
            if (rds16(fd, 0x5717, &raw)) { L.torque_act_dNm = raw;           mm_update(&L.mm[MM_TORQUE], L.torque_act_dNm); last_ms[TS_5717] = now; any = 1; tqa_fresh = 1; }
            if (rds16(fd, 0x4310, &raw)) { L.cool_tgt_dC   = raw / 10;       last_ms[TS_4310] = now; any = 1; }

            /* ---- per-cylinder misfire counters ---- */
            for (i = 0; i < 6; ++i) {
                if (rd16(fd, MIS_DID[i], &raw)) { L.misfire[i] = raw; mm_update(&L.mm[MM_MIS1 + i], raw); last_ms[TS_MIS1 + i] = now; any = 1;
                                                  mis_seen |= 1u << i; mis_fail[i] = 0; L.cyl_absent &= ~(1u << i); }
                /* never answered, while the engine unit answers everything else and another cylinder's counter:
                 * after 5 rounds the cylinder is taken as not existing (a four-cylinder engine) */
                else if (rpm_fresh && !(mis_seen & (1u << i)) && mis_seen && ++mis_fail[i] >= 5) L.cyl_absent |= 1u << i;
            }

            /* ---- OBD: barometric (boost gauge zero) + rpm cross-check ---- */
            n = hsfz_read_obd(fd, DME, 0x33, b, 1);
            if (n >= 1) { L.baro_hpa = (int)b[0] * 10; last_ms[TS_BARO] = now; any = 1; }
            n = hsfz_read_obd(fd, DME, 0x0C, b, 2);
            if (n >= 2) { L.rpm_obd = u16(b, 0) >> 2; last_ms[TS_RPMOBD] = now; any = 1; }

            /* horsepower (crank, est): Nm*rpm/7121 == deci-Nm*rpm/71210 */
            if (rpm_fresh && L.rpm > 0) {
                L.hp_tgt = L.torque_tgt_dNm * (int)L.rpm / 71210;
                L.hp_act = L.torque_act_dNm * (int)L.rpm / 71210;
                if (tqa_fresh) mm_update(&L.mm[MM_HP], L.hp_act);
            }

            if (any) last_ok = now;
            else if (now - last_ok > DEAD_MS) break;

            L.valid = 0;
            for (i = 0; i < TS_N; ++i) if (last_ms[i] && now - last_ms[i] < STALE_MS) L.valid |= 1u << i;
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
              F->oilp_tgt_cbar = L.oilp_tgt_cbar; F->oilp_act_cbar = L.oilp_act_cbar; F->oilt_C = L.oilt_C;
              for (i = 0; i < 6; ++i) { F->knock_mVms[i] = L.knock_mVms[i]; F->misfire[i] = L.misfire[i]; }
              F->batt_cV = L.batt_cV; F->rpm_obd = L.rpm_obd;
              F->valid = L.valid; F->layout_ok = L.layout_ok; F->connected = L.connected; F->cyl_absent = L.cyl_absent;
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

/* probe one channel: obd==0 -> UDS "22 hi lo"; obd==1 -> OBD "01 pid". Append one report line. */
static void dbg_one(int fd, int obd, unsigned id, const char *label, char *out, unsigned cap, unsigned *pos) {
    unsigned char req[3], pre[3], rep[80];
    unsigned nrc = 0, rl, pl; int hdr, n, j;
    if (obd) { req[0] = 0x01; req[1] = (unsigned char)id;                       rl = 2;
               pre[0] = 0x41; pre[1] = (unsigned char)id;                       pl = 2; hdr = 2;
               hsfz_emit(out, cap, pos, "%-8s 01 %02X ", label, id & 0xFFu); }
    else     { req[0] = 0x22; req[1] = (unsigned char)(id >> 8); req[2] = (unsigned char)id; rl = 3;
               pre[0] = 0x62; pre[1] = req[1]; pre[2] = req[2];                  pl = 3; hdr = 3;
               hsfz_emit(out, cap, pos, "%-8s 22 %04X ", label, id & 0xFFFFu); }
    n = hsfz_exchange(fd, DME, req, rl, pre, pl, rep, sizeof rep, 1000, &nrc);
    if (n == -2)      hsfz_emit(out, cap, pos, "NRC %02X %s\n", nrc, dbg_nrc(nrc));
    else if (n < 0)   hsfz_emit(out, cap, pos, "no reply\n");
    else if (n < hdr) hsfz_emit(out, cap, pos, "short(%d)\n", n);
    else { hsfz_emit(out, cap, pos, "OK");
           for (j = hdr; j < n && j < hdr + 10; ++j) hsfz_emit(out, cap, pos, " %02X", rep[j]);
           hsfz_emit(out, cap, pos, "\n"); }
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
    hsfz_emit(out, cap, &pos, "engine unit id %06X %s\n", hsfz_dme_index(), hsfz_dme_verified() == 1 ? "(verified)" : hsfz_dme_verified() == 0 ? "(NOT verified)" : "(no answer)");
    dbg_one(fd, 0, 0x4000, "blk-4000", out, cap, &pos);   /* rpm/iat/cool/timing/tq/batt/knock block */
    dbg_one(fd, 0, 0xF02C, "blk-F02C", out, cap, &pos);   /* oil temp/press block (often unanswered on MG1) */
    dbg_one(fd, 0, 0xF075, "blk-F075", out, cap, &pos);   /* PRIMARY oil block: off5 temp, off3 pressure */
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
    dbg_one(fd, 0, 0x4B23, "misf-1",   out, cap, &pos);
    dbg_one(fd, 0, 0x4B30, "misf-4",   out, cap, &pos);
    dbg_one(fd, 1, 0x33,   "baro",     out, cap, &pos);
    dbg_one(fd, 1, 0x0C,   "rpm-obd",  out, cap, &pos);
    close(fd);
    hsfz_emit(out, cap, &pos, "OK=positive reply+bytes. NRC=refused. Read-only probe.\n");
    return 0;
}
