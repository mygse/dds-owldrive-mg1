/* Host test for tuning_rows.h (TuningOwl row catalogue on the shared reader's owl_frame, package 29) with gauge_prefs
 * persistence: row values / targets / min-max / validity from synthetic frames, the display scaling of entries 0..15
 * against the formulas of the old poller (tuning_data.c.pre_owl), saved choices, the longer Change cycle, old
 * rows.prefs files, the full-screen prefs fallback order, tr_want masks, knock cells and Knock max.
 * Usage: tuning-rows-test <scratch dir>   (writes prefs files and the folders TuningOwl / TuningOwlFS there) */
#include "tuning_rows.h"
#include "gauge_prefs.h"
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static int fails, passes;
#define CHECK(name, cond) do { if (cond) { printf("  OK   %s\n", name); ++passes; } else { printf("  FAIL %s\n", name); ++fails; } } while (0)
#define B(id) (1u << (id))

static void wr(const char *path, const char *text) { FILE *f = fopen(path, "w"); if (f) { fputs(text, f); fclose(f); } }

int main(int argc, char **argv) {
    const char *dir = argc > 1 ? argv[1] : "/tmp";
    char old[512], nm[96];
    owl_frame f; tr_row r; unsigned char slot[TR_ROWS], back[TR_ROWS]; unsigned k, i; int ok;
    snprintf(old, sizeof old, "%s/tuning_old_rows.prefs", dir);

    /* ---------------- catalogue ---------------- */
    CHECK("catalogue has 31 entries, Pedal % is number 30 after Peak boost", TR_CAT == 31 && TR_PEDAL == 30 && TR_PEAK_BOOST == 29 &&
          !strcmp(TR_NAME[TR_PEDAL], "Pedal %") && TR_OV[TR_PEDAL] == OV_PEDAL);
    for (i = 0; i < TR_CAT; ++i) if (!TR_NAME[i] || !TR_NAME[i][0]) break;
    CHECK("every catalogue entry has a name", i == TR_CAT);
    { static const char *const was[16] = { "Boost psi", "Intake temp C", "AFR", "Rail bar", "Timing deg", "Knock retard",
          "Torque Nm", "RPM", "HP est", "Coolant C", "Oil press bar", "Oil temp C", "Battery V", "Knock max", "(empty)", "Trans temp C" };
      static const unsigned char ov[16] = { OV_BOOST, OV_IAT, OV_AFR, OV_RAIL, OV_TIMING, OV_KNOCK_RETARD, OV_TORQUE, OV_RPM,
          OV_POWER, OV_COOLANT, OV_OIL_PRESS, OV_OIL_TEMP, OV_BATTERY, TR_NO_OV, TR_NO_OV, OV_TRANS };
      for (i = 0, ok = 1; i < 16; ++i) if (strcmp(TR_NAME[i], was[i]) || TR_OV[i] != ov[i]) ok = 0;
      CHECK("saved choices 0..15 keep their meaning (names of the old catalogue, same values)", ok);
      CHECK("(empty) is still 14, Trans temp 15", TR_EMPTY == 14 && TR_TRANS == 15); }
    { unsigned seen = 0; for (i = 0; i < TR_CAT; ++i) if (TR_OV[i] != TR_NO_OV) seen |= B(TR_OV[i]);
      CHECK("every one of the 29 shared values is a row", seen == (1u << OV_COUNT) - 1u); }
    for (i = 0, ok = 1; i < TR_CAT; ++i) if (TR_OV[i] != TR_NO_OV && (TR_FMT[i].tgt != 0) != (OV_DEF[TR_OV[i]].has_tgt != 0)) ok = 0;
    CHECK("a row shows a target exactly when the value has one (oil pressure: none)", ok && !TR_FMT[TR_OILP].tgt && TR_FMT[TR_LAMBDA].tgt);
    for (i = 16, ok = 1; i < TR_CAT; ++i) {                 /* new rows: decimals as OV_DEF */
        const ov_def_t *d = &OV_DEF[TR_OV[i]]; int sc = d->dec == 0 ? 1 : d->dec == 1 ? 10 : d->dec == 2 ? 100 : 1000;
        int pd = d->per; int div = pd / sc;
        if (i == TR_PEAK_BOOST) { if (TR_FMT[i].scale != TR_FMT[TR_BOOST].scale || TR_FMT[i].div != TR_FMT[TR_BOOST].div) ok = 0; continue; }
        if (TR_FMT[i].scale != sc || TR_FMT[i].div != div || TR_FMT[i].mode != 1) { printf("    entry %u scale %d/%d div %d/%d\n", i, TR_FMT[i].scale, sc, TR_FMT[i].div, div); ok = 0; }
    }
    CHECK("rows 16..30: decimals from OV_DEF (peak boost as boost)", ok);

    /* ---------------- display scaling of 0..15 = the old poller's formulas ---------------- */
    { long h, baro; int bad = 0;                            /* boost: old (abs - baro) * 29 / 200, new ((abs - baro) * 29 / 20) / 10 */
      for (baro = 950; baro <= 1050; baro += 13) for (h = 0; h <= 4000; ++h) {
          long cps = (h - baro) * 29 / 20;                  /* owl_read.c */
          if (tr_scale(cps, TR_FMT[TR_BOOST].div, TR_FMT[TR_BOOST].mode) != (int)((h - baro) * 29 / 200)) ++bad; }
      CHECK("boost psi x10 identical to the old formula (abs 0..4000 hPa, 8 ambient pressures)", bad == 0); }
    { long u; int bad = 0;                                  /* oil temp, old 22 4402: u*3/4-48 whole C; new deci u*15/2-480 */
      for (u = 0; u <= 400; ++u) {
          long deci = u * 15 / 2 - 480;
          if (tr_scale(deci, TR_FMT[TR_OILT].div, TR_FMT[TR_OILT].mode) != (int)(u * 3 / 4 - 48)) ++bad; }
      for (u = 0; u <= 255; ++u) if (tr_scale((u - 60) * 10, 10, 2) != (int)(u - 60)) ++bad;   /* 22 5822: raw - 60 */
      CHECK("oil temp whole C identical to the old formulas (22 5822 and 22 4402, incl. below 0 C)", bad == 0); }
    { static const int unit[] = { TR_IAT, TR_AFR, TR_RAIL, TR_TIMING, TR_RETARD, TR_TORQUE, TR_RPM, TR_HP, TR_COOL, TR_OILP, TR_BATT, TR_TRANS };
      static const int scl[]  = { 10, 100, 10, 10, 10, 10, 1, 1, 10, 100, 100, 10 };
      for (i = 0, ok = 1; i < sizeof unit / sizeof unit[0]; ++i)
          if (TR_FMT[unit[i]].div != 1 || TR_FMT[unit[i]].scale != scl[i]) ok = 0;
      CHECK("rows 1..12 (except oil temp) pass the reader's raw value 1:1 with the old scale", ok && TR_FMT[TR_BOOST].scale == 10 &&
            TR_FMT[TR_OILT].scale == 1 && TR_FMT[TR_KNOCK].scale == 1000); }

    /* ---------------- tr_fill on a synthetic frame ---------------- */
    memset(&f, 0, sizeof f);
    for (i = 0; i < OV_COUNT; ++i) { f.val[i] = 100 + (long)i; f.mn[i] = 50 + (long)i; f.mx[i] = 150 + (long)i; }
    f.fresh = (1u << OV_COUNT) - 1u; f.seen = f.fresh; f.tfresh = 0;
    f.val[OV_BOOST] = 1449; f.tgt[OV_BOOST] = 1001; f.tfresh |= B(OV_BOOST); f.mn[OV_BOOST] = -987; f.mx[OV_BOOST] = 2135;
    f.val[OV_OIL_TEMP] = 1104; f.mn[OV_OIL_TEMP] = -55; f.mx[OV_OIL_TEMP] = 1129;
    f.val[OV_LAMBDA] = 856; f.tgt[OV_LAMBDA] = 1000; f.tfresh |= B(OV_LAMBDA);
    f.val[OV_ACC_LAT] = -105; f.mn[OV_ACC_LAT] = -105; f.mx[OV_ACC_LAT] = 44;
    f.val[OV_MAF] = 6125; f.val[OV_PEAK_BOOST] = 1832;
    f.val[OV_OIL_PRESS] = 312; f.val[OV_RPM] = 4250; f.val[OV_GEAR] = 4;
    tr_fill(TR_BOOST, &f, &r);
    CHECK("boost 14.4 psi (x10), target 10.0, range -9.8 .. 21.3", r.show && r.actOk && r.act == 144 && r.scale == 10 &&
          r.hasT && r.tgtOk && r.tgt == 100 && r.seen && r.lo == -98 && r.hi == 213);
    tr_fill(TR_OILT, &f, &r);   CHECK("oil temp 110 C (whole), range -6 .. 112 (floor)", r.actOk && r.act == 110 && r.scale == 1 && r.lo == -6 && r.hi == 112 && !r.hasT);
    tr_fill(TR_OILP, &f, &r);   CHECK("oil pressure 3.12 bar, NO target cell", r.actOk && r.act == 312 && r.scale == 100 && !r.hasT);
    tr_fill(TR_RPM, &f, &r);    CHECK("rpm 4250, no target", r.actOk && r.act == 4250 && !r.hasT && r.scale == 1);
    tr_fill(TR_LAMBDA, &f, &r); CHECK("lambda 0.86 (x100, rounded), target 1.00", r.actOk && r.act == 86 && r.scale == 100 && r.hasT && r.tgtOk && r.tgt == 100);
    tr_fill(TR_ACC_LAT, &f, &r);CHECK("sideways -0.11 g (rounded away from 0), range -0.11 .. 0.04", r.act == -11 && r.scale == 100 && r.lo == -11 && r.hi == 4);
    tr_fill(TR_MAF, &f, &r);    CHECK("air mass 613 kg/h (rounded)", r.act == 613 && r.scale == 1);
    tr_fill(TR_GEAR, &f, &r);   CHECK("gear 4", r.actOk && r.act == 4 && r.scale == 1);
    tr_fill(TR_PEAK_BOOST, &f, &r); CHECK("peak boost 18.3 psi, no min/max of its own", r.actOk && r.act == 183 && r.scale == 10 && !r.seen && !r.hasT);
    f.val[OV_PEDAL] = 732; f.mn[OV_PEDAL] = 150; f.mx[OV_PEDAL] = 885;
    tr_fill(TR_PEDAL, &f, &r);  CHECK("pedal 73 % (deci 732 rounded), range 15 .. 89, no target", r.actOk && r.act == 73 && r.scale == 1 && !r.hasT && r.seen && r.lo == 15 && r.hi == 89);
    { unsigned w = 0, t = 0, x = 0; unsigned char one[1] = { TR_PEDAL }; tr_want(one, 1, &w, &t, &x);
      CHECK("a Pedal % row wants exactly the pedal value", w == B(OV_PEDAL) && t == 0 && x == 0); }
    tr_fill(TR_AFR, &f, &r);    CHECK("target not fresh -> target cell '--' (hasT, !tgtOk)", r.hasT && !r.tgtOk);
    f.fresh &= ~B(OV_TORQUE); f.seen &= ~B(OV_TORQUE);
    tr_fill(TR_TORQUE, &f, &r); CHECK("value not fresh / never seen -> not ok, no range", !r.actOk && !r.seen && r.show);
    tr_fill(TR_EMPTY, &f, &r);  CHECK("empty row hidden", !r.show);
    tr_fill(99u, &f, &r);       CHECK("out-of-range index hidden", !r.show);

    /* ---------------- knock cells + Knock max ---------------- */
    memset(&f, 0, sizeof f);
    for (i = 0; i < 8; ++i) { f.knock_mVms[i] = 100 * (int)i; f.misfire[i] = (int)i; f.knock_mn[i] = -1; f.knock_mx[i] = -1; }
    f.knock_fresh = 0x3F; f.misfire_fresh = 0x3F; f.cyl_absent = 0xC0;
    f.knock_mn[2] = 50; f.knock_mx[2] = 900; f.knock_mn[4] = 20; f.knock_mx[4] = 700;
    f.knock_mn[7] = 1; f.knock_mx[7] = 9999;                 /* absent cylinder: must not count */
    tr_fill(TR_KNOCK, &f, &r); CHECK("knock max = worst present cylinder (0.500), scale 1000", r.actOk && r.act == 500 && r.scale == 1000);
    CHECK("knock max range across present cylinders 0.020 .. 0.900", r.seen && r.lo == 20 && r.hi == 900);
    { int kk, mm, lo, hi;
      tr_knock_cell(&f, 3, &kk, &mm, &lo, &hi); CHECK("knock cell 4: 0.300, 3 misfires", kk == 300 && mm == 3);
      tr_knock_cell(&f, 6, &kk, &mm, &lo, &hi); CHECK("knock cell 7 on a six-cylinder: absent (-2)", kk == -2 && mm == -2);
      f.knock_fresh = 0x3E; f.misfire_fresh = 0x3D;
      tr_knock_cell(&f, 0, &kk, &mm, &lo, &hi); CHECK("knock cell 1 not fresh -> -1, misfire 1 still 0", kk == -1 && mm == 0);
      tr_knock_cell(&f, 1, &kk, &mm, &lo, &hi); CHECK("misfire 2 not fresh -> -1", kk == 100 && mm == -1);
      f.knock_fresh = 0; tr_fill(TR_KNOCK, &f, &r); CHECK("no fresh knock -> Knock max '--', range kept", !r.actOk && r.seen);
      f.knock_fresh = 0xFF; f.misfire_fresh = 0xFF; f.cyl_absent = 0;
      tr_knock_cell(&f, 7, &kk, &mm, &lo, &hi); CHECK("V8: knock cell 8 = 0.700, range 0.001 .. 9.999", kk == 700 && mm == 7 && lo == 1 && hi == 9999);
      tr_fill(TR_KNOCK, &f, &r); CHECK("V8: knock max over eight cylinders (0.700)", r.actOk && r.act == 700 && r.hi == 9999); }

    /* ---------------- tr_want ---------------- */
    { unsigned w = 0, t = 0, x = 0;
      tr_want(TR_DEFAULTS, TR_ROWS, &w, &t, &x);
      CHECK("default rows: want = their 12 values", w == (B(OV_BOOST) | B(OV_IAT) | B(OV_AFR) | B(OV_RAIL) | B(OV_TIMING) | B(OV_KNOCK_RETARD) |
            B(OV_TORQUE) | B(OV_RPM) | B(OV_POWER) | B(OV_COOLANT) | B(OV_OIL_PRESS) | B(OV_OIL_TEMP)));
      CHECK("default rows: targets of boost, AFR, rail, timing, torque, power, coolant", t == (B(OV_BOOST) | B(OV_AFR) | B(OV_RAIL) | B(OV_TIMING) |
            B(OV_TORQUE) | B(OV_POWER) | B(OV_COOLANT)) && x == 0);
      gauge_slots_reset(slot, TR_DEFAULTS, TR_ROWS); slot[5] = TR_KNOCK; slot[6] = TR_EMPTY; slot[7] = TR_LAMBDA;
      w = t = x = 0; tr_want(slot, TR_ROWS, &w, &t, &x);
      CHECK("Knock max row -> knock extras; empty row -> nothing; lambda + its target", (x & OWL_X_KNOCK) && !(w & B(OV_KNOCK_RETARD)) &&
            !(w & B(OV_TORQUE)) && (w & B(OV_LAMBDA)) && (t & B(OV_LAMBDA))); }

    /* ---------------- moves, Change over the longer list ---------------- */
    gauge_slots_reset(slot, TR_DEFAULTS, TR_ROWS);
    k = tr_move(slot, 0, -1);  CHECK("move up at top = no-op", k == 0 && slot[0] == TR_BOOST);
    k = tr_move(slot, 11, 1);  CHECK("move down at bottom = no-op", k == 11 && slot[11] == TR_OILT);
    k = tr_move(slot, 2, -1);  CHECK("move up swaps with the row above", k == 1 && slot[1] == TR_AFR && slot[2] == TR_IAT);
    k = tr_move(slot, 5, 1);   CHECK("move down crosses into the right group", k == 6 && slot[6] == TR_RETARD && slot[5] == TR_TORQUE);
    gauge_slot_cycle(slot, 0, TR_ROWS, TR_CAT);  CHECK("change value cycles the catalogue", slot[0] == TR_IAT);
    slot[3] = TR_TRANS; gauge_slot_cycle(slot, 3, TR_ROWS, TR_CAT);
    CHECK("Change goes on after Trans temp (15) to the added entries (16 Road speed)", slot[3] == TR_SPEED);
    slot[3] = TR_PEAK_BOOST; gauge_slot_cycle(slot, 3, TR_ROWS, TR_CAT);
    CHECK("Change goes on after Peak boost (29) to Pedal % (30)", slot[3] == TR_PEDAL);
    gauge_slot_cycle(slot, 3, TR_ROWS, TR_CAT);
    CHECK("Change wraps after the last entry (30 Pedal %) to 0 Boost", slot[3] == TR_BOOST);
    { unsigned n = 0; slot[3] = TR_BOOST; do { gauge_slot_cycle(slot, 3, TR_ROWS, TR_CAT); ++n; } while (slot[3] != TR_BOOST && n < 100);
      CHECK("a full Change cycle visits 31 entries", n == 31); }

    /* ---------------- prefs: old files, own / menu fallback ---------------- */
    wr(old, "0 1 2 3 4 5 6 7 8 9 10 11\n");
    CHECK("an old rows.prefs (defaults) loads", gauge_prefs_load(old, back, TR_DEFAULTS, TR_ROWS, TR_CAT) == 1 && !memcmp(back, TR_DEFAULTS, TR_ROWS));
    wr(old, "15 13 14 12 0 1 2 3 4 5 6 7\n");
    CHECK("an old rows.prefs with Trans temp / Knock max / (empty) / Battery loads unchanged",
          gauge_prefs_load(old, back, TR_DEFAULTS, TR_ROWS, TR_CAT) == 1 && back[0] == TR_TRANS && back[1] == TR_KNOCK && back[2] == TR_EMPTY && back[3] == TR_BATT);
    wr(old, "29 16 0 1 2 3 4 5 6 7 8 9\n");
    CHECK("a new rows.prefs with entries 16..29 loads", gauge_prefs_load(old, back, TR_DEFAULTS, TR_ROWS, TR_CAT) == 1 && back[0] == TR_PEAK_BOOST && back[1] == TR_SPEED);
    wr(old, "30 16 0 1 2 3 4 5 6 7 8 9\n");
    CHECK("a rows.prefs with entry 30 (Pedal %) loads", gauge_prefs_load(old, back, TR_DEFAULTS, TR_ROWS, TR_CAT) == 1 && back[0] == TR_PEDAL);
    wr(old, "31 1 2 3 4 5 6 7 8 9 10 11\n");
    CHECK("an entry beyond the catalogue -> defaults", gauge_prefs_load(old, back, TR_DEFAULTS, TR_ROWS, TR_CAT) == 0 && !memcmp(back, TR_DEFAULTS, TR_ROWS));
    /* full screen: LOAD menu file -> own file -> defaults; SAVE own file + menu file when its folder exists */
    { char mdir[512], mfile[512], odir[512], ofile[512], gone[512], gfile[512];
      unsigned char fs[TR_ROWS], mn[TR_ROWS];
      snprintf(mdir, sizeof mdir, "%s/TuningOwl", dir);   snprintf(mfile, sizeof mfile, "%s/rows.prefs", mdir);
      snprintf(odir, sizeof odir, "%s/TuningOwlFS", dir); snprintf(ofile, sizeof ofile, "%s/rows.prefs", odir);
      snprintf(gone, sizeof gone, "%s/NoMenuApp", dir);   snprintf(gfile, sizeof gfile, "%s/rows.prefs", gone);
      mkdir(mdir, 0755); mkdir(odir, 0755); remove(mfile); remove(ofile); remove(gfile); rmdir(gone);
      CHECK("FS: neither file -> defaults (0)", tr_prefs_load_fs(ofile, mfile, back) == 0 && !memcmp(back, TR_DEFAULTS, TR_ROWS));
      wr(ofile, "11 10 9 8 7 6 5 4 3 2 1 0\n");
      CHECK("FS: menu file missing -> own file (1)", tr_prefs_load_fs(ofile, mfile, back) == 1 && back[0] == 11 && back[11] == 0);
      wr(mfile, "0 1 2 3 4 5 6 7 8 9 10 13\n");
      CHECK("FS: menu file first (2), even when the own file exists", tr_prefs_load_fs(ofile, mfile, back) == 2 && back[11] == TR_KNOCK);
      /* both installed: a change in full screen is seen by the menu-page app */
      gauge_slots_reset(fs, TR_DEFAULTS, TR_ROWS); fs[0] = TR_GEAR; fs[11] = TR_PEAK_BOOST;
      CHECK("FS both installed: save writes own + menu file (3)", tr_prefs_save_fs(ofile, mfile, mdir, fs) == 3);
      CHECK("FS both installed: the menu-page app loads the full-screen change",
            gauge_prefs_load(mfile, mn, TR_DEFAULTS, TR_ROWS, TR_CAT) == 1 && !memcmp(mn, fs, TR_ROWS));
      CHECK("FS both installed: own file holds the same choice", gauge_prefs_load(ofile, back, TR_DEFAULTS, TR_ROWS, TR_CAT) == 1 && !memcmp(back, fs, TR_ROWS));
      /* and a change in the menu-page app is seen by the full-screen app */
      mn[3] = TR_LAMBDA; gauge_prefs_save(mfile, mn, TR_ROWS);
      CHECK("FS both installed: a menu-page change is seen by the full-screen app", tr_prefs_load_fs(ofile, mfile, back) == 2 && back[3] == TR_LAMBDA);
      /* menu-page app not installed: its folder is absent */
      fs[1] = TR_SPEED;
      CHECK("FS alone: save writes only the own file (1), folder not created", tr_prefs_save_fs(ofile, gfile, gone, fs) == 1);
      { struct stat sb; CHECK("FS alone: the menu-page app's folder still absent", stat(gone, &sb) != 0); }
      CHECK("FS alone: the choice survives through the own file", tr_prefs_load_fs(ofile, gfile, back) == 1 && !memcmp(back, fs, TR_ROWS));
      wr(mfile, "garbage\n");
      CHECK("FS: unreadable menu file -> own file", tr_prefs_load_fs(ofile, mfile, back) == 1 && back[1] == TR_SPEED); }
    snprintf(nm, sizeof nm, "%s", TR_NAME[TR_ACC_LONG]); CHECK("customise text of a new entry", !strcmp(nm, "Accel forward g"));

    printf(fails ? "\n%d PASS, %d FAILED\n" : "\n%d PASS\nALL CHECKS PASSED\n", passes, fails);
    return fails ? 1 : 0;
}
