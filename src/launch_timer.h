#ifndef LAUNCH_TIMER_H
#define LAUNCH_TIMER_H

/* Acceleration timer (Draggy-style) driven by the DME's integer km/h (OBD PID 0x0D) samples.
 * Pure logic: no I/O, no clocks, no sockets — the caller passes monotonic milliseconds + a km/h
 * sample. Ported closely from iDriveDeck's launch_timer (self-contained state machine) for OUR
 * read-only NBT-Evo LaunchOwl (Etch 121).
 *
 * ABI (our cars' libc lacks the soft-FP/division helpers): INTEGER fixed-point only, NO floating
 * point, and NO division/modulo by a RUNTIME variable. The two interpolation divides that iDriveDeck
 * did on uint64 (which emit __aeabi_uldivmod) are reimplemented here with lt_udiv32 — a 32-bit
 * restoring long-division whose only variable shifts are 32-bit (a single ARM lsl/lsr, no libcall);
 * lt_format_seconds divides by the literal constants 1000/10 (compiler magic-multiply, no libcall).
 *
 * HONEST CAVEAT (physics, not code): BMW's OBD road speed (PID 0x0D) reads a few % optimistic vs GPS,
 * so these times flatter a GPS Draggy slightly — good for A/B consistency, NOT a GPS-exact figure.
 * Precision is bounded by the 1 km/h quantization, mitigated by the crossing interpolation below. */

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

enum {
    LT_TIMEOUT_MS = 60000,    /* a run slower than this is abandoned */
    LT_LIFT_KPH = 4,          /* falling this far below the run's peak aborts (lift-off) */
    LT_SPLIT_MKPH = 48280,    /* 30 mph, in thousandths of km/h (intermediate split, standing modes) */
    LT_TARGET_MKPH = 96561,   /* 60 mph, in thousandths of km/h */
    LT_CROSS_DT_CAP = 4000    /* cap on an interpolation time-delta (ms) so dt*num stays inside 32 bits;
                                 a gap longer than this is a stale/abort case, never a real crossing */
};

/* Thresholds in milli-km/h: 100 km/h = 100000, 200 km/h = 200000, 130 mph = 209215. */
enum lt_mode { LT_0_60, LT_60_130, LT_0_100, LT_100_200, LT_MODE_COUNT };
enum lt_state { LT_IDLE, LT_ARMED, LT_RUNNING, LT_DONE, LT_ABORTED };
enum lt_event { LT_EV_NONE, LT_EV_ARMED, LT_EV_STARTED, LT_EV_FINISHED, LT_EV_ABORTED };

typedef struct {
    enum lt_state state;
    uint64_t last_ms;       /* newest accepted sample time */
    unsigned start_mkph, finish_mkph;
    int last_kph;
    uint64_t last_zero_ms;  /* newest sample at 0 km/h (standing-start floor for the back-extrapolation) */
    uint64_t start_ms;      /* estimated launch instant */
    uint64_t change_ms;     /* newest sample whose speed differed from the one before */
    int change_kph;
    uint64_t first_ms;      /* first non-zero speed of the run */
    int first_kph;
    int start_refined;
    int peak_kph;
    uint32_t split30_ms;    /* 0 until reached (standing modes only) */
    uint32_t result_ms;     /* 0 until reached */
} launch_timer;

void lt_init(launch_timer *t);
void lt_set_mode(launch_timer *t, enum lt_mode mode);
/* kph < 0 means the sample is unavailable (stale/offline). Returns an lt_event. */
int lt_update(launch_timer *t, uint64_t now_ms, int kph);
/* Live elapsed time while running, the result when done, else 0. */
uint32_t lt_elapsed(const launch_timer *t, uint64_t now_ms);
/* Whether `candidate` beats the stored `best` (0 means no record). */
int lt_is_better(uint32_t candidate, uint32_t best);
/* "s.hh", truncated to hundredths, capped at the timeout. */
void lt_format_seconds(uint32_t ms, char *out, size_t len);

#ifdef __cplusplus
}
#endif
#endif
