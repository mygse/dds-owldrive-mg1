/* fs_lang_host_main.c - PC pictures of pages whose texts come from the plugins (Track, xDrive, Tuning, Sport, Dyno Owl FS), in the
 * language the program is compiled for (stage 2a, 2026-12-28). Usage: fs_lang_host <outdir> <messages>
 * <messages>: lines "X<tab>text" (xDrive message) and "D<tab>text" / "R<tab>text" (Dyno Owl: message / rejected-run line), written
 * by build/lang/layout_check.py from the language table, one byte per letter. */
#include "fs_state.h"
#include "trackdial_tables.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static unsigned px[1440 * 540]; static fs_state S; static const char *DIR;
static void shot(const char *name) {
    char p[512]; FILE *f; int i; fs_buf b = {px, 1440, 540};
    S.magic = FS_MAGIC; fs_screen_draw(&b, &S);
    snprintf(p, sizeof p, "%s/%s.ppm", DIR, name); f = fopen(p, "wb"); if (!f) { perror(p); exit(1); }
    fprintf(f, "P6\n1440 540\n255\n"); for (i = 0; i < 1440 * 540; ++i) { fputc((px[i] >> 16) & 255, f); fputc((px[i] >> 8) & 255, f); fputc(px[i] & 255, f); } fclose(f);
}
static void start(int app, int page, int flags) { memset(&S, 0, sizeof S); S.app = (unsigned short)app; S.page = (unsigned short)page; S.flags = (unsigned short)flags; }
/* as libXDriveOwlFS.cpp */
static void two_lines(const char *t, char *a, char *b) {
    unsigned len = (unsigned)strlen(t), cut = len;
    if (len > (unsigned)FS_SLEN - 1u) { cut = (unsigned)FS_SLEN - 1u; while (cut > 16u && t[cut] != ' ') --cut; }
    memcpy(a, t, cut); a[cut] = 0;
    while (t[cut] == ' ') ++cut;
    if (strlen(t + cut) > (unsigned)FS_SLEN - 1u) { printf("FAILED: message longer than two lines: %s\n", t); }
    strncpy(b, t + cut, FS_SLEN - 1); b[FS_SLEN - 1] = 0;
}
static void xdrive(void) { S.n[0] = 0; S.n[1] = 0; S.n[2] = 700; S.n[3] = 1; S.n[4] = 180; S.n[5] = 337; S.n[6] = 35; S.n[7] = 4714; S.n[8] = 517; S.n[9] = 1; }
int main(int argc, char **argv) {
    static const char *const VU[] = {"18.4|psi", "4250|", "126|km/h", "4.5|bar", "98|C", "85|C", "0.35|g", "12.6|"};
    char nm[64], ln[400]; int i, k, x = 0, d = 0; FILE *f;
    if (argc != 3) return 2;
    DIR = argv[1];
    for (k = 0; k < 3; ++k) {                                         /* all seventeen value names of Track Owl FS */
        start(FS_APP_TRACK, k == 2, FS_FLAG_LIVE); S.n[120] = 3; S.focus = 1;
        for (i = 0; i < 8; ++i) { S.n[4 * i] = 200 + 90 * i; S.n[4 * i + 1] = 700; S.n[4 * i + 2] = 1; strncpy(S.s[i], TD_NAMES[(8 * k + i) % TD_CAT], FS_SLEN - 1); strcpy(S.s[8 + i], VU[i]); }
        snprintf(nm, sizeof nm, "track_names_%d", k + 1); shot(nm);
    }
    for (k = 0; k < 3; ++k) for (i = 0; i < 3; ++i) {                 /* all values of Tuning Owl FS, main page and Customise; header notices */
        int r; if (i == 2 && k) continue;
        start(FS_APP_TUNING, i == 1 ? 2 : i == 2 ? 3 : 0, FS_FLAG_LIVE | (i ? 0 : k == 1 ? FS_FLAG_UNVERIFIED : k == 2 ? FS_FLAG_FAMILY : 0)); S.n[117] = 52; S.n[112] = 4; S.n[115] = 1;
        for (r = 0; r < 12; ++r) { int *n = &S.n[8 * r]; n[0] = 12 * k + r < 31 ? 12 * k + r : 14; if (n[0] != 14 || i) { n[1] = 1 | 2 | 4 | 8 | 16; n[2] = 120; n[3] = 134; n[4] = 20; n[5] = 160; n[6] = 10; } }
        if (i == 1) S.n[8 * 11] = 14;                                 /* "(empty)" */
        if (i < 2) snprintf(nm, sizeof nm, "tuning_values_%d_%s", k + 1, i ? "customise" : "main"); else strcpy(nm, "tuning_probe_reading");
        shot(nm);
    }
    start(FS_APP_TUNING, 3, FS_FLAG_IDLE); shot("tuning_probe_start");
    start(FS_APP_SPORT, 0, 0); shot("sport_no_link");
    start(FS_APP_XDRIVE, 1, FS_FLAG_LIVE); xdrive(); S.n[10] = 1; shot("xdrive_confirm_awd");
    start(FS_APP_XDRIVE, 0, 0); S.n[0] = S.n[1] = S.n[2] = S.n[3] = S.n[4] = S.n[5] = S.n[6] = S.n[8] = -1; shot("xdrive_no_link");
    f = fopen(argv[2], "rb"); if (!f) { perror(argv[2]); return 1; }
    while (fgets(ln, sizeof ln, f)) {
        ln[strcspn(ln, "\n")] = 0;
        if (ln[0] == 'X') { start(FS_APP_XDRIVE, 0, FS_FLAG_LIVE); xdrive(); S.n[9] = 2; two_lines(ln + 2, S.s[0], S.s[1]); snprintf(nm, sizeof nm, "xdrive_message_%02d", ++x); shot(nm); }
        else { start(FS_APP_DYNO, FSD_P_READY, FS_FLAG_LIVE); S.n[FSD_FULL] = 900; if (strlen(ln + 2) > FS_SLEN - 1) printf("FAILED: %s\n", ln); strncpy(S.s[ln[0] == 'D' ? 0 : 6], ln + 2, FS_SLEN - 1); snprintf(nm, sizeof nm, "dyno_message_%02d", ++d); shot(nm); }
    }
    fclose(f); return 0;
}
