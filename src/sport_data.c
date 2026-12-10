/* sport_data.c — lean read-only DME poller for SportOwl. See sport_data.h for the signal list.
 * Decodes are copied from tuning_data.c / trackdeck_data.c (same DIDs, same literal-divisor scalings).
 * Coexists with other apps through the 127.0.0.1:42861 gateway lease (gw_session.h). */
#define _POSIX_C_SOURCE 200112L
#include "sport_data.h"
#include "hsfz_core.h"
#include "gw_session.h"
#include <poll.h>
#include <stdint.h>
#include <string.h>
#include <unistd.h>

enum { DME = 0x12 };
enum { TICK_MS = 100, STALE_MS = 3000, DEAD_MS = 4000, G_WINDOW_MS = 250, BARO_EVERY = 50 };

enum { SG_N = 5 };
static const hsfz_item SG[SG_N] = { {0x4205, 2}, {0x5717, 2}, {0x5532, 2}, {0x4812, 2}, {0x5822, 1} };
static int s_group_off;      /* the engine unit refused several values in one request: single requests from then on */

static unsigned u16(const unsigned char *p, unsigned o) { return ((unsigned)p[o] << 8) | p[o + 1]; }
static int s16(const unsigned char *p, unsigned o) { int v = (int)u16(p, o); return v >= 0x8000 ? v - 0x10000 : v; }
static int iabs(int v) { return v < 0 ? -v : v; }

static unsigned clamp_step(int n, int span_ok) { (void)span_ok; return n < 0 ? 0u : n > SPORT_STEPS ? (unsigned)SPORT_STEPS : (unsigned)n; }
unsigned sport_step_boost(int cpsi) { return clamp_step((cpsi + 62) / 125, 0); }          /* 5000 cpsi / 40 = 125 */
unsigned sport_step_oil(int degC)   { return clamp_step(((degC - 50) * 2 + 2) / 5, 0); }  /* 100 C / 40 = 2.5     */
unsigned sport_step_torque(int nm)  { return clamp_step((nm + 10) / 20, 0); }             /* 800 / 40 = 20        */
unsigned sport_step_hp(int hp)      { return clamp_step((hp + 10) / 20, 0); }
unsigned sport_step_scaled(int v, int hi) { if (hi <= 0 || v <= 0) return 0u; return clamp_step((v * SPORT_STEPS + hi / 2) / hi, 0); }
unsigned sport_step_g(int mg)       { int n = mg + 900; if (n < 0) n = 0; return clamp_step((n + 22) / 45, 0); }  /* 1800/40 = 45 */

int sport_poll_run(const char *host, unsigned port, sport_frame *frame,
                   volatile sig_atomic_t *running, volatile sig_atomic_t *reset) {
    sport_frame L;
    uint64_t last_ms[SP_N];
    sig_atomic_t last_reset = reset ? *reset : 0;
    unsigned i, cycle = 0, rounds = 0; int grp_fail = 0;
    int fd, yielded = 0, baro_hpa = 1013, abs_hpa = 0, have_abs = 0;
    int have_g = 0, g_speed = 0, g_direct = 0; uint64_t g_at = 0;
    gw_session S;

    memset(&L, 0, sizeof L);
    for (i = 0; i < SP_N; ++i) last_ms[i] = 0;
    hsfz_set_cancel(running);

    while (hsfz_run_ok()) {
        L.connected = 0; frame->seq++; frame->connected = 0; frame->seq++;
        fd = gw_session_open(&S, host, port);
        if (fd < 0) return 0;
        L.connected = 1; have_g = 0; rounds = 0; grp_fail = 0; hsfz_note_dme(fd);

        { uint64_t last_ok = hsfz_mono_ms();
          while (hsfz_run_ok()) {
            uint64_t now = hsfz_mono_ms();
            unsigned char b[128];
            int n, any = 0, tq_fresh = 0, rpm_fresh = 0;

            if (reset && *reset != last_reset) {
                L.boost_peak_cpsi = 0; L.torque_peak_Nm = 0; L.hp_peak = 0; L.oilt_peak_C = 0; L.g_peak_mg = 0;
                last_reset = *reset;
            }

            n = hsfz_read_did(fd, DME, 0x4000, b, sizeof b);            /* omnibus block: rpm at offset 6 */
            if (n >= 8) { L.rpm = u16(b, 6) >> 1; last_ms[SP_RPM] = now; any = 1; rpm_fresh = 1; }

            /* The five plain values: 4205 boost (absolute), 5717 delivered torque (deci-Nm), 5532 / 4812 acceleration,
             * 5822 oil temperature. First round: one request each (the proven way, values appear at once). From the
             * second round: all five in ONE request; a refusal or two rounds without an answer -> single requests again.
             * car 2026-12-04: F075 is a test routine, never answered as a read. Plain value: 0x5822 TEMP_OEL u8 raw-60.
             * Acceleration straight from the DME (car 2026-12-05: the speed-derived value stepped in 0.11 g).
             * 22 5532 FZG_LAENGSBESCHL s16 0.001 m/s2 ; 22 4812 FAHRZEUG_QUERBESCHLEUNIGUNG s16 1/640 m/s2.
             * milli-g = m/s2 * 101.97.  A fresh value also keeps SP_SPEED fresh (it gates the g display). */
            { unsigned got = 0, k; unsigned char v[SG_N * 4];
              if (rounds && !s_group_off && grp_fail < 2) {
                  unsigned refused = 0, m = hsfz_read_group(fd, DME, 0, SG, SG_N, v, &refused);
                  if (m == (1u << SG_N) - 1u) { got = m; grp_fail = 0; }
                  else if (refused || m) s_group_off = 1;
                  else ++grp_fail;
              }
              if (!got) for (k = 0; k < SG_N; ++k) {
                  if (k == 4 && !((cycle & 3u) == 0 || !last_ms[SP_OILT])) continue;   /* slow value: every 4th round keeps the g-meter quick */
                  n = hsfz_read_did(fd, DME, SG[k].id, b, sizeof b);
                  if (n >= (int)SG[k].len) { memcpy(v + 4 * k, b, SG[k].len); got |= 1u << k; }
              }
              L.grouped = (got == (1u << SG_N) - 1u && rounds && !s_group_off && !grp_fail) ? 1 : 0;
              if (got & 1u)  { abs_hpa = (int)u16(v, 0) * 20 / 256; have_abs = 1; last_ms[SP_BOOST] = now; any = 1; }
              if (got & 2u)  { L.torque_Nm = s16(v, 4) / 10; last_ms[SP_TORQUE] = now; any = 1; tq_fresh = 1; }
              if (got & 4u)  { L.long_mg = s16(v, 8) * 102 / 1000; g_direct = 1; last_ms[SP_SPEED] = now; any = 1; }
              else g_direct = 0;
              if (got & 8u)  { L.lat_mg = s16(v, 12) * 51 / 320; last_ms[SP_LAT] = now; any = 1; }
              if (got & 16u) { L.oilt_C = (int)v[16] - 60; last_ms[SP_OILT] = now; any = 1; }
              ++rounds; }

            if (!g_direct || (cycle & 3u) == 0) {
                n = hsfz_read_obd(fd, DME, 0x0D, b, 1);                 /* vehicle speed */
                if (n >= 1) { L.speed_kph = (int)b[0]; if (!g_direct) last_ms[SP_SPEED] = now; any = 1; }
            }

            if (cycle == 0 || !last_ms[SP_BARO]) {                      /* barometric: changes slowly */
                n = hsfz_read_obd(fd, DME, 0x33, b, 1);
                if (n >= 1) { baro_hpa = (int)b[0] * 10; last_ms[SP_BARO] = now; any = 1; }
            }
            if (++cycle >= BARO_EVERY) cycle = 0;

            if (have_abs) L.boost_cpsi = (abs_hpa - baro_hpa) * 29 / 20;          /* hPa -> centi-psi (x1.45) */
            if (rpm_fresh && tq_fresh) L.hp = L.torque_Nm * (int)L.rpm / 7121;     /* same as TuningOwl */

            /* longitudinal g from the speed change over a fixed ~250 ms window (constant divisor) */
            if (!g_direct && last_ms[SP_SPEED] == now) {
                if (!have_g) { g_speed = L.speed_kph; g_at = now; have_g = 1; }
                else if (now - g_at >= G_WINDOW_MS) {
                    L.long_mg = (L.speed_kph - g_speed) * 28316 / 250;
                    g_speed = L.speed_kph; g_at = now;
                }
            }

            if (last_ms[SP_BOOST] == now && L.boost_cpsi > L.boost_peak_cpsi) L.boost_peak_cpsi = L.boost_cpsi;
            if (tq_fresh && L.torque_Nm > L.torque_peak_Nm) L.torque_peak_Nm = L.torque_Nm;
            if (rpm_fresh && tq_fresh && L.hp > L.hp_peak) L.hp_peak = L.hp;
            if (last_ms[SP_OILT] == now && L.oilt_C > L.oilt_peak_C) L.oilt_peak_C = L.oilt_C;
            if (iabs(L.long_mg) > L.g_peak_mg) L.g_peak_mg = iabs(L.long_mg);
            if (last_ms[SP_LAT] == now && iabs(L.lat_mg) > L.g_peak_mg) L.g_peak_mg = iabs(L.lat_mg);

            if (any) last_ok = now;
            else if (hsfz_link_dead(now, last_ok, DEAD_MS)) break;

            L.valid = 0;
            for (i = 0; i < SP_N; ++i) if (last_ms[i] && now - last_ms[i] < STALE_MS) L.valid |= 1u << i;

            if (!hsfz_run_ok()) break;
            frame->seq++;
            frame->connected = L.connected; frame->valid = L.valid;
            frame->boost_cpsi = L.boost_cpsi; frame->oilt_C = L.oilt_C; frame->torque_Nm = L.torque_Nm;
            frame->rpm = L.rpm; frame->hp = L.hp; frame->speed_kph = L.speed_kph; frame->long_mg = L.long_mg; frame->lat_mg = L.lat_mg;
            frame->boost_peak_cpsi = L.boost_peak_cpsi; frame->torque_peak_Nm = L.torque_peak_Nm;
            frame->hp_peak = L.hp_peak; frame->oilt_peak_C = L.oilt_peak_C; frame->g_peak_mg = L.g_peak_mg; frame->grouped = L.grouped;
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
