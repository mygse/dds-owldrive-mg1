#ifndef OWL_READ_H
#define OWL_READ_H
/* owl_read.h — one shared, demand-driven live-data reader for the Owl apps (2026-12-20, package 29).
 * Reads ONLY what the page shows (plus what a shown value needs) from the engine unit, falls back to standard OBD
 * per value when the engine-unit source does not answer, and publishes an owl_frame through a seqlock.
 * READ-ONLY: only services 0x22 and 0x01 are sent (through hsfz_read_did / hsfz_read_obd / hsfz_read_group).
 * Integer only, no division by a run-time variable. Value numbers and raw units: owl_values.h. */
#include <signal.h>   /* sig_atomic_t */
#include "owl_values.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    volatile unsigned seq;          /* odd = write in progress (same seqlock convention as the existing frames) */
    int connected;
    int dme_verified;               /* result of the engine-unit identification helper, as tuning_data publishes it */
    /* fresh = read within the hold time: 8 s (two rounds on a slow link), or 20 s for temperatures, oil pressure and ambient pressure. A value that
     * is not answered for a moment therefore stays on the page; after the hold time its bit goes out. OWL_X_STRICT:
     * 3 s instead of 8 s (for a recording, where an old reading would be a wrong measurement). */
    unsigned fresh;                 /* bit id set = val[id] is fresh */
    unsigned tfresh;                /* bit id set = tgt[id] is fresh */
    long val[OV_COUNT], tgt[OV_COUNT], mn[OV_COUNT], mx[OV_COUNT];
    unsigned seen;                  /* bit id set = mn/mx hold a value */
    int rate_x10;                   /* measured rounds per second x10 */
    /* extras for Tuning Owl's knock page, filled only when OWL_X_KNOCK is requested */
    int ncyl; unsigned cyl_absent;
    int knock_mVms[8], knock_mn[8], knock_mx[8]; int misfire[8]; unsigned knock_fresh, misfire_fresh;
} owl_frame;

enum { OWL_X_KNOCK = 1, OWL_X_STRICT = 2 };

/* Run the reader until *running == 0 (returns 0). Connects through the 42861 gateway lease, reconnects on a drop,
 * steps aside when another app asks for the gateway. The four request words may change at any time; they are
 * read at the start of every round. NULL pointers mean 0 / never. */
int owl_read_run(const char *host, unsigned port, owl_frame *frame, volatile sig_atomic_t *running,
                 volatile unsigned *want,        /* bit id = the page shows val[id] */
                 volatile unsigned *want_tgt,    /* bit id = the page also shows tgt[id] */
                 volatile unsigned *extras,      /* OWL_X_* */
                 volatile sig_atomic_t *reset_req /* counter: change = clear min/max and peak boost */);

#ifdef __cplusplus
}
#endif
#endif
