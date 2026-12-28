/* health_clear_test_main.c - host tests of clearing fault memories (package 34): allow list, the link program's own standstill
 * check, and whole runs against a simulated car with a simulated clock. The simulation judges every clear by itself:
 * UNSAFE counts clears that left without a correct and fresh standstill check directly before them. It must stay 0. */
#include "health_clear.h"
#include "health_policy.h"
#include "light_policy.h"
#include <stdio.h>
#include <string.h>

static int fails, checks;
#define CHECK(c, ...) do { ++checks; if (!(c)) { ++fails; printf("  FAIL %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

enum { B_OK = 0, B_REFUSE, B_PEND_OK, B_PEND_SILENT, B_SILENT, B_BUSY_N, B_LATE };
static struct {
    unsigned long t; unsigned lat;
    int beh[256], arg[256], asked[256], cleared[256];
    int speed, gear;                            /* what the car really does; gear: 0 P (00 00), 1 R, 2 N, 3 D, 6 P in the other form */
    int move_after, park_after;                 /* after that many clears the car rolls / leaves Park; -1 never */
    unsigned long move_at;
    int no_speed, no_gear, no_sel, empty_gear, busy_guard;  /* guard requests that get no answer / NRC 21 (counts down) */
    int lost_after, lost;
    int clears, unsafe, other, conn_guard; unsigned long t_speed, t_gear; int ok_speed, ok_gear;
    volatile sig_atomic_t run, stop; int stop_after, build;
    int order[128], norder; int notes, note_end;
} S;

static int xfer(void *x, unsigned ecu, const unsigned char *u, unsigned n, const unsigned char *pre, unsigned pn, unsigned char *r, unsigned cap, unsigned tmo, unsigned *nrc, int *lost) {
    unsigned char b[8]; int k = 0; (void)x; (void)pre; (void)pn; (void)cap;
    if (S.lost) { *lost = 1; return -1; }
    S.t += S.lat / 2;
    if (S.move_at && S.t >= S.move_at && !S.speed) S.speed = 5;
    if (n == 2 && u[0] == 1 && u[1] == 0x0D && ecu == 0x12) {
        S.ok_speed = 0; if (S.no_speed) { S.t += tmo; return -1; }
        if (S.busy_guard > 0) { --S.busy_guard; S.t += S.lat - S.lat / 2; *nrc = 0x21; return -2; }
        b[0] = 0x41; b[1] = 0x0D; b[2] = (unsigned char)S.speed; k = 3; S.ok_speed = S.speed == 0;
    } else if (n == 3 && u[1] == 0xDA && u[2] == 0x2E && ecu == 0x18) {
        S.ok_gear = 0; if (S.no_gear) { S.t += tmo; return -1; }
        b[0] = 0x62; b[1] = 0xDA; b[2] = 0x2E; b[3] = (unsigned char)(S.gear == 6 ? 0 : S.gear); b[4] = (unsigned char)(S.gear); k = 5; S.ok_gear = S.gear == 6;
        if (S.empty_gear) b[3] = b[4] = 0;
    } else if (n == 3 && u[1] == 0x55 && u[2] == 0x42 && ecu == 0x12) {
        if (S.no_sel) { S.t += tmo; return -1; }
        b[0] = 0x62; b[1] = 0x55; b[2] = 0x42; b[3] = S.gear == 0 ? 4 : S.gear == 1 ? 2 : S.gear == 2 ? 1 : 5; k = 4; if (S.gear == 0) S.ok_gear = 1;
    } else if (u[0] == 0x14) {
        ++S.clears; ++S.asked[ecu];
        if (S.norder < 128) S.order[S.norder++] = (int)ecu;
        if (n != 4 || u[1] != 0xFF || u[2] != 0xFF || u[3] != 0xFF) ++S.other;
        if (!S.ok_speed || !S.ok_gear || S.t - S.t_speed > 4000u + S.lat || S.t - S.t_gear > 4000u + S.lat) ++S.unsafe;
        S.ok_speed = S.ok_gear = 0;             /* each check is good for one clear */
        if (S.stop_after && S.clears == S.stop_after) S.stop = 1;
        if (S.move_after >= 0 && S.clears == S.move_after) S.speed = 4;
        if (S.park_after >= 0 && S.clears == S.park_after) S.gear = 3;
        if (S.lost_after && S.clears == S.lost_after) { S.lost = 1; *lost = 1; return -1; }
        switch (S.beh[ecu]) {
            case B_REFUSE: S.t += S.lat - S.lat / 2; *nrc = (unsigned)S.arg[ecu]; return -2;
            case B_BUSY_N: if (S.asked[ecu] <= S.arg[ecu]) { S.t += S.lat - S.lat / 2; *nrc = 0x21; return -2; } break;
            case B_PEND_OK: S.t += 3500; break;                      /* 7F 14 78, then 54: the link waits inside the request */
            case B_PEND_SILENT: case B_SILENT: S.t += tmo; return -1;
        }
        S.cleared[ecu] = 1; b[0] = 0x54; k = 1;
    } else { ++S.other; return -1; }
    S.t += S.lat - S.lat / 2;
    if (u[0] == 1) S.t_speed = S.t; else if (ecu == 0x18) S.t_gear = S.t;
    memcpy(r, b, (size_t)k); return k;
}
static unsigned long clk(void *x) { (void)x; return S.t; }
static void nap(void *x, unsigned ms) { (void)x; S.t += ms; if (S.move_at && S.t >= S.move_at) S.speed = 5; }
static int build(void *x) { (void)x; return S.build; }
static void note(void *x, unsigned c, unsigned a, unsigned b, unsigned d, unsigned e) { (void)x; (void)b; (void)d; (void)e; ++S.notes; if (c == 2) S.note_end = (int)a; }
static hc_io IO = {xfer, clk, nap, build, note, 0, &S.run, &S.stop};
static hc_run R; static int CNT[HU_N], UN[HU_N];

static void car(unsigned lat) { memset(&S, 0, sizeof S); S.t = 100000; S.lat = lat; S.run = 1; S.build = 1; S.move_after = S.park_after = -1; memset(CNT, 0, sizeof CNT); }
/* a run over the first n units, each with 2 faults */
static int go(int n) { int i; for (i = 0; i < n; ++i) { UN[i] = i; if (!CNT[i]) CNT[i] = 2; } hc_prepare(&R, UN, n, CNT); return hc_clear(&IO, &R); }
static int res(int i) { return R.res[i]; }
static void safe(const char *w) { CHECK(!S.unsafe, "%s: %d clears without a fresh Park check", w, S.unsafe); CHECK(!S.other, "%s: %d requests that must never leave", w, S.other); }

static void t_policy(void) {
    static const unsigned char ok[4] = {0x14, 0xFF, 0xFF, 0xFF}; unsigned e, known = 0; int a, b, c;
    static const struct { unsigned n; unsigned char b[6]; } BAD[] = {{4, {0x14, 0xFF, 0xFF, 0x33}}, {4, {0x14, 0, 0, 0}}, {3, {0x14, 0xFF, 0xFF}}, {5, {0x14, 0xFF, 0xFF, 0xFF, 0}}, {5, {0x14, 0xFF, 0xFF, 0xFF, 0xFF}},
        {1, {0x14}}, {4, {0x31, 1, 0x0F, 6}}, {4, {0x31, 0xFF, 0xFF, 0xFF}}, {4, {0x14, 0xFE, 0xFF, 0xFF}}, {4, {0x14, 0xFF, 0x00, 0xFF}}, {4, {0x2E, 0xFF, 0xFF, 0xFF}}, {0, {0}}};
    printf("allow list\n");
    for (e = 0; e < 256; ++e) { known += (unsigned)hp_clear_ok(e, ok, 4); CHECK(hp_clear_ok(e, ok, 4) == hp_known(e), "address %02X", e); }
    CHECK(known == HU_N, "%u addresses", known); CHECK(!hp_clear_ok(0xDF, ok, 4) && !hp_clear_ok(0xEF, ok, 4) && !hp_clear_ok(0xF0, ok, 4) && !hp_clear_ok(0x112, ok, 4), "broadcast addresses");
    for (e = 0; e < sizeof BAD / sizeof BAD[0]; ++e) CHECK(!hp_clear_ok(0x12, BAD[e].b, BAD[e].n) && !hp_clear_ok(0x29, BAD[e].b, BAD[e].n) && !hp_clear_ok(0x43, BAD[e].b, BAD[e].n), "bad request %u passes", e);
    c = 0; for (a = 0; a < 256; ++a) for (b = 0; b < 3; ++b) { unsigned char u[4] = {0x14, 0xFF, 0xFF, 0xFF}; u[1 + b] = (unsigned char)a; c += hp_clear_ok(0x12, u, 4); }
    CHECK(c == 3, "only FF FF FF: %d", c);
}
static void t_guard(void) {
    static const unsigned char sp[2] = {1, 0x0D}, ge[3] = {0x22, 0xDA, 0x2E}, se[3] = {0x22, 0x55, 0x42};
    static const unsigned char s0[3] = {0x41, 0x0D, 0}, s4[3] = {0x41, 0x0D, 4}, p0[5] = {0x62, 0xDA, 0x2E, 0, 0}, p6[5] = {0x62, 0xDA, 0x2E, 0, 6}, d3[5] = {0x62, 0xDA, 0x2E, 3, 3}, q4[4] = {0x62, 0x55, 0x42, 4}, q5[4] = {0x62, 0x55, 0x42, 5}, neg[3] = {0x7F, 0x22, 0x21};
    hp_guard g; int m; unsigned long t = 5000;
#define SEE(tt, e, u, r) hp_guard_see(&g, tt, e, u, sizeof u, r, sizeof r, &m)
#define NEW hp_guard_moved(&g); m = 0
    printf("the link program's own standstill check\n");
    NEW; CHECK(!hp_guard_ok(&g, t), "nothing seen");
    SEE(t, 0x12, sp, s0); CHECK(!hp_guard_ok(&g, t), "speed only"); SEE(t, 0x18, ge, p0); CHECK(!hp_guard_ok(&g, t), "00 00 alone is not Park"); SEE(t, 0x12, se, q4); CHECK(hp_guard_ok(&g, t), "speed 0, Park, selector");
    CHECK(hp_guard_ok(&g, t + 3999) && !hp_guard_ok(&g, t + 4001), "good for four seconds");
    NEW; SEE(t, 0x12, sp, s0); SEE(t, 0x18, ge, p6); CHECK(hp_guard_ok(&g, t), "Park in the other form"); SEE(t, 0x12, sp, neg); CHECK(!hp_guard_ok(&g, t), "a refused speed request ends it");
    NEW; SEE(t, 0x12, sp, s0); SEE(t, 0x18, ge, p6); SEE(t, 0x18, ge, neg); CHECK(!hp_guard_ok(&g, t), "a refused gear request ends it");
    NEW; SEE(t, 0x18, ge, p6); SEE(t, 0x12, sp, s4); CHECK(m && !hp_guard_ok(&g, t), "moving");
    NEW; SEE(t, 0x12, sp, s0); SEE(t, 0x18, ge, d3); CHECK(m && !hp_guard_ok(&g, t), "in D");
    NEW; SEE(t, 0x12, sp, s0); SEE(t, 0x18, ge, p0); SEE(t, 0x12, se, q5); CHECK(!hp_guard_ok(&g, t), "gearbox says 00 00, selector says D");
    NEW; SEE(t, 0x12, sp, s0); SEE(t, 0x12, se, q4); CHECK(!hp_guard_ok(&g, t), "selector alone");
    NEW; SEE(t, 0x12, sp, s0); SEE(t, 0x18, ge, p0); SEE(t + 5000, 0x12, se, q4); CHECK(!hp_guard_ok(&g, t + 5000), "selector answer comes too late");
    NEW; SEE(t, 0x29, sp, s0); SEE(t, 0x12, ge, p6); CHECK(!hp_guard_ok(&g, t), "answers of other units do not count");
    NEW; hp_guard_see(&g, t, 0x12, sp, 2, s0, 2, &m); SEE(t, 0x18, ge, p6); CHECK(!hp_guard_ok(&g, t), "cut answer");
    printf("the link program's standstill check for lamp commands (package 35)\n");
    NEW; CHECK(!hp_lamp_ok(&g, t), "lamp: nothing seen");
    SEE(t, 0x12, sp, s0); CHECK(!hp_lamp_ok(&g, t), "lamp: speed only"); SEE(t, 0x18, ge, p6); CHECK(hp_lamp_ok(&g, t), "lamp: speed 0 and Park");
    CHECK(hp_lamp_ok(&g, t + 8999) && !hp_lamp_ok(&g, t + 9001), "lamp: good for nine seconds");
    hp_guard_clear(&g); CHECK(hp_lamp_ok(&g, t) && !hp_guard_ok(&g, t), "lamp: a clear uses up the clear check only");
    NEW; SEE(t, 0x18, ge, p6); CHECK(!hp_lamp_ok(&g, t), "lamp: Park only");
    NEW; SEE(t, 0x12, sp, s0); SEE(t, 0x18, ge, p0); CHECK(!hp_lamp_ok(&g, t), "lamp: 00 00 alone is not Park"); SEE(t, 0x12, se, q4); CHECK(hp_lamp_ok(&g, t), "lamp: 00 00 with the selector's word");
    NEW; SEE(t, 0x12, sp, s0); SEE(t, 0x18, ge, p6); SEE(t + 1000, 0x12, sp, neg); SEE(t + 1000, 0x18, ge, neg); CHECK(hp_lamp_ok(&g, t + 1000) && !hp_guard_ok(&g, t + 1000), "lamp: a missing answer keeps the last good one");
    CHECK(!hp_lamp_ok(&g, t + 9001), "lamp: ...which still grows old");
    NEW; SEE(t, 0x12, sp, s0); SEE(t, 0x18, ge, p6); SEE(t + 100, 0x12, sp, s4); CHECK(m && !hp_lamp_ok(&g, t + 100), "lamp: moving");
    NEW; SEE(t, 0x12, sp, s0); SEE(t, 0x18, ge, p6); SEE(t + 100, 0x18, ge, d3); CHECK(m && !hp_lamp_ok(&g, t + 100), "lamp: in D");
    NEW; SEE(t, 0x12, sp, s0); SEE(t, 0x18, ge, p6); SEE(t + 100, 0x12, se, q5); CHECK(!hp_lamp_ok(&g, t + 100), "lamp: selector says D");
    NEW; SEE(t, 0x12, sp, s0); SEE(t, 0x18, ge, p0); SEE(t + 5000, 0x12, se, q4); CHECK(!hp_lamp_ok(&g, t + 5000), "lamp: selector answer comes too late");
    NEW; SEE(t, 0x12, sp, s0); SEE(t, 0x12, se, q4); CHECK(!hp_lamp_ok(&g, t), "lamp: selector alone, never checked with the gearbox");
    NEW; SEE(t, 0x12, sp, s0); SEE(t, 0x18, ge, p0); SEE(t, 0x12, se, q4); SEE(t + 8000, 0x12, sp, s0); SEE(t + 8500, 0x12, se, q4);
    CHECK(hp_lamp_ok(&g, t + 12000) && !hp_guard_ok(&g, t + 8500), "lamp: after the gearbox said 00 00 once, the selector alone renews Park (as the worker asks)");
    SEE(t + 12000, 0x12, se, q5); CHECK(!hp_lamp_ok(&g, t + 12000), "lamp: ...until the selector says D");
    SEE(t + 12100, 0x12, se, q4); CHECK(hp_lamp_ok(&g, t + 12100), "lamp: ...and back in Park");
    hp_guard_moved(&g); SEE(t + 12200, 0x12, sp, s0); SEE(t + 12200, 0x12, se, q4); CHECK(!hp_lamp_ok(&g, t + 12200), "lamp: after the car moved the gearbox must be asked again");
    NEW; SEE(t, 0x12, sp, s0); SEE(t, 0x18, ge, p0); SEE(t, 0x12, se, q4); SEE(t + 100, 0x18, ge, p6); SEE(t + 200, 0x12, sp, s0); CHECK(hp_lamp_ok(&g, t + 200), "lamp: gearbox answers Park itself");
    SEE(t + 9500, 0x12, sp, s0); SEE(t + 9500, 0x12, se, q4); CHECK(!hp_lamp_ok(&g, t + 9500), "lamp: ...then the selector alone no longer counts");
    NEW; SEE(t, 0x29, sp, s0); SEE(t, 0x12, ge, p6); CHECK(!hp_lamp_ok(&g, t), "lamp: answers of other units do not count");
    NEW; SEE(t, 0x12, sp, s0); SEE(t, 0x18, ge, p6); hp_guard_moved(&g); CHECK(!hp_lamp_ok(&g, t), "lamp: a car that moves ends it for this connection");
    { static const unsigned char aim[8] = {0x31, 1, 0xA5, 0x4F, 0x07, 0x9E, 20, 10}, pwm[7] = {0x31, 1, 0xA5, 0x4B, 10, 71, 15}, dis[6] = {0x2E, 0xD6, 0xDC, 0, 3, 10},
          st1[4] = {0x31, 2, 0xA5, 0x4F}, st2[4] = {0x31, 2, 0xA5, 0x4B}, st3[6] = {0x2E, 0xD6, 0xDC, 0, 3, 0}, rd1[4] = {0x31, 3, 0xA5, 0x4F}, rd2[3] = {0x22, 0xD7, 0xA7};
      CHECK(light_is_act(aim, 8) && light_is_act(pwm, 7) && light_is_act(dis, 6), "lamp: aim, brightness and distribution need the check");
      CHECK(!light_is_act(st1, 4) && !light_is_act(st2, 4) && !light_is_act(st3, 6) && !light_is_act(rd1, 4) && !light_is_act(rd2, 3), "lamp: stop commands and reads never need it"); }
}

static void t_answers(void) {
    static const int N[] = {0x11, 0x12, 0x22, 0x31, 0x33, 0x7F, 0x72}; unsigned i, k; hc_sum s;
    printf("answers of a unit\n");
    for (k = 0; k < 2; ++k) {
        const unsigned lat = k ? 1200 : 60;
        car(lat); CHECK(go(3) == HC_END_DONE && res(0) == HC_ACCEPTED && res(2) == HC_ACCEPTED && S.clears == 3, "accepts"); safe("accepts"); CHECK(S.notes == 2 && S.note_end == HC_END_DONE, "log notes %d %d", S.notes, S.note_end);
        for (i = 0; i < sizeof N / sizeof N[0]; ++i) {
            car(lat); S.beh[HU_ADDR[1]] = B_REFUSE; S.arg[HU_ADDR[1]] = N[i];
            CHECK(go(3) == HC_END_DONE && res(0) == HC_ACCEPTED && res(1) == HC_REFUSED && R.nrc[1] == N[i] && res(2) == HC_ACCEPTED && S.asked[HU_ADDR[1]] == 1, "refuses with %02X: %d, asked %d", N[i], res(1), S.asked[HU_ADDR[1]]); safe("refuses");
        }
        car(lat); S.beh[HU_ADDR[1]] = B_PEND_OK; CHECK(go(3) == HC_END_DONE && res(1) == HC_ACCEPTED && S.clears == 3, "78, then 54"); safe("pending");
        car(lat); S.beh[HU_ADDR[1]] = B_PEND_SILENT; CHECK(go(3) == HC_END_DONE && res(1) == HC_NOANSWER && S.asked[HU_ADDR[1]] == 1 && res(2) == HC_ACCEPTED, "78, then nothing: never asked twice"); safe("pending, silent");
        car(lat); S.beh[HU_ADDR[0]] = S.beh[HU_ADDR[2]] = B_SILENT; CHECK(go(4) == HC_END_DONE && res(0) == HC_NOANSWER && res(2) == HC_NOANSWER && S.asked[HU_ADDR[0]] == 1 && S.asked[HU_ADDR[2]] == 1 && res(3) == HC_ACCEPTED, "silent units are asked once"); safe("silent");
        car(lat); S.beh[HU_ADDR[1]] = B_REFUSE; S.arg[HU_ADDR[1]] = 0x25; CHECK(go(3) == HC_END_DONE && res(1) == HC_NOANSWER && S.asked[HU_ADDR[1]] == 1, "25 of the link = no answer"); safe("25");
        /* busy */
        car(lat); S.beh[HU_ADDR[1]] = B_BUSY_N; S.arg[HU_ADDR[1]] = 1; CHECK(go(3) == HC_END_DONE && res(1) == HC_ACCEPTED && S.asked[HU_ADDR[1]] == 2, "busy once"); safe("busy once");
        car(lat); S.beh[HU_ADDR[1]] = B_BUSY_N; S.arg[HU_ADDR[1]] = 4; CHECK(go(3) == HC_END_DONE && res(1) == HC_ACCEPTED && S.asked[HU_ADDR[1]] == 5, "busy four times"); safe("busy four times");
        car(lat); S.beh[HU_ADDR[1]] = B_BUSY_N; S.arg[HU_ADDR[1]] = 99; CHECK(go(4) == HC_END_DONE && res(1) == HC_BUSY && S.asked[HU_ADDR[1]] == 5 && res(3) == HC_ACCEPTED, "one unit stays busy: five tries, the run goes on"); safe("busy");
        car(lat); for (i = 0; i < HU_N; ++i) { S.beh[HU_ADDR[i]] = B_BUSY_N; S.arg[HU_ADDR[i]] = 99; } CHECK(go(10) == HC_END_BUSY && S.clears == 15 && res(2) == HC_BUSY && res(3) == HC_NOTSENT, "three busy units in a row end the run: %d", S.clears); hc_count(&R, &s); CHECK(s.busy == 3 && s.notsent == 7 && !s.accepted, "sums"); safe("all busy");
        car(lat); for (i = 0; i < 4; ++i) if (i != 2) { S.beh[HU_ADDR[i]] = B_BUSY_N; S.arg[HU_ADDR[i]] = 99; } CHECK(go(5) == HC_END_DONE && res(2) == HC_ACCEPTED && res(4) == HC_ACCEPTED, "busy, busy, fine, busy, fine goes on"); safe("busy with a gap");
    }
}

static void t_park(void) {
    unsigned k; int i;
    printf("standing in Park\n");
    for (k = 0; k < 2; ++k) {
        const unsigned lat = k ? 1200 : 60; hc_sum s;
        car(lat); S.speed = 3; CHECK(go(5) == HC_END_MOVING && !S.clears && res(0) == HC_NOTSENT && R.speed == 3, "rolls at the start: %d", R.end);
        for (i = 1; i <= 3; ++i) { car(lat); S.gear = i; CHECK(go(5) == HC_END_NOTPARK && !S.clears, "selector %d at the start", i); }
        car(lat); S.gear = 6; CHECK(go(5) == HC_END_DONE && S.clears == 5, "Park in the other form"); safe("other form");
        car(lat); S.move_after = 4; CHECK(go(10) == HC_END_MOVING && S.clears == 4 && res(3) == HC_ACCEPTED && res(4) == HC_NOTSENT, "rolls between unit 4 and 5"); hc_count(&R, &s); CHECK(s.accepted == 4 && s.notsent == 6 && R.speed == 4, "sums"); safe("rolls");
        car(lat); S.park_after = 4; CHECK(go(10) == HC_END_NOTPARK && S.clears == 4 && R.gear == 'D', "leaves Park between unit 4 and 5"); safe("leaves Park");
        car(lat); S.beh[HU_ADDR[0]] = B_BUSY_N; S.arg[HU_ADDR[0]] = 99; S.move_at = S.t + 6 * lat + 1200; go(3); CHECK(R.end == HC_END_MOVING && S.clears >= 1 && S.clears < 5 && res(1) == HC_NOTSENT, "rolls between two busy tries: %d clears", S.clears); safe("rolls while busy");
        car(lat); S.no_speed = 1; CHECK(go(3) == HC_END_UNREADABLE && !S.clears, "speed not readable");
        car(lat); S.no_gear = 1; CHECK(go(3) == HC_END_UNREADABLE && !S.clears, "gear not readable");
        car(lat); S.no_sel = 1; CHECK(go(3) == HC_END_UNREADABLE && !S.clears, "00 00 without the engine unit's word");
        for (i = 1; i <= 3; ++i) { car(lat); S.gear = i; S.empty_gear = 1; CHECK(go(3) == HC_END_NOTPARK && !S.clears, "gearbox answers 00 00 but the engine unit says selector %d: %d", i, R.end); }
        car(lat); S.busy_guard = 1; CHECK(go(3) == HC_END_DONE && S.clears == 3, "guard busy once: asked again"); safe("guard busy");
    }
    car(1500); CHECK(go(3) == HC_END_UNREADABLE && !S.clears, "1.5 s per request: the check is too old before it is complete, nothing is sent");
}

static void t_ends(void) {
    int i;
    printf("stop, lost link, old link program, clean units\n");
    car(60); S.stop_after = 3; CHECK(go(10) == HC_END_STOP && S.clears == 3 && res(2) == HC_ACCEPTED && res(3) == HC_NOTSENT, "STOP: the unit in work finishes"); safe("stop");
    car(60); S.lost_after = 3; CHECK(go(10) == HC_END_LOST && S.clears == 3 && res(2) == HC_NOANSWER && res(3) == HC_NOTSENT, "link lost"); safe("lost");
    car(60); S.build = 0; CHECK(go(5) == HC_END_OLDLINK && !S.clears, "old link program: nothing is sent, and it does not look like 'conditions not correct'");
    car(60); S.build = -1; CHECK(go(5) == HC_END_DONE && S.clears == 5, "over the cable there is no link program"); safe("cable");
    car(60); S.beh[HU_ADDR[1]] = B_REFUSE; S.arg[HU_ADDR[1]] = HP_NRC_GUARD; CHECK(go(4) == HC_END_REFUSEDLINK && S.clears == 2 && res(1) == HC_NOTSENT, "refused by our own link program"); safe("own refusal");
    car(60); S.run = 0; CHECK(go(3) == HC_END_STOP && !S.clears, "app closed");
    car(60); S.stop = 1; CHECK(go(3) == HC_END_STOP && !S.clears, "stopped before it began");
    /* clean, silent and unknown units get nothing */
    car(60); for (i = 0; i < 10; ++i) { UN[i] = i; CNT[i] = i == 1 ? 0 : i == 2 ? -1 : i == 3 ? -2 : i == 4 ? -3 : 1; } UN[10] = -1; UN[11] = 200;
    CHECK(hc_prepare(&R, UN, 12, CNT) == 6 && hc_clear(&IO, &R) == HC_END_DONE && S.clears == 6 && !S.asked[HU_ADDR[1]] && !S.asked[HU_ADDR[2]] && !S.asked[HU_ADDR[3]] && !S.asked[HU_ADDR[4]], "only units that showed faults"); safe("clean units");
    car(60); CHECK(hc_prepare(&R, UN, 0, CNT) == 0 && hc_clear(&IO, &R) == HC_END_DONE && !S.clears, "empty run");
}

static void t_time(void) {
    static const int N[3] = {1, 10, 25}; static const unsigned L[2] = {60, 1200}; int i, k, j;
    printf("time of a run\n");
    for (k = 0; k < 2; ++k) for (i = 0; i < 3; ++i) for (j = 0; j < 2; ++j) {
        unsigned long t0; int e, q;
        car(L[k]); if (j) for (q = 0; q < HU_N; ++q) S.beh[HU_ADDR[q]] = B_SILENT;
        t0 = S.t; e = go(N[i]); CHECK(e == HC_END_DONE && S.clears == N[i], "%d units", N[i]); safe("time");
        for (q = 0; q < S.norder; ++q) CHECK(S.order[q] == HU_ADDR[q], "order");
        printf("  %2d units, %4u ms per request, %s: %lu.%lu s\n", N[i], L[k], j ? "every unit silent (5 s each)" : "every unit answers at once", (S.t - t0) / 1000, (S.t - t0) % 1000 / 100);
        CHECK(S.t - t0 <= (unsigned long)(N[i] + 1) * (4 * L[k] + (j ? 5000u : 0u)) + 100u, "takes too long");
    }
}

static void t_verdict(void) {
    printf("what the new scan decides\n");
    memset(&R, 0, sizeof R); R.n = 1; R.before[0] = 3;
#define V(rs, af, want) R.res[0] = rs; R.after[0] = af; CHECK(hc_verdict(&R, 0) == want, "answer %d, afterwards %d: %d", rs, af, hc_verdict(&R, 0))
    V(HC_ACCEPTED, 0, HV_CLEARED); V(HC_ACCEPTED, 2, HV_BACK); V(HC_ACCEPTED, -1, HV_SILENT); V(HC_ACCEPTED, -2, HV_SILENT); V(HC_REFUSED, 3, HV_REFUSED); V(HC_REFUSED, 0, HV_CLEARED);
    V(HC_REFUSED, -1, HV_REFUSED); V(HC_BUSY, 3, HV_REFUSED); V(HC_NOANSWER, 0, HV_CLEARED); V(HC_NOANSWER, 3, HV_BACK); V(HC_NOANSWER, -1, HV_SILENT); V(HC_NOTSENT, 3, HV_NOTSENT); V(HC_NOTSENT, 0, HV_NOTSENT);
}

int main(void) {
    t_policy(); t_guard(); t_answers(); t_park(); t_ends(); t_time(); t_verdict();
    printf("clear core: %d/%d checks passed%s\n", checks - fails, checks, fails ? "  -- CHECK(S) FAILED" : "");
    return fails != 0;
}
