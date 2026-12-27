#ifndef HEALTH_APP_H
#define HEALTH_APP_H
/* health_app.h - pages, keys, touch and texts of Health Owl, both versions (package 34). Plain C without threads or HMI calls:
 * the plugins (libHealthOwlFS.cpp, libHealthOwl.cpp) start the workers this module asks for with `todo`; the host tests do the
 * same with a simulated car. Full screen = ha_*, BMW's menu page = hm_*. Designs: work/next_release_design/png 01-18. */
#include <stdint.h>
#include "health_data.h"
#include "fs_state.h"
#ifdef __cplusplus
extern "C" {
#endif

enum { HA_FIRST_MS = 1000,                      /* CLEAR NOW ignores the first second of its page */
       HA_FRESH_MS = 30 * 60 * 1000,            /* "all units" needs a full scan not older than this */
       HA_GUARD_SHOWN_MS = 6000 };              /* the live check counts as lost when its last answer is older */
/* what the plugin has to do now; taken with ha_todo() */
enum { HA_DO_SCAN = 1, HA_DO_FULL = 2, HA_DO_OPEN = 4, HA_DO_GO = 8, HA_DO_STOP = 16, HA_DO_STOPSCAN = 32, HA_DO_CLOSE = 64, HA_DO_AGAIN = 128 };
/* what a key press or tap did (tests) */
enum { HW_NOTHING = 0, HW_SCAN, HW_FULL, HW_NEXT, HW_INFO, HW_CLEAR, HW_BACK, HW_UNIT, HW_THIS, HW_ALL, HW_NOW, HW_STOP, HW_TILE };

/* ---- shared by both versions ---- */
int  hx_faulty(const health_result *r, int *units);               /* units with faults (HU index), returns their number */
int  hx_codes(const health_result *r, const int *units, int n);
int  hx_engine(const int *units, int n);                          /* 1 = the engine unit is among them */

typedef struct {
    health_result *res; health_session *ses;
    const signed char *present;                 /* which units this car has: 1 yes, 0 no, -1 not known (units.prefs) */
    uint32_t now, t_page, t_full;
    int page;                                   /* FSH_P_* (fs_state.h) */
    int focus, focus_events;                    /* drawn focus; focus reports from BMW since the page opened */
    int sel, off, loff;                         /* selected unit (HU index), first code shown, first line of the result list */
    int scanning, started, full_ok;             /* a scan runs / one was started / the last one was a complete full scan */
    int open;                                   /* the clear worker runs */
    int all;                                    /* the run is for all units */
    int units[HS_ECUS], n;                      /* what the confirm page is about */
    int go;                                     /* CLEAR NOW was pressed on this confirm page */
    int todo, what, arg;
    int keyset;                                 /* counts page changes: the plugin then puts BMW's focus on the first key */
} health_app;

void ha_init(health_app *a, health_result *res, health_session *ses, const signed char *present);
void ha_enter(health_app *a, uint32_t now);                       /* page entered */
void ha_leave(health_app *a);                                     /* page left: a run stops after the unit in work */
void ha_tick(health_app *a, uint32_t now, int scan_running, int session_running);
int  ha_todo(health_app *a);
void ha_scan_done(health_app *a, int full, int complete, uint32_t now);
int  ha_key(health_app *a, int k, uint32_t now);
void ha_focus(health_app *a, int k);
int  ha_zone(health_app *a, int z, uint32_t now);
void ha_fill(const health_app *a, fs_state *st);
int  ha_keymask(const health_app *a);                             /* bit k = key k does something on this page */
void ha_lines(const health_app *a, const fs_state *st, char l0[96], char l1[96], char l2[96]);      /* plain fallback page */

/* ---- BMW's menu page: pages 101 (choose), 102 (this unit), 103 (all units); texts for one label each, lines at most 56 characters ---- */
enum { HM_P_CHOOSE = 101, HM_P_ONE = 102, HM_P_ALL = 103, HM_TEXT = 420 };
void hm_choose(const health_app *a, char *out);
void hm_confirm(const health_app *a, char *out);
void hm_open(health_app *a, int page, uint32_t now);              /* one of the pages was entered (100 = main page) */
void hm_step(health_app *a, int dir);                             /* Prev unit / Next unit */
int  hm_now(health_app *a, uint32_t now);                         /* Clear now; 1 = the run starts */
void hm_again(health_app *a);                                     /* Check again */
#ifdef __cplusplus
}
#endif
#endif
