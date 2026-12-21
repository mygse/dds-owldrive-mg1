#ifndef DYNO_REC_H
#define DYNO_REC_H
/* dyno_rec.h — pull recorder of Dyno Owl (logic only; 2026-12-21). One full-throttle pull in ONE gear per run.
 *
 * Fed ONE sample per reader round by the caller (dyno_feed); holds everything itself (no allocation, no threads).
 * Pure C, integer only, NO division or modulo by a run-time value (averages use dyno_udiv32, a shift-subtract long
 * division as launch_timer.c lt_udiv32); no dependency on the BMW framework. File I/O only in dyno_save / dyno_load /
 * dyno_list / dyno_keep (stdio + opendir / rename / remove). Host test: dyno_rec_test_main.c
 * (build/test_dyno_rec_host.sh).
 *
 * States:  IDLE --dyno_arm--> ARMED --(pedal >= full threshold AND engine speed valid; manual: dyno_start)--> RECORDING
 *          RECORDING --(end rule)--> DONE (result in dyno_result) | ARMED or IDLE with reason DY_R_SHORT (cfg.rearm)
 *          any --dyno_disarm--> IDLE (a run in progress is dropped, reason DY_R_CANCEL)
 * End rules while RECORDING (checked on every fed sample, in this order):
 *   DY_R_TIME     60 000 ms since the first sample (that sample is not stored), or the buffer (DY_CAP) is full
 *   DY_R_GEAR     the gear value changes to another valid gear; when the sample has no gear value (0): engine speed
 *                 fell by >= 300 rpm from the previous sample (the sample that showed it is not stored)
 *   DY_R_LIFT     pedal below the lift threshold continuously for >= 300 ms (pedal mode only); trimmed from the
 *                 first sample of that streak
 *   DY_R_LOST     engine speed or torque not valid continuously for >= 1500 ms; trimmed from the first invalid one
 *   DY_R_NOACCEL  engine speed has not risen above its highest value so far for >= 2000 ms; samples after the
 *                 (first) highest one are trimmed
 *   DY_R_STOP     dyno_stop (manual mode only); nothing trimmed
 * Then: engine-speed span (highest - lowest of the kept samples) < 1500 rpm -> DY_R_SHORT, nothing kept.
 * A stored sample with a valid pedal below the full-throttle threshold is marked lifted (DY_S_LIFTED) and the run is
 * flagged DY_F_LIFTED (only if such a sample survives the trimming). Manual mode: no pedal rules, no lifted marks.
 *
 * Units = owl_values.h raw units: rpm | torque deci-Nm | boost and target centi-psi | timing and knock retard
 * deci-deg (retard negative) | AFR x100 | pedal deci-% (NOT normalised) | oil / intake temp deci-degC | ambient hPa. */
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

enum { DY_IDLE = 0, DY_ARMED = 1, DY_RECORDING = 2, DY_DONE = 3 };
enum { DY_R_NONE = 0, DY_R_LIFT, DY_R_GEAR, DY_R_NOACCEL, DY_R_TIME, DY_R_LOST, DY_R_STOP, DY_R_SHORT, DY_R_CANCEL };

/* validity bits of a fed sample (dyno_in.valid) and of a stored one (dyno_sample.flags, low 12 bits) */
enum { DY_V_RPM = 1u << 0, DY_V_TQ = 1u << 1, DY_V_BOOST = 1u << 2, DY_V_BTGT = 1u << 3, DY_V_TIMING = 1u << 4,
       DY_V_KNOCK = 1u << 5, DY_V_AFR = 1u << 6, DY_V_PEDAL = 1u << 7, DY_V_OIL = 1u << 8, DY_V_IAT = 1u << 9,
       DY_V_AMB = 1u << 10 };
enum { DY_S_LIFTED = 1u << 15 };                     /* stored sample: pedal below the full-throttle threshold */
/* run flags (dyno_run.flags) */
enum { DY_F_LIFTED = 1u << 0, DY_F_MANUAL = 1u << 1, DY_F_OIL_S = 1u << 2, DY_F_OIL_E = 1u << 3, DY_F_IAT_S = 1u << 4,
       DY_F_IAT_E = 1u << 5, DY_F_AMB = 1u << 6 };   /* *_S / *_E / AMB: that header value is present */
/* which averages / worst values a bin holds (dyno_bin.have) */
enum { DY_H_TQ = 1u << 0, DY_H_BOOST = 1u << 1, DY_H_BTGT = 1u << 2, DY_H_TIMING = 1u << 3, DY_H_AFR = 1u << 4,
       DY_H_KNOCK = 1u << 5, DY_H_SHORT = 1u << 6 };   /* DY_H_TQ also means power is set */

#define DY_CAP          640      /* samples per run: 60 s at the reader's rate */
#define DY_BINS         100      /* 100 rpm per bin, bin = rpm / 100, 0..99 (9900+ rpm -> 99) */
#define DY_MAX_RUNS     10       /* files kept in the directory */
#define DY_FILE_VERSION 1
#define DY_POWER_DIV    71210L   /* hp = deci-Nm x rpm / 71210 (owl_read.c, tuning_data.c) */

/* one fed sample */
typedef struct {
    uint32_t t_ms;               /* monotonic time in ms (wraps after 49 days; only differences are used) */
    unsigned valid;              /* DY_V_* */
    int rpm, torque, boost, boost_tgt, timing, knock, afr, pedal;
    int gear;                    /* 1.. = gear, 0 = unknown */
    int oil, iat, ambient;       /* slow context values */
} dyno_in;

/* one stored sample (22 bytes) */
typedef struct {
    uint16_t t;                  /* ms since the first sample of the run */
    uint16_t flags;              /* DY_V_* (fast channels) | DY_S_LIFTED */
    int16_t rpm, torque, boost, boost_tgt, timing, knock, afr, pedal;   /* saturated to int16 */
    int8_t gear, pad;
} dyno_sample;

/* one 100-rpm bin (22 bytes); averages rounded half away from zero, over the samples where that channel was valid */
typedef struct {
    uint16_t n;                  /* samples with a valid engine speed in this bin; 0 = empty bin */
    uint16_t have;               /* DY_H_* */
    int16_t torque, boost, boost_tgt, timing, afr;   /* averages */
    int16_t knock_worst;         /* most negative knock retard */
    int16_t short_worst;         /* largest boost target - actual */
    int16_t power;               /* hp: average torque x bin centre (bin x 100 + 50) / 71210 */
    uint8_t lifted, pad;         /* 1 = a sample in it was marked lifted */
} dyno_bin;

typedef struct {
    /* header */
    uint32_t number;             /* run number in the directory (0 = not saved yet) */
    int keep;                    /* KEEP flag (pruning spares kept runs) */
    int gear;                    /* gear at start (the first valid gear of the run), 0 = unknown */
    uint32_t duration_ms;        /* last kept sample - first */
    unsigned n;                  /* kept samples */
    int rpm_lo, rpm_hi;          /* over kept samples with a valid engine speed */
    int oil_start, oil_end, iat_start, iat_end, ambient;   /* present when the DY_F_* bit is set */
    unsigned flags;              /* DY_F_* */
    int reason;                  /* end reason (DY_R_*) */
    /* peaks, taken from the bins (0 when no bin holds the channel) */
    int pk_power, pk_power_rpm;  /* hp, bin-centre rpm */
    int pk_torque, pk_torque_rpm;/* deci-Nm, bin-centre rpm */
    int pk_boost, pk_boost_rpm;  /* centi-psi, bin-centre rpm */
    int pk_knock;                /* worst (most negative) bin knock retard, deci-deg; 0 = none */
    int pk_knock_lo, pk_knock_hi;/* rpm range [lo, hi) of the bins with any knock retard (< 0); 0 / 0 = none */
    int pk_short;                /* worst boost shortfall over the bins, centi-psi */
    dyno_bin bin[DY_BINS];
    dyno_sample s[DY_CAP];       /* the raw samples (kept part) */
} dyno_run;

typedef struct {
    int full_dpct;               /* full-throttle threshold, deci-% (default 900) */
    int lift_dpct;               /* lift threshold, deci-% (default 500) */
    int manual;                  /* 1 = no pedal value exists: dyno_start / dyno_stop replace the pedal rules */
    int rearm;                   /* after a run too short: 1 = back to ARMED (default), 0 = IDLE */
} dyno_cfg;

typedef struct {
    int state, reason;           /* reason = last end / abort reason */
    dyno_cfg cfg;
    int start_req;               /* manual: start at the next sample with a valid engine speed */
    uint32_t t0;                 /* time of the first sample */
    int max_rpm; uint32_t max_t; unsigned max_idx;
    int prev_rpm_ok, prev_rpm, gear_ref;
    int below_on; uint32_t below_t; unsigned below_idx;   /* pedal-below-lift streak */
    int bad_on; uint32_t bad_t; unsigned bad_idx;         /* rpm-or-torque-invalid streak */
    int oil, iat, amb; unsigned slow_ok;                  /* latest valid slow values (DY_V_OIL / IAT / AMB) */
    int oil_s, iat_s, amb_s; unsigned slow_s;             /* at the start of the run */
    dyno_run run;                /* working buffer while RECORDING, the result when DONE */
} dyno_rec;

typedef struct {                 /* one line of dyno_list */
    uint32_t number;
    int keep, gear, reason;
    unsigned flags, n;
    uint32_t duration_ms;
    int rpm_lo, rpm_hi;
    int pk_power, pk_power_rpm, pk_torque, pk_torque_rpm, pk_boost, pk_knock;
} dyno_entry;

/* ---- recorder ---- */
void dyno_cfg_defaults(dyno_cfg *c);
void dyno_init(dyno_rec *r, const dyno_cfg *c);          /* c NULL = defaults; state IDLE */
int  dyno_arm(dyno_rec *r);                               /* IDLE / DONE -> ARMED (drops a result); 0 ok, -1 not now */
void dyno_disarm(dyno_rec *r);                            /* -> IDLE; a run in progress is dropped (DY_R_CANCEL) */
int  dyno_start(dyno_rec *r);                             /* manual + ARMED: record from the next sample; 0 / -1 */
int  dyno_stop(dyno_rec *r);                              /* manual + RECORDING: end now (DY_R_STOP); 0 / -1 */
int  dyno_feed(dyno_rec *r, const dyno_in *in);           /* one reader round; returns the state after it */
int  dyno_state(const dyno_rec *r);
int  dyno_reason(const dyno_rec *r);
const dyno_run *dyno_result(const dyno_rec *r);           /* the finished run when DONE, else NULL */
unsigned dyno_count(const dyno_rec *r);                   /* samples stored so far (RECORDING) / kept (DONE) */
const char *dyno_reason_text(int reason);

/* ---- maths (exported for the pages and the test) ---- */
uint32_t dyno_udiv32(uint32_t num, uint32_t den);         /* shift-subtract long division, den 0 -> 0 */
int  dyno_avg(int32_t sum, uint32_t n);                   /* sum / n rounded half away from zero, n 0 -> 0 */
int  dyno_power_hp(int torque_dnm, int rpm);              /* deci-Nm x rpm / 71210 */
void dyno_compute(dyno_run *run);                         /* bins, peaks, rpm span, lifted flag from run->s[0..n) */

/* ---- files: <dir>/dyno_<number>.txt, written as dyno_<number>.tmp then renamed ---- */
/* Save run as the next number (highest existing + 1); sets run->number. Then prunes to DY_MAX_RUNS: the oldest run
 * NOT kept (never the new one) is deleted; when every other run is kept, the oldest kept one is deleted.
 * *pruned = deleted number (0 = none), *pruned_kept = 1 when that one was kept. Returns the number, 0 on error. */
uint32_t dyno_save(const char *dir, dyno_run *run, uint32_t *pruned, int *pruned_kept);
int  dyno_load(const char *dir, uint32_t number, dyno_run *run);   /* 0 ok, -1 missing, -2 corrupt */
/* runs with a readable header, ascending number; returns how many were written to out (at most max) */
unsigned dyno_list(const char *dir, dyno_entry *out, unsigned max);
int  dyno_keep(const char *dir, uint32_t number, int on);          /* 0 ok, -1 missing / corrupt, -2 write failed */

#ifdef __cplusplus
}
#endif
#endif
