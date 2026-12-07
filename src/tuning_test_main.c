/* Host test driver for tuning_data: runs the poller on a thread against a mock gateway for a few
 * seconds, then prints the final frame for the Python harness to assert. Host-only (gcc + pthread). */
#include "tuning_data.h"
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static tuning_frame F;
static volatile sig_atomic_t run = 1;
static volatile sig_atomic_t reset = 0;
static char HOST[64]; static unsigned PORT;

static void *th(void *a) { (void)a; tuning_poll_run(HOST, PORT, &F, &run, &reset); return 0; }

int main(int argc, char **argv) {
    const char *host = "127.0.0.1"; unsigned port = 0, secs = 4, reset_at = 0; int i, probe = 0, speed = 0, page = 0;
    for (i = 1; i < argc; ++i) {
        if      (!strcmp(argv[i], "--host") && i + 1 < argc) host = argv[++i];
        else if (!strcmp(argv[i], "--port") && i + 1 < argc) port = (unsigned)atoi(argv[++i]);
        else if (!strcmp(argv[i], "--secs") && i + 1 < argc) secs = (unsigned)atoi(argv[++i]);
        else if (!strcmp(argv[i], "--reset-at") && i + 1 < argc) reset_at = (unsigned)atoi(argv[++i]);
        else if (!strcmp(argv[i], "--probe")) probe = 1;
        else if (!strcmp(argv[i], "--speed") && i + 1 < argc) speed = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--page") && i + 1 < argc) page = atoi(argv[++i]);
    }
    strncpy(HOST, host, sizeof HOST - 1); PORT = port;
    memset(&F, 0, sizeof F);
    tuning_set_mode(speed, page);
    if (probe) {   /* one-shot DID-probe smoke test (the at-car debug readout) against the mock gateway */
        char buf[4096]; buf[0] = 0;
        tuning_debug_report(HOST, PORT, buf, sizeof buf, &run);
        fputs(buf, stdout);
        return 0;
    }
    pthread_t t; if (pthread_create(&t, 0, th, 0)) { puts("thread fail"); return 1; }
    if (reset_at > 0 && reset_at < secs) { sleep(reset_at); reset++; sleep(secs - reset_at); }
    else sleep(secs);
    run = 0; pthread_join(t, 0);
    printf("connected=%d valid=%u layout_ok=%d rpm=%u rpm_obd=%u batt_cV=%d "
           "boost_tgt_hpa=%d boost_act_hpa=%d baro_hpa=%d iat_dC=%d "
           "afr_tgt_x100=%d afr_act_x100=%d rail_tgt_dbar=%d rail_act_dbar=%d "
           "timing_tgt_ddeg=%d timing_act_ddeg=%d retard_ddeg=%d "
           "torque_tgt_dNm=%d torque_act_dNm=%d hp_tgt=%d hp_act=%d "
           "cool_tgt_dC=%d cool_act_dC=%d oilp_tgt_cbar=%d oilp_act_cbar=%d oilt_C=%d "
           "k1=%d k2=%d k3=%d k4=%d k5=%d k6=%d m1=%d m2=%d m3=%d m4=%d m5=%d m6=%d\n",
           F.connected, F.valid, F.layout_ok, F.rpm, F.rpm_obd, F.batt_cV,
           F.boost_tgt_hpa, F.boost_act_hpa, F.baro_hpa, F.iat_dC,
           F.afr_tgt_x100, F.afr_act_x100, F.rail_tgt_dbar, F.rail_act_dbar,
           F.timing_tgt_ddeg, F.timing_act_ddeg, F.retard_ddeg,
           F.torque_tgt_dNm, F.torque_act_dNm, F.hp_tgt, F.hp_act,
           F.cool_tgt_dC, F.cool_act_dC, F.oilp_tgt_cbar, F.oilp_act_cbar, F.oilt_C,
           F.knock_mVms[0], F.knock_mVms[1], F.knock_mVms[2], F.knock_mVms[3], F.knock_mVms[4], F.knock_mVms[5],
           F.misfire[0], F.misfire[1], F.misfire[2], F.misfire[3], F.misfire[4], F.misfire[5]);
    printf("mm boost_lo=%d boost_hi=%d afr_lo=%d afr_hi=%d rpm_lo=%d rpm_hi=%d "
           "oilt_lo=%d oilt_hi=%d oilt_seen=%d kn1_lo=%d kn1_hi=%d kn1_seen=%d "
           "mis1_lo=%d mis1_hi=%d hp_lo=%d hp_hi=%d\n",
           F.mm[MM_BOOST].lo, F.mm[MM_BOOST].hi, F.mm[MM_AFR].lo, F.mm[MM_AFR].hi,
           F.mm[MM_RPM].lo, F.mm[MM_RPM].hi, F.mm[MM_OILT].lo, F.mm[MM_OILT].hi, F.mm[MM_OILT].seen,
           F.mm[MM_KN1].lo, F.mm[MM_KN1].hi, F.mm[MM_KN1].seen, F.mm[MM_MIS1].lo, F.mm[MM_MIS1].hi,
           F.mm[MM_HP].lo, F.mm[MM_HP].hi);
    printf("cyl cyl_absent=%u cylinders=%d k7=%d k8=%d m7=%d m8=%d kn8_hi=%d valid_u2=%u\n", F.cyl_absent, F.cylinders,
           F.knock_mVms[6], F.knock_mVms[7], F.misfire[6], F.misfire[7], F.mm[MM_KN8].hi, (F.valid >> TS_4000B) & 1u);
    printf("speed speed=%d multi=%d rate_x10=%u\n", F.speed, F.multi, F.rate_x10);
    return 0;
}
