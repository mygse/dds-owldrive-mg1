#ifndef ENGINE_DATA_H
#define ENGINE_DATA_H
#include <signal.h>   /* sig_atomic_t */
#include "minmax.h"   /* mm_t session min/max */

#ifdef __cplusplus
extern "C" {
#endif

/* EngineDeck data layer — B58 (B58B30M1 Gen2) live-tune readout over HSFZ/UDS.
 * REBUILT 2026-11-22 against the car's ACTUAL DME: Bosch MG1 (DME8.6T.0 B58TUE1), SGBD DME8FF_R @ F150
 * index 0F26B4 — verified 3 ways (T_GRTB table, SVT title, unique DTC match). The previous build used
 * dme_bx82 (= ME VD17.2.3, the ME17 architecture) and was WRONG for this car. Map: the project notes.
 *
 * Clean DME reads (service 0x22):
 *   0x4000 (RES_0X4000_D, 63-byte block) -> rpm, vehicle speed, cam in/ex, IAT, coolant, ignition timing,
 *                                           throttle, MAF, torque req, battery, KNOCK integral per cyl 1..6
 *   0xF02C (RES_0XF02C_R)                -> engine OIL TEMPERATURE, oil pressure (actual)
 * Standard OBD mode-01 (portable; the MG1 DME buries lambda/boost in variable info-blocks, so OBD is cleaner):
 *   01 0C  -> rpm (independent cross-check of the 0x4000 layout)
 *   01 0B  -> intake manifold absolute pressure (MAP) -> boost
 *   01 34  -> O2 sensor 1 wide-range equivalence ratio -> lambda / AFR
 * All big-endian, consecutive-block for the DME DIDs. READ-ONLY: 0x22 / 0x01 only, never a write.
 * EGT, per-cylinder roughness/mix/injection, and the DME-native lambda/boost DIDs the old build used do NOT
 * exist (or are not cleanly fixed-offset) on MG1 — dropped. See the project notes.
 *
 * NOTE — car-unverified: offsets/scaling are SGBD-authoritative but not yet confirmed on THIS car. The poller
 * publishes `layout_ok` (battery sane AND DID-0x4000 rpm matches the independent OBD 01 0C rpm); until that
 * reads 1 at the car, treat the DME-DID gauges as provisional (SignalScout confirms the raw bytes). */

enum { EG_4000, EG_F02C, EG_OBD, EG_MAP, EG_LAM, EG_N };   /* freshness bit indices in frame.valid */

/* Session min/max channels (index into frame.mm[]). One per primary scalar gauge. */
enum { EM_RPM, EM_OILT, EM_COOL, EM_IAT, EM_BOOST, EM_LAM, EM_TIMING, EM_TPS, EM_MAF, EM_TORQUE,
       EM_BATT, EM_OILP, EM_KN1, EM_KN2, EM_KN3, EM_KN4, EM_KN5, EM_KN6, EM_CAMIN, EM_CAMEX, EM_N };

typedef struct {
    volatile unsigned seq;        /* bumped before/after each publish (odd = write in progress) */

    /* --- DID 0x4000 (MG1 MESSWERTE block) --- */
    unsigned rpm;                 /* @6  STAT_NMOT_W  s16 /2            (1/min) */
    int cam_in_cdeg;              /* @10 STAT_CAM_IN  s16 *0.015625 deg -> centi-deg (raw*25/16), signed */
    int cam_ex_cdeg;              /* @12 STAT_CAM_EX  s16 *0.015625     -> centi-deg, signed */
    int iat_dC;                   /* @14 STAT_TIA     u8  *0.75 - 48    -> deci-degC */
    int cool_dC;                  /* @15 STAT_TCO_MES s16 *0.1 - 273.14 -> deci-degC (raw - 2731) */
    int timing_ddeg;              /* @17 STAT_IGA_IGC s16 *0.1          -> deci-deg KW (raw), signed */
    int tps_pct_x10;              /* @19 STAT_TPS_AV_1 s16 *0.0078125 % -> deci-% (raw*5/64) */
    int maf_dkgh;                 /* @21 STAT_MAF_KGH s16 *0.1 kg/h     -> deci-kg/h (raw), signed */
    int torque_nm;                /* @23 STAT_TQI_AV  s16 *0.5 Nm (request) -> raw/2, signed */
    int batt_cV;                  /* @25 STAT_VB      s16 *20 mV        -> centi-V (raw*2); self-check anchor */
    int knock_mVms[6];            /* @31+4n STAT_KLOPFWERT_SPANNUNG_ZYLn u32 *0.05/65536 V*ms -> milli-V*ms (raw/1311); -1 n/a */

    /* --- DID 0xF02C --- */
    int oilt_C;                   /* @2 STAT_TOEL      u16 raw - 60     -> degC */
    int oilp_hpa;                 /* @6 STAT_P_OEL_IST s16 hPa (actual), signed */

    /* --- OBD --- */
    unsigned rpm_obd;             /* 01 0C  (layout cross-check) */
    int map_kpa;                  /* 101 + charge pressure above ambient in kPa (22 4205 minus OBD 33); boost = map_kpa - 101 */
    int lam_mlam;                 /* 01 34  O2S1 equivalence ratio -> milli-lambda (raw16*1000/32768) */

    unsigned valid;               /* bit EG_* set = that group fresh (< STALE_MS) */
    int layout_ok;                /* 1 = batt sane AND |rpm-rpm_obd| small => DID-0x4000 layout confirmed live */
    int connected;                /* 1 once the HSFZ link is up */

    mm_t mm[EM_N];                /* session lowest/highest per EM_* channel (peak-hold; reset on request) */
} engine_frame;

/* Run the poll loop: connect, read the DME DIDs + OBD, decode, track session min/max, publish *frame
 * until *running is 0 (NULL = forever). Reconnects if the gateway drops. Returns 0 on clean stop.
 * `reset` is a request COUNTER the HMI bumps (++) to clear min/max; the poller (sole reader) applies a
 * reset whenever the counter changes, so there is no write race. NULL = no reset channel. */
int engine_poll_run(const char *host, unsigned port, engine_frame *frame,
                    volatile sig_atomic_t *running, volatile sig_atomic_t *reset);

#ifdef __cplusplus
}
#endif
#endif
