#ifndef OWL_VALUES_H
#define OWL_VALUES_H
/* owl_values.h — the shared value catalogue of the Owl apps (2026-12-20, package 29).
 * One number per value that every app (Tuning Owl, Track Owl, ...) and the shared reader (owl_read.c) use.
 * Raw values are fixed-point integers (no floats anywhere); OV_DEF says how to show them.
 * Integer only, no division by a run-time variable (the car's C library has no __aeabi_idiv). */

#ifdef __cplusplus
extern "C" {
#endif

enum { OV_RPM, OV_SPEED, OV_GEAR, OV_BOOST, OV_PEAK_BOOST, OV_IAT, OV_MAF, OV_THROTTLE, OV_LOAD, OV_AMBIENT,
       OV_AFR, OV_LAMBDA, OV_RAIL, OV_STFT, OV_LTFT, OV_TIMING, OV_KNOCK_RETARD, OV_TORQUE, OV_POWER,
       OV_COOLANT, OV_OIL_TEMP, OV_OIL_PRESS, OV_TRANS, OV_BATTERY, OV_ACC_LONG, OV_ACC_LAT, OV_CAM_IN, OV_CAM_EX,
       OV_PEDAL,     /* 28, added 2026-12-21 (Dyno Owl step): accelerator pedal, raw as the engine unit reports it */
       OV_COUNT };   /* 29; NEVER reorder: apps save these numbers; only append */

/* "no limit" for cold / hot */
#define OV_NONE (-2147483647L - 1L)

/* Raw units:
 *   rpm | km/h | gear 1..8 | boost + peak boost centi-psi (gauge pressure) | temperatures deci-degC |
 *   air mass deci-kg/h | throttle, load, fuel trims deci-% | ambient hPa | AFR x100 | lambda x1000 |
 *   rail deci-bar | timing, knock retard deci-deg | torque deci-Nm | power hp | oil pressure centi-bar |
 *   battery centi-V | acceleration milli-g | cams centi-deg | accelerator pedal deci-% (NOT normalised: a pedal
 *   at rest may read e.g. 15 %, full throttle may stay below 100 %) */
typedef struct {
    const char *name;        /* long name, e.g. "Oil temp" */
    const char *short_name;  /* upper case, at most 9 characters, for gauges, e.g. "OIL TEMP" */
    const char *unit;        /* unit text ("" = none) */
    int per;                 /* raw units per display unit: 1, 10, 100 or 1000 */
    int dec;                 /* decimals to show (never more than the digits of per) */
    long lo, hi;             /* bar range, raw units */
    long cold, hot;          /* limits in raw units, or OV_NONE */
    int has_tgt;             /* 1 = the reader can deliver a target for this value */
} ov_def_t;

extern const ov_def_t OV_DEF[OV_COUNT];

/* Value as text, e.g. "14.70" or "14.70 psi" (with_unit). Unknown id -> "". Always NUL-terminated (cap > 0). */
void ov_format(char *b, unsigned cap, unsigned id, long raw, int with_unit);
/* Bar position 0..steps for raw on the value's bar range (clamped, rounded). steps above 10000 are taken as 10000.
 * Unknown id -> 0. */
unsigned ov_step(unsigned id, long raw, unsigned steps);

#ifdef __cplusplus
}
#endif
#endif
