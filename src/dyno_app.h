#ifndef DYNO_APP_H
#define DYNO_APP_H
/* dyno_app.h — page / key / recording logic of Dyno Owl FS (2026-12-21), kept out of the plugin so it can be tested
 * on the PC (src/dyno_app_test_main.c, build/test_dynoowl_host.sh) and reused by the PC renders (fs/fs_host_main.c).
 * Pure C, integer only, no division or modulo by a run-time value, no BMW framework. Owns the recorder (dyno_rec)
 * and the shown / compare runs; turns the shared reader's frame (owl_read.h) into one recorder sample per NEW frame;
 * fills the renderer state (fs_state.h, app FS_APP_DYNO, layout FSD_*). File I/O through dyno_rec.c only, plus
 * mkdir of the runs directory and one header-line read per listed run (intake temperature for the list).
 *
 * Keys (slot 0..4) per page, the same order as the labels the renderer draws:
 *   READY    ARM | CANCEL (pedal mode)  or  START | STOP (manual mode),  RUNS
 *   RESULT   RECORD, BOOST + TIMING, COMPARE, RUNS, KEEP
 *   BOOST    RECORD, RESULT, COMPARE, RUNS, KEEP
 *   COMPARE  RECORD, RESULT, OTHER RUN, RUNS, KEEP
 *   RUNS     NEXT, OPEN, KEEP, BACK
 * RECORD = back to READY and armed. KEEP toggles the shown run's KEEP mark (RUNS page: the run under the cursor). */
#include <stdint.h>
#include "dyno_rec.h"
#include "owl_read.h"
#include "fs_state.h"

#ifdef __cplusplus
extern "C" {
#endif

enum { DA_PEDAL_WAIT_MS = 3000,    /* no fresh pedal value this long after the link is up (pedal wanted) -> manual */
       DA_GAP_MS = 300,            /* RECORDING and no new frame this long: feed empty samples (data lost rule) */
       DA_GAP_STEP_MS = 100 };     /* at most one empty sample per this time */
enum { DA_MSG_NONE = 0, DA_MSG_SAVE_FAILED, DA_MSG_LOAD_FAILED, DA_MSG_KEEP_FAILED };

typedef struct {
    dyno_rec rec;
    char dir[160];
    int page, back_page;             /* FSD_P_*; back_page = where RUNS returns to */
    /* pedal / manual decision, per page visit */
    int manual, pedal_seen;
    int want_on; uint32_t want_t0;   /* link up and pedal wanted since want_t0 */
    /* frames */
    int have_seq; unsigned last_seq; uint32_t last_new_t, last_gap_t;
    int connected;
    /* live values for the Ready page */
    int live[5]; unsigned live_ok;   /* rpm, pedal, gear, oil, intake; bits 1 2 4 8 16 */
    int reason;                      /* last rejected run (DY_R_*), shown on READY; 0 none */
    int msg; uint32_t msg_num;       /* DA_MSG_* and the run number it is about */
    /* runs */
    dyno_run a, b; int have_a, have_b;
    dyno_entry list[DY_MAX_RUNS]; int liat[DY_MAX_RUNS]; unsigned nlist;
    int cursor;                      /* RUNS page: display row (0 = newest) */
    unsigned saves;                  /* runs saved since init (test / diagnostics) */
} dyno_app;

void da_init(dyno_app *d, const char *dir);           /* IDLE, page READY, creates the directory, reads the list */
void da_enter(dyno_app *d, uint32_t now_ms);           /* the page became visible: Ready page, new pedal decision, list re-read */
void da_leave(dyno_app *d);                            /* the page was left: the reader stops, an armed run is dropped */
/* One UI tick with a consistent snapshot of the reader's frame. Feeds the recorder once per new frame (f->seq
 * changed), decides manual mode, saves a finished run and shows it. */
void da_frame(dyno_app *d, const owl_frame *f, uint32_t now_ms);
void da_key(dyno_app *d, int k, uint32_t now_ms);     /* slot 0..4 pressed on the current page */
void da_want(const dyno_app *d, unsigned *want, unsigned *want_tgt);   /* what the reader should read now */
/* Renderer state: page, n[] (FSD_*), s[0], dy. Leaves magic / app / flags / focus / seq to the caller. */
void da_fill(const dyno_app *d, fs_state *st);
const char *da_key_label(const dyno_app *d, int k);   /* label of slot k on the current page ("" = empty slot) */
int  da_key_count(const dyno_app *d);                  /* keys on the current page */
void da_refresh_list(dyno_app *d);

#ifdef __cplusplus
}
#endif
#endif
