#ifndef LIGHT_APP_H
#define LIGHT_APP_H
/* light_app - pages, keys and touch of Light Owl. No I/O: gets the worker's snapshot (light_ipc.h), returns the wish for
 * the worker and the picture for the renderer. Host-tested in light_app_test_main.c. */
#include "fs_state.h"
#include "light_ipc.h"
#ifdef __cplusplus
extern "C" {
#endif

/* what a key press or a touch did (for the tests) */
enum { LA_NOTHING = 0, LA_BACK, LA_PAGE_AIM, LA_PAGE_DIST, LA_PAGE_BRI, LA_CONTINUE, LA_LAMP, LA_STEP, LA_LOWER, LA_HIGHER, LA_RELEASE, LA_SCALE, LA_DIST, LA_STOP, LA_OUTPUT };

typedef struct {
    lw_snap s; int have; uint32_t now;
    int page, want_page;                     /* FSL_P_LIVE / SAFETY / AIM / DIST / BRI; the page behind the safety check */
    int confirmed;                           /* safety check done since the app was opened */
    int focus;
    uint32_t t_page;
    lw_intent in;                            /* the wish; in.run / in.gen */
    int sel, step;                           /* AIM: 0 both 1 left 2 right; 0 = 0.05, 1 = 0.10 */
    int ang, ang_state;                      /* 0 start angle, 1 sent, 2 last angle, released */
    int bsel, bstep, set[2], set_ok;         /* BRIGHTNESS: 0 linked 1 output 6 2 output 10; 0..2 = 1 / 5 / 10 */
    int nn;                                  /* running distribution (index 0..4), -1 */
    char hint[48]; uint32_t t_hint;
    int what, arg;                           /* last action: LA_*, value */
} light_app;

void la_init(light_app *a);
void la_enter(light_app *a, uint32_t now);                 /* page entered: LIVE, nothing wanted */
void la_leave(light_app *a);                               /* page left: nothing wanted */
void la_snap(light_app *a, const lw_snap *s, uint32_t now);/* s = 0: only the time passes */
int  la_key(light_app *a, int k, uint32_t now);            /* key 0..5, by controller or touch; returns LA_* */
int  la_zone(light_app *a, int z, uint32_t now);           /* touch area z of light_zones.h; returns LA_* */
void la_fill(const light_app *a, fs_state *st);            /* page + n[] + s[] + flags; the caller adds app, magic, focus, seq */
int  la_shown(const light_app *a);                         /* FSL_P_* on screen: the page, or MOVING / LOST in its place */
int  la_code(int today, int angle, int car, int *clamped); /* high-beam code: today + (angle - car) / 0.0097 degree, signed 8 bit */

#ifdef __cplusplus
}
#endif
#endif
