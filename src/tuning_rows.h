#ifndef TUNING_ROWS_H
#define TUNING_ROWS_H
/* TuningOwl row catalogue + customisation (redesign 2026-11-30, the project notes 13).
 * The main page has TR_ROWS rows (0..5 left group, 6..11 right group). Each row shows one catalogue value
 * (TR_*), chosen and ordered by the user on the Customise page and persisted with gauge_prefs.
 * Pure C, header-only, host-tested (tuning_rows_test_main.c). Integer-only, literal divisors only. */
#include "tuning_data.h"

#ifdef __cplusplus
extern "C" {
#endif

enum { TR_BOOST, TR_IAT, TR_AFR, TR_RAIL, TR_TIMING, TR_RETARD, TR_TORQUE, TR_RPM, TR_HP, TR_COOL,
       TR_OILP, TR_OILT, TR_BATT, TR_KNOCK, TR_EMPTY, TR_CAT };
enum { TR_ROWS = 12 };

static const char *const TR_NAME[TR_CAT] = {
    "Boost psi", "Intake temp C", "AFR", "Rail bar", "Timing deg", "Knock retard", "Torque Nm", "RPM",
    "HP est", "Coolant C", "Oil press bar", "Oil temp C", "Battery V", "Knock max", "(empty)" };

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

static void tr_mm(tr_row *r, const mm_t *m) { r->seen = m->seen; r->lo = m->lo; r->hi = m->hi; }

/* Fill *r for catalogue value idx from frame f. Same arithmetic as the fixed page it replaces. */
static void tr_fill(unsigned idx, const tuning_frame *f, tr_row *r) {
    int v = (int)f->valid;
    int f4000 = (v & (1 << TS_4000)) != 0, ff02c = (v & (1 << TS_F02C)) != 0;
    int ff075 = (v & (1 << TS_F075)) != 0, oil_ok = ff02c || ff075;
    r->show = 1; r->hasT = 0; r->tgtOk = 0; r->tgt = 0; r->actOk = 0; r->act = 0;
    r->seen = 0; r->lo = 0; r->hi = 0; r->scale = 1;
    switch (idx) {
    case TR_BOOST: { int baro = f->baro_hpa > 0 ? f->baro_hpa : 1013;          /* hPa gauge -> psi*10 */
        r->hasT = 1; r->tgtOk = (v & (1 << TS_4AB0)) != 0; r->tgt = (f->boost_tgt_hpa - baro) * 29 / 200;
        r->actOk = (v & (1 << TS_4205)) != 0;              r->act = (f->boost_act_hpa - baro) * 29 / 200;
        r->seen = f->mm[MM_BOOST].seen; r->lo = (f->mm[MM_BOOST].lo - baro) * 29 / 200;
        r->hi = (f->mm[MM_BOOST].hi - baro) * 29 / 200; r->scale = 10; break; }
    case TR_IAT:    r->actOk = f4000; r->act = f->iat_dC; tr_mm(r, &f->mm[MM_IAT]); r->scale = 10; break;
    case TR_AFR:    r->hasT = 1; r->tgtOk = (v & (1 << TS_4704)) != 0; r->tgt = f->afr_tgt_x100;
                    r->actOk = (v & (1 << TS_5640)) != 0; r->act = f->afr_act_x100;
                    tr_mm(r, &f->mm[MM_AFR]); r->scale = 100; break;
    case TR_RAIL:   r->hasT = 1; r->tgtOk = (v & (1 << TS_56C1)) != 0; r->tgt = f->rail_tgt_dbar;
                    r->actOk = (v & (1 << TS_5658)) != 0; r->act = f->rail_act_dbar;
                    tr_mm(r, &f->mm[MM_RAIL]); r->scale = 10; break;
    case TR_TIMING: r->hasT = 1; r->tgtOk = (v & (1 << TS_59FD)) != 0; r->tgt = f->timing_tgt_ddeg;
                    r->actOk = f4000; r->act = f->timing_act_ddeg;
                    tr_mm(r, &f->mm[MM_TIMING]); r->scale = 10; break;
    case TR_RETARD: r->actOk = (v & (1 << TS_554A)) != 0; r->act = f->retard_ddeg;
                    tr_mm(r, &f->mm[MM_RETARD]); r->scale = 10; break;
    case TR_TORQUE: r->hasT = 1; r->tgtOk = f4000; r->tgt = f->torque_tgt_dNm;
                    r->actOk = (v & (1 << TS_5717)) != 0; r->act = f->torque_act_dNm;
                    tr_mm(r, &f->mm[MM_TORQUE]); r->scale = 10; break;
    case TR_RPM:    r->actOk = f4000; r->act = (int)f->rpm; tr_mm(r, &f->mm[MM_RPM]); break;
    case TR_HP:     r->hasT = 1; r->tgtOk = f4000; r->tgt = f->hp_tgt;
                    r->actOk = ((v & (1 << TS_5717)) != 0) && f4000; r->act = f->hp_act;
                    tr_mm(r, &f->mm[MM_HP]); break;
    case TR_COOL:   r->hasT = 1; r->tgtOk = (v & (1 << TS_4310)) != 0; r->tgt = f->cool_tgt_dC;
                    r->actOk = f4000; r->act = f->cool_act_dC; tr_mm(r, &f->mm[MM_COOL]); r->scale = 10; break;
    case TR_OILP:   r->hasT = 1; r->tgtOk = ff02c; r->tgt = f->oilp_tgt_cbar;
                    r->actOk = oil_ok; r->act = f->oilp_act_cbar; tr_mm(r, &f->mm[MM_OILP]); r->scale = 100; break;
    case TR_OILT:   r->actOk = oil_ok; r->act = f->oilt_C; tr_mm(r, &f->mm[MM_OILT]); break;
    case TR_BATT:   r->actOk = f4000; r->act = f->batt_cV; r->scale = 100; break;
    case TR_KNOCK: { int i, mx = -1, lo = 0, hi = 0, seen = 0;                 /* worst cylinder, V*ms */
        for (i = 0; i < 8; ++i) {
            const mm_t *m = &f->mm[TUNING_MM_KN(i)];
            if (f->cyl_absent & (1u << i)) continue;
            if (f->knock_mVms[i] > mx) mx = f->knock_mVms[i];
            if (m->seen) {
                if (!seen || m->lo < lo) lo = m->lo;
                if (!seen || m->hi > hi) hi = m->hi;
                seen = 1;
            }
        }
        r->actOk = f4000 && mx >= 0; r->act = mx; r->seen = seen; r->lo = lo; r->hi = hi; r->scale = 1000; break; }
    default: r->show = 0; break;                                               /* TR_EMPTY / out of range */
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

#ifdef __cplusplus
}
#endif
#endif
