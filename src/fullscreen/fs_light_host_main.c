/* PC renders of Light Owl from the REAL page logic (src/light_app.c) and the real drawing code: snapshots carry the example
 * values of the approved designs, keys are pressed through la_key(). Usage: fs_light_host <outdir>   -> <outdir>/NN_name.ppm */
#include "light_app.h"
#include "light_policy.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static unsigned px[1440 * 540]; static const char *DIR; static light_app A; static lw_snap S; static uint32_t T = 500000;
static void save(const char *name, int focus) {
    char p[512]; FILE *f; int i; fs_state st; fs_buf b = {px, 1440, 540};
    memset(&st, 0, sizeof st); st.magic = FS_MAGIC; st.app = FS_APP_LIGHT; st.focus = (short)focus; la_fill(&A, &st);
    fs_screen_draw(&b, &st);
    snprintf(p, sizeof p, "%s/%s.ppm", DIR, name); f = fopen(p, "wb"); if (!f) { perror(p); exit(1); }
    fprintf(f, "P6\n1440 540\n255\n"); for (i = 0; i < 1440 * 540; ++i) { fputc((px[i] >> 16) & 255, f); fputc((px[i] >> 8) & 255, f); fputc(px[i] & 255, f); } fclose(f);
}
static void lamp(int i, int pos, int dist, int high, int p6, int p10, int ma6, int ma10, int c6, int c10, int t6, int t10, int volt, int age) {
    lw_lamp *l = &S.lamp[i];
    l->pos = (int16_t)pos; l->dist = (uint8_t)dist; l->low = 2; l->high = (uint8_t)(high ? 2 : 1); l->pwm[0] = (uint8_t)p6; l->pwm[1] = (uint8_t)p10; l->ma[0] = (int16_t)ma6; l->ma[1] = (int16_t)ma10;
    l->cls[0] = (uint8_t)c6; l->cls[1] = (uint8_t)c10; l->temp[0] = (int16_t)t6; l->temp[1] = (int16_t)t10; l->lev[0] = l->lev[1] = 1; l->volt = (uint8_t)volt; l->ref = 1; l->state = LWS_FREE; l->t_end = 0; l->nrc = 0;
    l->t_ans = l->t_pos = l->t_stat = l->t_temp = l->t_volt = l->t_class = l->t_ref = T - 500; l->t_out = T - 1000u * (unsigned)age;
}
static void car(int a0, int a1, int d, int age) {
    S.magic = LW_MAGIC_S; S.link = 1; S.h_front = -12; S.h_rear = -19; S.h_src = 1; S.h_qual = 22; S.pitch = -13; S.ask[0] = (int16_t)a0; S.ask[1] = (int16_t)a1; S.st_lev = 4; S.err_lev = 0; S.st_swi = 6; S.err_swi = 0;
    S.heard[0] = S.heard[1] = (uint8_t)d; S.t_ans = S.t_d57e = S.t_d5e6 = S.t_d604 = T - 500; S.t_d54d = T - 1000u * (unsigned)age; S.speed = 0; S.gear = 'P'; S.guard = LWG_OK; S.t_guard = S.t_speed = S.t_gear = T - 300;
}
static void std(int high, int o6, int o10) {
    memset(&S, 0, sizeof S); car(-12, -12, high ? 16 : 12, 1); lamp(0, -12, high ? 16 : 12, high, o6, o10, 770, 850, 3, 3, 58, 55, 138, 4); lamp(1, -12, high ? 16 : 12, high, o6, o10, 840, 850, 2, 3, 59, 57, 137, 8);
}
static void show(void) { la_snap(&A, &S, T); }
static void held(int kind, int tt, int left, int idle) {
    S.run = (uint8_t)kind; S.tt = (uint8_t)tt; S.t_first_end = T + 1000u * (unsigned)left; S.t_idle_end = T + 1000u * (unsigned)idle;
    S.lamp[0].t_end = S.lamp[1].t_end = S.t_first_end; S.lamp[0].state = S.lamp[1].state = LWS_ACTIVE;
}
static void fresh_app(int key) { la_init(&A); la_enter(&A, T - 20000); la_snap(&A, &S, T); A.confirmed = 1; if (key >= 0) la_key(&A, key, T); A.t_page = T - 20000; }

int main(int argc, char **argv) {
    int i;
    if (argc != 2) return 2;
    DIR = argv[1];
    std(0, 100, 100); fresh_app(-1); save("01_live", 0);
    std(1, 81, 91); car(-50, 23, 16, 2); S.lamp[0].pos = -50; S.lamp[1].pos = 0; S.lamp[0].t_out = T - 7000; S.lamp[1].t_out = T - 11000; fresh_app(-1); save("02_live_difference", 0);
    std(0, 100, 100); S.lamp[0].low = S.lamp[1].low = 1; fresh_app(-1); A.confirmed = 0; la_key(&A, 0, T); show(); save("03_safety", 0);
    /* AIM */
    std(1, 81, 91); car(-50, 23, 16, 1); S.lamp[0].pos = -50; S.lamp[1].pos = 23; fresh_app(0); show(); save("04_aim_ready", 3);
    A.ang_state = 1; A.ang = -69; la_key(&A, 3, T); held(LW_M_AIM, 10, 7, 38); S.lamp[0].pos = -74; S.lamp[1].pos = -73; show(); save("05_aim_holding", 3);
    std(1, 81, 91); car(-50, 23, 16, 1); fresh_app(0); la_key(&A, 1, T); la_key(&A, 2, T); A.ang_state = 1; A.ang = -80; la_key(&A, 3, T); held(LW_M_AIM, 10, 9, 44); S.lamp[1].state = LWS_FREE; S.lamp[1].t_end = 0; S.lamp[0].pos = -81; S.lamp[1].pos = 23; show(); save("06_aim_left", 3);
    std(1, 81, 91); car(-50, 23, 16, 1); fresh_app(0); la_key(&A, 3, T); held(LW_M_AIM, 10, 8, 41); S.lamp[0].pos = -55; S.lamp[1].t_pos = 0; S.lamp[1].state = LWS_REFERENCING; S.lamp[1].t_end = 0; S.t_retry = T + 3000; show(); save("07_aim_waiting", 5);
    S.end_gen = A.in.gen; S.end_reason = LWE_REFUSED; S.end_lamp = 1; S.end_val = 0x22; S.run = 0; S.t_first_end = 0; S.t_idle_end = 0; S.lamp[0].t_end = 0; S.lamp[0].state = LWS_RELEASED; S.lamp[1].state = LWS_REFUSED; S.lamp[0].pos = -50; show(); save("08_aim_refused", 0);
    /* DISTRIBUTION */
    std(0, 100, 100); S.lamp[0].t_out = S.lamp[1].t_out = T - 3000; fresh_app(1); show(); save("09_distribution_ready", 2);
    la_key(&A, 2, T); held(LW_M_DIST, 10, 7, 45); S.t_idle_end = 0; for (i = 0; i < 2; ++i) { S.lamp[i].dist = 3; S.lamp[i].pwm[0] = 91; S.lamp[i].pwm[1] = 61; S.lamp[i].t_out = T - 2900 + 900; } show(); save("10_distribution_running", 2);
    /* BRIGHTNESS */
    std(0, 100, 100); for (i = 0; i < 2; ++i) S.lamp[i].t_out = T - 4000; S.lamp[0].temp[0] = 61; S.lamp[1].temp[0] = 62; S.lamp[0].temp[1] = 58; S.lamp[1].temp[1] = 59; fresh_app(2); show(); save("11_brightness_ready", 3);
    for (i = 0; i < 2; ++i) { S.lamp[i].pwm[0] = 91; S.lamp[i].pwm[1] = 71; } show(); A.bstep = 0; la_key(&A, 4, T); la_key(&A, 3, T); A.bstep = 1; held(LW_M_BRI, 15, 11, 42); show(); save("12_brightness_linked", 3);
    la_key(&A, 5, T); A.bsel = 2; A.bstep = 1; S.lamp[0].pwm[1] = S.lamp[1].pwm[1] = 80; show(); la_key(&A, 4, T); held(LW_M_BRI, 15, 14, 45); S.lamp[0].pwm[1] = S.lamp[1].pwm[1] = 85; show(); save("13_brightness_separate", 4);
    A.bsel = 0; S.end_gen = A.in.gen; S.end_reason = LWE_HOT; S.run = 0; S.t_first_end = 0; S.lamp[0].t_end = S.lamp[1].t_end = 0; S.lamp[0].state = S.lamp[1].state = LWS_RELEASED; S.lamp[0].pwm[1] = 57; S.lamp[1].pwm[1] = 71;
    S.lamp[0].temp[0] = 104; S.lamp[1].temp[0] = 98; S.lamp[0].temp[1] = 116; S.lamp[1].temp[1] = 109; S.lamp[0].lev[1] = 2; show(); save("14_brightness_stopped", 0);
    /* MOVING / NO ANSWER */
    std(1, 81, 91); fresh_app(0); S.speed = 6; S.gear = 'D'; S.guard = LWG_MOVING; S.lamp[0].state = S.lamp[1].state = LWS_RELEASED; show(); save("15_moving", 0);
    std(1, 81, 91); fresh_app(0); S.link = 0; S.t_guard = T - 9000; S.lamp[0].t_ans = T - 8000; S.lamp[1].t_ans = T - 7000; S.lamp[0].state = S.lamp[1].state = LWS_STOPPING; S.lamp[0].t_end = S.lamp[1].t_end = T + 4000; show(); save("16_link_lost", 0);
    /* states the designs do not show */
    la_init(&A); la_enter(&A, T); save("17_live_opening", 0);
    std(0, 100, 100); S.lamp[1].high = 14; S.calib_bad = 1; S.err_lev = 0x3B; S.st_lev = 6; S.lamp[1].dist = 5; S.lamp[0].lev[0] = 2; S.lamp[1].lev[1] = 5; S.lamp[1].temp[1] = LW_NOVAL; S.lamp[1].ref = 0; fresh_app(-1); save("18_live_faults", 1);
    std(0, 100, 100); fresh_app(-1); A.confirmed = 0; la_key(&A, 0, T); show(); save("19_safety_ok", 1);
    std(0, 100, 100); fresh_app(0); show(); save("20_aim_no_high_beam", 3);
    std(1, 81, 91); car(-50, 23, 16, 1); fresh_app(0); la_zone(&A, 3 + 3, T); held(LW_M_AIM, 15, 12, 45); show(); save("21_aim_code_range", 3);
    /* package 32: this car (segment chip silent, output 10 without a sensor) and a healthy lamp, high beam on */
    std(1, 80, 91); car(-34, 38, 0, 0); for (i = 0; i < 2; ++i) { S.lamp[i].pos = (int16_t)(i ? 38 : -34); S.lamp[i].dist = 0; S.lamp[i].high = 0x0E; S.lamp[i].pwm2 = 100; S.lamp[i].t_out = T - 400; S.lamp[i].temp[1] = LW_NOVAL; } fresh_app(-1); save("22_live_segments_dark", 0);
    fresh_app(0); la_key(&A, 3, T); held(LW_M_AIM, 10, 7, 38); S.lamp[0].pos = S.lamp[1].pos = -39; show(); save("23_aim_not_confirmed", 3);
    std(1, 81, 91); car(-34, 38, 16, 0); for (i = 0; i < 2; ++i) { S.lamp[i].pos = (int16_t)(i ? 38 : -34); S.lamp[i].pwm2 = 100; S.lamp[i].seg_pwm[0] = S.lamp[i].seg_pwm[1] = 100; S.lamp[i].seg_ma[0] = 406; S.lamp[i].seg_ma[1] = 950; } fresh_app(-1); save("24_live_segments_lit", 0);
    std(0, 100, 100); for (i = 0; i < 2; ++i) S.lamp[i].temp[1] = LW_NOVAL; fresh_app(2); show(); save("25_brightness_no_sensor", 3);
    return 0;
}
