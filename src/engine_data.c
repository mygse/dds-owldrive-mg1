/* engine_data.c — in-process DME poller for EngineDeck, REBUILT 2026-11-22 for the car's actual Bosch MG1
 * DME (DME8.6T.0 B58, SGBD DME8FF_R @ 0F26B4). Reads two DME omnibus UDS-0x22 blocks (0x4000, 0xF02C) +
 * three standard OBD mode-01 PIDs (0C rpm, 0B MAP->boost, 34 O2-lambda), decodes each big-endian, tracks
 * session min/max, publishes the shared frame. READ-ONLY (0x22 / 0x01). Integer/fixed-point: all scalings
 * use CONSTANT divisors so the compiler emits mul/shift, never __aeabi_idiv / a soft-FP libcall. Reconnects
 * on gateway drop. Signal map + scaling: the project notes (mined from DME8FF_R). */
#define _POSIX_C_SOURCE 200112L
#include "engine_data.h"
#include "hsfz_core.h"
#include "gw_session.h"   /* 42861 gateway lease so we coexist with the inotbarnacle apps */
#include <poll.h>
#include <stdint.h>
#include <string.h>
#include <unistd.h>

enum { DME = 0x12 };
enum { TICK_MS = 150, STALE_MS = 3000, DEAD_MS = 4000 };

/* big-endian field readers (payload is MSB-first per the SGBD "L/H=high" column) */
static unsigned u16(const unsigned char *p, unsigned o) { return ((unsigned)p[o] << 8) | p[o + 1]; }
static int      s16(const unsigned char *p, unsigned o) { int v = (int)u16(p, o); return v >= 0x8000 ? v - 0x10000 : v; }
static unsigned u32(const unsigned char *p, unsigned o) {
    return ((unsigned)p[o] << 24) | ((unsigned)p[o + 1] << 16) | ((unsigned)p[o + 2] << 8) | p[o + 3];
}

static int iabs(int v) { return v < 0 ? -v : v; }

enum { EGQ_N = 3, EGO_N = 2 };
static const hsfz_item EGQ[EGQ_N] = { {0x4ABC, 2}, {0x5822, 1}, {0x586F, 2} };   /* service 22 */
static const hsfz_item EGO[EGO_N] = { {0x0C, 2}, {0x34, 4} };         /* service 01 */
static int s_group_off, s_obd_group_off;   /* the unit refused several values in one request: single requests from then on */

int engine_poll_run(const char *host, unsigned port, engine_frame *frame,
                    volatile sig_atomic_t *running, volatile sig_atomic_t *reset) {
    engine_frame L;
    uint64_t last_ms[EG_N];
    sig_atomic_t last_reset = reset ? *reset : 0;   /* HMI bumps *reset to request a min/max clear */
    unsigned i, rounds = 0;
    int fd, yielded = 0, grp_fail = 0, obd_fail = 0, baro_hpa = 0;
    gw_session S;

    memset(&L, 0, sizeof L);
    for (i = 0; i < 6; ++i) L.knock_mVms[i] = -1;
    for (i = 0; i < EG_N; ++i) last_ms[i] = 0;
    hsfz_set_cancel(running);

    while (hsfz_run_ok()) {
        /* (re)acquire the 42861 gateway lease + connect; gw_session_open retries with backoff internally */
        L.connected = 0; frame->seq++; frame->connected = 0; frame->seq++;
        fd = gw_session_open(&S, host, port);
        if (fd < 0) return 0;                        /* cancelled while (re)acquiring */
        L.connected = 1; rounds = 0; grp_fail = 0; obd_fail = 0; hsfz_note_dme(fd);

        { uint64_t last_ok = hsfz_mono_ms();
          while (hsfz_run_ok()) {
            uint64_t now = hsfz_mono_ms();
            unsigned char b[128];
            int n, any = 0;

            /* user min/max reset: counter changed since we last looked => clear the peak-hold history */
            if (reset && *reset != last_reset) { mm_reset(L.mm, EM_N); last_reset = *reset; }

            /* ---- DID 0x4000 (MG1 MESSWERTE): rpm, cams, temps, timing, throttle, MAF, torque, batt, knock ---- */
            n = hsfz_read_did(fd, DME, 0x4000, b, sizeof b);
            if (n >= 27) {                                       /* core present through battery @25..26 */
                L.rpm         = u16(b, 6) >> 1;                  /* s16 /2 */
                L.cam_in_cdeg = s16(b, 10) * 25 / 16;            /* *0.015625 -> centi-deg */
                L.cam_ex_cdeg = s16(b, 12) * 25 / 16;
                L.iat_dC      = (int)b[14] * 75 / 10 - 480;      /* *0.75 - 48 -> deci-degC */
                L.cool_dC     = s16(b, 15) - 2731;               /* *0.1 - 273.14 -> deci-degC */
                L.timing_ddeg = s16(b, 17);                      /* *0.1 -> deci-deg (already tenths) */
                L.tps_pct_x10 = s16(b, 19) * 5 / 64;             /* *0.0078125 % -> deci-% */
                L.maf_dkgh    = s16(b, 21);                      /* *0.1 -> deci-kg/h (already tenths) */
                L.torque_nm   = s16(b, 23) / 2;                  /* *0.5 */
                L.batt_cV     = s16(b, 25) * 2;                  /* *20 mV -> centi-V */
                for (i = 0; i < 6; ++i)                          /* knock cyl1..6 @ 31,35,..51 (u32) */
                    L.knock_mVms[i] = ((unsigned)n >= 35 + 4 * i)
                                      ? (int)(u32(b, 31 + 4 * i) / 1311) : -1;   /* *0.05/65536 V*ms -> milli-V*ms */
                mm_update(&L.mm[EM_RPM], (int)L.rpm);     mm_update(&L.mm[EM_IAT], L.iat_dC);
                mm_update(&L.mm[EM_COOL], L.cool_dC);     mm_update(&L.mm[EM_TIMING], L.timing_ddeg);
                mm_update(&L.mm[EM_TPS], L.tps_pct_x10);  mm_update(&L.mm[EM_MAF], L.maf_dkgh);
                mm_update(&L.mm[EM_TORQUE], L.torque_nm); mm_update(&L.mm[EM_BATT], L.batt_cV);
                mm_update(&L.mm[EM_CAMIN], L.cam_in_cdeg);mm_update(&L.mm[EM_CAMEX], L.cam_ex_cdeg);
                for (i = 0; i < 6; ++i) if (L.knock_mVms[i] >= 0) mm_update(&L.mm[EM_KN1 + i], L.knock_mVms[i]);
                last_ms[EG_4000] = now; any = 1;
            }

            /* ---- plain values: 0x4ABC air mass (u16 *0.1 kg/h; else 0x5511 modelled s16), 0x5822 oil temperature
             *      (u8 raw-60), 0x586F oil pressure (s16 hPa). car 2026-12-04: the block value at offset 21 showed
             *      -48 kg/h at idle; F02C is a test routine and was refused (NRC 31), so it is not asked any more.
             *      First round one request each; from the second round all three in ONE request. ---- */
            { unsigned got = 0; unsigned char v[EGQ_N * 4];
              if (rounds && !s_group_off && grp_fail < 2) {
                  unsigned refused = 0, m = hsfz_read_group(fd, DME, 0, EGQ, EGQ_N, v, &refused);
                  if (m == (1u << EGQ_N) - 1u) { got = m; grp_fail = 0; }
                  else if (refused || m) s_group_off = 1;
                  else ++grp_fail;
              }
              if (!got) {
                  n = hsfz_read_did(fd, DME, 0x4ABC, b, sizeof b);
                  if (n >= 2) { memcpy(v, b, 2); got |= 1u; }
                  else { n = hsfz_read_did(fd, DME, 0x5511, b, sizeof b);
                         if (n >= 2) { L.maf_dkgh = s16(b, 0); mm_update(&L.mm[EM_MAF], L.maf_dkgh); } }
                  n = hsfz_read_did(fd, DME, 0x5822, b, sizeof b);
                  if (n >= 1) { v[4] = b[0]; got |= 2u; }
                  n = hsfz_read_did(fd, DME, 0x586F, b, sizeof b);
                  if (n >= 2) { memcpy(v + 8, b, 2); got |= 4u; }
              }
              if (got & 1u) { L.maf_dkgh = (int)u16(v, 0); mm_update(&L.mm[EM_MAF], L.maf_dkgh); }
              if (got & 2u) L.oilt_C = (int)v[4] - 60;
              if (got & 4u) L.oilp_hpa = s16(v, 8);
              if ((got & 6u) == 6u) { mm_update(&L.mm[EM_OILT], L.oilt_C); mm_update(&L.mm[EM_OILP], L.oilp_hpa);
                                      last_ms[EG_F02C] = now; any = 1; } }

            /* ---- OBD: 01 0C rpm (cross-check of the block layout), 01 0B intake pressure -> boost, 01 34 lambda.
             *      Same rule: single requests first, then the three in ONE request. ---- */
            { unsigned got = 0; unsigned char v[EGO_N * 4];
              if (rounds && !s_obd_group_off && obd_fail < 2) {
                  unsigned refused = 0, m = hsfz_read_group(fd, DME, 1, EGO, EGO_N, v, &refused);
                  if (m == (1u << EGO_N) - 1u) { got = m; obd_fail = 0; }
                  else if (refused || m) s_obd_group_off = 1;
                  else ++obd_fail;
              }
              if (!got) {
                  n = hsfz_read_obd(fd, DME, 0x0C, b, 2); if (n >= 2) { memcpy(v, b, 2); got |= 1u; }
                  n = hsfz_read_obd(fd, DME, 0x34, b, 4); if (n >= 2) { memcpy(v + 4, b, 2); got |= 2u; }
              }
              if (got & 1u) { L.rpm_obd = u16(v, 0) >> 2; last_ms[EG_OBD] = now; any = 1; }
              if (got & 2u) { L.lam_mlam = (int)(u16(v, 4) * 1000u >> 15); mm_update(&L.mm[EM_LAM], L.lam_mlam);
                              last_ms[EG_LAM] = now; any = 1; } }
            /* ---- boost: charge pressure before the throttle (22 4205, absolute) against the measured ambient pressure
             *      (OBD 33, every 50th round) - the same reading as Sport / Tuning Owl (user 2026-12-10). The frame keeps
             *      its field: map_kpa = 101 + gauge pressure in kPa, so the pages (boost = map_kpa - 101) are unchanged. ---- */
            if (!baro_hpa || rounds % 50u == 0u) { n = hsfz_read_obd(fd, DME, 0x33, b, 1); if (n >= 1) { baro_hpa = (int)b[0] * 10; any = 1; } }
            n = hsfz_read_did(fd, DME, 0x4205, b, 2);
            if (n >= 2 && baro_hpa) { int g = (int)(u16(b, 0) * 20u / 256u) - baro_hpa;
                L.map_kpa = 101 + (g >= 0 ? (g + 5) / 10 : -((5 - g) / 10));
                mm_update(&L.mm[EM_BOOST], L.map_kpa); last_ms[EG_MAP] = now; any = 1; }
            ++rounds;

            if (any) last_ok = now;
            else if (hsfz_link_dead(now, last_ok, DEAD_MS)) break;             /* gateway gone -> reconnect */

            /* freshness + layout self-check */
            L.valid = 0;
            for (i = 0; i < EG_N; ++i) if (last_ms[i] && now - last_ms[i] < STALE_MS) L.valid |= 1u << i;
            { int batt_ok = (L.batt_cV >= 800 && L.batt_cV <= 1600);
              int rpm_ok  = !(L.valid & (1u << EG_OBD)) ? 1 : (iabs((int)L.rpm - (int)L.rpm_obd) <= 400);
              L.layout_ok = ((L.valid & (1u << EG_4000)) && batt_ok && rpm_ok) ? 1 : 0; }

            /* publish (seqlock) */
            if (!hsfz_run_ok()) break;    /* cancelled mid-tick: don't publish a half-read frame */
            frame->seq++;
            frame->rpm = L.rpm; frame->cam_in_cdeg = L.cam_in_cdeg; frame->cam_ex_cdeg = L.cam_ex_cdeg;
            frame->iat_dC = L.iat_dC; frame->cool_dC = L.cool_dC; frame->timing_ddeg = L.timing_ddeg;
            frame->tps_pct_x10 = L.tps_pct_x10; frame->maf_dkgh = L.maf_dkgh; frame->torque_nm = L.torque_nm;
            frame->batt_cV = L.batt_cV;
            for (i = 0; i < 6; ++i) frame->knock_mVms[i] = L.knock_mVms[i];
            frame->oilt_C = L.oilt_C; frame->oilp_hpa = L.oilp_hpa;
            frame->rpm_obd = L.rpm_obd; frame->map_kpa = L.map_kpa; frame->lam_mlam = L.lam_mlam;
            frame->valid = L.valid; frame->layout_ok = L.layout_ok; frame->connected = L.connected;
            for (i = 0; i < EM_N; ++i) frame->mm[i] = L.mm[i];
            frame->seq++;

            if (gw_session_pinged(&S)) { yielded = 1; break; }   /* a waiter wants the gateway: step aside */
            { uint64_t el = hsfz_mono_ms() - now; int idle = el < TICK_MS ? (int)(TICK_MS - el) : 2; poll(0, 0, idle); }
          }
        }
        gw_session_close(&S);
        if (!hsfz_run_ok()) return 0;    /* cancelled: keep last frame */
        L.connected = 0; frame->seq++; frame->connected = 0; frame->seq++;
        if (yielded) { yielded = 0; gw_session_backoff(); }   /* let the waiter take the lease before we retry */
    }
    return 0;
}
