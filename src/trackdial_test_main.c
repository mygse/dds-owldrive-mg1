/* Host test for trackdial_compute: mock track_frame -> exact expected fill step + value label per CATALOG
 * sensor (TD_CAT = 17, hand-computed). No framework, no car. */
#include "trackdial_render.h"
#include "trackdeck_data.h"
#include "trackdial_tables.h"
#include <stdio.h>
#include <string.h>

static int fails = 0;
static void ck(const char *w, int c) { printf(c ? "  OK   %s\n" : "  FAIL %s\n", w); if (!c) fails++; }

int main(void) {
    track_frame f; memset(&f, 0, sizeof f);
    f.connected = 1;
    f.valid = (1u << TD_BOOST) | (1u << TD_RPM) | (1u << TD_SPEED) | (1u << TD_OILP) |
              (1u << TD_COOL) | (1u << TD_TRANS) | (1u << TD_IAT) | (1u << TD_AFR) |
              (1u << TD_RAIL) | (1u << TD_LOAD) | (1u << TD_TPS) | (1u << TD_TIMING) |
              (1u << TD_STFT) | (1u << TD_LTFT) | (1u << TD_OILT);
    f.boost_cpsi = 1500; f.rpm = 4000; f.speed_kph = 120; f.oilp_cbar = 450;
    f.cool_dC = 900; f.trans_dC = 850; f.iat_dC = 300; f.afr_x100 = 1470;
    f.rail_cbar = 20000; f.load_pct_x10 = 650; f.tps_pct_x10 = 800; f.timing_ddeg = 150;
    f.long_mg = 350; f.stft_pct_x10 = -50; f.ltft_pct_x10 = 30; f.boost_peak_cpsi = 2250;   /* tiles added 2026-11-30 */
    f.oilt_dC = 1050;           /* engine oil temperature, added 2026-12-08 */
    unsigned exp_step[TD_CAT] = {21, 18, 13, 21, 22, 18, 16, 15, 18, 21, 26, 16, 22, 13, 18, 27, 22};
    const char *exp_txt[TD_CAT] = {"15.0 psi", "4000", "120 km/h", "4.5 bar", "90 C", "85 C", "30 C",
                                   "14.7", "200 bar", "65 %", "80 %", "15.0 deg",
                                   "0.35 g", "-5.0 %", "3.0 %", "22.5 psi", "105 C"};
    unsigned i;
    for (i = 0; i < (unsigned)TD_CAT; ++i) {
        unsigned step = 99; char t[40];
        int ok = trackdial_compute(&f, i, &step, t, sizeof t);
        char w[96];
        snprintf(w, sizeof w, "g%-2u %-9s step=%u(exp %u) txt=\"%s\"(exp \"%s\")",
                 i, TD_NAMES[i], step, exp_step[i], t, exp_txt[i]);
        ck(w, ok == 1 && step == exp_step[i] && !strcmp(t, exp_txt[i]));
    }
    { unsigned step = 99; char t[40]; f.boost_cpsi = 5000; trackdial_compute(&f, 0, &step, t, sizeof t);
      ck("BOOST clamp-high -> step 32", step == 32); f.boost_cpsi = 1500; }
    { unsigned step = 99; char t[40]; f.rail_cbar = 40000; trackdial_compute(&f, 8, &step, t, sizeof t);
      ck("RAIL clamp-high -> step 32", step == 32); f.rail_cbar = 20000; }
    { unsigned step = 99; char t[40]; int ok = trackdial_compute(&f, TD_CAT, &step, t, sizeof t);
      ck("out-of-catalog index -> 0 + empty", ok == 0 && step == 0 && t[0] == 0); }
    { unsigned step = 99; char t[40]; f.connected = 0;
      int ok = trackdial_compute(&f, 1, &step, t, sizeof t);
      ck("disconnected -> step 0 + \"--\"", ok == 0 && step == 0 && !strcmp(t, "--")); f.connected = 1; }
    { unsigned step = 99; char t[40]; unsigned sv = f.valid; f.valid = 0;
      int ok = trackdial_compute(&f, 9, &step, t, sizeof t);
      ck("stale gauge -> step 0 + \"--\"", ok == 0 && step == 0 && !strcmp(t, "--")); f.valid = sv; }
    printf("\n%s (%d fail)\n", fails ? "SOME CHECKS FAILED" : "ALL CHECKS PASSED", fails);
    return fails ? 1 : 0;
}
