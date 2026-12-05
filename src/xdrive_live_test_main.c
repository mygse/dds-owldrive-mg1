/* Host test driver for xdrive_live: runs the live poller on a thread against a mock gateway for a few
 * seconds, then prints the final frame for the Python harness to assert. Host-only (gcc + pthread). */
#include "xdrive_live.h"
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static xdrive_frame F;
static volatile sig_atomic_t run = 1;
static char HOST[64]; static unsigned PORT;

static void *th(void *a) { (void)a; xdrive_live_run(HOST, PORT, &F, &run); return 0; }

static xdrive_frame snap(void) {
    xdrive_frame f; unsigned s0, s1; int tries = 0;
    do { s0 = F.seq; f = F; s1 = F.seq; ++tries; } while ((s0 & 1u || s0 != s1) && tries < 8);
    return f;
}

int main(int argc, char **argv) {
    const char *host = "127.0.0.1"; unsigned port = 0, secs = 3; int i;
    for (i = 1; i < argc; ++i) {
        if      (!strcmp(argv[i], "--host") && i+1 < argc) host = argv[++i];
        else if (!strcmp(argv[i], "--port") && i+1 < argc) port = (unsigned)atoi(argv[++i]);
        else if (!strcmp(argv[i], "--secs") && i+1 < argc) secs = (unsigned)atoi(argv[++i]);
    }
    strncpy(HOST, host, sizeof HOST - 1); PORT = port; memset(&F, 0, sizeof F);
    pthread_t t; if (pthread_create(&t, 0, th, 0)) { puts("thread fail"); return 1; }
    sleep(secs);
    run = 0; pthread_join(t, 0);
    xdrive_frame f = snap();
    printf("connected=%d mode=%d front_nm=%d rpm=%u speed_kph=%d gear=%d valid=%u eng=%d total=%d show=%d rear=%d pct=%d\n",
           f.connected, f.mode, f.front_nm, f.rpm, f.speed_kph, f.gear, f.valid, f.eng_nm, f.total_nm, f.front_show, f.rear_nm, f.front_pct);
    printf("ratio=%d src=%d\n", f.ratio_x1000, f.ratio_src);
    { int t, sh, re, pc, bad = 0;                               /* pure split / ratio checks */
      if (!xdrive_split(400, xdrive_gear_ratio(3), 200, &t, &sh, &re, &pc) || t != 842 || sh != 200 || re != 642 || pc != 23) bad |= 1;
      if (!xdrive_split(300, xdrive_gear_ratio(6), 500, &t, &sh, &re, &pc) || t != 300 || sh != 150 || re != 150 || pc != 50) bad |= 2;   /* capped */
      if (xdrive_split(20, xdrive_gear_ratio(4), 60, &t, &sh, &re, &pc) || pc != -1 || re != 0 || sh != 0 || t != 0) bad |= 4;            /* coasting: nothing flows (2026-12-05) */
      if (xdrive_split(300, xdrive_gear_ratio(0), 60, &t, &sh, &re, &pc) || xdrive_split(300, xdrive_gear_ratio(-1), 60, &t, &sh, &re, &pc)) bad |= 8;
      if (!xdrive_split(300, xdrive_gear_ratio(5), 0, &t, &sh, &re, &pc) || pc != 0 || re != 385) bad |= 16;                             /* RWD */
      if (xdrive_udiv(1000000u, 839u) != 1191u || xdrive_udiv(7u, 0u) != 0u || xdrive_udiv(5u, 9u) != 0u || xdrive_udiv(4294967295u, 3u) != 1431655765u) bad |= 32;
      if (xdrive_ratio_from_speeds(3143, 1000) != 3143 || xdrive_ratio_from_speeds(700, 0) != 0 || xdrive_ratio_from_speeds(300, 300) != 0
          || xdrive_ratio_from_speeds(6000, 600) != 0) bad |= 64;                                    /* standing / slipping = unknown */
      if (xdrive_gear_from_ratio(3143) != 2 || xdrive_gear_from_ratio(690) != 8 || xdrive_gear_from_ratio(1020) != 6
          || xdrive_gear_from_ratio(2600) != -1) bad |= 128;
      printf("split_selftest=%d\n", bad); }
    return 0;
}
