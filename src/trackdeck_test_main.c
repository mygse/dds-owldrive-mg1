/* Host test driver for trackdeck_data: runs the poller on a thread against a mock gateway for a few
 * seconds, then prints the final frame for the Python harness to assert. Host-only (gcc + pthread). */
#define _DEFAULT_SOURCE   /* usleep */
#include "trackdeck_data.h"
#include <assert.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static track_frame F;
static volatile sig_atomic_t run = 1;
static volatile sig_atomic_t reset = 0;
static char HOST[64]; static unsigned PORT, SHIFT;

static void *th(void *a) { (void)a; trackdeck_poll_run(HOST, PORT, &F, &run, SHIFT, &reset); return 0; }

int main(int argc, char **argv) {
    const char *host = "127.0.0.1"; unsigned port = 0, secs = 12, shift = 5500, reset_at = 0; int i, tr = 0;
    for (i = 1; i < argc; ++i) {
        if      (!strcmp(argv[i], "--host")  && i+1 < argc) host  = argv[++i];
        else if (!strcmp(argv[i], "--port")  && i+1 < argc) port  = (unsigned)atoi(argv[++i]);
        else if (!strcmp(argv[i], "--secs")  && i+1 < argc) secs  = (unsigned)atoi(argv[++i]);
        else if (!strcmp(argv[i], "--shift") && i+1 < argc) shift = (unsigned)atoi(argv[++i]);
        else if (!strcmp(argv[i], "--trace")) tr = 1;
        else if (!strcmp(argv[i], "--reset-at") && i+1 < argc) reset_at = (unsigned)atoi(argv[++i]);
    }
    /* unit-check the shared shift-light formula (used by both the poller and the HMI render) */
    assert(td_shift_level(6500, 6500) == 5);
    assert(td_shift_level(7000, 6500) == 5);
    assert(td_shift_level(6000, 6500) == 3);
    assert(td_shift_level(5500, 6500) == 1);
    assert(td_shift_level(5499, 6500) == 0);
    assert(td_shift_level(0, 6500) == 0);
    assert(td_shift_level(7000, 0) == 0);
    assert(td_shift_level(7500, 7500) == 5);
    strncpy(HOST, host, sizeof HOST - 1); PORT = port; SHIFT = shift;
    memset(&F, 0, sizeof F);
    pthread_t t; if (pthread_create(&t, 0, th, 0)) { puts("thread fail"); return 1; }
    if (tr) {                             /* one line every 100 ms, for tools/test_owl_dropout_gateway.py */
        unsigned k;
        for (k = 0; k < secs * 10u; ++k) { usleep(100000); printf("trace ms=%u connected=%d fresh=%u rpm=%u trans=%d afr=%d\n", (k + 1u) * 100u, F.connected, F.valid, F.rpm, F.trans_dC, F.afr_x100); }
    }
    else if (reset_at > 0 && reset_at < secs) { sleep(reset_at); reset++; sleep(secs - reset_at); }
    else sleep(secs);
    run = 0; pthread_join(t, 0);
    printf("connected=%d valid=%u boost_cpsi=%d afr_x100=%d cool_dC=%d trans_dC=%d iat_dC=%d "
           "oilp_cbar=%d rail_cbar=%d timing_ddeg=%d rpm=%u speed_kph=%d long_mg=%d long_peak_mg=%d "
           "boost_peak_cpsi=%d t_0_60_ms=%u t_0_100_ms=%u t_quarter_ms=%u quarter_trap_kph=%d "
           "timer_state=%d shift=%d "
           "load_pct_x10=%d tps_pct_x10=%d maf_cgs=%d stft_pct_x10=%d ltft_pct_x10=%d oilt_dC=%d\n",
           F.connected, F.valid, F.boost_cpsi, F.afr_x100, F.cool_dC, F.trans_dC, F.iat_dC,
           F.oilp_cbar, F.rail_cbar, F.timing_ddeg, F.rpm, F.speed_kph, F.long_mg, F.long_peak_mg,
           F.boost_peak_cpsi, F.t_0_60_ms, F.t_0_100_ms, F.t_quarter_ms, F.quarter_trap_kph,
           F.timer_state, F.shift,
           F.load_pct_x10, F.tps_pct_x10, F.maf_cgs, F.stft_pct_x10, F.ltft_pct_x10, F.oilt_dC);
    printf("mm speed_lo=%d speed_hi=%d speed_seen=%d rpm_lo=%d rpm_hi=%d boost_lo=%d boost_hi=%d "
           "cool_lo=%d cool_hi=%d\n",
           F.mm[TD_SPEED].lo, F.mm[TD_SPEED].hi, F.mm[TD_SPEED].seen,
           F.mm[TD_RPM].lo, F.mm[TD_RPM].hi, F.mm[TD_BOOST].lo, F.mm[TD_BOOST].hi,
           F.mm[TD_COOL].lo, F.mm[TD_COOL].hi);
    return 0;
}
