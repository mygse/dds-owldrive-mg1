/* gauge_prefs.c — per-tile sensor selection + persistence (see gauge_prefs.h). Pure C, integer-only.
 * No runtime division: cycle wraps with a compare, not modulo. Shared by libEngineOwl.cpp / libTrackOwl.cpp
 * and host-tested by gauge_prefs_test_main.c. */
#include "gauge_prefs.h"
#include <stdio.h>

#define GP_MAXTILES 32   /* layout cap; both apps use 8 */

void gauge_slots_reset(unsigned char *slot, const unsigned char *defaults, unsigned tiles) {
    unsigned i;
    for (i = 0; i < tiles; ++i) slot[i] = defaults[i];
}

void gauge_slot_cycle(unsigned char *slot, unsigned k, unsigned tiles, unsigned cat) {
    unsigned v;
    if (k >= tiles || cat == 0) return;
    v = (unsigned)slot[k] + 1u;
    if (v >= cat) v = 0u;              /* wrap by compare -> no __aeabi_uidivmod */
    slot[k] = (unsigned char)v;
}

int gauge_prefs_load(const char *path, unsigned char *slot, const unsigned char *defaults,
                     unsigned tiles, unsigned cat) {
    FILE *f;
    unsigned char tmp[GP_MAXTILES];
    unsigned i;
    gauge_slots_reset(slot, defaults, tiles);          /* default unless a full valid line is read */
    if (tiles > GP_MAXTILES) return 0;
    f = fopen(path, "r");
    if (!f) return 0;
    for (i = 0; i < tiles; ++i) {
        int v = -1;
        if (fscanf(f, "%d", &v) != 1 || v < 0 || (unsigned)v >= cat) { fclose(f); return 0; }
        tmp[i] = (unsigned char)v;
    }
    fclose(f);
    for (i = 0; i < tiles; ++i) slot[i] = tmp[i];
    return 1;
}

int gauge_prefs_save(const char *path, const unsigned char *slot, unsigned tiles) {
    FILE *f;
    unsigned i;
    f = fopen(path, "w");
    if (!f) return 0;
    for (i = 0; i < tiles; ++i) fprintf(f, "%u%s", (unsigned)slot[i], (i + 1 < tiles) ? " " : "\n");
    fclose(f);
    return 1;
}
