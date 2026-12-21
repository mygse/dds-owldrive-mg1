#ifndef TUNING_DATA_H
#define TUNING_DATA_H
#include <signal.h>   /* sig_atomic_t */
#include "minmax.h"   /* mm_t session min/max (peak-hold) */

#ifdef __cplusplus
extern "C" {
#endif

/* TuningOwl data layer — READ-ONLY live-tuning monitor for the car's Bosch MG1 DME (DME8FF_R, B58).
 * Target/Requested vs Actual per tuning parameter, over HSFZ/UDS service 0x22 (+ OBD 0x01 baro / rpm).
 * Signal map + scalings mined from the real SGBD: the project notes. All scalings use
 * CONSTANT divisors so the compiler emits mul/shift (no __aeabi_idiv / soft-FP). Reconnects on drop.
 *
 * SGBD-authoritative but CAR-UNVERIFIED byte layout (per brutal-validation): the single-value DIDs have
 * no offset ambiguity (one value each), the two omnibus blocks (0x4000, 0xF02C) reuse the EngineDeck
 * offsets already proven in host tests. layout_ok (batt sane AND 0x4000 rpm == OBD rpm) is the live check. */

/* Freshness slots (one per UDS/OBD read), bit index into frame.valid. */
enum { TS_4000, TS_F02C, TS_4AB0, TS_4205, TS_56C1, TS_5658, TS_4704, TS_5640,
       TS_59FD, TS_554A, TS_5717, TS_4310,
       TS_MIS1, TS_MIS2, TS_MIS3, TS_MIS4, TS_MIS5, TS_MIS6, TS_BARO, TS_RPMOBD,
       TS_F075,   /* 0xF075 live oil block (oil temp off5 + oil press actual off3) — primary over F02C */
       TS_MIS7, TS_MIS8,   /* V8: misfire counters of cylinders 7 and 8 */
       TS_4000B,           /* V8: block 0x4000 of the second engine unit (knock of cylinders 5-8) */
       TS_TRANS,           /* gearbox oil temperature */
       TS_N };

/* Session min/max channels (index into frame.mm[]) — one per ACTUAL (the project notes: min/max on actuals). */
enum { MM_BOOST, MM_IAT, MM_AFR, MM_RAIL, MM_TIMING, MM_RETARD, MM_TORQUE, MM_RPM, MM_HP, MM_COOL,
       MM_OILP, MM_OILT, MM_KN1, MM_KN2, MM_KN3, MM_KN4, MM_KN5, MM_KN6,
       MM_MIS1, MM_MIS2, MM_MIS3, MM_MIS4, MM_MIS5, MM_MIS6,
       MM_KN7, MM_KN8, MM_MIS7, MM_MIS8,   /* V8 (appended: the indices above stay as they were) */
       MM_TRANS, MM_N };
/* index helpers for cylinder k = 0..7 */
#define TUNING_MM_KN(k)  ((k) < 6 ? MM_KN1 + (k) : MM_KN7 + (k) - 6)
#define TUNING_MM_MIS(k) ((k) < 6 ? MM_MIS1 + (k) : MM_MIS7 + (k) - 6)
#define TUNING_TS_MIS(k) ((k) < 6 ? TS_MIS1 + (k) : TS_MIS7 + (k) - 6)

typedef struct {
    volatile unsigned seq;        /* odd = write in progress (seqlock) */

    /* ---- Page 1: Target / Actual pairs (stored in integer display-ish units) ---- */
    int boost_tgt_hpa;            /* 0x4AB0 STAT_S_LADEDRUCK   u16 *10/256 -> hPa abs (pre-throttle) */
    int boost_act_hpa;            /* 0x4205 STAT_LADEDRUCK     u16 *20/256 -> hPa abs */
    int baro_hpa;                 /* OBD 01 33 barometric kPa *10 -> hPa (for boost gauge zero) */
    int iat_dC;                   /* 0x4000@14 STAT_TIA  u8 *0.75-48 -> deci-degC (actual only) */
    int afr_tgt_x100;             /* 0x4704 STAT_LAMBDA_BANK1_SOLL u16 /4096 -> AFR*100 (raw*1470/4096) */
    int afr_act_x100;             /* 0x5640 STAT_LAMBDA_SONDE_IST  u16 /4096 -> AFR*100 */
    int rail_tgt_dbar;            /* 0x56C1 STAT_S_RAILDRUCKREGELUNG u16 *0.002 MPa -> deci-bar (raw/5) */
    int rail_act_dbar;            /* 0x5658 STAT_I_DRUCK_RAIL_ABS_FILT u16 *0.002 MPa -> deci-bar */
    int timing_tgt_ddeg;          /* 0x59FD STAT_S_ZUENDWINKEL s8 *0.75 -> deci-deg (raw*15/2) desired */
    int timing_act_ddeg;          /* 0x4000@17 STAT_IGA_IGC s16 *0.1 -> deci-deg actual */
    int retard_ddeg;              /* 0x554A STAT_ZW_AEND_ADAP_KR s16 *0.1 -> deci-deg (knock adaptation; <0 = pull) */
    int torque_tgt_dNm;           /* 0x4000@23 STAT_TQI_AV s16 *0.5 Nm -> deci-Nm (raw*5) request */
    int torque_act_dNm;           /* 0x5717 STAT_ISTMOMENT... s16 *0.1 Nm -> deci-Nm (raw) delivered */
    unsigned rpm;                 /* 0x4000@6 STAT_NMOT_W s16 /2 (actual; idle-only target omitted) */
    int hp_tgt;                   /* calc = torque_tgt_dNm*rpm/71210 (crank, est) */
    int hp_act;                   /* calc = torque_act_dNm*rpm/71210 */
    int cool_tgt_dC;              /* 0x4310 STAT_S_TEMP_KUEHLMITTEL s16 *0.01 -> deci-degC (raw/10) desired */
    int cool_act_dC;              /* 0x4000@15 STAT_TCO_MES s16 *0.1-273.14 -> deci-degC (raw-2731) */
    int oilp_tgt_cbar;            /* 0xF02C@4 STAT_P_OEL_SOLL u16 *0.1 kPa -> centi-bar (raw/10); target only on F02C */
    int oilp_act_cbar;            /* actual: 0xF075@3 STAT_OEL_DRK s16 hPa (PRIMARY) else 0xF02C@6, both ->centi-bar (raw/10) */
    int oilt_C;                   /* actual: 0xF075@5 STAT_OEL_TEMP s16 (raw-2731)/10 K->degC (PRIMARY) else 0xF02C@2 raw-60; else CDS */
    int trans_dC;                 /* gearbox oil: EGS 0xD9D0 u8-40, else DME 0x4150@20 s16-2731 -> deci-degC */

    /* ---- Page 2: per-cylinder knock + misfire ---- */
    int knock_mVms[8];            /* 0x4000@31+4n STAT_KLOPFWERT u32 *0.05/65536 V*ms -> milli-V*ms (raw/1311); -1 n/a.
                                   * V8: 0..3 = slots 1-4 of the unit at 0x12, 4..7 = slots 1-4 of the unit at 0x13 */
    int misfire[8];               /* 0x4B23/24/25 (cyl1-3) 0x4B30/31/32 (cyl4-6) 0x4B33/34 (cyl7-8) u16 count */
    int cylinders;                /* 3 / 4 / 6 / 8 from the engine-unit identification, 0 = unknown */

    int batt_cV;                  /* 0x4000@25 STAT_VB *20mV -> centi-V (layout-check anchor; not displayed) */
    unsigned rpm_obd;             /* OBD 01 0C (layout cross-check) */

    unsigned valid;               /* bit TS_* set = that read fresh (< STALE_MS) */
    int layout_ok;                /* 1 = batt sane AND |rpm-rpm_obd| small => 0x4000 layout confirmed live */
    int connected;                /* 1 once the HSFZ link is up */
    unsigned rate_x10;            /* measured rounds per second x 10 */
    int speed, multi;             /* speed mode in use; identifiers per request in mode 3 (7 / 5 / 3, 0 = singles) */
    unsigned cyl_absent;          /* bit i (0..7) = cylinder i+1 does not exist on this engine */

    mm_t mm[MM_N];                /* session lowest/highest per MM_* (actuals; peak-hold, reset on request) */
} tuning_frame;

/* Run the poll loop: connect (42861 lease), read the DME DIDs + OBD, decode, track min/max, publish
 * *frame until *running==0. Reconnects on gateway drop. `reset` is a COUNTER the HMI bumps (++) to clear
 * min/max. Returns 0 on clean stop. */
/* Speed mode 0..3 (see tuning_data.c) and the page being shown: 0 live, 1 knock, 2 other. Default 1 / 0. */
void tuning_set_mode(int speed, int page);
int tuning_poll_run(const char *host, unsigned port, tuning_frame *frame,
                    volatile sig_atomic_t *running, volatile sig_atomic_t *reset);

/* One-shot DID probe (read-only diagnostic): connect, fire each TuningOwl DID + OBD PID once with an
 * NRC-capturing exchange, and write a human-readable per-channel status line into out[cap] — the raw
 * positive-reply bytes, or "NRC xx <name>", or "no reply". Lets you see AT THE CAR exactly why a channel
 * is blank (refused vs unsupported vs not answering). No writes, no actuation. Returns 0 on completion,
 * <0 on connect failure. *running gates/cancels, like the poller. */
int tuning_debug_report(const char *host, unsigned port, char *out, unsigned cap,
                        volatile sig_atomic_t *running);

#ifdef __cplusplus
}
#endif
#endif
