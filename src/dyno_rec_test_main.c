/* Host test of the Dyno Owl pull recorder (dyno_rec.c), 2026-12-21. gcc, no car.
 * Feeds synthetic pulls one sample at a time and checks every rule of dyno_rec.h, the bins / averages / peaks against
 * hand-computed numbers AND an independent reference computation, and the file round trip (save, load, list, keep,
 * prune incl. the all-kept case, corrupt / cut files). Prints PASS / FAIL per check; exit 1 on any failure.
 *   dyno-rec-test <scratch dir> */
#include "dyno_rec.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static int fails, passes;
static void ok(int c, const char *what) { printf("%s  %s\n", c ? "PASS" : "FAIL", what); if (c) ++passes; else ++fails; }

static dyno_rec R;
static dyno_run L, L2;
#define ALLV (DY_V_RPM | DY_V_TQ | DY_V_BOOST | DY_V_BTGT | DY_V_TIMING | DY_V_KNOCK | DY_V_AFR | DY_V_PEDAL | DY_V_OIL | DY_V_IAT | DY_V_AMB)

static dyno_in mk(uint32_t t, int rpm, int tq, int pedal, int gear) {
    dyno_in s; memset(&s, 0, sizeof s);
    s.t_ms = t; s.valid = ALLV; s.rpm = rpm; s.torque = tq; s.boost = 1500; s.boost_tgt = 1600; s.timing = 100; s.knock = 0;
    s.afr = 1200; s.pedal = pedal; s.gear = gear; s.oil = 950; s.iat = 300; s.ambient = 1005;
    return s;
}
static int feed(dyno_in s) { return dyno_feed(&R, &s); }
static void fresh(int manual, int rearm) {
    dyno_cfg c; dyno_cfg_defaults(&c); c.manual = manual; c.rearm = rearm; dyno_init(&R, &c);
}
/* rising pull: from t0, every dt ms, rpm += step, pedal 1000, gear g; n samples; returns time of the next sample */
static uint32_t rise(uint32_t t0, int n, int dt, int rpm0, int step, int g) {
    int i; for (i = 0; i < n; ++i) feed(mk(t0 + (uint32_t)(i * dt), rpm0 + i * step, 4000, 1000, g));
    return t0 + (uint32_t)(n * dt);
}

/* ---- independent reference for the bins (plain C division, host only) ---- */
static int ref_avg(long s, long n) { long q = (labs(s) * 2 + n) / (2 * n); return s < 0 ? (int)-q : (int)q; }
static int check_bins(const dyno_run *u) {
    long sum[DY_BINS][5], cnt[DY_BINS][5], nn[DY_BINS]; int kn[DY_BINS], sh[DY_BINS], hk[DY_BINS], hs[DY_BINS], lif[DY_BINS];
    unsigned i, b; int bad = 0;
    memset(sum, 0, sizeof sum); memset(cnt, 0, sizeof cnt); memset(nn, 0, sizeof nn); memset(hk, 0, sizeof hk); memset(hs, 0, sizeof hs); memset(lif, 0, sizeof lif);
    for (i = 0; i < u->n; ++i) {
        const dyno_sample *s = &u->s[i]; int v[5]; unsigned bits[5] = { DY_V_TQ, DY_V_BOOST, DY_V_BTGT, DY_V_TIMING, DY_V_AFR }, k;
        if (!(s->flags & DY_V_RPM)) continue;
        b = (unsigned)s->rpm / 100; if (b > 99) b = 99;
        nn[b]++; if (s->flags & DY_S_LIFTED) lif[b] = 1;
        v[0] = s->torque; v[1] = s->boost; v[2] = s->boost_tgt; v[3] = s->timing; v[4] = s->afr;
        for (k = 0; k < 5; ++k) if (s->flags & bits[k]) { sum[b][k] += v[k]; cnt[b][k]++; }
        if (s->flags & DY_V_KNOCK) { if (!hk[b] || s->knock < kn[b]) kn[b] = s->knock; hk[b] = 1; }
        if ((s->flags & DY_V_BOOST) && (s->flags & DY_V_BTGT)) { int d = s->boost_tgt - s->boost; if (!hs[b] || d > sh[b]) sh[b] = d; hs[b] = 1; }
    }
    for (b = 0; b < DY_BINS; ++b) {
        const dyno_bin *x = &u->bin[b];
        if ((long)x->n != nn[b]) { ++bad; continue; }
        if (!nn[b]) continue;
        if (cnt[b][0] && (x->torque != ref_avg(sum[b][0], cnt[b][0]) || x->power != (int)((long)x->torque * (long)(b * 100 + 50) / 71210))) ++bad;
        if (cnt[b][1] && x->boost != ref_avg(sum[b][1], cnt[b][1])) ++bad;
        if (cnt[b][2] && x->boost_tgt != ref_avg(sum[b][2], cnt[b][2])) ++bad;
        if (cnt[b][3] && x->timing != ref_avg(sum[b][3], cnt[b][3])) ++bad;
        if (cnt[b][4] && x->afr != ref_avg(sum[b][4], cnt[b][4])) ++bad;
        if (hk[b] && x->knock_worst != kn[b]) ++bad;
        if (hs[b] && x->short_worst != sh[b]) ++bad;
        if (x->lifted != lif[b]) ++bad;
    }
    return bad;
}

static long fsize(const char *p) { struct stat sb; return stat(p, &sb) == 0 ? (long)sb.st_size : -1; }
static void put(const char *p, const char *s) { FILE *f = fopen(p, "w"); if (f) { fputs(s, f); fclose(f); } }

/* a saved-able run quickly: a 2000 -> 4000 pull then plateau (not accelerating) */
static const dyno_run *quick_run(int torque_bump) {
    uint32_t t; int i;
    fresh(0, 1); dyno_arm(&R);
    for (i = 0, t = 0; i < 41; ++i, t += 100) feed(mk(t, 2000 + 50 * i, 4000 + torque_bump, 1000, 3));
    for (i = 0; i < 25; ++i, t += 100) feed(mk(t, 4000, 4000, 1000, 3));
    return dyno_result(&R);
}

int main(int argc, char **argv) {
    const char *dir = argc > 1 ? argv[1] : "/tmp/dyno_test";
    char line[200], p[512];
    uint32_t t; int i, st;
    const dyno_run *u;
    mkdir(dir, 0755);

    printf("sizes: dyno_sample %u B, dyno_bin %u B, dyno_run %u B, dyno_rec %u B\n", (unsigned)sizeof(dyno_sample),
           (unsigned)sizeof(dyno_bin), (unsigned)sizeof(dyno_run), (unsigned)sizeof(dyno_rec));

    /* ================= maths ================= */
    ok(dyno_avg(7, 2) == 4 && dyno_avg(-7, 2) == -4 && dyno_avg(5, 3) == 2 && dyno_avg(-5, 3) == -2 && dyno_avg(9, 0) == 0 && dyno_avg(-201, 2) == -101,
       "dyno_avg rounds half away from zero (7/2=4, -7/2=-4, 5/3=2, -5/3=-2, n 0 -> 0, -201/2=-101)");
    { unsigned k, bad = 0; uint32_t a = 12345u, b = 678u;
      for (k = 0; k < 200000; ++k) { a = a * 1103515245u + 12345u; b = b * 22695477u + 1u; { uint32_t d = (b >> (k & 31)) | 1u; if (dyno_udiv32(a, d) != a / d) ++bad; } }
      ok(bad == 0 && dyno_udiv32(5, 0) == 0 && dyno_udiv32(0xFFFFFFFFu, 1) == 0xFFFFFFFFu, "dyno_udiv32 == C division on 200000 random pairs; den 0 -> 0"); }
    ok(dyno_power_hp(4004, 2050) == 115 && dyno_power_hp(5000, 6000) == 421 && dyno_power_hp(4270, 3950) == 236 && dyno_power_hp(0, 5000) == 0,
       "power = deci-Nm x rpm / 71210: 400.4 Nm @2050 = 115 hp, 500 Nm @6000 = 421 hp, 427.0 Nm @3950 = 236 hp");

    /* ================= arming and the start threshold ================= */
    fresh(0, 1);
    ok(feed(mk(0, 2000, 4000, 1000, 3)) == DY_IDLE, "IDLE: a full-throttle sample does nothing before ARM");
    ok(dyno_arm(&R) == 0 && dyno_state(&R) == DY_ARMED, "ARM -> ARMED");
    ok(feed(mk(100, 2000, 4000, 899, 3)) == DY_ARMED, "pedal 89.9 % (below 900) -> stays ARMED");
    { dyno_in s = mk(200, 2000, 4000, 1000, 3); s.valid &= ~(unsigned)DY_V_RPM; ok(feed(s) == DY_ARMED, "pedal 100 % but engine speed not valid -> stays ARMED"); }
    { dyno_in s = mk(250, 2000, 4000, 1000, 3); s.valid &= ~(unsigned)DY_V_PEDAL; ok(feed(s) == DY_ARMED, "pedal not valid -> stays ARMED"); }
    ok(feed(mk(300, 2000, 4000, 900, 3)) == DY_RECORDING && dyno_count(&R) == 1, "pedal exactly 900 (threshold) + engine speed -> RECORDING, that sample stored");
    { dyno_cfg c; dyno_cfg_defaults(&c); c.full_dpct = 850; c.lift_dpct = 400; dyno_init(&R, &c); dyno_arm(&R);
      ok(feed(mk(0, 2000, 4000, 849, 3)) == DY_ARMED && feed(mk(100, 2000, 4000, 850, 3)) == DY_RECORDING, "caller's threshold 850: 849 stays, 850 starts"); }
    ok(dyno_arm(&R) == -1, "ARM while RECORDING refused");
    dyno_disarm(&R); ok(dyno_state(&R) == DY_IDLE && dyno_reason(&R) == DY_R_CANCEL && !dyno_result(&R), "DISARM while recording -> IDLE, reason cancelled, no result");

    /* ================= lifted marking + lift end ================= */
    fresh(0, 1); dyno_arm(&R);
    t = rise(0, 10, 100, 2000, 100, 3);                              /* 2000..2900, t 0..900 */
    feed(mk(t, 3000, 4000, 700, 3)); t += 100;                       /* 70 %: lifted, stored */
    ok(dyno_state(&R) == DY_RECORDING && dyno_count(&R) == 11 && (R.run.s[10].flags & DY_S_LIFTED) && !(R.run.s[9].flags & DY_S_LIFTED),
       "pedal 70 % (between 50 and 90): stored, marked lifted, run goes on");
    t = rise(t, 10, 100, 3100, 100, 3);                              /* 3100..4000 */
    feed(mk(t, 4100, 4000, 400, 3)); feed(mk(t + 100, 4150, 4000, 400, 3)); feed(mk(t + 200, 4200, 4000, 400, 3));
    ok(dyno_state(&R) == DY_RECORDING, "pedal below 50 % for 200 ms: still recording");
    feed(mk(t + 300, 4250, 4000, 1000, 3));                          /* back on: streak ends */
    feed(mk(t + 400, 4300, 4000, 300, 3)); feed(mk(t + 500, 4350, 4000, 300, 3)); feed(mk(t + 600, 4400, 4000, 300, 3));
    ok(dyno_state(&R) == DY_RECORDING, "a dip of 200 ms, pedal back, then below again 200 ms: still recording");
    st = feed(mk(t + 700, 4450, 4000, 300, 3));
    u = dyno_result(&R);
    ok(st == DY_DONE && u && u->reason == DY_R_LIFT && dyno_reason(&R) == DY_R_LIFT, "pedal below 50 % for 300 ms -> DONE, reason lift");
    ok(u && u->n == 25 && u->s[u->n - 1].rpm == 4250, "lift: trimmed from the first sample of the final low streak (25 kept, last 4250 rpm)");
    ok(u && (u->flags & DY_F_LIFTED) && u->bin[30].lifted && u->bin[41].lifted && !u->bin[29].lifted,
       "run flagged lifted; bins 30 (70 %) and 41 (the 200 ms dip, kept) lifted, bin 29 not");
    ok(u && u->gear == 3 && !(u->flags & DY_F_MANUAL), "gear at start 3, not manual");
    ok(u && (u->flags & (DY_F_OIL_S | DY_F_OIL_E | DY_F_IAT_S | DY_F_IAT_E | DY_F_AMB)) == (DY_F_OIL_S | DY_F_OIL_E | DY_F_IAT_S | DY_F_IAT_E | DY_F_AMB) &&
       u->oil_start == 950 && u->iat_end == 300 && u->ambient == 1005, "header: oil / intake temp at start and end, ambient pressure");

    /* ================= gear change with a gear value ================= */
    fresh(0, 1); dyno_arm(&R);
    t = rise(0, 20, 100, 2000, 100, 3);                              /* 2000..3900 in 3rd */
    feed(mk(t, 3700, 4000, 1000, 3)); t += 100;                      /* -200 rpm, same gear: goes on */
    ok(dyno_state(&R) == DY_RECORDING, "gear value present: a 200 rpm drop in the same gear does not end the run");
    { dyno_in s = mk(t, 3800, 4000, 1000, 0); feed(s); t += 100; }   /* one sample without a gear value */
    ok(dyno_state(&R) == DY_RECORDING, "one sample without a gear value (no drop): goes on");
    st = feed(mk(t, 3900, 4000, 1000, 4));
    u = dyno_result(&R);
    ok(st == DY_DONE && u && u->reason == DY_R_GEAR && u->n == 22 && u->gear == 3, "gear 3 -> 4 -> DONE, reason gear change; the 4th-gear sample not stored (22 kept)");

    /* ================= gear change without a gear value (engine speed falls >= 300) ================= */
    fresh(0, 1); dyno_arm(&R);
    t = rise(0, 20, 100, 2000, 100, 0);                              /* 2000..3900, gear unknown */
    feed(mk(t, 3601, 4000, 1000, 0)); t += 100;                      /* -299 */
    ok(dyno_state(&R) == DY_RECORDING, "no gear value: a fall of 299 rpm does not end the run");
    t = rise(t, 3, 100, 3700, 100, 0);                               /* 3700, 3800, 3900 */
    st = feed(mk(t, 3600, 4000, 1000, 0));                           /* -300 */
    u = dyno_result(&R);
    ok(st == DY_DONE && u && u->reason == DY_R_GEAR && u->n == 24 && u->s[23].rpm == 3900 && u->gear == 0,
       "no gear value: a fall of 300 rpm -> gear change; that sample not stored; gear at start unknown (0)");

    /* ================= not accelerating ================= */
    fresh(0, 1); dyno_arm(&R);
    t = rise(0, 20, 100, 2000, 100, 3);                              /* max 3900 at t 1900 (index 19) */
    for (i = 0; i < 19; ++i) { feed(mk(t, i & 1 ? 3850 : 3900, 4000, 1000, 3)); t += 100; }   /* t 2000..3800: equal, never above */
    ok(dyno_state(&R) == DY_RECORDING, "engine speed equal to the highest for 1900 ms: still recording");
    st = feed(mk(t, 3900, 4000, 1000, 3));                           /* t 3900 = 2000 ms after the max */
    u = dyno_result(&R);
    ok(st == DY_DONE && u && u->reason == DY_R_NOACCEL && u->n == 20 && u->s[19].rpm == 3900 && u->duration_ms == 1900,
       "not risen above the highest for 2000 ms -> no longer accelerating; trimmed after the (first) highest sample");

    /* ================= time limit and buffer full ================= */
    fresh(0, 1); dyno_arm(&R);
    t = rise(0, 600, 100, 2000, 5, 3);                               /* t 0..59900, 2000..4995 */
    ok(dyno_state(&R) == DY_RECORDING && dyno_count(&R) == 600, "600 samples in 59.9 s: still recording");
    st = feed(mk(t, 5000, 4000, 1000, 3));                           /* t 60000 */
    u = dyno_result(&R);
    ok(st == DY_DONE && u && u->reason == DY_R_TIME && u->n == 600 && u->duration_ms == 59900, "60 000 ms since start -> time limit; that sample not stored");
    fresh(0, 1); dyno_arm(&R);
    rise(0, 639, 50, 2000, 5, 3);
    ok(dyno_state(&R) == DY_RECORDING && dyno_count(&R) == 639, "639 samples (50 ms apart): still recording");
    st = feed(mk(639 * 50, 2000 + 639 * 5, 4000, 1000, 3));
    u = dyno_result(&R);
    ok(st == DY_DONE && u && u->reason == DY_R_TIME && u->n == DY_CAP, "buffer full (640) -> time limit, all 640 kept");

    /* ================= data lost ================= */
    fresh(0, 1); dyno_arm(&R);
    t = rise(0, 20, 100, 2000, 100, 3);
    for (i = 0; i < 14; ++i) { dyno_in s = mk(t, 4000 + i, 4000, 1000, 3); s.valid &= ~(unsigned)DY_V_TQ; feed(s); t += 100; }  /* 1300 ms */
    t = rise(t, 3, 100, 4100, 100, 3);
    ok(dyno_state(&R) == DY_RECORDING, "torque missing for 1300 ms, then back: still recording");
    for (i = 0; i < 15; ++i) { dyno_in s = mk(t, 4400 + 10 * i, 4000, 1000, 3); s.valid &= ~(unsigned)DY_V_RPM; feed(s); t += 100; }  /* 0..1400 ms */
    ok(dyno_state(&R) == DY_RECORDING, "engine speed missing for 1400 ms: still recording");
    { dyno_in s = mk(t, 4550, 4000, 1000, 3); s.valid &= ~(unsigned)DY_V_RPM; st = feed(s); }
    u = dyno_result(&R);
    ok(st == DY_DONE && u && u->reason == DY_R_LOST && u->n == 37 && (u->s[36].flags & DY_V_RPM),
       "engine speed missing for 1500 ms -> data lost; trimmed from the first missing sample (37 kept)");

    /* ================= too short ================= */
    fresh(0, 1); dyno_arm(&R);
    t = rise(0, 15, 100, 2000, 100, 3);                              /* 2000..3400: span 1400 */
    for (i = 0; i < 3; ++i) { feed(mk(t, 3450, 4000, 100, 3)); t += 100; }
    st = feed(mk(t, 3450, 4000, 100, 3));
    ok(st == DY_ARMED && dyno_reason(&R) == DY_R_SHORT && !dyno_result(&R) && dyno_count(&R) == 0, "span 1400 rpm -> run too short, back to ARMED (rearm), nothing kept");
    t = rise(t + 100, 16, 100, 2000, 100, 3);                        /* re-armed: a new run starts by itself */
    ok(dyno_state(&R) == DY_RECORDING, "after a too-short run the next full-throttle sample starts a new run");
    fresh(0, 0); dyno_arm(&R);
    t = rise(0, 15, 100, 2000, 100, 3);
    for (i = 0; i < 4; ++i) { feed(mk(t, 3450, 4000, 100, 3)); t += 100; }
    ok(dyno_state(&R) == DY_IDLE && dyno_reason(&R) == DY_R_SHORT, "rearm 0: too short -> IDLE");
    fresh(0, 1); dyno_arm(&R);
    t = rise(0, 16, 100, 2000, 100, 3);                              /* 2000..3500: span 1500 exactly */
    for (i = 0; i < 4; ++i) { feed(mk(t, 3500, 4000, 100, 3)); t += 100; }
    ok(dyno_state(&R) == DY_DONE && dyno_result(&R)->rpm_hi - dyno_result(&R)->rpm_lo == 1500, "span exactly 1500 rpm is kept");

    /* ================= manual mode ================= */
    fresh(1, 1); dyno_arm(&R);
    ok(feed(mk(0, 2000, 4000, 1000, 3)) == DY_ARMED, "manual: full pedal does not start");
    ok(dyno_stop(&R) == -1 && dyno_start(&R) == 0, "manual: STOP before start refused, START accepted");
    { dyno_in s = mk(100, 2000, 4000, 0, 3); s.valid &= ~(unsigned)DY_V_RPM; ok(feed(s) == DY_ARMED, "manual: START waits for a sample with engine speed"); }
    { dyno_in s = mk(200, 2000, 4000, 0, 3); s.valid &= ~(unsigned)DY_V_PEDAL; ok(feed(s) == DY_RECORDING, "manual: next sample with engine speed starts (no pedal value)"); }
    t = 300;
    for (i = 1; i <= 25; ++i) { feed(mk(t, 2000 + 80 * i, 4000, 100, 3)); t += 100; }   /* pedal 10 %: ignored */
    ok(dyno_state(&R) == DY_RECORDING && !(R.run.s[5].flags & DY_S_LIFTED), "manual: low pedal neither ends the run nor marks lifted");
    ok(dyno_stop(&R) == 0, "manual: STOP");
    u = dyno_result(&R);
    ok(u && u->reason == DY_R_STOP && u->n == 26 && (u->flags & DY_F_MANUAL) && !(u->flags & DY_F_LIFTED), "manual: DONE reason stopped, all 26 kept, flagged manual, not lifted");
    fresh(1, 1); dyno_arm(&R); dyno_start(&R);
    t = rise(0, 20, 100, 2000, 100, 3);
    st = feed(mk(t, 4000, 4000, 1000, 4));
    ok(st == DY_DONE && dyno_result(&R)->reason == DY_R_GEAR, "manual: the other end conditions stay (gear change)");
    ok(dyno_start(&R) == -1, "pedal mode check: START refused when not manual / not ARMED");
    fresh(0, 1); dyno_arm(&R); ok(dyno_start(&R) == -1, "pedal mode: START refused");

    /* ================= bins, averages, worst values, peaks (hand-computed) ================= */
    fresh(0, 1); dyno_arm(&R);
    for (i = 0, t = 0; i < 40; ++i, t += 100) {
        dyno_in s = mk(t, 2000 + 50 * i, 4000 + 7 * i, 1000, 2);
        s.boost = 1500 + 3 * i; s.boost_tgt = 1600; s.afr = i & 1 ? 1190 : 1200; s.timing = 100 + (i & 1);
        if (i == 2) s.timing = -100;
        if (i == 3) s.timing = -101;                                  /* bin 21: -100.5 -> -101 */
        s.knock = i == 5 ? -15 : i == 30 ? -30 : i == 31 ? 5 : 0;
        if (i == 10) s.valid &= ~(unsigned)DY_V_BTGT;                 /* bin 25: target from one sample only */
        if (i == 12) { s.valid &= ~(unsigned)DY_V_TQ; }               /* bin 26: torque from one sample only */
        feed(s);
    }
    for (i = 0; i < 21; ++i, t += 100) feed(mk(t, 3950, 4000, 1000, 2));
    u = dyno_result(&R);
    ok(u && u->reason == DY_R_NOACCEL && u->n == 40 && u->rpm_lo == 2000 && u->rpm_hi == 3950 && u->duration_ms == 3900, "test pull: 40 samples kept, 2000..3950 rpm, 3.9 s");
    if (u) {
        const dyno_bin *b20 = &u->bin[20], *b21 = &u->bin[21], *b22 = &u->bin[22], *b25 = &u->bin[25], *b26 = &u->bin[26], *b39 = &u->bin[39];
        ok(b20->n == 2 && b20->torque == 4004 && b20->power == 115, "bin 20: 2 samples, torque (4000+4007)/2 = 400.35 -> 4004 deci-Nm, power 4004 x 2050 / 71210 = 115 hp");
        ok(b21->torque == 4018 && b21->power == 121 && b21->timing == -101, "bin 21: torque 4018, power 121 hp, timing (-100 + -101)/2 -> -101 (half away from zero)");
        ok(b20->afr == 1195 && b20->boost == 1502 && b20->boost_tgt == 1600 && b20->short_worst == 100 && b20->timing == 101,
           "bin 20: AFR 11.95, boost (1500+1503)/2 -> 1502, target 1600, worst shortfall 100 (1600-1500), timing 100.5 -> 101");
        ok(b22->knock_worst == -15 && b20->knock_worst == 0 && (b22->have & DY_H_KNOCK), "bin 22: worst knock retard -1.5 deg (one sample), bin 20: 0");
        ok(u->bin[35].knock_worst == -30, "bin 35: worst knock -3.0 (with +0.5 in the same bin)");
        ok(b25->boost_tgt == 1600 && (b25->have & DY_H_BTGT) && b25->short_worst == 1600 - 1533, "bin 25: target from the one valid sample, shortfall only where both valid (67)");
        ok(b26->torque == 4091 && b26->power == dyno_power_hp(4091, 2650), "bin 26: torque average over the one valid sample (4091), power from it");
        ok(b39->torque == 4270 && b39->power == 236 && b39->boost == 1616 && b39->short_worst == -14, "bin 39: torque 4270, power 236 hp, boost (1614+1617)/2 -> 1616, shortfall -14");
        ok(u->bin[19].n == 0 && u->bin[40].n == 0, "bins outside the run are empty");
        ok(u->pk_power == 236 && u->pk_power_rpm == 3950 && u->pk_torque == 4270 && u->pk_torque_rpm == 3950, "peaks from the bins: 236 hp @3950, 427.0 Nm @3950");
        ok(u->pk_boost == 1616 && u->pk_boost_rpm == 3950, "peak boost 16.16 psi @3950 (bin average)");
        ok(u->pk_knock == -30 && u->pk_knock_lo == 2200 && u->pk_knock_hi == 3600, "worst knock -3.0 deg, knock rpm range 2200..3600 (bins 22..35)");
        ok(u->pk_short == 100, "worst boost shortfall over the bins 1.00 psi");
        ok(check_bins(u) == 0, "every bin equals the independent reference computation (counts, averages, worst values, power, lifted)");
        ok(u->gear == 2 && !(u->flags & DY_F_LIFTED), "gear at start 2, not lifted");
    }
    /* a bin at 9900+ rpm and rpm above 10000 go to bin 99 */
    fresh(1, 1); dyno_arm(&R); dyno_start(&R);
    for (i = 0, t = 0; i < 20; ++i, t += 100) feed(mk(t, 8500 + 100 * i, 3000, 1000, 5));
    dyno_stop(&R); u = dyno_result(&R);
    ok(u && u->bin[99].n == 6 && u->bin[98].n == 1 && check_bins(u) == 0, "rpm 9900..10400 all in bin 99");

    /* ================= files ================= */
    { char cmd[600]; snprintf(cmd, sizeof cmd, "rm -rf '%s'/dyno_* 2>/dev/null", dir); if (system(cmd)) {} }
    { uint32_t pr = 9; int pk = 9, rc;
      fresh(0, 1); dyno_arm(&R);
      for (i = 0, t = 0; i < 40; ++i, t += 100) {
          dyno_in s = mk(t, 2000 + 50 * i, 4000 + 7 * i, i == 7 ? 800 : 1000, 2);
          s.boost = 1500 + 3 * i; s.knock = i == 5 ? -15 : 0; s.timing = -i; feed(s);
      }
      for (i = 0; i < 21; ++i, t += 100) feed(mk(t, 3950, 4000, 1000, 2));
      u = dyno_result(&R);
      ok(u != 0 && dyno_save(dir, (dyno_run *)u, &pr, &pk) == 1 && u->number == 1 && pr == 0 && pk == 0, "save: first run gets number 1, nothing pruned");
      snprintf(p, sizeof p, "%s/dyno_1.txt", dir);
      { FILE *f = fopen(p, "r"); line[0] = 0; if (f) { if (!fgets(line, sizeof line, f)) line[0] = 0; fclose(f); } }
      ok(!strcmp(line, "OWLDYNO 1\n"), "file starts with the format version line 'OWLDYNO 1'");
      rc = dyno_load(dir, 1, &L);
      ok(rc == 0 && L.number == 1 && L.n == u->n && !memcmp(L.s, u->s, sizeof(dyno_sample) * u->n) && !memcmp(L.bin, u->bin, sizeof L.bin),
         "load: samples and bins identical to the saved run");
      ok(rc == 0 && L.gear == u->gear && L.duration_ms == u->duration_ms && L.rpm_lo == u->rpm_lo && L.rpm_hi == u->rpm_hi &&
         L.oil_start == u->oil_start && L.oil_end == u->oil_end && L.iat_start == u->iat_start && L.iat_end == u->iat_end &&
         L.ambient == u->ambient && L.flags == u->flags && L.reason == u->reason && L.keep == 0 &&
         L.pk_power == u->pk_power && L.pk_power_rpm == u->pk_power_rpm && L.pk_torque == u->pk_torque && L.pk_torque_rpm == u->pk_torque_rpm &&
         L.pk_boost == u->pk_boost && L.pk_boost_rpm == u->pk_boost_rpm && L.pk_knock == u->pk_knock && L.pk_knock_lo == u->pk_knock_lo &&
         L.pk_knock_hi == u->pk_knock_hi && L.pk_short == u->pk_short, "load: every header and peak field identical");
      memcpy(&L2, &L, sizeof L2); dyno_compute(&L2);
      ok(!memcmp(L2.bin, L.bin, sizeof L.bin) && L2.pk_power == L.pk_power && (L.flags & DY_F_LIFTED), "loaded samples recompute to the stored bins (lifted run)");
      printf("file size of this 40-sample run: %ld bytes\n", fsize(p));
      ok(dyno_load(dir, 2, &L) == -1, "load of a missing number -> -1");
    }
    { dyno_entry e[16]; unsigned n;
      n = dyno_list(dir, e, 16);
      ok(n == 1 && e[0].number == 1 && e[0].keep == 0 && e[0].pk_power == 236 && e[0].pk_power_rpm == 3950 && e[0].gear == 2 && e[0].n == 40,
         "list: one run, headline figures (236 hp @3950, gear 2, 40 samples), not kept");
      ok(dyno_keep(dir, 1, 1) == 0 && dyno_list(dir, e, 16) == 1 && e[0].keep == 1, "keep on -> list shows KEEP");
      ok(dyno_load(dir, 1, &L) == 0 && L.keep == 1 && L.n == 40, "kept file still loads complete");
      ok(dyno_keep(dir, 1, 0) == 0 && dyno_list(dir, e, 16) == 1 && e[0].keep == 0 && dyno_keep(dir, 1, 1) == 0, "keep off and on again");
      ok(dyno_keep(dir, 7, 1) == -1, "keep of a missing number -> -1");
    }
    { uint32_t pr, num = 0; int pk, k; dyno_entry e[16]; unsigned n;
      for (k = 2; k <= 10; ++k) { pr = 9; num = dyno_save(dir, (dyno_run *)quick_run(k), &pr, &pk); if (num != (uint32_t)k || pr) break; }
      n = dyno_list(dir, e, 16);
      ok(num == 10 && n == 10, "ten runs saved, numbered 1..10, nothing pruned");
      num = dyno_save(dir, (dyno_run *)quick_run(11), &pr, &pk);
      n = dyno_list(dir, e, 16);
      ok(num == 11 && pr == 2 && pk == 0 && n == 10 && e[0].number == 1 && e[1].number == 3 && e[9].number == 11,
         "11th save: the oldest NOT kept (2) is deleted, kept run 1 survives, 10 runs remain");
      for (k = 0; k < (int)n; ++k) dyno_keep(dir, e[k].number, 1);
      num = dyno_save(dir, (dyno_run *)quick_run(12), &pr, &pk);
      n = dyno_list(dir, e, 16);
      ok(num == 12 && pr == 1 && pk == 1 && n == 10 && e[0].number == 3 && e[9].number == 12 && e[9].keep == 0,
         "all ten kept: the next save deletes the oldest kept one (1) and reports it was kept; the new run is not kept");
      num = dyno_save(dir, (dyno_run *)quick_run(13), &pr, &pk);
      ok(num == 13 && pr == 12 && pk == 0, "then the only run not kept (12, the newest old one) goes before any kept one");
      snprintf(p, sizeof p, "%s/dyno_13.txt", dir);
      printf("file size of a 41-sample run: %ld bytes\n", fsize(p));
    }
    /* numbers keep counting upward, temp files ignored, corrupt files */
    { uint32_t pr; int pk; dyno_entry e[16]; unsigned n; FILE *f, *g; long sz; char *buf; char q[512];
      snprintf(p, sizeof p, "%s/dyno_99.tmp", dir); put(p, "OWLDYNO 1\nH 99 0");          /* a half-written temp file */
      n = dyno_list(dir, e, 16);
      ok(n == 10 && e[9].number == 13, "a leftover .tmp file is not listed");
      /* cut file: copy dyno_13 without its last line as dyno_14 */
      snprintf(p, sizeof p, "%s/dyno_13.txt", dir); snprintf(q, sizeof q, "%s/dyno_14.txt", dir);
      f = fopen(p, "rb"); sz = fsize(p); buf = (char *)malloc((size_t)sz + 1);
      if (f && buf && fread(buf, 1, (size_t)sz, f) == (size_t)sz) {
          long cut = sz - 2; char *h;
          buf[sz] = 0;
          while (cut > 0 && buf[cut] != '\n') --cut;                  /* drop the last line (E) */
          h = strstr(buf, "\nH 13 ");
          g = fopen(q, "wb");
          if (g && h) { fwrite(buf, 1, (size_t)(h - buf), g); fputs("\nH 14 ", g); fwrite(h + 6, 1, (size_t)(buf + cut + 1 - (h + 6)), g); }
          if (g) fclose(g);
      }
      if (f) fclose(f);
      free(buf);
      ok(dyno_load(dir, 14, &L) == -2, "a file cut before its end line -> corrupt (-2)");
      ok(dyno_keep(dir, 14, 1) == -1 && dyno_load(dir, 14, &L) == -2, "keep refuses a cut file and leaves it as it was");
      snprintf(q, sizeof q, "%s/dyno_15.txt", dir); put(q, "this is not a run\n");
      ok(dyno_load(dir, 15, &L) == -2, "garbage file -> corrupt (-2)");
      snprintf(q, sizeof q, "%s/dyno_16.txt", dir); put(q, "OWLDYNO 1\nH 16 0 3 100 1 2000 2000 0 0 0 0 0 0 1\nP 0 0 0 0 0 0 0 0 0 0\nS 0 1 2000 x 0 0 0 0 0 0 3\nE 0 1\n");
      ok(dyno_load(dir, 16, &L) == -2, "a sample line with a non-number -> corrupt (-2)");
      snprintf(q, sizeof q, "%s/dyno_17.txt", dir); put(q, "OWLDYNO 1\nH 99 0 3 100 0 2000 2000 0 0 0 0 0 0 1\nP 0 0 0 0 0 0 0 0 0 0\nE 0 0\n");
      ok(dyno_load(dir, 17, &L) == -2, "a header with another run number -> corrupt (-2)");
      snprintf(q, sizeof q, "%s/dyno_18.txt", dir); put(q, "OWLDYNO 2\nH 18 0 3 100 0 2000 2000 0 0 0 0 0 0 1\nP 0 0 0 0 0 0 0 0 0 0\nE 0 0\n");
      ok(dyno_load(dir, 18, &L) == -2, "an unknown format version -> corrupt (-2)");
      n = dyno_list(dir, e, 16);
      ok(n == 12 && e[10].number == 14 && e[11].number == 16, "list shows files with a readable header only (cut 14 and bad-sample 16 have one; 15, 17, 18 skipped)");
      for (i = 15; i <= 18; ++i) { snprintf(q, sizeof q, "%s/dyno_%d.txt", dir, i); remove(q); }
      ok(dyno_save(dir, (dyno_run *)quick_run(20), &pr, &pk) == 15, "numbers keep counting upward: highest existing (14) + 1 = 15");
      n = dyno_list(dir, e, 16);
      snprintf(q, sizeof q, "%s/dyno_14.txt", dir);
      ok(n == 10 && pr == 13 && pk == 0 && fsize(q) < 0 && e[9].number == 15,
         "pruning counts every run file: 12 files -> the oldest not kept (13), then the unreadable 14, are deleted");
    }
    /* full-size file */
    fresh(0, 1); dyno_arm(&R);
    for (i = 0; i < DY_CAP; ++i) { dyno_in s = mk((uint32_t)i * 50, 2000 + 9 * i, 4000 + i, 1000, 3); s.boost = -1234; s.knock = -25; s.timing = -105; feed(s); }
    u = dyno_result(&R);
    { uint32_t pr; int pk; uint32_t num = u ? dyno_save(dir, (dyno_run *)u, &pr, &pk) : 0;
      snprintf(p, sizeof p, "%s/dyno_%u.txt", dir, (unsigned)num);
      ok(num && dyno_load(dir, num, &L) == 0 && L.n == DY_CAP && !memcmp(L.s, u->s, sizeof L.s), "a full 640-sample run (negative values) round-trips");
      printf("file size of a full 640-sample run: %ld bytes (%u bins)\n", fsize(p), (unsigned)(u ? (u->rpm_hi / 100 - u->rpm_lo / 100 + 1) : 0)); }

    printf("\n%d PASS, %d FAIL\n%s\n", passes, fails, fails ? "SOME CHECKS FAILED" : "ALL CHECKS PASSED");
    return fails ? 1 : 0;
}
