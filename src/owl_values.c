/* owl_values.c — the shared value catalogue (see owl_values.h).
 * Bar ranges come from the existing tables where the value exists there:
 *   trackdial_tables.c td_step (Track Owl): boost -15..30 psi, rpm 0..7000, speed 0..300, oil press 0..7 bar,
 *   coolant 0..130, gearbox 0..150, intake -20..80, AFR 10..20, rail 0..350 bar, load / throttle 0..100 %,
 *   timing -10..40, acceleration -1..+1 g, fuel trims -25..25 %, oil temp 0..150;
 *   fs/fs_screens.c TR[] (Tuning Owl FS): knock retard -8..2 deg, torque 0..800 Nm, power 0..600 hp, battery 10..16 V.
 * New ones: gear 0..8, lambda 0.70..1.30, air mass 0..1000 kg/h, cams -60..60 deg, ambient 800..1100 hPa,
 * accelerator pedal 0..100 % (2026-12-21).
 * The list below is the ONE place each range lives: the table and ov_step() are both generated from it, so the
 * divisions in ov_step() are by literal constants (no run-time divisor, no __aeabi_idiv). */
#include "owl_values.h"
#include <stdio.h>

#define N OV_NONE
/*      id               long name          short        unit     per dec  lo     hi     cold  hot   tgt */
#define OV_LIST(X) \
    X(OV_RPM,          "Engine speed",    "RPM",       "rpm",      1, 0,     0,  7000,    N, 6500, 0) \
    X(OV_SPEED,        "Road speed",      "SPEED",     "km/h",     1, 0,     0,   300,    N,    N, 0) \
    X(OV_GEAR,         "Gear",            "GEAR",      "",         1, 0,     0,     8,    N,    N, 0) \
    X(OV_BOOST,        "Boost",           "BOOST",     "psi",    100, 1, -1500,  3000,    N,    N, 1) \
    X(OV_PEAK_BOOST,   "Peak boost",      "PEAK BST",  "psi",    100, 1, -1500,  3000,    N,    N, 0) \
    X(OV_IAT,          "Intake temp",     "INTAKE",    "C",       10, 0,  -200,   800,    N,    N, 0) \
    X(OV_MAF,          "Air mass",        "AIR MASS",  "kg/h",    10, 0,     0, 10000,    N,    N, 0) \
    X(OV_THROTTLE,     "Throttle",        "THROTTLE",  "%",       10, 0,     0,  1000,    N,    N, 0) \
    X(OV_LOAD,         "Engine load",     "LOAD",      "%",       10, 0,     0,  1000,    N,    N, 0) \
    X(OV_AMBIENT,      "Ambient press",   "AMBIENT",   "hPa",      1, 0,   800,  1100,    N,    N, 0) \
    X(OV_AFR,          "AFR",             "AFR",       "",       100, 2,  1000,  2000,    N,    N, 1) \
    X(OV_LAMBDA,       "Lambda",          "LAMBDA",    "",      1000, 2,   700,  1300,    N,    N, 1) \
    X(OV_RAIL,         "Rail pressure",   "RAIL",      "bar",     10, 0,     0,  3500,    N,    N, 1) \
    X(OV_STFT,         "Fuel trim short", "FUEL ST",   "%",       10, 1,  -250,   250,    N,    N, 0) \
    X(OV_LTFT,         "Fuel trim long",  "FUEL LT",   "%",       10, 1,  -250,   250,    N,    N, 0) \
    X(OV_TIMING,       "Timing",          "TIMING",    "deg",     10, 1,  -100,   400,    N,    N, 1) \
    X(OV_KNOCK_RETARD, "Knock retard",    "KNOCK RET", "deg",     10, 1,   -80,    20,    N,    N, 0) \
    X(OV_TORQUE,       "Torque",          "TORQUE",    "Nm",      10, 0,     0,  8000,    N,    N, 1) \
    X(OV_POWER,        "Power",           "POWER",     "hp",       1, 0,     0,   600,    N,    N, 1) \
    X(OV_COOLANT,      "Coolant",         "COOLANT",   "C",       10, 0,     0,  1300,  700, 1150, 1) \
    X(OV_OIL_TEMP,     "Oil temp",        "OIL TEMP",  "C",       10, 0,     0,  1500,  700, 1250, 0) \
    X(OV_OIL_PRESS,    "Oil pressure",    "OIL PRESS", "bar",    100, 1,     0,   700,    N,    N, 0) \
    X(OV_TRANS,        "Gearbox temp",    "TRANS",     "C",       10, 0,     0,  1500,  600, 1100, 0) \
    X(OV_BATTERY,      "Battery",         "BATTERY",   "V",      100, 1,  1000,  1600,    N,    N, 0) \
    X(OV_ACC_LONG,     "Acceleration",    "LONG G",    "g",     1000, 2, -1000,  1000,    N,    N, 0) \
    X(OV_ACC_LAT,      "Lateral accel",   "LAT G",     "g",     1000, 2, -1000,  1000,    N,    N, 0) \
    X(OV_CAM_IN,       "Intake cam",      "CAM IN",    "deg",    100, 1, -6000,  6000,    N,    N, 0) \
    X(OV_CAM_EX,       "Exhaust cam",     "CAM EX",    "deg",    100, 1, -6000,  6000,    N,    N, 0) \
    X(OV_PEDAL,        "Accelerator pedal", "PEDAL",   "%",       10, 0,     0,  1000,    N,    N, 0)

#define OV_ROW(id, nm, sn, un, per, dec, lo, hi, cold, hot, tg) \
    [id] = { nm, sn, un, per, dec, lo, hi, cold, hot, tg },
const ov_def_t OV_DEF[OV_COUNT] = { OV_LIST(OV_ROW) };

/* every id of the enum has a row: a missing one would leave a NULL name (checked by the host test) */

/* rounded |v| / 10^k for k = 0..3, literal divisors only */
static unsigned long rdiv10(unsigned long v, int k) {
    switch (k) {
    case 1:  return (v + 5u) / 10u;
    case 2:  return (v + 50u) / 100u;
    case 3:  return (v + 500u) / 1000u;
    default: return v;
    }
}
static int digits_of(int per) { return per >= 1000 ? 3 : per >= 100 ? 2 : per >= 10 ? 1 : 0; }

void ov_format(char *b, unsigned cap, unsigned id, long raw, int with_unit) {
    const ov_def_t *d; unsigned long a, q; int pd, dec; const char *sg; const char *u; const char *sp;
    if (!b || !cap) return;
    b[0] = 0;
    if (id >= (unsigned)OV_COUNT) return;
    d = &OV_DEF[id];
    pd = digits_of(d->per); dec = d->dec < 0 ? 0 : d->dec > pd ? pd : d->dec;
    a = raw < 0 ? (unsigned long)(-(raw + 1)) + 1u : (unsigned long)raw;     /* |raw| without overflow */
    q = rdiv10(a, pd - dec);                                                  /* |value| in units of 10^-dec */
    sg = (raw < 0 && q) ? "-" : "";
    u = (with_unit && d->unit[0]) ? d->unit : ""; sp = u[0] ? " " : "";
    switch (dec) {
    case 1:  snprintf(b, cap, "%s%lu.%01lu%s%s", sg, q / 10u, q % 10u, sp, u); break;
    case 2:  snprintf(b, cap, "%s%lu.%02lu%s%s", sg, q / 100u, q % 100u, sp, u); break;
    case 3:  snprintf(b, cap, "%s%lu.%03lu%s%s", sg, q / 1000u, q % 1000u, sp, u); break;
    default: snprintf(b, cap, "%s%lu%s%s", sg, q, sp, u); break;
    }
}

#define OV_STEP_CASE(id, nm, sn, un, per, dec, lo, hi, cold, hot, tg) \
    case id: { long n = raw - (lo); if (n < 0) n = 0; if (n > (hi) - (lo)) n = (hi) - (lo); \
               return (unsigned)(((unsigned long)n * s + (unsigned long)((hi) - (lo)) / 2u) / (unsigned long)((hi) - (lo))); }

unsigned ov_step(unsigned id, long raw, unsigned steps) {
    const unsigned long s = steps > 10000u ? 10000u : steps;
    switch (id) {
    OV_LIST(OV_STEP_CASE)
    default: return 0;
    }
}
