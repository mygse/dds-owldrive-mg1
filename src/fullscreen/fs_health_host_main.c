/* PC renders of Health Owl FS from the REAL page logic (src/health_app.c) and the real drawing code. The simulated car carries the
 * example values of the approved designs; pages are reached through ha_key() / ha_zone(). Usage: fs_health_host <outdir> */
#include "health_app.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static unsigned px[1440 * 540]; static const char *DIR; static health_app A; static health_result R; static health_session S; static signed char P[HS_ECUS]; static uint32_t T = 5000000;

static void save(const char *name, int focus) {
    char p[512]; FILE *f; int i; fs_state st; fs_buf b = {px, 1440, 540};
    memset(&st, 0, sizeof st); ha_fill(&A, &st); if (focus >= 0) st.focus = (short)focus;
    fs_screen_draw(&b, &st);
    snprintf(p, sizeof p, "%s/%s.ppm", DIR, name); f = fopen(p, "wb"); if (!f) { perror(p); exit(1); }
    fprintf(f, "P6\n1440 540\n255\n"); for (i = 0; i < 1440 * 540; ++i) { fputc((px[i] >> 16) & 255, f); fputc((px[i] >> 8) & 255, f); fputc(px[i] & 255, f); } fclose(f);
}
static int U(const char *s) { int i; for (i = 0; i < HS_ECUS; ++i) if (!strcmp(HU_SHORT[i], s)) return i; fprintf(stderr, "unit %s\n", s); exit(1); }
static void code(int u, int k, unsigned c, int st, const char *t) { R.code[u][k][0] = (unsigned char)(c >> 16); R.code[u][k][1] = (unsigned char)(c >> 8); R.code[u][k][2] = (unsigned char)c; R.status[u][k] = (unsigned char)st; strcpy(R.text[u][k], t); }
static void car(void) {
    static const struct { const char *u; int n; } D[] = {{"DME", 3}, {"EGS", 0}, {"DSC", 5}, {"BDC", 2}, {"ACSM", 1}, {"EPS", 0}, {"LMV", 1}, {"KOMBI", 0}, {"ZGW", 4}, {"GWS", 0}, {"FLM L", 3}, {"FLM R", 6}, {"HKFM", 0}, {"IHKA", 0},
        {"SEAT D", 0}, {"HU", 0}, {"ZBE", 0}, {"ATM", 2}, {"FZD", 0}, {"VDP", 0}, {"SAS", 0}, {"ICAM", 0}, {"PDC", 7}};
    unsigned i; int d;
    memset(&R, 0, sizeof R); memset(&S, 0, sizeof S); memset(P, 0, sizeof P);
    for (i = 0; i < HS_ECUS; ++i) R.count[i] = -3;
    for (i = 0; i < sizeof D / sizeof D[0]; ++i) { R.count[U(D[i].u)] = D[i].n; P[U(D[i].u)] = 1; }
    d = U("DSC"); R.connected = 1;
    code(d, 0, 0x48077C, 0x09, "Sample text: tyre pressure sensor, front left, battery low"); code(d, 1, 0x480A91, 0x08, "Sample text: message from the engine unit missing");
    code(d, 2, 0xD35A2B, 0x08, "Sample text: supply voltage too low"); code(d, 3, 0x480D10, 0x89, "Sample text: sensor not initialised"); code(d, 4, 0x480D11, 0x08, "Sample text");
    ha_init(&A, &R, &S, P); ha_enter(&A, T); A.started = 1; ha_scan_done(&A, 1, 1, T); A.sel = d;
}
static void guard(int speed, int gear, int g) { S.link = HL_ANSWERS; S.speed = speed; S.gear = gear; S.guard = g; S.guard_ms = T; }
/* choose -> confirm (all / this unit) as the plugin does it */
static void to_confirm(int all) {
    ha_key(&A, 4, T); ha_key(&A, all ? 3 : 2, T); (void)ha_todo(&A);
    hc_prepare(&S.run, A.units, A.n, R.count); guard(0, 'P', HG_OK); ha_tick(&A, T, 0, 1); T += 1500; guard(0, 'P', HG_OK);
}
static void run(void) { if (ha_zone(&A, 43, T) != HW_NOW) { fprintf(stderr, "CLEAR NOW refused\n"); exit(1); } (void)ha_todo(&A); S.run.phase = HC_PH_CLEAR; ha_tick(&A, T, 0, 1); }
static int at(const char *u) { int i; for (i = 0; i < S.run.n; ++i) if (S.run.unit[i] == U(u)) return i; exit(1); }
static void after(const char *u, int n) { const int i = at(u); S.run.after[i] = (short)n; S.run.scanned[U(u)] = 1; R.count[U(u)] = n; }

int main(int argc, char **argv) {
    int i;
    if (argc != 2) return 2;
    DIR = argv[1];
    car(); save("01_scan", 4);
    ha_key(&A, 4, T); save("02_choose", 0);
    A.full_ok = 0; save("03_choose_full_scan", 0);
    car(); to_confirm(0); save("04_confirm_unit", 0);
    guard(0, 'N', HG_NOTPARK); save("06_confirm_not_park", 0);
    car(); to_confirm(1); save("05_confirm_all", 0);
    run(); for (i = 0; i < 4; ++i) S.run.res[i] = HC_ACCEPTED;
    S.run.at = 4; S.run.res[4] = HC_NOW; save("07_running", 0);
    for (i = 0; i < S.run.n; ++i) S.run.res[i] = HC_ACCEPTED;
    S.run.res[at("FLM R")] = HC_REFUSED; S.run.nrc[at("FLM R")] = 0x22; S.run.res[at("ATM")] = HC_NOANSWER;
    S.run.end = HC_END_DONE; S.run.phase = HC_PH_RESCAN; S.run.scan_n = 23; S.run.scan_at = 3; S.run.scan_unit = U("BDC"); S.run.scanned[U("EGS")] = 1; after("DME", 0); after("DSC", 2);
    ha_tick(&A, T, 0, 1); save("08_rescan", 0);
    for (i = 0; i < S.run.n; ++i) if (!S.run.scanned[S.run.unit[i]]) after(HU_SHORT[S.run.unit[i]], 0);
    after("FLM R", 6); after("ATM", -1); S.run.scan_unit = -1; S.run.scan_at = 23; S.run.rescanned = 1; S.run.phase = HC_PH_OVER;
    ha_tick(&A, T, 0, 0); save("09_result", 0);
    /* stopped pages */
    car(); to_confirm(1); run(); for (i = 0; i < 10; ++i) S.run.res[i] = i < 4 ? HC_ACCEPTED : HC_NOTSENT;
    S.run.speed = 4; S.run.gear = 'D'; S.run.end = HC_END_NOTPARK; S.run.phase = HC_PH_PAUSE; ha_tick(&A, T, 0, 1); save("10_moving", 0);
    car(); to_confirm(1); run(); for (i = 0; i < 10; ++i) S.run.res[i] = i < 3 ? HC_BUSY : HC_NOTSENT;
    S.run.end = HC_END_BUSY; S.run.phase = HC_PH_OVER; ha_tick(&A, T, 0, 0); save("11_busy", 0);
    /* states the designs do not show */
    car(); to_confirm(0); S.link = HL_CONNECTING; save("x01_confirm_asking", 0); S.link = HL_NOLINK; save("x02_confirm_no_link", 0); guard(12, 'D', HG_MOVING); save("x03_confirm_moving", 0);
    car(); A.sel = U("DME"); to_confirm(0); save("x04_confirm_engine", 0); run(); S.run.res[0] = HC_NOW; S.stop = 1; save("x05_running_stopping", 0);
    S.run.res[0] = HC_ACCEPTED; S.run.end = HC_END_DONE; after("DME", 0); S.run.scan_n = S.run.scan_at = 23; S.run.rescanned = 1; S.run.phase = HC_PH_OVER; ha_tick(&A, T, 0, 0); save("x06_result_all_clear", 0);
    car(); to_confirm(1); run(); for (i = 0; i < 10; ++i) { S.run.res[i] = i < 6 ? HC_REFUSED : HC_NOTSENT; S.run.nrc[i] = i & 1 ? 0x31 : 0x33; S.run.scanned[S.run.unit[i]] = 1; S.run.after[i] = S.run.before[i]; }
    S.run.end = HC_END_STOP; S.run.scan_n = S.run.scan_at = 23; S.run.rescanned = 1; S.run.phase = HC_PH_OVER; ha_tick(&A, T, 0, 0); save("x07_result_long_list", 0); ha_key(&A, 2, T); save("x08_result_long_list_2", 2);
    car(); to_confirm(1); run(); for (i = 0; i < 10; ++i) S.run.res[i] = HC_NOTSENT;
    S.run.end = HC_END_OLDLINK; S.run.phase = HC_PH_OVER; ha_tick(&A, T, 0, 0); save("x09_old_link_program", 0);
    car(); to_confirm(1); run(); for (i = 0; i < 10; ++i) S.run.res[i] = i < 5 ? HC_ACCEPTED : HC_NOTSENT;
    S.run.end = HC_END_LOST; S.run.phase = HC_PH_OVER; ha_tick(&A, T, 0, 0); save("x10_link_lost", 0);
    car(); A.scanning = 1; save("x11_scanning", 1); A.scanning = 0; R.info = 1; R.mil = 0; R.mon_ready = 9; R.mon_total = 11; strcpy(R.vin, "WBA00000000000000"); R.pad_rear = 1; ha_key(&A, 3, T); save("x12_info", 0);
    for (i = 0; i < HS_ECUS; ++i) if (R.count[i] > 0) R.count[i] = 0;
    ha_key(&A, 2, T); save("x13_scan_no_faults", 0);
    return 0;
}
