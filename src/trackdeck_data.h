#ifndef TRACKDECK_DATA_H
#define TRACKDECK_DATA_H
#include <signal.h>   /* sig_atomic_t */
#include "minmax.h"   /* mm_t session min/max */

#ifdef __cplusplus
extern "C" {
#endif

/* Gauge indices (bit i in frame.valid = gauge i is fresh). The TD_LOAD..TD_LTFT block is the
 * Tune/Fueling page (all standard OBD mode-01). */
enum { TD_BOOST, TD_AFR, TD_COOL, TD_TRANS, TD_IAT, TD_OILP, TD_RAIL, TD_TIMING, TD_RPM, TD_SPEED,
       TD_LOAD, TD_TPS, TD_MAF, TD_STFT, TD_LTFT,
       TD_OILT,   /* engine oil temperature (appended 2026-12-08) */
       TD_N };

/* Timer states. */
enum { TD_T_IDLE = 0, TD_T_ARMED = 1, TD_T_RUNNING = 2, TD_T_DONE = 3 };

/* Shared frame the poller writes and the HMI reads. All values are integer fixed-point so the ARM build
 * stays soft-FP-free. `seq` is bumped before and after each write (odd = write in progress) for a light
 * torn-read guard. Read-only diagnostics: nothing here comes from or causes a write to the car. */
typedef struct {
    volatile unsigned seq;
    /* --- live gauges (fixed-point) --- */
    int boost_cpsi;    /* boost, centi-psi (×100); can be negative (vacuum) */
    int afr_x100;      /* gasoline-equivalent AFR ×100 */
    int cool_dC;       /* coolant temp, deci-°C */
    int trans_dC;      /* transmission temp, deci-°C */
    int iat_dC;        /* intake-air temp, deci-°C */
    int oilp_cbar;     /* oil pressure, centi-bar */
    int oilt_dC;       /* engine oil temperature, deci-degC (engine unit 22 5822, raw - 60) */
    int rail_cbar;     /* rail pressure, centi-bar */
    int timing_ddeg;   /* ignition timing, deci-deg BTDC (signed) */
    unsigned rpm;      /* engine rpm */
    int speed_kph;     /* vehicle speed, km/h (OBD, 1 km/h resolution) */
    /* --- tune / fueling (standard OBD mode-01) --- */
    int load_pct_x10;  /* calculated engine load, deci-% (0..1000) */
    int tps_pct_x10;   /* throttle position, deci-% */
    int maf_cgs;       /* MAF air flow, centi-g/s (×100 ⇒ g/s = maf_cgs/100) */
    int stft_pct_x10;  /* short-term fuel trim bank 1, deci-% (signed; 0 = stoich) */
    int ltft_pct_x10;  /* long-term fuel trim bank 1, deci-% (signed) */
    unsigned valid;    /* bit i set = gauge i fresh */
    /* --- computed --- */
    int long_mg;       /* longitudinal accel, milli-g (signed; from speed derivative) */
    int long_peak_mg;  /* peak |long_mg| this session */
    int boost_peak_cpsi;
    unsigned t_0_60_ms;    /* 0-60 mph, ms (0 = not measured this run) */
    unsigned t_0_100_ms;   /* 0-100 km/h, ms */
    unsigned t_quarter_ms; /* quarter-mile, ms */
    int quarter_trap_kph;  /* trap speed at quarter, km/h */
    int timer_state;       /* TD_T_* */
    int shift;             /* shift-light level 0..5 (5 = at/над shift point) */
    int connected;         /* 1 once the HSFZ link is up */
    mm_t mm[TD_N];         /* session lowest/highest per gauge (peak-hold; reset on request) */
} track_frame;

/* Run the poll loop: connect HSFZ to host:port, then continuously read the gauge DIDs + OBD rpm/speed,
 * decode, track session min/max, run the drag-timer / g / shift computations, and publish into *frame —
 * until *running is 0 (NULL = run forever). shift_rpm = the shift-light set point. `reset` is a request
 * COUNTER the HMI bumps (++) to clear min/max + the g/boost peaks; the poller (sole reader) applies a
 * reset whenever it changes, so there is no write race. NULL = no reset channel. Returns 0 on clean stop. */
/* Shift-light level 0..5 from engine rpm vs the shift set point (shared by the poller AND the HMI
 * render so there's a single source of truth). 5 = at/above the point; 1..4 linear over the 1000 rpm
 * below it; 0 further below or when rpm/shift_rpm is 0. CONSTANT divisor only (ARM soft-FP-safe). */
int td_shift_level(unsigned rpm, unsigned shift_rpm);

int trackdeck_poll_run(const char *host, unsigned port, track_frame *frame,
                       volatile sig_atomic_t *running, unsigned shift_rpm, volatile sig_atomic_t *reset);

#ifdef __cplusplus
}
#endif
#endif
