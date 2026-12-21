/* Host harness: render every V2 screen with the sample values of the approved design to <outdir>/<app>.ppm.
 * This is the offline check of the drawing code (the real screen window can only be tested on the car). */
#include "fs_state.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned px[1440 * 540];

static void save(const char *dir, const char *name) {
    char p[512]; FILE *f; int i;
    snprintf(p, sizeof p, "%s/%s.ppm", dir, name);
    f = fopen(p, "wb"); if (!f) { perror(p); exit(1); }
    fprintf(f, "P6\n1440 540\n255\n");
    for (i = 0; i < 1440 * 540; ++i) { fputc((px[i] >> 16) & 255, f); fputc((px[i] >> 8) & 255, f); fputc(px[i] & 255, f); }
    fclose(f);
}
static void row(fs_state *s, int r, int idx, int fl, int tgt, int act, int lo, int hi, int sc) {
    int *n = &s->n[8 * r]; n[0] = idx; n[1] = fl | 16; n[2] = tgt; n[3] = act; n[4] = lo; n[5] = hi; n[6] = sc;
}
static void init(fs_state *s, int app) { memset(s, 0, sizeof *s); s->magic = FS_MAGIC; s->app = (unsigned short)app; s->flags = FS_FLAG_LIVE; s->focus = 0; }

int main(int argc, char **argv) {
    const char *dir = argc > 1 ? argv[1] : ".";
    fs_buf b; fs_state s; int i;
    b.px = px; b.w = 1440; b.h = 540;

    init(&s, FS_APP_TUNING);
    row(&s, 0, 0, 15, 180, 176, -98, 213, 10);   row(&s, 1, 1, 12, 0, 41, 31, 44, 1);       row(&s, 2, 2, 15, 1250, 1262, 1190, 1510, 100);
    row(&s, 3, 3, 15, 200, 198, 48, 203, 1);     row(&s, 4, 4, 15, 120, 115, -30, 245, 10); row(&s, 5, 5, 12, 0, -15, -45, 0, 10);
    row(&s, 6, 6, 15, 520, 512, 0, 566, 1);      row(&s, 7, 7, 12, 0, 4250, 680, 6480, 1);  row(&s, 8, 8, 15, 310, 305, 0, 412, 1);
    row(&s, 9, 9, 15, 102, 101, 64, 104, 1);     row(&s, 10, 10, 15, 32, 31, 11, 49, 10);   row(&s, 11, 11, 12, 0, 108, 61, 112, 1);
    fs_screen_draw(&b, &s); save(dir, "tuningdeck");
    { static const int kn[6] = {120, 340, 95, 1450, 210, 60}, mi[6] = {0, 0, 0, 3, 0, 0};
      for (i = 0; i < 6; ++i) { s.n[100 + i] = kn[i]; s.n[106 + i] = mi[i]; }
      s.n[120] = s.n[121] = s.n[122] = s.n[123] = -2; }      /* six cylinders: no 7 and 8 */
    s.page = 1; fs_screen_draw(&b, &s); save(dir, "tuningdeck_knock");
    s.page = 2; s.n[112] = 2; s.focus = 1; fs_screen_draw(&b, &s); save(dir, "tuningdeck_customise");
    { static const char *ln[12] = {"boost-t  22 4AB0 OK 2E 14", "boost-a  22 4205 OK 3A 10", "afr-t    22 4704 OK 0D 9C", "afr-a    22 5640 OK 0D B0",
        "rail-t   22 56C1 OK 03 E8", "rail-a   22 5658 OK 03 DE", "timing-t 22 59FD OK 10", "retard   22 554A NRC 31 requestOutOfRange",
        "torque-a 22 5717 OK 14 00", "cool-t   22 4310 OK 27 D8", "oil      22 F075 OK 00 00 00 0C 1C 0E E3", "baro     01 33 OK 65"};
      for (i = 0; i < 12; ++i) strcpy(s.s[i], ln[i]); }
    s.page = 3; s.n[113] = 0; s.n[114] = 2; s.n[115] = 2; s.focus = 1; fs_screen_draw(&b, &s); save(dir, "tuningdeck_probe");
    /* package 29: the rows added with the shared value list (16..29), the longer Customise list, a V8 knock page */
    init(&s, FS_APP_TUNING); s.n[117] = 84;
    row(&s, 0, 16, 12, 0, 126, 0, 184, 1);       row(&s, 1, 17, 12, 0, 4, 1, 6, 1);         row(&s, 2, 18, 12, 0, 612, 18, 803, 1);
    row(&s, 3, 19, 12, 0, 63, 0, 100, 1);        row(&s, 4, 20, 12, 0, 71, 14, 96, 1);      row(&s, 5, 21, 12, 0, 1004, 1002, 1013, 1);
    row(&s, 6, 22, 15, 86, 85, 78, 101, 100);    row(&s, 7, 23, 12, 0, -23, -78, 47, 10);   row(&s, 8, 24, 12, 0, 31, 23, 39, 10);
    row(&s, 9, 25, 12, 0, 35, -82, 51, 100);     row(&s, 10, 26, 12, 0, -12, -94, 88, 100); row(&s, 11, 29, 4, 0, 184, 0, 0, 10);
    fs_screen_draw(&b, &s); save(dir, "tuningdeck_newrows");
    row(&s, 10, 27, 12, 0, 125, -31, 287, 10);   row(&s, 11, 28, 12, 0, -96, -150, 12, 10);
    fs_screen_draw(&b, &s); save(dir, "tuningdeck_newrows2");
    s.page = 2; s.n[112] = 7; s.focus = 1; fs_screen_draw(&b, &s); save(dir, "tuningdeck_customise_new");
    { static const int kn[8] = {120, 340, 95, 1450, 210, 60, 180, 75}, mi[8] = {0, 0, 0, 3, 0, 0, 1, 0};
      init(&s, FS_APP_TUNING); s.page = 1;
      for (i = 0; i < 6; ++i) { s.n[100 + i] = kn[i]; s.n[106 + i] = mi[i]; }
      s.n[120] = kn[6]; s.n[121] = kn[7]; s.n[122] = mi[6]; s.n[123] = mi[7];
      fs_screen_draw(&b, &s); save(dir, "tuningdeck_knock_v8"); }

    init(&s, FS_APP_HEALTH);
    s.n[0] = 23; s.n[1] = 3; s.n[2] = 18; s.n[3] = 2; s.n[4] = 2; s.n[5] = 2; s.n[6] = 5; s.n[124] = 5; s.n[69] = 26; { int k; for (k = 0; k < 26; ++k) { s.n[70 + k] = k; s.n[8 + k] = 0; } s.n[8 + 23] = -2; s.n[8 + 24] = -2; s.n[8 + 25] = -2; }
    s.n[8 + 0] = 2; s.n[8 + 2] = 4; s.n[8 + 7] = 1; s.n[8 + 17] = -1; s.n[8 + 20] = -1;
    strcpy(s.s[0], "48077C"); strcpy(s.s[1], "480A91"); strcpy(s.s[2], "D35A2B"); strcpy(s.s[3], "480D10"); strcpy(s.s[4], "CHASSIS CONTROL");
    s.n[120] = 0x6D; s.n[121] = 0x28; s.n[122] = 0x08; s.n[123] = 0xAF; strcpy(s.s[6], "RDCi: wheel electronics, battery life, front"); strcpy(s.s[7], "left"); strcpy(s.s[8], "Message (control, diagnosis OBD driving"); strcpy(s.s[9], "dynamics, 247.0.2) missing, receiver DME,..."); strcpy(s.s[12], "Steering angle sensor: not initialised");
    fs_screen_draw(&b, &s); save(dir, "healthdeck");
    s.page = 1; s.focus = 1; s.n[60] = 1; s.n[61] = 0; s.n[62] = 0; s.n[63] = 9; s.n[64] = 11; s.n[65] = 0; s.n[66] = 1;
    strcpy(s.s[5], "WBA00000000000000"); fs_screen_draw(&b, &s); save(dir, "healthdeck_info");

    init(&s, FS_APP_XDRIVE);
    s.n[0] = 84; s.n[1] = 4; s.n[2] = 3450; s.n[3] = 1; s.n[4] = 167; s.n[5] = 350; s.n[6] = 32; s.n[7] = 1667; s.n[8] = 517; s.n[9] = 1;
    fs_screen_draw(&b, &s); save(dir, "xdrive");
    s.n[3] = 0; s.n[4] = 0; s.n[5] = 517; s.n[6] = 0; fs_screen_draw(&b, &s); save(dir, "xdrive_rwd");
    s.n[3] = 1; s.n[0] = 62; s.n[2] = 1400; s.n[5] = 0; s.n[8] = 0; fs_screen_draw(&b, &s); save(dir, "xdrive_coast");
    s.page = 1; s.focus = 0; s.n[10] = 0; fs_screen_draw(&b, &s); save(dir, "xdrive_confirm");
    s.page = 0; s.focus = 1; strcpy(s.s[0], "Needs the car stationary and in Park."); fs_screen_draw(&b, &s); save(dir, "xdrive_message");

    init(&s, FS_APP_SPORT);
    s.n[0] = 1840; s.n[1] = 105; s.n[2] = 520; s.n[3] = 430; s.n[4] = 350; s.n[5] = -120; s.n[6] = 2700; s.n[7] = 112; s.n[8] = 566; s.n[9] = 468;
    s.n[10] = 820; s.n[11] = 63;
    fs_screen_draw(&b, &s); save(dir, "sportdial");

    init(&s, FS_APP_TRACK); s.n[121] = 5;
    { static const char *nm[8] = {"Boost", "RPM", "Speed", "Oil press", "Coolant", "Trans", "G force", "AFR"};
      static const char *vu[8] = {"18.4|psi", "4250|", "126|km/h", "4.5|bar", "98|\260C", "85|\260C", "0.35|g", "12.6|"};
      static const int fill[8] = {620, 610, 420, 640, 700, 570, 680, 330}, pk[8] = {780, 920, 700, 700, 740, 600, 900, 500};
      for (i = 0; i < 8; ++i) { s.n[4 * i] = fill[i]; s.n[4 * i + 1] = pk[i]; s.n[4 * i + 2] = 1; strcpy(s.s[i], nm[i]); strcpy(s.s[8 + i], vu[i]); } }
    fs_screen_draw(&b, &s); save(dir, "trackdial");
    s.page = 1; s.n[120] = 5; s.focus = 1; fs_screen_draw(&b, &s); save(dir, "trackdial_configure");

    init(&s, FS_APP_ENGINE); s.n[121] = 5;
    s.n[0] = 4250; s.n[1] = 512; s.n[2] = 3; s.n[3] = 305;
    { static const char *nm[6] = {"Boost", "Oil temp", "Oil press", "Coolant", "Intake air", "Lambda"};
      static const char *vu[6] = {"18.4 / 1.27|psi / bar", "108|\260C", "4.5|bar", "98|\260C", "41|\260C", "0.86|"};
      static const int fill[6] = {510, 680, 640, 750, 610, 270};
      for (i = 0; i < 6; ++i) { s.n[8 + 4 * i] = fill[i]; s.n[8 + 4 * i + 1] = 1; strcpy(s.s[i], nm[i]); strcpy(s.s[6 + i], vu[i]); } }
    fs_screen_draw(&b, &s); save(dir, "enginedial");
    s.page = 1; s.n[120] = 3; s.focus = 1; fs_screen_draw(&b, &s); save(dir, "enginedial_configure");
    printf("rendered 6 screens to %s (state size %u bytes)\n", dir, (unsigned)sizeof(fs_state));
    return 0;
}
