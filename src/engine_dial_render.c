/* engine_dial_render.c — pure-C gauge mapping for the graphical EngineOwl. Maps a live engine_frame to a
 * fill-bar STEP + value text for any sensor in the CATALOG (ED_CAT = 12). The per-sensor step + value
 * formatting (with LITERAL divisors, no runtime __aeabi_idiv) live in the GENERATED engine_dial_tables.c
 * (build/gauge_dial_gen.py); here we only pick the backing frame field (ed_raw) and the validity bit
 * (ed_bit) — the parts that touch engine_frame. Integer-only. The plugin calls compute() with a CATALOG
 * index (the sensor the user assigned to a tile), not a tile index. Catalog order = ED_NAMES in
 * engine_dial_tables.h: RPM,BOOST,OILTEMP,OILPRESS,COOLANT,INTAKE,TIMING,LAMBDA,THROTTLE,MAF,TORQUE,BATTERY.
 * Shared by libEngineOwl.cpp and engine_dial_test_main.c. */
#include "engine_dial_render.h"
#include "engine_dial_tables.h"
#include <stdio.h>

/* the raw engine_frame field backing catalog sensor i (decoded + published by engine_data.c) */
static long ed_raw(const engine_frame *f, unsigned i) {
    switch (i) {
        case 0:  return (long)f->rpm;          /* RPM */
        case 1:  return (long)f->map_kpa;      /* BOOST = MAP abs kPa */
        case 2:  return (long)f->oilt_C;       /* OIL TEMP (C) */
        case 3:  return (long)f->oilp_hpa;     /* OIL PRESS (hPa) */
        case 4:  return (long)f->cool_dC;      /* COOLANT (deci-C) */
        case 5:  return (long)f->iat_dC;       /* INTAKE AIR (deci-C) */
        case 6:  return (long)f->timing_ddeg;  /* TIMING (deci-deg) */
        case 7:  return (long)f->lam_mlam;     /* LAMBDA (milli-lambda) */
        case 8:  return (long)f->tps_pct_x10;  /* THROTTLE (deci-%) */
        case 9:  return (long)f->maf_dkgh;     /* MAF (deci-kg/h) */
        case 10: return (long)f->torque_nm;    /* TORQUE (Nm) */
        default: return (long)f->batt_cV;      /* 11 BATTERY (centi-V) */
    }
}
/* which frame.valid bit gates catalog sensor i (all 0x4000-block sensors share EG_4000) */
static const unsigned ed_bit[ED_CAT] = {
    EG_4000, EG_MAP, EG_F02C, EG_F02C, EG_4000, EG_4000, EG_4000, EG_LAM,
    EG_4000, EG_4000, EG_4000, EG_4000 };

int engine_dial_compute(const engine_frame *f, unsigned i, unsigned *step, char *txt, unsigned cap) {
    if (i >= (unsigned)ED_CAT) { *step = 0; if (cap) txt[0] = 0; return 0; }
    if (!(f->connected && (f->valid & (1u << ed_bit[i])))) {
        *step = 0;
        snprintf(txt, cap, "--");
        return 0;
    }
    long raw = ed_raw(f, i);
    *step = ed_step(raw, i);        /* 0..ED_STEPS, via generated literal-divisor code */
    ed_fmt(txt, cap, raw, i);
    return 1;
}
