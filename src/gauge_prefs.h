#ifndef GAUGE_PREFS_H
#define GAUGE_PREFS_H
/* Per-tile sensor selection + its persistence for the graphical dial apps (EngineOwl/TrackOwl).
 * slot[] has `tiles` entries; each is a catalog index in [0,cat). The plugin maps tile i -> catalog
 * sensor slot[i], lets the user re-point a tile on the car (cycle), and persists the choice to a prefs
 * file so it survives restarts. Pure C, host-testable, integer-only, NO runtime division (cycle wraps by
 * compare, not modulo). App-agnostic: the prefs path + defaults are passed in. */
#ifdef __cplusplus
extern "C" {
#endif

/* slot[0..tiles) = defaults[0..tiles). */
void gauge_slots_reset(unsigned char *slot, const unsigned char *defaults, unsigned tiles);

/* Advance tile k to the next catalog sensor, wrapping cat-1 -> 0. No-op if k >= tiles. */
void gauge_slot_cycle(unsigned char *slot, unsigned k, unsigned tiles, unsigned cat);

/* Load slot[] from `path`. Returns 1 iff a complete, in-range mapping was read; otherwise returns 0 and
 * leaves slot[] = defaults (missing file, short/garbage content, or any value >= cat => full fallback). */
int gauge_prefs_load(const char *path, unsigned char *slot, const unsigned char *defaults,
                     unsigned tiles, unsigned cat);

/* Write slot[] to `path` as space-separated decimals + newline. Returns 1 on success, 0 if it can't open. */
int gauge_prefs_save(const char *path, const unsigned char *slot, unsigned tiles);

#ifdef __cplusplus
}
#endif
#endif
