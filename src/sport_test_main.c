/* Host test driver for sport_data: runs the poller on a thread against a mock gateway for a few seconds,
 * then prints the final frame for the Python harness to assert. Host-only (gcc + pthread). */
#include "sport_data.h"
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static sport_frame F;
static volatile sig_atomic_t run = 1;
static volatile sig_atomic_t reset = 0;
static char HOST[64]; static unsigned PORT;

static void *th(void *a) { (void)a; sport_poll_run(HOST, PORT, &F, &run, &reset); return 0; }

int main(int argc, char **argv) {
    const char *host = "127.0.0.1"; unsigned port = 0, secs = 3; int i;
    for (i = 1; i < argc; ++i) {
        if      (!strcmp(argv[i], "--host") && i + 1 < argc) host = argv[++i];
        else if (!strcmp(argv[i], "--port") && i + 1 < argc) port = (unsigned)atoi(argv[++i]);
        else if (!strcmp(argv[i], "--secs") && i + 1 < argc) secs = (unsigned)atoi(argv[++i]);
    }
    strncpy(HOST, host, sizeof HOST - 1); PORT = port;
    memset(&F, 0, sizeof F);
    pthread_t t; if (pthread_create(&t, 0, th, 0)) { puts("thread fail"); return 1; }
    sleep(secs);
    run = 0; pthread_join(t, 0);
    printf("connected=%d valid=%u grouped=%d boost_cpsi=%d oilt_C=%d torque_Nm=%d rpm=%u hp=%d speed_kph=%d "
           "long_mg=%d lat_mg=%d boost_peak=%d torque_peak=%d hp_peak=%d oilt_peak=%d g_peak=%d\n",
           F.connected, F.valid, F.grouped, F.boost_cpsi, F.oilt_C, F.torque_Nm, F.rpm, F.hp, F.speed_kph,
           F.long_mg, F.lat_mg, F.boost_peak_cpsi, F.torque_peak_Nm, F.hp_peak, F.oilt_peak_C, F.g_peak_mg);
    return 0;
}
