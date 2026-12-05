/* Host test for gauge_prefs (slot selection + persistence). No framework, no car. */
#include "gauge_prefs.h"
#include <stdio.h>
#include <string.h>

static int fails = 0;
static void ck(const char *what, int cond) { printf(cond ? "  OK   %s\n" : "  FAIL %s\n", what); if (!cond) fails++; }

#define TILES 8u
#define CAT   12u
static const unsigned char DEF[TILES] = {0, 1, 2, 3, 4, 5, 6, 7};
static const char *PATH = "/tmp/gauge_prefs_test.prefs";

static int eqdef(const unsigned char *s) { return memcmp(s, DEF, TILES) == 0; }

int main(void) {
    unsigned char slot[TILES];

    gauge_slots_reset(slot, DEF, TILES);
    ck("reset -> slot == defaults", eqdef(slot));

    gauge_slot_cycle(slot, 3, TILES, CAT);            /* 3 -> 4 */
    ck("cycle tile3 3->4", slot[3] == 4 && slot[0] == 0 && slot[7] == 7);

    slot[0] = (unsigned char)(CAT - 1);               /* 11 -> wrap to 0 */
    gauge_slot_cycle(slot, 0, TILES, CAT);
    ck("cycle wraps cat-1 -> 0", slot[0] == 0);

    { unsigned char save[TILES]; memcpy(save, slot, TILES);
      gauge_slot_cycle(slot, 99, TILES, CAT);          /* out-of-range k = no-op */
      ck("cycle k>=tiles is no-op", memcmp(slot, save, TILES) == 0); }

    /* save a non-default mapping, reload into a fresh array */
    { unsigned char a[TILES] = {5, 4, 3, 2, 1, 0, 11, 10}, b[TILES];
      int sv = gauge_prefs_save(PATH, a, TILES);
      int ld = gauge_prefs_load(PATH, b, DEF, TILES, CAT);
      ck("save ok", sv == 1);
      ck("load round-trips saved mapping", ld == 1 && memcmp(a, b, TILES) == 0); }

    /* missing file -> 0 + defaults */
    { unsigned char b[TILES]; remove(PATH);
      int ld = gauge_prefs_load(PATH, b, DEF, TILES, CAT);
      ck("missing file -> 0 + defaults", ld == 0 && eqdef(b)); }

    /* out-of-range value -> rejected, defaults */
    { unsigned char b[TILES]; FILE *f = fopen(PATH, "w");
      fputs("0 1 2 3 4 5 6 12\n", f); fclose(f);        /* 12 >= CAT */
      int ld = gauge_prefs_load(PATH, b, DEF, TILES, CAT);
      ck("out-of-range value -> 0 + defaults", ld == 0 && eqdef(b)); }

    /* short file -> rejected, defaults */
    { unsigned char b[TILES]; FILE *f = fopen(PATH, "w");
      fputs("1 2 3\n", f); fclose(f);
      int ld = gauge_prefs_load(PATH, b, DEF, TILES, CAT);
      ck("short file -> 0 + defaults", ld == 0 && eqdef(b)); }

    remove(PATH);
    printf("\n%s (%d fail)\n", fails ? "SOME CHECKS FAILED" : "ALL CHECKS PASSED", fails);
    return fails ? 1 : 0;
}
