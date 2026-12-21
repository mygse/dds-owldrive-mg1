#ifndef TUNING_ROWS_H
#define TUNING_ROWS_H
/* TuningOwl row catalogue + customisation (redesign 2026-11-30, the project notes 13; shared reader 2026-12-20, package 29).
 * The main page has TR_ROWS rows (0..5 left group, 6..11 right group). Each row shows one catalogue value
 * (TR_*), chosen and ordered by the user on the Customise page and persisted with gauge_prefs.
 * Since package 29 the numbers come from the shared reader owl_read (owl_frame, value ids OV_* of owl_values.h);
 * the reader is told what to read with tr_want(). Entries 0..15 keep their numbers AND their display scaling
 * (saved row choices are these numbers); 16..29 were added with the shared value list, 30 (pedal) on 2026-12-21.
 * Pure C, header-only, host-tested (tuning_rows_test_main.c, tuning_owl_test_main.c). Integer-only, literal
 * divisors only. */
#include "owl_read.h"
#include "owl_values.h"
#include "gauge_prefs.h"
#include <sys/stat.h>   /* tr_prefs_save_fs: does the menu-page app's folder exist */

#ifdef __cplusplus
extern "C" {
#endif

enum { TR_BOOST, TR_IAT, TR_AFR, TR_RAIL, TR_TIMING, TR_RETARD, TR_TORQUE, TR_RPM, TR_HP, TR_COOL,
       TR_OILP, TR_OILT, TR_BATT, TR_KNOCK, TR_EMPTY,
       TR_TRANS,        /* after TR_EMPTY on purpose: row choices saved by older versions keep their meaning */
       /* package 29: the rest of the shared value list, appended (never reorder: saved choices are these numbers) */
       TR_SPEED, TR_GEAR, TR_MAF, TR_THROTTLE, TR_LOAD, TR_AMBIENT, TR_LAMBDA, TR_STFT, TR_LTFT,
       TR_ACC_LONG, TR_ACC_LAT, TR_CAM_IN, TR_CAM_EX, TR_PEAK_BOOST,
       TR_PEDAL,        /* 30, 2026-12-21 (Dyno Owl step): accelerator pedal, appended */
       TR_CAT };        /* 31 */
enum { TR_ROWS = 12 };
enum { TR_NO_OV = 0xFF };   /* catalogue entry without a value of its own (Knock max, empty) */

/* Customise list text (menu page) and the FS plain fallback page. */
static const char *const TR_NAME[TR_CAT] = {
    "Boost psi", "Intake temp C", "AFR", "Rail bar", "Timing deg", "Knock retard", "Torque Nm", "RPM",
    "HP est", "Coolant C", "Oil press bar", "Oil temp C", "Battery V", "Knock max", "(empty)", "Trans temp C",
    "Road speed km/h", "Gear", "Air mass kg/h", "Throttle %", "Engine load %", "Ambient hPa", "Lambda",
    "Fuel trim short %", "Fuel trim long %", "Accel forward g", "Accel sideways g", "Intake cam deg",
    "Exhaust cam deg", "Peak boost psi", "Pedal %" };

/* catalogue entry -> shared value id (owl_values.h), TR_NO_OV = none */
static const unsigned char TR_OV[TR_CAT] = {
    OV_BOOST, OV_IAT, OV_AFR, OV_RAIL, OV_TIMING, OV_KNOCK_RETARD, OV_TORQUE, OV_RPM, OV_POWER, OV_COOLANT,
    OV_OIL_PRESS, OV_OIL_TEMP, OV_BATTERY, TR_NO_OV, TR_NO_OV, OV_TRANS,
    OV_SPEED, OV_GEAR, OV_MAF, OV_THROTTLE, OV_LOAD, OV_AMBIENT, OV_LAMBDA, OV_STFT, OV_LTFT,
    OV_ACC_LONG, OV_ACC_LAT, OV_CAM_IN, OV_CAM_EX, OV_PEAK_BOOST, OV_PEDAL };

static const unsigned char TR_DEFAULTS[TR_ROWS] = { TR_BOOST, TR_IAT, TR_AFR, TR_RAIL, TR_TIMING, TR_RETARD,
                                                    TR_TORQUE, TR_RPM, TR_HP, TR_COOL, TR_OILP, TR_OILT };

/* One displayed row: target / actual / session range, all in (value * scale) units. */
typedef struct {
    int show;            /* 0 = empty row (all three columns blank) */
    int hasT, tgtOk, tgt;
    int actOk, act;
    int seen, lo, hi;
    int scale;           /* 1, 10, 100 or 1000 */
} tr_row;

/* Display divisor and scale of a catalogue entry: shown value = raw / div (literal 1/10/100), shown with `scale`.
 * Entries 0..15 keep the scaling they had before package 29 (oil temp in whole degrees, boost in tenths of a psi);
 * 16..30 follow OV_DEF (per / dec), peak boost like boost. mode: 0 = truncate toward zero (the old boost formula),
 * 1 = round half away from zero (as ov_format), 2 = floor (the old oil temperature formula). */
typedef struct { short div, scale, mode, tgt; } tr_fmt_t;
static const tr_fmt_t TR_FMT[TR_CAT] = {
    /* BOOST   */ {10, 10, 0, 1}, /* IAT    */ {1, 10, 0, 0}, /* AFR    */ {1, 100, 0, 1}, /* RAIL */ {1, 10, 0, 1},
    /* TIMING  */ {1, 10, 0, 1},  /* RETARD */ {1, 10, 0, 0}, /* TORQUE */ {1, 10, 0, 1},  /* RPM  */ {1, 1, 0, 0},
    /* HP      */ {1, 1, 0, 1},   /* COOL   */ {1, 10, 0, 1}, /* OILP   */ {1, 100, 0, 0}, /* OILT */ {10, 1, 2, 0},
    /* BATT    */ {1, 100, 0, 0}, /* KNOCK  */ {1, 1000, 0, 0}, /* EMPTY */ {1, 1, 0, 0},  /* TRANS */ {1, 10, 0, 0},
    /* SPEED   */ {1, 1, 1, 0},   /* GEAR   */ {1, 1, 1, 0},  /* MAF    */ {10, 1, 1, 0},  /* THROTTLE */ {10, 1, 1, 0},
    /* LOAD    */ {10, 1, 1, 0},  /* AMBIENT */ {1, 1, 1, 0}, /* LAMBDA */ {10, 100, 1, 1}, /* STFT */ {1, 10, 1, 0},
    /* LTFT    */ {1, 10, 1, 0},  /* ACC_LONG */ {10, 100, 1, 0}, /* ACC_LAT */ {10, 100, 1, 0},
    /* CAM_IN  */ {10, 10, 1, 0}, /* CAM_EX */ {10, 10, 1, 0}, /* PEAK_BOOST */ {10, 10, 0, 0},
    /* PEDAL   */ {10, 1, 1, 0} };

/* raw / div with the entry's rounding; div is 1, 10 or 100 (literal divisors only) */
static int tr_scale(long raw, int div, int mode) {
    long a = raw < 0 ? -raw : raw, q;
    if (div == 10) {
        if (mode == 1) q = (a + 5) / 10;
        else if (mode == 2 && raw < 0) q = (a + 9) / 10;          /* floor of a negative value */
        else q = a / 10;
    } else if (div == 100) {
        if (mode == 1) q = (a + 50) / 100;
        else if (mode == 2 && raw < 0) q = (a + 99) / 100;
        else q = a / 100;
    } else q = a;
    return (int)(raw < 0 ? -q : q);
}

/* Knock data of cylinder i (0..7) for the knock pages and "Knock max": *k knock milli-V*ms, *m misfire count;
 * -1 = no fresh value, -2 = the engine has no such cylinder. *klo / *khi = session lowest / highest (-1 = none). */
static void tr_knock_cell(const owl_frame *f, unsigned i, int *k, int *m, int *klo, int *khi) {
    if (i >= 8u || (f->cyl_absent & (1u << i))) { *k = -2; *m = -2; *klo = -1; *khi = -1; return; }
    *k = ((f->knock_fresh & (1u << i)) && f->knock_mVms[i] >= 0) ? f->knock_mVms[i] : -1;
    *m = ((f->misfire_fresh & (1u << i)) && f->misfire[i] >= 0) ? f->misfire[i] : -1;
    *klo = f->knock_mn[i]; *khi = f->knock_mx[i];
}

/* Fill *r for catalogue value idx from the shared reader's frame f. */
static void tr_fill(unsigned idx, const owl_frame *f, tr_row *r) {
    r->show = 1; r->hasT = 0; r->tgtOk = 0; r->tgt = 0; r->actOk = 0; r->act = 0;
    r->seen = 0; r->lo = 0; r->hi = 0; r->scale = 1;
    if (idx >= (unsigned)TR_CAT || idx == (unsigned)TR_EMPTY) { r->show = 0; return; }
    if (idx == (unsigned)TR_KNOCK) {                                        /* worst cylinder, V*ms */
        int i, mx = -1, lo = 0, hi = 0, seen = 0;
        for (i = 0; i < 8; ++i) {
            int k, m, klo, khi;
            tr_knock_cell(f, (unsigned)i, &k, &m, &klo, &khi);
            if (k == -2) continue;
            if (k > mx) mx = k;
            if (klo >= 0 && khi >= 0) {
                if (!seen || klo < lo) lo = klo;
                if (!seen || khi > hi) hi = khi;
                seen = 1;
            }
        }
        r->actOk = mx >= 0; r->act = mx; r->seen = seen; r->lo = lo; r->hi = hi; r->scale = 1000;
        return;
    }
    {   const unsigned id = TR_OV[idx];
        const tr_fmt_t *fm = &TR_FMT[idx];
        r->scale = fm->scale;
        r->actOk = (f->fresh >> id) & 1u;
        r->act = tr_scale(f->val[id], fm->div, fm->mode);
        if (fm->tgt) {
            r->hasT = 1;
            r->tgtOk = (f->tfresh >> id) & 1u;
            r->tgt = tr_scale(f->tgt[id], fm->div, fm->mode);
        }
        if (id != OV_PEAK_BOOST && ((f->seen >> id) & 1u)) {   /* the peak is itself a maximum: no min / max */
            r->seen = 1;
            r->lo = tr_scale(f->mn[id], fm->div, fm->mode);
            r->hi = tr_scale(f->mx[id], fm->div, fm->mode);
        }
    }
}

/* What the reader must read for rows[0..n): *want = the rows' values, *want_tgt = those whose target is shown,
 * *extras |= OWL_X_KNOCK when a "Knock max" row is among them. Bits are OR-ed in (caller clears). */
static void tr_want(const unsigned char *rows, unsigned n, unsigned *want, unsigned *want_tgt, unsigned *extras) {
    unsigned k;
    for (k = 0; k < n; ++k) {
        const unsigned idx = rows[k];
        if (idx >= (unsigned)TR_CAT) continue;
        if (idx == (unsigned)TR_KNOCK) { *extras |= OWL_X_KNOCK; continue; }
        if (TR_OV[idx] == TR_NO_OV) continue;
        *want |= 1u << TR_OV[idx];
        if (TR_FMT[idx].tgt) *want_tgt |= 1u << TR_OV[idx];
    }
}

/* Move row k one place up (dir < 0) or down (dir > 0) by swapping with its neighbour.
 * Returns the row's new index (unchanged at the ends). */
static unsigned tr_move(unsigned char *slot, unsigned k, int dir) {
    unsigned char t;
    unsigned j;
    if (k >= TR_ROWS) return k;
    if (dir < 0) { if (k == 0) return k; j = k - 1; }
    else         { if (k + 1 >= TR_ROWS) return k; j = k + 1; }
    t = slot[k]; slot[k] = slot[j]; slot[j] = t;
    return j;
}

/* Full-screen app: the two versions share one row choice when both are installed.
 * LOAD: the menu-page app's rows.prefs if it can be read, else the own file, else the defaults.
 * Returns 2 = menu-page app's file, 1 = own file, 0 = defaults. */
static int tr_prefs_load_fs(const char *own, const char *menu, unsigned char *slot) {
    if (gauge_prefs_load(menu, slot, TR_DEFAULTS, (unsigned)TR_ROWS, (unsigned)TR_CAT)) return 2;
    if (gauge_prefs_load(own, slot, TR_DEFAULTS, (unsigned)TR_ROWS, (unsigned)TR_CAT)) return 1;
    return 0;
}
/* SAVE: always the own file, and the menu-page app's file when its folder exists (the folder is never created).
 * Returns bit 0 = own file written, bit 1 = menu-page app's file written. */
static int tr_prefs_save_fs(const char *own, const char *menu, const char *menu_dir, const unsigned char *slot) {
    struct stat sb; int r = 0;
    if (gauge_prefs_save(own, slot, (unsigned)TR_ROWS)) r |= 1;
    if (stat(menu_dir, &sb) == 0 && S_ISDIR(sb.st_mode) && gauge_prefs_save(menu, slot, (unsigned)TR_ROWS)) r |= 2;
    return r;
}

#ifdef __cplusplus
}
#endif
#endif
