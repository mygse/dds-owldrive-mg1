/* trackdial_render.c — per-app frame mapping for the graphical TrackOwl (perf cluster). Picks the
 * track_frame field + validity bit per CATALOG sensor (TD_CAT = 17); the literal-divisor step/format math
 * is in the GENERATED trackdial_tables.c (build/gauge_dial_gen.py). Integer-only. The plugin calls
 * compute() with a CATALOG index (the sensor the user assigned to a tile), not a tile index. Catalog order =
 * TD_NAMES: BOOST,RPM,SPEED,OILPRESS,COOLANT,TRANS,INTAKE,AFR,RAIL,LOAD,THROTTLE,TIMING,G FORCE,FUEL ST,FUEL LT,PEAK BOOST,OIL TEMP. */
#include "trackdial_render.h"
#include "trackdial_tables.h"
#include <stdio.h>

static long td_raw(const track_frame *f, unsigned i) {
    switch (i) {
        case 0:  return (long)f->boost_cpsi;   /* BOOST (centi-psi) */
        case 1:  return (long)f->rpm;          /* RPM */
        case 2:  return (long)f->speed_kph;    /* SPEED (km/h) */
        case 3:  return (long)f->oilp_cbar;    /* OIL PRESS (centi-bar) */
        case 4:  return (long)f->cool_dC;      /* COOLANT (deci-C) */
        case 5:  return (long)f->trans_dC;     /* TRANS (deci-C) */
        case 6:  return (long)f->iat_dC;       /* INTAKE (deci-C) */
        case 7:  return (long)f->afr_x100;     /* AFR (x100) */
        case 8:  return (long)f->rail_cbar;    /* RAIL (centi-bar) */
        case 9:  return (long)f->load_pct_x10; /* LOAD (deci-%) */
        case 10: return (long)f->tps_pct_x10;  /* THROTTLE (deci-%) */
        case 11: return (long)f->timing_ddeg;  /* TIMING (deci-deg) */
        case 12: return (long)f->long_mg;      /* G FORCE (milli-g, from the speed derivative) */
        case 13: return (long)f->stft_pct_x10; /* FUEL ST (deci-%) */
        case 14: return (long)f->ltft_pct_x10; /* FUEL LT (deci-%) */
        case 16: return (long)f->oilt_dC;      /* OIL TEMP (deci-C) */
        default: return (long)f->boost_peak_cpsi; /* 15 PEAK BOOST (centi-psi, session) */
    }
}
static const unsigned td_bit[TD_CAT] = {
    TD_BOOST, TD_RPM, TD_SPEED, TD_OILP, TD_COOL, TD_TRANS, TD_IAT, TD_AFR,
    TD_RAIL, TD_LOAD, TD_TPS, TD_TIMING,
    TD_SPEED /* g needs speed */, TD_STFT, TD_LTFT, TD_BOOST /* peak */, TD_OILT };

int trackdial_compute(const track_frame *f, unsigned i, unsigned *step, char *txt, unsigned cap) {
    if (i >= (unsigned)TD_CAT) { *step = 0; if (cap) txt[0] = 0; return 0; }
    if (!(f->connected && (f->valid & (1u << td_bit[i])))) {
        *step = 0;
        snprintf(txt, cap, "--");
        return 0;
    }
    long raw = td_raw(f, i);
    *step = td_step(raw, i);
    td_fmt(txt, cap, raw, i);
    return 1;
}
