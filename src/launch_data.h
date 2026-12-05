#ifndef LAUNCH_DATA_H
#define LAUNCH_DATA_H
#include <signal.h>   /* sig_atomic_t */
#include <stdint.h>
#include "launch_timer.h"

#ifdef __cplusplus
extern "C" {
#endif

/* LaunchOwl data layer — in-process OBD speed poller + launch state machine, folded into the plugin .so
 * (no separate QNX worker exe, no UDP). Reads OBD PID 0x0D (km/h = reply byte) from the DME (0x12) over
 * the shared hsfz_core at ~50 ms, feeds lt_update(), tracks best/last/previous per mode, persists records
 * OUTSIDE the Plugins folder (so a reinstall keeps them), and publishes a seqlock frame. READ-ONLY: OBD
 * 0x01 reads only, never a write to any ECU. Integer-only; constant divisors only (no __aeabi/soft-FP). */

/* Best / last / previous run for one mode, in milliseconds; 0 means "none yet". */
typedef struct { uint32_t best_ms, last_ms, prev_ms; } launch_records;

/* Seqlock frame published by the poller, read by the plugin. `seq` odd = write in progress. */
typedef struct {
    volatile unsigned seq;
    int connected;          /* 1 once the HSFZ link is up */
    int mode;               /* current enum lt_mode */
    int state;              /* current enum lt_state */
    int current_kph;        /* newest raw km/h sample, -1 = none/stale */
    int current_speed;      /* display speed in the mode's unit (km/h for metric, mph for imperial) */
    unsigned elapsed_ms;    /* live elapsed while running, result when done, else 0 */
    unsigned split_ms;      /* 30 mph split (standing modes), 0 = none/not-reached */
    unsigned last_ms;       /* record: last completed run (this mode) */
    unsigned best_ms;       /* record: best run (this mode) */
    unsigned prev_ms;       /* record: previous run (this mode) */
    int new_best;           /* 1 = the most recent completed run set a new best */
    int bar_permille;       /* progress 0..1000 from start_mkph toward finish (constant-divisor math) */
} launch_frame;

/* Fold a finished run (result_ms, 0 = ignore) into records: last always updates, best only when beaten,
 * the old last becomes previous. Returns 1 iff this run set a new best. Pure — host-testable, no IO. */
static inline int record_finish(launch_records *r, uint32_t result_ms) {
    int best;
    if (result_ms == 0) return 0;
    best = lt_is_better(result_ms, r->best_ms);
    r->prev_ms = r->last_ms;
    r->last_ms = result_ms;
    if (best) r->best_ms = result_ms;
    return best;
}

/* km/h -> mph, rounded, using the literal constant divisor 1000000 (no runtime division). */
static inline int lt_mph_from_kph(int kph) { return kph < 0 ? -1 : (kph * 621371 + 500000) / 1000000; }

/* Persistence (single text file, all 4 modes + the selected mode). Returns 1 on success. A missing /
 * short / garbage / out-of-range file loads as all-zero records + leaves *selmode untouched (fresh). */
int launch_prefs_load(const char *path, int *selmode, launch_records recs[LT_MODE_COUNT]);
int launch_prefs_save(const char *path, int selmode, const launch_records recs[LT_MODE_COUNT]);

/* Run the poll loop until *running == 0. `mode_req` (read each tick) selects the live mode; `clear_req`
 * is a counter the HMI bumps (++) to clear the current mode's saved records. Publishes *frame, reconnects
 * on gateway drop, honours the cancel flag. Returns 0 on a clean stop. */
int launch_poll_run(const char *host, unsigned port, const char *prefs_path, launch_frame *frame,
                    volatile sig_atomic_t *running, volatile sig_atomic_t *mode_req,
                    volatile sig_atomic_t *clear_req);

#ifdef __cplusplus
}
#endif
#endif
