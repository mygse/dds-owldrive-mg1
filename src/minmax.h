#ifndef MINMAX_H
#define MINMAX_H
/* Session min/max (peak-hold) tracking for the gauge apps (EngineDeck, TrackDeck).
 * Header-only, INTEGER-ONLY — no floating point, no division, so it adds no soft-FP /
 * __aeabi_idiv libcall to the ARM build. One mm_t per tracked signal lives in the app's
 * published frame; the poller feeds samples with mm_update() when (and only when) a signal
 * is fresh, and clears them with mm_reset() on an user reset request.
 *
 * seen == 0  => no sample taken since start / last reset  => the HMI shows "--" (leave blank,
 *               per the project rule to never display an unverified / absent value).
 * After the first sample lo == hi == that value; thereafter lo is the lowest and hi the
 * highest value observed. Values are the app's native fixed-point integers (same scale the
 * "now" field uses), so the HMI formats min/max with the identical divisor it already uses. */

typedef struct { int lo, hi; unsigned char seen; } mm_t;

static inline void mm_update(mm_t *m, int v) {
    if (!m->seen) { m->lo = m->hi = v; m->seen = 1; }
    else { if (v < m->lo) m->lo = v; if (v > m->hi) m->hi = v; }
}

static inline void mm_reset(mm_t *m, unsigned n) {
    unsigned i;
    for (i = 0; i < n; ++i) { m[i].lo = 0; m[i].hi = 0; m[i].seen = 0; }
}

#endif
