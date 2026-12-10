/* trackdeck_data.c — in-process HSFZ poller for TrackDeck. Reads the gauge DIDs + OBD rpm/speed,
 * decodes to integer fixed-point, runs the drag-timer / longitudinal-g / shift-light math, and
 * publishes a track_frame. READ-ONLY (UDS 22 / OBD 01 only). Uses the shared hsfz_core.
 * No floating point and only CONSTANT divisors (soft-FP-free, no __aeabi_idiv). Reconnects on drop. */
#define _POSIX_C_SOURCE 200112L
#include "trackdeck_data.h"
#include "hsfz_core.h"
#include <poll.h>
#include <stdint.h>
#include <string.h>
#include <unistd.h>

enum { DME = 0x12, EGS = 0x18 };
enum { STALE_MS = 8000,   /* values come in rotation (11 OBD requests); over the tunnel a full round can take several seconds */
       TEMP_STALE_MS = 15000,   /* temperatures move slowly; over the tunnel a full round takes seconds */ TICK_MS = 50, G_WINDOW_MS = 250, DEAD_MS = 4000 };

/* decode a true DME/EGS DID read into L. MG1 NOTE (2026-11-22): the car's Bosch MG1 DME exposes
 * coolant/IAT/timing/boost/AFR/rail only inside the 0xF236 A2L block, NOT as direct 22-reads (the old
 * 0x4205/5889/4300/580f/586f/56d7/4a49 DIDs = ME17, dead on this car) -> those gauges moved to standard
 * OBD (decode_obd_tune). Only oil pressure (DME 0xF02C) + trans temp (EGS 0xda12) remain DID reads. */
static int s_baro_hpa;      /* ambient pressure from OBD 33, 0 = not read yet */
static int decode_gauge(unsigned did, const unsigned char *p, int dl, track_frame *L) {
    int r;
    switch (did) {
    case 0x4205: if (dl < 2 || !s_baro_hpa) return -1;      /* charge pressure before the throttle, absolute, u16 * 20/256 hPa:
                                                               the same reading as Sport / Tuning Owl (user 2026-12-10);
                                                               shown only once the ambient pressure is known */
        r = (int)(((unsigned)p[0] << 8 | p[1]) * 20u / 256u);
        L->boost_cpsi = (r - s_baro_hpa) * 29 / 20; return TD_BOOST;   /* hPa -> centi-psi (x1.45) */
    case 0xf02c: if (dl < 8) return -1; r = (p[6]<<8)|p[7]; if (r >= 0x8000) r -= 0x10000;
        L->oilp_cbar = r / 10; return TD_OILP;                 /* MG1 0xF02C @6 oil press hPa -> centi-bar */
    case 0x586f: if (dl < 2) return -1; r = (p[0]<<8)|p[1]; if (r >= 0x8000) r -= 0x10000;
        L->oilp_cbar = r / 10; return TD_OILP;                 /* OELDRUCK s16 hPa (plain 22 read; F02C is a routine) */
    case 0x5822: if (dl < 1) return -1;
        L->oilt_dC = ((int)p[0] - 60) * 10; return TD_OILT;     /* TEMP_OEL u8 raw-60 degC */
    case 0xd9d0: if (dl < 1 || p[0] == 0) return -1;           /* raw 0 = empty reply, was drawn as -40 C (car 2026-12-04) */
        L->trans_dC = ((int)p[0] - 40) * 10; return TD_TRANS;  /* EGS 0xD9D0 STAT_OEL_TEMP u8 -40 C (0xda12 was legacy/dead) */
    }
    return -1;
}

/* decode one standard-OBD mode-01 PID into L; returns TD_* index or -1. On MG1 the gauge group
 * (coolant/IAT/timing/boost/AFR/rail) is read here via portable OBD. Constant divisors (255/128/32768/2)
 * ⇒ no runtime-division libcall. */
static int decode_obd_tune(unsigned pid, const unsigned char *p, int dl, track_frame *L) {
    int a, r;
    switch (pid) {
    case 0x05: if (dl < 1) return -1; L->cool_dC = ((int)p[0] - 40) * 10; return TD_COOL;         /* A-40 C -> deci */
    case 0x0F: if (dl < 1) return -1; L->iat_dC  = ((int)p[0] - 40) * 10; return TD_IAT;          /* A-40 C -> deci */
    case 0x0E: if (dl < 1) return -1; L->timing_ddeg = ((int)p[0] - 128) * 5; return TD_TIMING;   /* (A-128)/2 deg -> deci */
    case 0x33: if (dl < 1) return -1; s_baro_hpa = (int)p[0] * 10; return -1;                    /* ambient pressure kPa: no gauge of its own */
    case 0x34: if (dl < 2) return -1; r = (p[0]<<8)|p[1]; L->afr_x100 = r * 1470 / 32768; return TD_AFR; /* lambda*14.7 */
    case 0x23: if (dl < 2) return -1; r = (p[0]<<8)|p[1]; L->rail_cbar = r * 10; return TD_RAIL;   /* *10 kPa -> centi-bar */
    case 0x04: if (dl < 1) return -1; a = p[0]; L->load_pct_x10 = a * 1000 / 255; return TD_LOAD;   /* A*100/255 % */
    case 0x11: if (dl < 1) return -1; a = p[0]; L->tps_pct_x10  = a * 1000 / 255; return TD_TPS;    /* A*100/255 % */
    case 0x10: if (dl < 2) return -1; L->maf_cgs = (p[0] << 8) | p[1];            return TD_MAF;    /* raw = g/s*100 */
    case 0x06: if (dl < 1) return -1; a = p[0]; L->stft_pct_x10 = a * 1000 / 128 - 1000; return TD_STFT; /* (A-128)*100/128 % */
    case 0x07: if (dl < 1) return -1; a = p[0]; L->ltft_pct_x10 = a * 1000 / 128 - 1000; return TD_LTFT;
    }
    return -1;
}

static int iabs(int v) { return v < 0 ? -v : v; }

/* current integer value of gauge `idx` in L, for min/max tracking (same scale as the published field) */
static int td_val(const track_frame *L, int idx) {
    switch (idx) {
    case TD_BOOST:  return L->boost_cpsi;
    case TD_AFR:    return L->afr_x100;
    case TD_COOL:   return L->cool_dC;
    case TD_TRANS:  return L->trans_dC;
    case TD_IAT:    return L->iat_dC;
    case TD_OILP:   return L->oilp_cbar;
    case TD_OILT:   return L->oilt_dC;
    case TD_RAIL:   return L->rail_cbar;
    case TD_TIMING: return L->timing_ddeg;
    case TD_RPM:    return (int)L->rpm;
    case TD_SPEED:  return L->speed_kph;
    case TD_LOAD:   return L->load_pct_x10;
    case TD_TPS:    return L->tps_pct_x10;
    case TD_MAF:    return L->maf_cgs;
    case TD_STFT:   return L->stft_pct_x10;
    case TD_LTFT:   return L->ltft_pct_x10;
    }
    return 0;
}

int td_shift_level(unsigned rpm, unsigned shift_rpm) {
    if (!shift_rpm || !rpm) return 0;
    if ((int)rpm >= (int)shift_rpm) return 5;
    if ((int)rpm >= (int)shift_rpm - 1000)
        return 1 + ((int)rpm - ((int)shift_rpm - 1000)) * 4 / 1000;
    return 0;
}

int trackdeck_poll_run(const char *host, unsigned port, track_frame *frame,
                       volatile sig_atomic_t *running, unsigned shift_rpm, volatile sig_atomic_t *reset) {
    static const unsigned gdids[] = {0x4205, 0x586f, 0x4205, 0xd9d0, 0x4205, 0x5822};   /* boost every second turn */   /* F02C dropped: refused on the car (NRC 31) */   /* DME oil press (0xF02C) + EGS trans-oil temp (0xD9D0) */
    static const unsigned ngd = sizeof gdids / sizeof gdids[0];
    /* DME trans-temp FALLBACK probes (CAR-VERIFY), tried ONLY when the EGS 0xD9D0 primary is stale (over-MOST /
     * no-EGS / EGS NRC). 0x4150 = STAT_GETRIEBETMP_WERT, RES_0X4150_D off20, s16, raw*0.1-273.14 C (SGBD-grounded
     * in DME8FF_R). 0x4650 = raw*0.75-48 C (field-report value; NOT in DME8FF_R -> speculative, harmless NRC). */
    static const unsigned fbdids[] = {0x4150, 0x4650};
    static const unsigned nfb = sizeof fbdids / sizeof fbdids[0];
    /* gauges (05 cool/0F IAT/0E timing/33 ambient pressure for boost/34 O2->AFR/23 rail) + tune (04/11/10/06/07) over OBD */
    static const unsigned char opids[] = {0x05,0x0F,0x0E,0x33,0x34,0x23,0x04,0x11,0x10,0x06,0x07};
    static const unsigned nop = sizeof opids / sizeof opids[0];
    static const unsigned char oplen[] = {1,1,1,1,4,2,1,1,2,1,1};   /* answer bytes of each PID above */
    static int group_off;          /* the unit refused several PIDs in one request: single requests from then on */
    unsigned rounds = 0; int grp_fail = 0;
    track_frame L; unsigned last_ok[TD_N]; uint64_t last_ms[TD_N];
    sig_atomic_t last_reset = reset ? *reset : 0;   /* HMI bumps *reset to request a min/max clear */
    unsigned gi = 0, oi = 0, fi = 0, i;
    uint64_t prev_tick = 0, g_at = 0, run_start = 0; int g_speed = 0, have_g = 0;
    unsigned long long dist_mm = 0;
    int fd;

    hsfz_set_cancel(running);
    memset(&L, 0, sizeof L);
    for (i = 0; i < TD_N; ++i) { last_ok[i] = 0; last_ms[i] = 0; }
    L.timer_state = TD_T_IDLE;

    while (hsfz_run_ok()) {
        for (;;) {                                   /* (re)connect until success or cancel */
            if (!hsfz_run_ok()) return 0;
            fd = hsfz_connect(host, port);
            if (fd >= 0) break;
            frame->seq++; frame->connected = 0; frame->seq++;
            { int w; for (w = 0; w < 20 && hsfz_run_ok(); ++w) poll(0, 0, 100); }   /* ~2 s backoff */
        }
        L.connected = 1; hsfz_note_dme(fd);
        prev_tick = 0; have_g = 0; dist_mm = 0; L.timer_state = TD_T_IDLE;  /* fresh link: no gap-integration, abort any run */
        rounds = 0; grp_fail = 0;

        { uint64_t last_ok_ms = hsfz_mono_ms();
          while (hsfz_run_ok()) {
            uint64_t now = hsfz_mono_ms();
            unsigned char b[40];   /* >=22 so the DME 0x4150 trans-temp fallback can capture offset 20-21 */
            int sp_valid = 0, got = 0, sp = L.speed_kph;

            /* user min/max reset: counter changed since we last looked => clear peaks + per-gauge history */
            if (reset && *reset != last_reset) {
                mm_reset(L.mm, TD_N); L.long_peak_mg = 0; L.boost_peak_cpsi = 0; last_reset = *reset;
            }

            /* rpm + speed every tick, plus the rotating PIDs (coolant, intake air, timing, intake pressure, lambda, rail,
             * load, throttle, air mass, trims). First round and whenever the unit does not take it: one request each
             * (rpm, speed, one rotating PID). Otherwise ONE request with rpm, speed and four rotating PIDs. */
            { int grouped = 0;
              if (rounds && !group_off && grp_fail < 2) {
                  hsfz_item it[6]; unsigned char v[6 * 4]; unsigned k, refused = 0, m;
                  it[0].id = 0x0C; it[0].len = 2; it[1].id = 0x0D; it[1].len = 1;
                  for (k = 0; k < 4u; ++k) { unsigned j = oi + k; if (j >= nop) j -= nop; it[2 + k].id = opids[j]; it[2 + k].len = oplen[j]; }
                  m = hsfz_read_group(fd, DME, 1, it, 6, v, &refused);
                  if ((m & 3u) == 3u && !refused) {
                      grouped = 1; grp_fail = 0; got = 1;
                      L.rpm = (unsigned)((v[0] << 8) | v[1]) / 4; last_ms[TD_RPM] = now; mm_update(&L.mm[TD_RPM], (int)L.rpm);
                      sp = v[4]; L.speed_kph = sp; sp_valid = 1; last_ms[TD_SPEED] = now; mm_update(&L.mm[TD_SPEED], L.speed_kph);
                      for (k = 0; k < 4u; ++k) if (m & (4u << k)) {
                          int idx = decode_obd_tune(it[2 + k].id, v + 4 * (2 + k), it[2 + k].len, &L);
                          if (idx >= 0) { last_ms[idx] = now; mm_update(&L.mm[idx], td_val(&L, idx)); } }
                      oi += 4u; if (oi >= nop) oi -= nop;
                  }
                  else if (refused || m) group_off = 1;
                  else ++grp_fail;
              }
              if (!grouped) {
                  if (hsfz_read_obd(fd, DME, 0x0C, b, 2) >= 2) { L.rpm = (unsigned)((b[0]<<8)|b[1]) / 4; last_ms[TD_RPM] = now; got = 1; mm_update(&L.mm[TD_RPM], (int)L.rpm); }
                  if (hsfz_read_obd(fd, DME, 0x0D, b, 1) >= 1) { sp = b[0]; L.speed_kph = sp; sp_valid = 1; last_ms[TD_SPEED] = now; got = 1; mm_update(&L.mm[TD_SPEED], L.speed_kph); }
                  { unsigned pid = opids[oi]; oi = oi + 1u >= nop ? 0u : oi + 1u; int dl = hsfz_read_obd(fd, DME, pid, b, sizeof b);
                    if (dl > 0) { got = 1; int idx = decode_obd_tune(pid, b, dl, &L); if (idx >= 0) { last_ms[idx] = now; mm_update(&L.mm[idx], td_val(&L, idx)); } } }
              }
              ++rounds; }

            /* one rotating DID per tick: DME oil press (0xF02C) or EGS trans temp (0xD9D0) */
            { unsigned did = gdids[gi]; gi = (gi + 1) % ngd; int dl = hsfz_read_did(fd, did == 0xd9d0 ? EGS : DME, did, b, sizeof b);
              if (dl > 0) { got = 1; int idx = decode_gauge(did, b, dl, &L); if (idx >= 0) { last_ms[idx] = now; mm_update(&L.mm[idx], td_val(&L, idx)); } } }

            /* DME trans-temp fallback: probe one fbdid per tick ONLY while EGS 0xD9D0 trans temp is stale.
               Fills TD_TRANS so the tile survives over-MOST / no-EGS. EGS stays primary (never overridden while fresh). */
            if (!last_ms[TD_TRANS] || now - last_ms[TD_TRANS] >= TEMP_STALE_MS) {
                unsigned fdid = fbdids[fi % nfb]; fi++;
                int dl = hsfz_read_did(fd, DME, fdid, b, sizeof b);
                if (dl > 0) {
                    int tv, ok = 0;
                    if (fdid == 0x4150) { if (dl >= 22) { int r = (int)((b[20] << 8) | b[21]); if (r >= 0x8000) r -= 0x10000; tv = r - 2731; ok = 1; } }
                    else                { if (dl >= 1)  { tv = (int)b[0] * 30 / 4 - 480; ok = 1; } }   /* 30/4 = 7.5 = 0.75*10, literal */
                    if (ok && tv <= -390) ok = 0;            /* -40.0 C = the DME's "no value" (233.1 K): this was the -40 on the car */
                    if (ok) { got = 1; L.trans_dC = tv; last_ms[TD_TRANS] = now; mm_update(&L.mm[TD_TRANS], tv); }
                }
            }

            if (got) last_ok_ms = now;
            else if (hsfz_link_dead(now, last_ok_ms, DEAD_MS)) break;      /* gateway gone ~4 s -> drop & reconnect */

            /* ---- longitudinal g over a fixed ~250 ms window (constant divisor) ---- */
            if (!have_g) { g_speed = sp; g_at = now; have_g = 1; }
            else if (now - g_at >= G_WINDOW_MS) {
                int dsp = sp - g_speed;                    /* km/h over ~250 ms */
                L.long_mg = dsp * 28316 / 250;             /* (dv[m/s])/(0.25s)/9.81*1000 ; /250 constant */
                if (iabs(L.long_mg) > L.long_peak_mg) L.long_peak_mg = iabs(L.long_mg);
                g_speed = sp; g_at = now;
            }
            if (L.boost_cpsi > L.boost_peak_cpsi) L.boost_peak_cpsi = L.boost_cpsi;

            /* ---- drag timer state machine ---- */
            if (sp_valid) {
                if (sp <= 2) {                                  /* stopped -> arm + reset the run */
                    if (L.timer_state != TD_T_ARMED) {
                        L.timer_state = TD_T_ARMED;
                        L.t_0_60_ms = L.t_0_100_ms = L.t_quarter_ms = 0; L.quarter_trap_kph = 0;
                        dist_mm = 0;
                    }
                } else if (L.timer_state == TD_T_ARMED && sp >= 3) {   /* launch */
                    L.timer_state = TD_T_RUNNING; run_start = now; dist_mm = 0;
                }
            }
            if (L.timer_state == TD_T_RUNNING) {
                unsigned el = (unsigned)(now - run_start);
                if (prev_tick && sp_valid) {
                    unsigned dt = (unsigned)(now - prev_tick);
                    dist_mm += (unsigned long long)((sp * (int)dt * 5) / 18);   /* km/h*ms -> mm, /18 constant */
                }
                if (!L.t_0_60_ms  && sp >= 97)  L.t_0_60_ms  = el;    /* 96.56 km/h ~ 60 mph (OBD 1 km/h res) */
                if (!L.t_0_100_ms && sp >= 100) L.t_0_100_ms = el;
                if (dist_mm >= 402336ULL) {                           /* quarter mile = 402.336 m */
                    L.t_quarter_ms = el; L.quarter_trap_kph = sp; L.timer_state = TD_T_DONE;
                }
            }

            /* ---- shift light (shared formula; HMI recomputes live from the user set point) ---- */
            L.shift = td_shift_level(L.rpm, shift_rpm);

            /* ---- freshness -> valid bitmask ---- */
            L.valid = 0;
            for (i = 0; i < TD_N; ++i) {
                unsigned limit = (i == TD_COOL || i == TD_TRANS || i == TD_IAT || i == TD_OILT) ? TEMP_STALE_MS : STALE_MS;
                if (last_ms[i] && now - last_ms[i] < limit) L.valid |= 1u << i;
            }

            /* ---- publish (seqlock) ---- */
            frame->seq++;                       /* odd: write in progress */
            frame->boost_cpsi = L.boost_cpsi; frame->afr_x100 = L.afr_x100; frame->cool_dC = L.cool_dC;
            frame->trans_dC = L.trans_dC; frame->iat_dC = L.iat_dC; frame->oilp_cbar = L.oilp_cbar; frame->oilt_dC = L.oilt_dC;
            frame->rail_cbar = L.rail_cbar; frame->timing_ddeg = L.timing_ddeg; frame->rpm = L.rpm;
            frame->speed_kph = L.speed_kph;
            frame->load_pct_x10 = L.load_pct_x10; frame->tps_pct_x10 = L.tps_pct_x10; frame->maf_cgs = L.maf_cgs;
            frame->stft_pct_x10 = L.stft_pct_x10; frame->ltft_pct_x10 = L.ltft_pct_x10;
            frame->valid = L.valid; frame->long_mg = L.long_mg;
            frame->long_peak_mg = L.long_peak_mg; frame->boost_peak_cpsi = L.boost_peak_cpsi;
            frame->t_0_60_ms = L.t_0_60_ms; frame->t_0_100_ms = L.t_0_100_ms; frame->t_quarter_ms = L.t_quarter_ms;
            frame->quarter_trap_kph = L.quarter_trap_kph; frame->timer_state = L.timer_state;
            frame->shift = L.shift; frame->connected = L.connected;
            for (i = 0; i < TD_N; ++i) frame->mm[i] = L.mm[i];
            frame->seq++;                       /* even: done */

            prev_tick = now;
            (void)last_ok;
            { uint64_t el = hsfz_mono_ms() - now; int idle = el < TICK_MS ? (int)(TICK_MS - el) : 2; poll(0, 0, idle); }
          }
        }
        close(fd);
        if (!hsfz_run_ok()) return 0;    /* cancelled: keep the last frame as-is */
        L.connected = 0; frame->seq++; frame->connected = 0; frame->seq++;  /* link dropped: show reconnecting */
    }
    return 0;
}
