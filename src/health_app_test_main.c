/* health_app_test_main.c - host tests of Health Owl's pages, keys, touch and texts (package 34). A synthetic touch at panel (x, y)
 * goes to the invisible button whose rectangle contains it (health_zones.h = the table of HealthOwlFS.xml), as BMW's page does it;
 * what follows is the plugin's own code. The worker is played by the test through the shared health_session. */
#include "health_app.h"
#include "health_zones.h"
#include <stdio.h>
#include <string.h>

static int fails, checks;
#define CHECK(c, ...) do { ++checks; if (!(c)) { ++fails; printf("  FAIL %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static health_app A; static health_result R; static health_session S; static signed char P[HS_ECUS]; static uint32_t T; static fs_state ST; static int TODO, OPENED;
static int U(const char *s) { int i; for (i = 0; i < HS_ECUS; ++i) if (!strcmp(HU_SHORT[i], s)) return i; return -1; }
static void pic(void) { memset(&ST, 0, sizeof ST); ha_fill(&A, &ST); }
/* the plugin's part: take the wishes, start / stop the (played) workers */
static void work(void) {
    const int t = ha_todo(&A); TODO |= t;
    if (t & HA_DO_CLOSE) OPENED = 0;
    if ((t & HA_DO_OPEN) && !OPENED) { memset(&S, 0, sizeof S); S.alive = 1; S.speed = -1; S.guard = HG_UNREADABLE; hc_prepare(&S.run, A.units, A.n, R.count); OPENED = 1; }
    if (t & HA_DO_GO) { S.go = 1; S.run.phase = HC_PH_CLEAR; if (S.run.n) S.run.res[0] = HC_NOW; }
    if (t & HA_DO_STOP) S.stop = 1;
    if (t & HA_DO_STOPSCAN) S.stop_scan = 1;
    ha_tick(&A, T, A.scanning, OPENED); pic();
}
static void guard(int sp, int g, int v) { S.link = HL_ANSWERS; S.speed = sp; S.gear = g; S.guard = v; S.guard_ms = T; ha_tick(&A, T, A.scanning, OPENED); pic(); }
static void later(unsigned ms) { T += ms; S.guard_ms = S.link == HL_ANSWERS ? T : S.guard_ms; ha_tick(&A, T, A.scanning, OPENED); pic(); }
static void car(int full) {
    static const struct { const char *u; int n; } D[] = {{"DME", 3}, {"EGS", 0}, {"DSC", 5}, {"BDC", 2}, {"ACSM", 1}, {"EPS", 0}, {"LMV", 1}, {"KOMBI", 0}, {"ZGW", 4}, {"GWS", 0}, {"FLM L", 3}, {"FLM R", 6}, {"HKFM", 0},
        {"IHKA", 0}, {"SEAT D", 0}, {"HU", -1}, {"ZBE", 0}, {"ATM", 2}, {"FZD", 0}, {"VDP", 0}, {"SAS", 0}, {"ICAM", 0}, {"PDC", 7}};
    unsigned i;
    memset(&R, 0, sizeof R); memset(&S, 0, sizeof S); memset(P, 0, sizeof P); T = 5000000; OPENED = 0; TODO = 0;
    for (i = 0; i < HS_ECUS; ++i) R.count[i] = -3;
    for (i = 0; i < sizeof D / sizeof D[0]; ++i) { R.count[U(D[i].u)] = D[i].n; P[U(D[i].u)] = 1; }
    R.connected = 1; ha_init(&A, &R, &S, P); ha_enter(&A, T); A.started = 1; ha_scan_done(&A, full, 1, T); pic();
}
static int HITS;
static int touch(int x, int y) {
    int i, r = -1; HITS = 0;
    for (i = 0; i < 5; ++i) if (x >= HZ_KEY[i].x && x < HZ_KEY[i].x + HZ_KEY[i].w && y >= HZ_KEY[i].y && y < HZ_KEY[i].y + HZ_KEY[i].h) { ++HITS; if (A.focus != i) ha_focus(&A, i); r = ha_key(&A, i, T); }     /* BMW reports the focus first, then the press (emulator) */
    for (i = 0; i < HZ_N; ++i) if (x >= HZ_ZONE[i].x && x < HZ_ZONE[i].x + HZ_ZONE[i].w && y >= HZ_ZONE[i].y && y < HZ_ZONE[i].y + HZ_ZONE[i].h) { ++HITS; r = ha_zone(&A, i, T); }
    work(); return r;
}
/* every point of a drawn control gives the wanted action, each time on a fresh copy; allow = share of points (in %) without a button */
static void area(const char *name, int x0, int y0, int x1, int y1, int want, int allow) {
    const health_app keep = A; const health_session ks = S; const int ko = OPENED; int x, y, bad = 0, n = 0, dead = 0;
    for (y = y0; y <= y1; y += 4) for (x = x0; x <= x1; x += 5) {
        int r; A = keep; S = ks; OPENED = ko; r = touch(x, y); ++n;
        if (HITS > 1) { ++bad; continue; }
        if (r == -1) { ++dead; continue; }
        if (r != want) { if (!bad) printf("  touch %s at %d,%d gives %d\n", name, x, y, r); ++bad; }
    }
    A = keep; S = ks; OPENED = ko; TODO = 0; pic();
    CHECK(!bad && (want == HW_NOTHING || dead * 100 <= allow * n), "touch %s: %d of %d points wrong, %d without a button", name, bad, n, dead);
}
#define KEYAREA(i) 316 + 161 * (i), 484, 316 + 161 * (i) + 148, 532
static void confirm_ready(int all) { touch(all ? 700 : 300, 200); CHECK(A.page == FSH_P_CONFIRM && OPENED, "confirm page"); guard(0, 'P', HG_OK); later(1500); }

static void t_layout(void) {
    int i;
    printf("touch areas\n");
    for (i = 0; i < HZ_N; ++i) CHECK(HZ_ZONE[i].h >= 49 && HZ_ZONE[i].x + HZ_ZONE[i].w <= 1420, "area %d", i);
}

static void t_scan_page(void) {
    int i;
    printf("scan page\n");
    car(1);
    CHECK(ST.n[0] == 23 && ST.n[1] == 10 && ST.n[2] == 12 && ST.n[3] == 1 && ST.n[69] == 23 && ST.n[125] == 1, "header %d %d %d %d", ST.n[0], ST.n[1], ST.n[2], ST.n[3]);
    area("PRIMARY SCAN", KEYAREA(0), HW_SCAN, 0); area("FULL SCAN", KEYAREA(1), HW_FULL, 0); area("NEXT", KEYAREA(2), HW_NEXT, 0); area("VEHICLE INFO", KEYAREA(3), HW_INFO, 0); area("CLEAR FAULTS", KEYAREA(4), HW_CLEAR, 0);
    for (i = 0; i < 23; ++i) {                                        /* a tile with faults selects its unit, the others do nothing */
        const int u = ST.n[70 + i] & 0xFF, x = 28 + i % 7 * 126, y = 100 + i / 7 * 63; const health_app keep = A; char nm[40];
        sprintf(nm, "tile %s", HU_SHORT[u]); area(nm, x, y, x + 117, y + 56, R.count[u] > 0 ? HW_TILE : HW_NOTHING, 17);
        if (R.count[u] > 0) { touch(x + 60, y + 30); CHECK(A.sel == u && ST.n[4] == i && ST.n[6] == R.count[u], "tile selects %s", HU_SHORT[u]); }
        A = keep; pic();
    }
    area("empty tile places", 280, 290, 890, 470, HW_NOTHING, 0); area("fault list", 940, 100, 1400, 470, HW_NOTHING, 0);
    /* controller: NEXT pages through the faults of a unit, then to the next unit */
    A.sel = U("PDC"); A.off = 0; ha_key(&A, 2, T); CHECK(A.sel == U("PDC") && A.off == 4, "NEXT: more faults"); ha_key(&A, 2, T); CHECK(A.sel == U("DME") && !A.off, "NEXT: next unit, around the end");
    ha_key(&A, 3, T); CHECK(A.page == FSH_P_INFO, "info"); pic(); CHECK(ha_key(&A, 4, T) == HW_NOTHING && ha_key(&A, 3, T) == HW_NOTHING, "info: empty keys"); ha_key(&A, 2, T); CHECK(A.page == FSH_P_SCAN, "back");
    /* no CLEAR FAULTS while scanning, before a scan, or without faults */
    A.scanning = 1; pic(); area("CLEAR FAULTS while scanning", KEYAREA(4), HW_NOTHING, 0); CHECK(ha_key(&A, 0, T) == HW_NOTHING && !ST.n[125], "second scan while scanning"); A.scanning = 0;
    A.started = 0; pic(); area("CLEAR FAULTS before a scan", KEYAREA(4), HW_NOTHING, 0); A.started = 1;
    for (i = 0; i < HS_ECUS; ++i) if (R.count[i] > 0) R.count[i] = 0;
    pic(); area("CLEAR FAULTS without faults", KEYAREA(4), HW_NOTHING, 0);
}

static void t_choose(void) {
    printf("choose page\n");
    car(1); A.sel = U("DSC"); touch(1034, 512);
    CHECK(ST.page == FSH_P_CHOOSE && ST.n[FSH_UNITS] == 10 && ST.n[FSH_TOTAL] == 34 && ST.n[FSH_CODES] == 5 && ST.n[FSH_FULL], "numbers");
    area("box THIS UNIT", 155, 104, 486, 350, HW_THIS, 0); area("box ALL UNITS", 535, 104, 934, 350, HW_ALL, 7); area("box ALL UNITS, left edge is never THIS UNIT", 508, 104, 530, 350, HW_NOTHING, 100);
    area("below the boxes", 160, 360, 890, 470, HW_NOTHING, 0); area("BACK", KEYAREA(0), HW_BACK, 0); area("NEXT UNIT", KEYAREA(1), HW_UNIT, 0); area("THIS UNIT", KEYAREA(2), HW_THIS, 0); area("ALL UNITS", KEYAREA(3), HW_ALL, 0); area("empty key", KEYAREA(4), HW_NOTHING, 0);
    touch(551, 512); CHECK(A.sel == U("LMV") || A.sel == U("BDC"), "NEXT UNIT moves on"); CHECK(!TODO, "nothing was started so far: %d", TODO);
    /* only the primary units were scanned */
    car(0); touch(1034, 512); CHECK(!ST.n[FSH_FULL] && !strcmp(ST.s[3], "FULL SCAN"), "needs a full scan"); area("box ALL UNITS without a full scan", 535, 104, 968, 350, HW_NOTHING, 100); area("FULL SCAN", KEYAREA(3), HW_FULL, 0);
    touch(873, 512); CHECK((TODO & HA_DO_FULL) && A.page == FSH_P_SCAN, "FULL SCAN starts the scan");
    /* an old full scan does not count */
    car(1); T += HA_FRESH_MS + 1000; touch(1034, 512); CHECK(!ST.n[FSH_FULL], "a full scan older than half an hour"); CHECK(touch(700, 200) == HW_NOTHING, "...clears nothing");
}

static void t_confirm(void) {
    printf("confirm page\n");
    car(1); A.sel = U("DSC"); touch(1034, 512); touch(300, 200);
    CHECK(ST.page == FSH_P_CONFIRM && !strcmp(ST.s[5], "CLEAR 5 CODES IN DSC?") && !ST.n[FSH_ENGINE] && !ST.n[FSH_READY] && !ST.s[4][0] && ST.focus == 0 && A.n == 1, "%s", ST.s[5]);
    area("CLEAR NOW before the car answered", 902, 374, 1378, 458, HW_NOTHING, 0);
    guard(0, 'P', HG_OK); CHECK(ST.n[FSH_READY], "ready"); area("CLEAR NOW in the first second", 902, 374, 1378, 458, HW_NOTHING, 0); area("key CLEAR NOW in the first second", KEYAREA(4), HW_NOTHING, 0);
    later(1100); area("CLEAR NOW", 902, 374, 1378, 458, HW_NOW, 0); area("key CLEAR NOW by touch", KEYAREA(4), HW_NOW, 0); area("BACK", KEYAREA(0), HW_BACK, 0); area("rest of the page", 160, 60, 890, 460, HW_NOTHING, 0); area("empty keys", 477, 484, 950, 532, HW_NOTHING, 0);
    { const health_app k = A; A.focus_events = 0; CHECK(ha_key(&A, 4, T) == HW_NOTHING && !A.go, "a press left over from the page before does nothing"); ha_focus(&A, 0); ha_focus(&A, 4); CHECK(ha_key(&A, 4, T) == HW_NOW, "controller: turn to the key, then press"); A = k; }
    guard(0, 'N', HG_NOTPARK); CHECK(!ST.n[FSH_READY], "N"); area("CLEAR NOW in N", 902, 374, 1378, 458, HW_NOTHING, 0); area("key in N", KEYAREA(4), HW_NOTHING, 0);
    guard(0, 'D', HG_NOTPARK); area("CLEAR NOW in D", 902, 374, 1378, 458, HW_NOTHING, 0); guard(6, 'P', HG_MOVING); area("CLEAR NOW while rolling", 902, 374, 1378, 458, HW_NOTHING, 0); guard(-1, 0, HG_UNREADABLE); area("CLEAR NOW without values", 902, 374, 1378, 458, HW_NOTHING, 0);
    guard(0, 'P', HG_OK); T += 7000; ha_tick(&A, T, 0, 1); pic(); CHECK(!ST.n[FSH_READY] && ST.n[FSH_LINK] == 2, "the check is older than six seconds"); area("CLEAR NOW with an old check", 902, 374, 1378, 458, HW_NOTHING, 0);
    guard(0, 'P', HG_OK); later(100); TODO = 0; CHECK(touch(1300, 420) == HW_NOW && (TODO & HA_DO_GO) && A.page == FSH_P_RUN, "the run starts"); TODO = 0; CHECK(touch(1300, 420) == HW_NOTHING && !TODO, "one press, one run");
    /* BACK closes the worker, and the engine line */
    car(1); A.sel = U("DME"); touch(1034, 512); touch(300, 200); CHECK(ST.n[FSH_ENGINE], "engine line for the engine alone"); TODO = 0; touch(390, 512); CHECK((TODO & HA_DO_CLOSE) && !OPENED && A.page == FSH_P_CHOOSE, "BACK");
    touch(700, 200); CHECK(!strcmp(ST.s[5], "CLEAR 34 CODES IN 10 UNITS?") && ST.n[FSH_ENGINE] && ST.n[FSH_ALL] && A.n == 10, "%s", ST.s[5]);
    /* no button that acts lies where the page before had one: double taps */
    { int x, y, hit = 0; for (y = 50; y < 540; y += 6) for (x = 160; x < 1380; x += 7) { car(1); touch(1034, 512); if (touch(x, y) != HW_NOTHING && A.page == FSH_P_CONFIRM) { guard(0, 'P', HG_OK); later(2000); if (touch(x, y) == HW_NOW) ++hit; } } CHECK(!hit, "%d places where a double tap clears", hit); }
}

static void end_run(int end, int over) { S.run.end = end; S.run.phase = over ? HC_PH_OVER : HC_PH_PAUSE; if (over) { S.done = 1; OPENED = 0; } ha_tick(&A, T, 0, OPENED); pic(); }
static void rescan_all(int back) { int i; S.run.scan_n = S.run.scan_at = 23; S.run.rescanned = 1; for (i = 0; i < S.run.n; ++i) { const int n = i < back ? 1 : 0; S.run.after[i] = (short)n; S.run.scanned[S.run.unit[i]] = 1; R.count[S.run.unit[i]] = n; } }

static void t_run(void) {
    int i, e; static const int END[] = {HC_END_MOVING, HC_END_NOTPARK, HC_END_UNREADABLE, HC_END_BUSY, HC_END_LOST, HC_END_OLDLINK, HC_END_REFUSEDLINK};
    printf("run, new scan, result\n");
    car(1); touch(1034, 512); confirm_ready(1); touch(1100, 420); CHECK(ST.page == FSH_P_RUN && ST.n[FSH_TOGO] == 10 && ST.n[FSH_AT] == 1 && ST.n[FSH_OF] == 10, "run page");
    area("STOP", 938, 270, 1408, 340, HW_STOP, 0); area("key STOP", KEYAREA(0), HW_STOP, 0); area("other keys", 480, 484, 1115, 532, HW_NOTHING, 0); area("tiles during a run", 160, 104, 890, 470, HW_NOTHING, 0);
    TODO = 0; touch(1100, 300); CHECK((TODO & HA_DO_STOP) && S.stop && ST.n[FSH_STOPPING], "STOP");
    for (i = 0; i < 10; ++i) S.run.res[i] = HC_ACCEPTED;
    S.run.end = HC_END_DONE; S.run.phase = HC_PH_RESCAN; S.run.scan_n = 23; S.run.scan_at = 4; ha_tick(&A, T, 0, 1); pic(); CHECK(ST.page == FSH_P_RESCAN && ST.n[FSH_AT] == 5, "new scan page");
    area("STOP during the new scan", 938, 270, 1408, 340, HW_STOP, 0); TODO = 0; touch(390, 512); CHECK(TODO & HA_DO_STOPSCAN, "ends the new scan");
    rescan_all(4); end_run(HC_END_DONE, 1); CHECK(ST.page == FSH_P_RESULT && ST.n[FSH_ACC] == 6 && ST.n[FSH_TOGO] == 4 && ST.n[FSH_LTOTAL] == 4 && ST.n[FSH_LN] == 3 && ST.n[FSH_NOW] == 4 && ST.n[FSH_BEFORE] == 34, "result: %d %d", ST.n[FSH_ACC], ST.n[FSH_TOGO]);
    area("BACK", KEYAREA(0), HW_BACK, 0); area("NEXT", KEYAREA(2), HW_NEXT, 0); area("CLEAR FAULTS again", KEYAREA(4), HW_CLEAR, 0); area("empty keys", 480, 484, 620, 532, HW_NOTHING, 0); area("rest", 160, 60, 1370, 470, HW_NOTHING, 100);
    touch(712, 512); CHECK(ST.n[FSH_LFIRST] == 3 && ST.n[FSH_LN] == 1, "NEXT page"); touch(712, 512); CHECK(ST.n[FSH_LFIRST] == 0, "and around");
    touch(1034, 512); CHECK(ST.page == FSH_P_CHOOSE && ST.n[FSH_UNITS] == 4 && ST.n[FSH_FULL], "the new scan is the base of the next run");
    /* every reason to stop has words, a BACK key, and no cut sentence */
    for (e = 0; e < (int)(sizeof END / sizeof END[0]); ++e) {
        int k; car(1); touch(1034, 512); confirm_ready(1); touch(1100, 420);
        for (i = 0; i < 10; ++i) S.run.res[i] = END[e] == HC_END_BUSY ? (i < 3 ? HC_BUSY : HC_NOTSENT) : END[e] == HC_END_OLDLINK || i > 3 ? HC_NOTSENT : HC_ACCEPTED;
        end_run(END[e], 0); CHECK(ST.page == FSH_P_STOPPED && ST.s[5][0] && ST.s[6][0] && ST.s[7][0] && ST.s[8][0] && ST.s[10][0], "stopped %d", END[e]);
        for (k = 5; k <= 10; ++k) CHECK(strlen(ST.s[k]) < FS_SLEN - 1, "sentence cut: %s", ST.s[k]);
        area("STOPPED / BACK", KEYAREA(0), HW_BACK, 0); area("STOPPED / rest", 160, 60, 1370, 470, HW_NOTHING, 100);
        end_run(END[e], 1); CHECK(ST.page == FSH_P_STOPPED, "stays until BACK"); touch(390, 512); CHECK(ST.page == FSH_P_SCAN, "BACK");
    }
    /* BACK while the new scan still runs: the scan page, no second job until it has ended */
    car(1); touch(1034, 512); confirm_ready(1); touch(1100, 420); for (i = 0; i < 10; ++i) S.run.res[i] = i < 4 ? HC_ACCEPTED : HC_NOTSENT; end_run(HC_END_MOVING, 0); touch(390, 512);
    CHECK(ST.page == FSH_P_SCAN && !ST.n[125] && touch(390, 512) == HW_NOTHING && touch(1034, 512) == HW_NOTHING, "busy with the new scan"); rescan_all(0); end_run(HC_END_MOVING, 1); CHECK(touch(390, 512) == HW_SCAN, "free again");
    /* leaving the page */
    car(1); touch(1034, 512); confirm_ready(0); TODO = 0; ha_leave(&A); work(); CHECK((TODO & HA_DO_CLOSE) && A.page == FSH_P_SCAN, "left on the confirm page: nothing runs");
    car(1); touch(1034, 512); confirm_ready(1); touch(1100, 420); TODO = 0; ha_leave(&A); work(); CHECK(TODO & HA_DO_STOP, "left during a run: stops after the unit in work"); ha_enter(&A, T); pic(); CHECK(ST.page == FSH_P_RUN, "comes back to it");
    for (i = 0; i < 10; ++i) S.run.res[i] = i < 2 ? HC_ACCEPTED : HC_NOTSENT; rescan_all(0); end_run(HC_END_STOP, 1); CHECK(ST.page == FSH_P_RESULT && ST.n[FSH_NSENT] == 8 && ST.n[FSH_ACC] == 2, "stopped by the user: %d not sent", ST.n[FSH_NSENT]);
    /* a half new scan is not a base for all units */
    car(1); touch(1034, 512); confirm_ready(1); touch(1100, 420); for (i = 0; i < 10; ++i) S.run.res[i] = HC_ACCEPTED; S.run.scan_n = 23; S.run.scan_at = 5; end_run(HC_END_DONE, 1); CHECK(!A.full_ok && ST.n[FSH_SIL] == 10, "half scan");
}

static int wide(const char *s) { int n = 0, m = 0; for (; *s; ++s) if (*s == '\n') n = 0; else if (++n > m) m = n; return m; }
static int lines(const char *s) { int n = 1; for (; *s; ++s) n += *s == '\n'; return n; }
static void text(const char *want, int choose) {
    char b[HM_TEXT]; if (choose) hm_choose(&A, b); else hm_confirm(&A, b);
    CHECK(!strcmp(b, want), "text:\n%s\n--- wanted:\n%s", b, want); CHECK(wide(b) <= 56 && lines(b) <= (choose ? 2 : 5), "size %d x %d", wide(b), lines(b));
}
static void t_menu(void) {
    int i; char b[HM_TEXT];
    printf("menu page\n");
    car(1); A.sel = U("DSC"); hm_open(&A, HM_P_CHOOSE, T); text("Unit 2 of 10 with faults: Stability (DSC), 5 codes\nAll 10 units together: 34 codes", 1);
    hm_step(&A, 1); text("Unit 3 of 10 with faults: Body (BDC), 2 codes\nAll 10 units together: 34 codes", 1); hm_step(&A, -1); hm_step(&A, -1); text("Unit 1 of 10 with faults: Engine (DME), 3 codes\nAll 10 units together: 34 codes", 1); hm_step(&A, 1);
    hm_open(&A, HM_P_ONE, T); work(); CHECK(OPENED, "worker"); text("Clear 5 codes in Stability (DSC)?\nFaults still present come back.\nStored details are lost.\n\nAsking the car for speed and gear...", 0);
    guard(0, 'P', HG_OK); text("Clear 5 codes in Stability (DSC)?\nFaults still present come back.\nStored details are lost.\n\nCar: stands still, in Park. Ready.", 0); CHECK(!hm_now(&A, T), "first second");
    guard(0, 'N', HG_NOTPARK); text("Not possible now.\nThe car must stand still, in Park.\n\nSpeed 0 km/h, gear N", 0); later(1500); CHECK(!hm_now(&A, T), "Clear now in N"); TODO = 0; hm_again(&A); work(); CHECK(TODO & HA_DO_AGAIN, "Check again");
    guard(0, 'P', HG_OK); CHECK(hm_now(&A, T) && !hm_now(&A, T), "one press, one run"); work();
    hm_open(&A, 100, T); work(); OPENED = 0; ha_tick(&A, T, 0, 0);
    hm_open(&A, HM_P_ALL, T); work(); guard(0, 'P', HG_OK); text("Clear 34 codes in 10 units?\nFaults still present come back. Stored details are lost.\nEmission self-tests start over: not before a test.\nCan take up to two minutes. Stay in Park.\nCar: stands still, in Park. Ready.", 0);
    later(1500); hm_now(&A, T); work(); for (i = 0; i < 4; ++i) S.run.res[i] = HC_ACCEPTED;
    S.run.at = 4; S.run.res[4] = HC_NOW; text("Clearing 5 of 10: Transfer case (LMV)\nAccepted 4, refused 0, no answer 0\n\nStay in Park. BACK stops after this unit.", 0);
    for (i = 0; i < 10; ++i) S.run.res[i] = HC_ACCEPTED; rescan_all(0);
    for (i = 0; i < 10; ++i) { const int u = S.run.unit[i]; if (u == U("DSC")) S.run.after[i] = 2; if (u == U("FLM R")) { S.run.after[i] = 6; S.run.res[i] = HC_REFUSED; S.run.nrc[i] = 0x22; } if (u == U("ATM")) { S.run.after[i] = -1; S.run.res[i] = HC_NOANSWER; } }
    end_run(HC_END_DONE, 1); text("Done. 7 of 10 units cleared.\nStability (DSC): 2 codes are back\nHeadlight R: refused (22), 6 codes remain\nTelematics (ATM): no answer\nBACK shows the new scan.", 0);
    for (i = 0; i < 10; ++i) S.run.after[i] = 1; hm_confirm(&A, b); CHECK(lines(b) == 5 && strstr(b, "and 8 more units") && wide(b) <= 56, "long list: %s", b);
    end_run(HC_END_NOTPARK, 1); hm_confirm(&A, b); CHECK(strstr(b, "The car left Park.") == b && lines(b) <= 5 && wide(b) <= 56, "%s", b);
    for (i = HC_END_MOVING; i <= HC_END_NOLINK; ++i) { S.run.end = i; hm_confirm(&A, b); CHECK(lines(b) <= 5 && wide(b) <= 56, "end %d: %s", i, b); }
    /* what the pages say when there is nothing to do */
    car(0); hm_open(&A, HM_P_CHOOSE, T); hm_choose(&A, b); CHECK(strstr(b, "Full scan") && wide(b) <= 56, "%s", b); hm_open(&A, HM_P_ALL, T); work(); CHECK(!OPENED && !hm_now(&A, T + 5000), "all units without a full scan"); hm_confirm(&A, b); CHECK(strstr(b, "Full scan first"), "%s", b);
    memset(&R, 0, sizeof R); hm_open(&A, HM_P_CHOOSE, T); hm_choose(&A, b); CHECK(strstr(b, "nothing to clear"), "%s", b); hm_open(&A, HM_P_ONE, T); work(); CHECK(!OPENED, "nothing to clear: no worker");
    /* the widest names of the list still fit */
    for (i = 0; i < HS_ECUS; ++i) { car(1); R.count[i] = 16; A.sel = i; hm_open(&A, HM_P_CHOOSE, T); hm_choose(&A, b); CHECK(wide(b) <= 56, "%s", b); hm_open(&A, HM_P_ONE, T); hm_confirm(&A, b); CHECK(wide(b) <= 56, "%s", b); }
}

int main(void) {
    t_layout(); t_scan_page(); t_choose(); t_confirm(); t_run(); t_menu();
    printf("Health Owl pages and touch: %d/%d checks passed%s\n", checks - fails, checks, fails ? "  -- CHECK(S) FAILED" : "");
    return fails != 0;
}
