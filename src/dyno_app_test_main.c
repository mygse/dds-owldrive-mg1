/* Host test of Dyno Owl FS page / key / recording logic (src/dyno_app.c, 2026-12-21). Real recorder (dyno_rec.c) and
 * real files in a scratch directory. Prints PASS / FAIL per check, exits 1 on any failure.
 * Usage: dynoowl-app-test <scratch dir> */
#include "dyno_app.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static int fails, checks;
#define CHECK(c, ...) do { ++checks; if (c) printf("PASS "); else { printf("FAIL "); ++fails; } printf(__VA_ARGS__); printf("\n"); } while (0)
#define B(id) (1u << (id))
#define WANT_RUN  (B(OV_RPM) | B(OV_TORQUE) | B(OV_BOOST) | B(OV_TIMING) | B(OV_KNOCK_RETARD) | B(OV_AFR) | B(OV_PEDAL) | B(OV_GEAR) | B(OV_OIL_TEMP) | B(OV_IAT) | B(OV_AMBIENT))
#define WANT_READY (B(OV_RPM) | B(OV_PEDAL) | B(OV_GEAR) | B(OV_OIL_TEMP) | B(OV_IAT))

static dyno_app D;
static owl_frame F;
static uint32_t T = 50000u;
static char DIR[300];

/* one reader frame, dt ms after the previous one */
static void fr(int conn, int rpm, int tq, int pedal, int gear, int with_pedal, unsigned dt) {
    unsigned f = B(OV_RPM) | B(OV_TORQUE) | B(OV_BOOST) | B(OV_TIMING) | B(OV_KNOCK_RETARD) | B(OV_AFR) | B(OV_OIL_TEMP) | B(OV_IAT) | B(OV_AMBIENT);
    if (gear > 0) f |= B(OV_GEAR);
    if (with_pedal) f |= B(OV_PEDAL);
    F.seq += 2; F.connected = conn; F.fresh = f; F.tfresh = B(OV_BOOST);
    F.val[OV_RPM] = rpm; F.val[OV_TORQUE] = tq; F.val[OV_PEDAL] = pedal; F.val[OV_GEAR] = gear;
    F.val[OV_BOOST] = rpm < 3000 ? 1200 : 2200; F.tgt[OV_BOOST] = 2200; F.val[OV_TIMING] = 80; F.val[OV_AFR] = 1240;
    F.val[OV_KNOCK_RETARD] = rpm >= 5000 && rpm < 5200 ? -15 : 0;
    F.val[OV_OIL_TEMP] = 1000; F.val[OV_IAT] = 380; F.val[OV_AMBIENT] = 1013;
    T += dt; da_frame(&D, &F, T);
}
/* a pull: from r0 to r1 at 150 ms per frame, pedal 100 %; lift at the end when lift */
static void pull(int r0, int r1, int gear, int with_pedal, int lift) {
    int r;
    for (r = r0; r <= r1; r += 120) fr(1, r, 5000 + (r - r0) / 10, 1000, gear, with_pedal, 150);
    if (lift) { int k; for (k = 0; k < 4; ++k) fr(1, r1, 3000, 0, gear, with_pedal, 150); }
}
static int file_exists(unsigned n) { char p[400]; struct stat st; snprintf(p, sizeof p, "%s/dyno_%u.txt", DIR, n); return stat(p, &st) == 0; }
static void fill(fs_state *s) { memset(s, 0, sizeof *s); da_fill(&D, s); }

int main(int argc, char **argv) {
    fs_state s; unsigned w, t; int i; struct stat sb;
    snprintf(DIR, sizeof DIR, "%s/dynoowl", argc > 1 ? argv[1] : "/tmp/dynoowl_app_test");
    { char cmd[400]; snprintf(cmd, sizeof cmd, "rm -rf '%s'", DIR); if (system(cmd) != 0) return 2; }

    printf("== init, want, arm / cancel\n");
    da_init(&D, DIR); da_enter(&D, T);
    CHECK(stat(DIR, &sb) == 0 && S_ISDIR(sb.st_mode), "runs directory created");
    CHECK(D.page == FSD_P_READY && dyno_state(&D.rec) == DY_IDLE && D.nlist == 0, "starts on READY, idle, no runs");
    da_want(&D, &w, &t); CHECK(w == WANT_READY && t == 0, "READY idle wants rpm, pedal, gear, oil, intake only (%#x)", w);
    CHECK(!strcmp(da_key_label(&D, 0), "ARM") && !strcmp(da_key_label(&D, 1), "RUNS") && da_key_count(&D) == 2, "READY keys ARM, RUNS");
    da_key(&D, 0, T); CHECK(dyno_state(&D.rec) == DY_ARMED && !strcmp(da_key_label(&D, 0), "CANCEL"), "ARM -> armed, key reads CANCEL");
    da_want(&D, &w, &t); CHECK(w == WANT_RUN && t == B(OV_BOOST), "armed wants the full set + boost target");
    da_key(&D, 0, T); CHECK(dyno_state(&D.rec) == DY_IDLE && !strcmp(da_key_label(&D, 0), "ARM"), "CANCEL -> idle");

    printf("== one sample per new frame\n");
    da_key(&D, 0, T);
    fr(1, 2500, 5000, 1000, 3, 1, 150);                    /* first frame after enter: only remembered */
    fr(1, 2500, 5000, 1000, 3, 1, 150);
    CHECK(dyno_state(&D.rec) == DY_RECORDING && dyno_count(&D.rec) == 1, "full pedal starts recording (1 point)");
    T += 40; da_frame(&D, &F, T); T += 40; da_frame(&D, &F, T);
    CHECK(dyno_count(&D.rec) == 1, "same frame seen again: no new point (%u)", dyno_count(&D.rec));
    fr(1, 2620, 5010, 1000, 3, 1, 70);
    CHECK(dyno_count(&D.rec) == 2, "changed seq: one new point");
    fill(&s); CHECK(s.n[FSD_STATE] == DY_RECORDING && s.n[FSD_POINTS] == 2, "state shows RECORDING with 2 points");

    printf("== pull ends by lift: saved, Result page\n");
    pull(2740, 6800, 3, 1, 1);
    CHECK(dyno_state(&D.rec) == DY_DONE && D.page == FSD_P_RESULT, "lift ends the run -> DONE, RESULT page");
    CHECK(D.have_a && D.a.number == 1 && file_exists(1) && D.saves == 1, "saved as run 1 (file present)");
    CHECK(D.nlist == 1 && D.list[0].number == 1, "list has run 1");
    da_want(&D, &w, &t); CHECK(w == 0 && t == 0, "RESULT page while not armed: reader asks nothing");
    fill(&s);
    CHECK(s.page == FSD_P_RESULT && s.n[FSD_A] == 1 && s.n[FSD_A_NUM] == 1 && s.n[FSD_A_GEAR] == 3, "fill: run 1, gear 3");
    CHECK(s.n[FSD_A_PWR] == D.a.pk_power && s.n[FSD_A_TQ] == D.a.pk_torque && s.n[FSD_A_TQ_RPM] == D.a.pk_torque_rpm, "fill: peaks from the recorder");
    { int bt = D.a.pk_torque_rpm / 100 - FS_DB0, tq = D.a.bin[D.a.pk_torque_rpm / 100].torque;
      CHECK(bt >= 0 && bt < FS_DB && (s.dy.bf[0][bt] & FS_B_TQ) && s.dy.tq[0][bt] == (tq + 5) / 10, "bin of the torque peak in dy (%d Nm)", s.dy.tq[0][bt]); }
    CHECK(s.n[FSD_A_KNOCK] == -15 && s.n[FSD_A_KNOCK_LO] == 5000 && s.n[FSD_A_KNOCK_HI] == 5200, "knock -1.5 deg at 5000..5200 rpm");
    { int kb = 5000 / 100 - FS_DB0; CHECK((s.dy.bf[0][kb] & FS_B_KNOCK) && s.dy.knock[kb] == -15, "knock flag in bin 50"); }
    CHECK(s.n[FSD_A_REACH_RPM] == 3150, "boost reached target in the bin of the first point >= 3000 rpm, 3100 (%d)", s.n[FSD_A_REACH_RPM]);
    CHECK(s.n[FSD_A_SHORT] == 0 && s.n[FSD_A_SHORT_RPM] > 0, "no shortfall after the target was reached");
    CHECK(s.n[FSD_A_AFR_LO] == 1240 && s.n[FSD_A_AFR_HI] == 1240 && s.n[FSD_A_TOP_TIM] == 80, "AFR range and top timing");
    CHECK(!strcmp(s.s[1], "RECORD") && !strcmp(s.s[2], "BOOST + TIMING") && !strcmp(s.s[3], "COMPARE") && !strcmp(s.s[4], "RUNS") && !strcmp(s.s[5], "KEEP"), "RESULT key labels in s[1..5]");

    printf("== too short: reason, stays armed, nothing saved\n");
    da_key(&D, 0, T);
    CHECK(D.page == FSD_P_READY && dyno_state(&D.rec) == DY_ARMED, "RECORD -> READY, armed");
    pull(3000, 3800, 3, 1, 1);
    CHECK(dyno_state(&D.rec) == DY_ARMED && D.reason == DY_R_SHORT && D.page == FSD_P_READY && D.saves == 1 && !file_exists(2), "short pull rejected, still armed, not saved");
    fill(&s); CHECK(s.n[FSD_REASON] == DY_R_SHORT && s.s[6][0], "reason line shown: %s", s.s[6]);

    printf("== gear change ends the run\n");
    for (i = 2500; i <= 4600; i += 120) fr(1, i, 5000, 1000, 3, 1, 150);
    fr(1, 3400, 5000, 1000, 4, 1, 150);
    CHECK(dyno_state(&D.rec) == DY_DONE && D.a.reason == DY_R_GEAR && D.a.number == 2 && file_exists(2), "shift 3 -> 4 ends and saves run 2");
    CHECK(D.reason == DY_R_NONE, "no rejection reason after a good run");

    printf("== link lost while recording: data lost rule\n");
    da_key(&D, 0, T);
    for (i = 2500; i <= 4700; i += 120) fr(1, i, 5000, 1000, 3, 1, 150);
    CHECK(dyno_state(&D.rec) == DY_RECORDING, "recording");
    { int k; for (k = 0; k < 60 && dyno_state(&D.rec) == DY_RECORDING; ++k) { T += 40; da_frame(&D, &F, T); } }   /* no new frame */
    CHECK(dyno_state(&D.rec) == DY_DONE && D.a.reason == DY_R_LOST && D.a.number == 3, "silent link -> DATA LOST end, usable part saved as run 3 (reason %d)", D.a.reason);

    printf("== Result / Boost / Compare / Runs keys\n");
    da_key(&D, 1, T); CHECK(D.page == FSD_P_BOOST && !strcmp(da_key_label(&D, 1), "RESULT"), "BOOST + TIMING");
    da_key(&D, 1, T); CHECK(D.page == FSD_P_RESULT, "RESULT again");
    da_key(&D, 2, T); CHECK(D.page == FSD_P_COMPARE && D.have_b && D.b.number == 2, "COMPARE takes the newest other run (2)");
    fill(&s); CHECK(s.n[FSD_B] == 1 && s.n[FSD_B_NUM] == 2 && s.n[FSD_OTHERS] == 2 && !strcmp(s.s[3], "OTHER RUN"), "fill: compare run 2, two others");
    da_key(&D, 2, T); CHECK(D.b.number == 1, "OTHER RUN -> run 1");
    da_key(&D, 2, T); CHECK(D.b.number == 2, "OTHER RUN wraps -> run 2");
    da_key(&D, 4, T); CHECK(D.a.keep == 1 && D.list[2].keep == 1 && !strcmp(da_key_label(&D, 4), "UNKEEP"), "KEEP marks run 3 (file + list)");
    da_key(&D, 4, T); CHECK(D.a.keep == 0 && D.list[2].keep == 0, "KEEP again removes the mark");
    da_key(&D, 4, T);
    da_key(&D, 3, T); CHECK(D.page == FSD_P_RUNS && D.cursor == 0 && da_key_count(&D) == 4, "RUNS: cursor on the shown run (newest row)");
    fill(&s); CHECK(s.n[FSD_L_COUNT] == 3 && s.n[FSD_L0] == 3 && s.n[FSD_L0 + 5] == 2 && s.n[FSD_L0 + 10] == 1 && (s.n[FSD_L0 + 1] & (1 << 16)), "list newest first, run 3 kept");
    CHECK(s.n[FSD_L0 + 4] == 380, "list intake temperature from the file (38.0 C)");
    da_key(&D, 0, T); da_key(&D, 0, T); CHECK(D.cursor == 2, "NEXT, NEXT -> row 2");
    da_key(&D, 0, T); CHECK(D.cursor == 0, "NEXT wraps to row 0");
    da_key(&D, 0, T); da_key(&D, 0, T);
    da_key(&D, 2, T); CHECK(D.list[0].keep == 1 && !strcmp(da_key_label(&D, 2), "UNKEEP"), "KEEP on the list row marks run 1");
    da_key(&D, 1, T); CHECK(D.page == FSD_P_RESULT && D.a.number == 1 && D.a.keep == 1, "OPEN shows run 1 (kept)");
    da_key(&D, 3, T); da_key(&D, 3, T); CHECK(D.page == FSD_P_RESULT, "BACK returns to RESULT");

    printf("== prune keeps the kept runs\n");
    for (i = 0; i < 9; ++i) { da_key(&D, 0, T); pull(2500, 5000, 3, 1, 1); }
    CHECK(D.saves == 12 && D.nlist == DY_MAX_RUNS, "12 runs saved, 10 listed (%u)", D.nlist);
    CHECK(D.list[0].number == 1 && D.list[0].keep, "kept run 1 survives the pruning");
    CHECK(!file_exists(2) && !file_exists(4) && file_exists(3) && file_exists(12), "oldest not-kept runs 2 and 4 removed, kept run 3 stays");

    printf("== leaving the page drops an armed run\n");
    da_key(&D, 0, T); CHECK(dyno_state(&D.rec) == DY_ARMED, "armed");
    da_leave(&D); CHECK(dyno_state(&D.rec) == DY_IDLE, "leave -> idle");
    da_enter(&D, T); CHECK(D.page == FSD_P_READY, "enter -> READY");

    printf("== manual mode\n");
    for (i = 0; i < 19; ++i) fr(1, 850, 300, 0, 3, 0, 150);          /* 2.7 s after the first frame, no pedal */
    fr(1, 850, 300, 0, 3, 0, 290);
    CHECK(!D.manual, "no pedal for 2.99 s: still pedal mode");
    fr(1, 850, 300, 0, 3, 0, 10);
    CHECK(D.manual && D.rec.cfg.manual && !strcmp(da_key_label(&D, 0), "START"), "no pedal for 3 s -> manual, key START");
    fill(&s); CHECK(s.n[FSD_MANUAL] == 1, "fill: manual flag");
    da_key(&D, 0, T); CHECK(dyno_state(&D.rec) == DY_ARMED && !strcmp(da_key_label(&D, 0), "STOP"), "START -> armed, waits for the next point, key STOP");
    pull(2500, 5200, 3, 0, 0);
    CHECK(dyno_state(&D.rec) == DY_RECORDING && !strcmp(da_key_label(&D, 0), "STOP"), "recording without a pedal value");
    da_key(&D, 0, T); CHECK(dyno_state(&D.rec) == DY_DONE && D.page == FSD_P_RESULT && (D.a.flags & DY_F_MANUAL) && D.a.reason == DY_R_STOP, "STOP ends and saves a MANUAL run");
    da_leave(&D); da_enter(&D, T);
    for (i = 0; i < 10; ++i) fr(1, 850, 300, 140, 3, (i == 8), 150);   /* a pedal value arrives within 3 s */
    for (i = 0; i < 20; ++i) fr(1, 850, 300, 140, 3, 0, 150);
    CHECK(!D.manual, "pedal seen within 3 s: stays pedal mode");
    da_leave(&D); da_enter(&D, T);
    for (i = 0; i < 40; ++i) fr(0, 0, 0, 0, 0, 0, 150);
    CHECK(!D.manual, "no link for 6 s: no manual decision");
    for (i = 0; i < 25; ++i) fr(1, 850, 300, 0, 3, 0, 150);
    CHECK(D.manual, "3 s after the link is up without pedal: manual");

    printf("== RESULT/RUNS pages ask nothing; Compare with one run; empty list\n");
    {
        char d2[400]; snprintf(d2, sizeof d2, "%s_one", DIR);
        { char cmd[500]; snprintf(cmd, sizeof cmd, "rm -rf '%s'", d2); if (system(cmd) != 0) return 2; }
        da_init(&D, d2); da_enter(&D, T);
        da_key(&D, 1, T); CHECK(D.page == FSD_P_RUNS && D.nlist == 0, "RUNS with no runs");
        da_key(&D, 0, T); da_key(&D, 1, T); da_key(&D, 2, T);
        CHECK(D.page == FSD_P_RUNS && !D.have_a, "NEXT / OPEN / KEEP do nothing on an empty list");
        da_want(&D, &w, &t); CHECK(w == 0, "RUNS page idle: reader asks nothing");
        fill(&s); CHECK(s.n[FSD_L_COUNT] == 0, "fill: empty list");
        da_key(&D, 3, T); CHECK(D.page == FSD_P_READY, "BACK -> READY");
        da_key(&D, 0, T); fr(1, 2000, 5000, 0, 3, 1, 150); pull(2500, 5000, 3, 1, 1);
        CHECK(D.page == FSD_P_RESULT && D.a.number == 1, "first run saved");
        da_key(&D, 2, T); fill(&s);
        CHECK(D.page == FSD_P_COMPARE && !D.have_b && s.n[FSD_B] == 0 && s.n[FSD_OTHERS] == 0, "COMPARE with one run: nothing to compare with");
        da_key(&D, 2, T); CHECK(!D.have_b, "OTHER RUN with one run: still none");
    }

    printf("== save failure\n");
    da_init(&D, "/proc/dynoowl_cannot_exist"); da_enter(&D, T);
    da_key(&D, 0, T); fr(1, 2000, 5000, 0, 3, 1, 150); pull(2500, 5000, 3, 1, 1);
    fill(&s);
    CHECK(D.page == FSD_P_RESULT && D.have_a && D.a.number == 0 && D.msg == DA_MSG_SAVE_FAILED && s.s[0][0], "not writable: result shown, NOT SAVED, message '%s'", s.s[0]);
    da_key(&D, 4, T); CHECK(D.a.keep == 0, "KEEP does nothing on an unsaved run");

    printf("\n%d checks, %d failed\n", checks, fails);
    return fails ? 1 : 0;
}
