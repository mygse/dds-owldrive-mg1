/* launch_test_main.c — pure-logic host regression for the LaunchOwl launch timer. Drives lt_update()
 * with synthetic (time, km/h) sample sequences and asserts the computed times + state transitions. NO
 * gateway, NO sockets, NO files — the state machine is tested directly. Also checks record_finish(),
 * lt_format_seconds(), lt_is_better(), lt_mph_from_kph() and the per-mode start/finish thresholds.
 * Build (gcc, host): see build/LaunchOwl/test_launch_host.sh. Exits non-zero iff any check fails. */
#include "launch_timer.h"
#include "launch_data.h"
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static int checks = 0, fails = 0;
static void ok(const char *name, int cond) {
    ++checks;
    if (cond) printf("  OK   %s\n", name);
    else { ++fails; printf("  FAIL %s\n", name); }
}

/* Feed mode m: arm at 0, then a constant-accel ramp of `step` km/h per 50 ms, capped at `topk` km/h
   (which must exceed the mode's finish speed so the crossing resolves), for up to 20 s. Returns the
   final event; fills st + res with the end state and result_ms. */
static int ramp_standing(enum lt_mode m, int step, int topk, int *st, uint32_t *res) {
    launch_timer t;
    int k, ev;
    lt_set_mode(&t, m);
    lt_update(&t, 0, 0);                          /* arm (standstill) */
    ev = LT_EV_NONE;
    for (k = 1; k <= 400; ++k) {                  /* 400 ticks * 50 ms = 20 s cap */
        int kph = step * k;
        if (kph > topk) kph = topk;
        ev = lt_update(&t, (uint64_t)k * 50u, kph);
        if (t.state == LT_DONE || t.state == LT_ABORTED) break;
    }
    *st = (int)t.state;
    *res = t.result_ms;
    return ev;
}

int main(void) {
    char s[16];
    launch_timer t;
    int st, ev, k, started_seen;
    uint32_t res;
    launch_records r = {0, 0, 0};
    int nb;

    printf("LaunchOwl launch-timer host test\n");

    /* ---- per-mode start/finish thresholds (milli-km/h) ---- */
    lt_set_mode(&t, LT_0_60);    ok("mode 0-60 thresholds",   t.start_mkph == 0 && t.finish_mkph == 96561 && t.state == LT_IDLE);
    lt_set_mode(&t, LT_60_130);  ok("mode 60-130 thresholds", t.start_mkph == 96561 && t.finish_mkph == 209215);
    lt_set_mode(&t, LT_0_100);   ok("mode 0-100 thresholds",  t.start_mkph == 0 && t.finish_mkph == 100000);
    lt_set_mode(&t, LT_100_200); ok("mode 100-200 thresholds",t.start_mkph == 100000 && t.finish_mkph == 200000);

    /* ---- arm semantics ---- */
    lt_set_mode(&t, LT_0_100);
    ok("arm once -> ARMED", lt_update(&t, 0, 0) == LT_EV_ARMED && t.state == LT_ARMED);
    ok("arm twice -> NONE", lt_update(&t, 50, 0) == LT_EV_NONE && t.state == LT_ARMED);

    /* ---- clean standing 0-100 @ 20 km/h/s (1 km/h per 50 ms): crosses 100 at t=5000, start refined to 0 ---- */
    ev = ramp_standing(LT_0_100, 1, 100, &st, &res);
    ok("0-100 clean: FINISHED+DONE", ev == LT_EV_FINISHED && st == LT_DONE);
    ok("0-100 clean: result ~5.00s", res >= 4990 && res <= 5010);

    /* ---- clean standing 0-60 mph (finish 96.561 km/h) @ 1 km/h per 50 ms, cap 100 km/h ---- */
    ev = ramp_standing(LT_0_60, 1, 100, &st, &res);
    ok("0-60 clean: FINISHED+DONE", ev == LT_EV_FINISHED && st == LT_DONE);
    ok("0-60 clean: result plausible (4..6s)", res >= 4000 && res <= 6000);

    /* ---- crossing interpolation: 0-100 @ 60 km/h/s (3 km/h per 50 ms) skips 100/101; true=1666.7ms ---- */
    lt_set_mode(&t, LT_0_100);
    lt_update(&t, 0, 0);
    for (k = 1; ; ++k) {
        int kph = 3 * k;
        ev = lt_update(&t, (uint64_t)k * 50u, kph);
        if (t.state == LT_DONE || t.state == LT_ABORTED || kph > 150) break;
    }
    ok("0-100 interp: FINISHED+DONE", ev == LT_EV_FINISHED && t.state == LT_DONE);
    ok("0-100 interp: result ~1.67s (sub-sample)", t.result_ms >= 1655 && t.result_ms <= 1680);

    /* ---- standing-start refine is floored by the last standstill sample (sit at 0 for 1s, then launch) ---- */
    lt_set_mode(&t, LT_0_100);
    for (k = 0; k <= 20; ++k) lt_update(&t, (uint64_t)k * 50u, 0);   /* 0 km/h, t=0..1000ms */
    ev = LT_EV_NONE;
    for (k = 1; k <= 100; ++k) ev = lt_update(&t, 1050u + (uint64_t)(k - 1) * 50u, k);
    ok("0-100 idle-then-launch: FINISHED+DONE", ev == LT_EV_FINISHED && t.state == LT_DONE);
    ok("0-100 idle-then-launch: result ~5.00s (clamped start)", t.result_ms >= 4990 && t.result_ms <= 5010);

    /* ---- lift-off abort: accelerate to peak 50 then drop 4 below ---- */
    lt_set_mode(&t, LT_0_100);
    lt_update(&t, 0, 0);
    for (k = 1; k <= 50; ++k) lt_update(&t, (uint64_t)k * 50u, k);   /* peak 50 @ t=2500 */
    ev = lt_update(&t, 2550, 46);                                    /* 46 <= 50-4 -> abort */
    ok("lift-off -> ABORTED", ev == LT_EV_ABORTED && t.state == LT_ABORTED);

    /* ---- speed=0 mid-run aborts ---- */
    lt_set_mode(&t, LT_0_100);
    lt_update(&t, 0, 0);
    for (k = 1; k <= 50; ++k) lt_update(&t, (uint64_t)k * 50u, k);
    ev = lt_update(&t, 2550, 0);
    ok("speed 0 mid-run -> ABORTED", ev == LT_EV_ABORTED && t.state == LT_ABORTED);

    /* ---- stale sample (kph<0) mid-run aborts ---- */
    lt_set_mode(&t, LT_0_100);
    lt_update(&t, 0, 0);
    for (k = 1; k <= 30; ++k) lt_update(&t, (uint64_t)k * 50u, k);
    ev = lt_update(&t, 1550, -1);
    ok("stale (-1) mid-run -> ABORTED", ev == LT_EV_ABORTED && t.state == LT_ABORTED);

    /* ---- 60s timeout aborts ---- */
    lt_set_mode(&t, LT_0_100);
    lt_update(&t, 0, 0);
    lt_update(&t, 50, 1);        /* launch */
    lt_update(&t, 100, 2);       /* running, start refined to 0 */
    ev = lt_update(&t, 61000, 2);
    ok("60s timeout -> ABORTED", ev == LT_EV_ABORTED && t.state == LT_ABORTED);

    /* ---- rolling 100-200 @ 20 km/h/s: timing starts at the 100 crossing (~500ms), result ~5s not ~5.5s ---- */
    lt_set_mode(&t, LT_100_200);
    ev = lt_update(&t, 0, 90);
    ok("100-200 arm below 100 -> ARMED", ev == LT_EV_ARMED && t.state == LT_ARMED);
    started_seen = 0;
    for (k = 1; k <= 110; ++k) {
        int kph = 90 + k;                                 /* 91..200; crosses 100 at k=10 (t=500) */
        int e = lt_update(&t, (uint64_t)k * 50u, kph);
        if (e == LT_EV_STARTED) started_seen = 1;
        if (t.state == LT_DONE || t.state == LT_ABORTED) break;
    }
    ok("100-200 rolling: STARTED at 100 crossing", started_seen);
    ok("100-200 rolling: FINISHED+DONE", t.state == LT_DONE);
    ok("100-200 rolling: result ~5.00s (not 5.5s -> timed from 100)", t.result_ms >= 4950 && t.result_ms <= 5050);

    /* ---- lt_elapsed live while running ---- */
    lt_set_mode(&t, LT_0_100);
    lt_update(&t, 0, 0);
    lt_update(&t, 50, 1);
    lt_update(&t, 100, 2);       /* start refined to 0 */
    ok("elapsed live ~2000ms @ t=2000", lt_elapsed(&t, 2000) >= 1990 && lt_elapsed(&t, 2000) <= 2010);

    /* ---- formatting (truncate to hundredths, cap at timeout) ---- */
    lt_format_seconds(5000, s, sizeof s);  ok("fmt 5000 -> 5.00",   !strcmp(s, "5.00"));
    lt_format_seconds(5432, s, sizeof s);  ok("fmt 5432 -> 5.43",   !strcmp(s, "5.43"));
    lt_format_seconds(12340, s, sizeof s); ok("fmt 12340 -> 12.34", !strcmp(s, "12.34"));
    lt_format_seconds(70000, s, sizeof s); ok("fmt 70000 -> 60.00 (cap)", !strcmp(s, "60.00"));

    /* ---- lt_is_better ---- */
    ok("better: first record", lt_is_better(5000, 0) == 1);
    ok("better: beats",        lt_is_better(4900, 5000) == 1);
    ok("better: worse",        lt_is_better(5100, 5000) == 0);
    ok("better: equal",        lt_is_better(5000, 5000) == 0);
    ok("better: zero candidate", lt_is_better(0, 5000) == 0);

    /* ---- record_finish (best/last/previous roll) ---- */
    nb = record_finish(&r, 5000); ok("rec: first is best", nb == 1 && r.best_ms == 5000 && r.last_ms == 5000 && r.prev_ms == 0);
    nb = record_finish(&r, 5200); ok("rec: slower keeps best, rolls last->prev", nb == 0 && r.best_ms == 5000 && r.last_ms == 5200 && r.prev_ms == 5000);
    nb = record_finish(&r, 4800); ok("rec: faster sets new best", nb == 1 && r.best_ms == 4800 && r.last_ms == 4800 && r.prev_ms == 5200);
    nb = record_finish(&r, 0);    ok("rec: 0 result ignored", nb == 0 && r.best_ms == 4800 && r.last_ms == 4800 && r.prev_ms == 5200);

    /* ---- km/h -> mph (constant-divisor, rounded) ---- */
    ok("mph: 100 km/h -> 62", lt_mph_from_kph(100) == 62);
    ok("mph: 0 -> 0", lt_mph_from_kph(0) == 0);
    ok("mph: -1 -> -1", lt_mph_from_kph(-1) == -1);

    printf("\n%d checks, %s\n", checks, fails ? "FAILED" : "ALL PASSED");
    if (fails) printf("%d FAILED\n", fails);
    return fails ? 1 : 0;
}
