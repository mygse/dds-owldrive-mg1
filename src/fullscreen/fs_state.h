#ifndef FS_STATE_H
#define FS_STATE_H
/* State message plugin -> renderer for the V2 full-screen apps (the project notes 7). One fixed-size struct per frame,
 * written whole to the renderer's stdin (the renderer reads exactly sizeof(fs_state) bytes per frame and checks
 * magic). All numbers are integers; strings are Latin-1, NUL-terminated. The renderer is stateless: every frame
 * carries everything needed to draw the page. */
#ifdef __cplusplus
extern "C" {
#endif

#define FS_MAGIC 0x46533231u            /* "FS21" */
enum { FS_APP_TUNING = 1, FS_APP_HEALTH, FS_APP_XDRIVE, FS_APP_SPORT, FS_APP_TRACK, FS_APP_ENGINE };
enum { FS_FLAG_LIVE = 1, FS_FLAG_HIDE = 2, FS_FLAG_IDLE = 4, FS_FLAG_UNVERIFIED = 8, FS_FLAG_FAMILY = 16 };   /* FAMILY: unit type checked in BMW's files, not driven */   /* UNVERIFIED: the engine unit is not one the apps were proven on */   /* IDLE: nothing asked yet (header shows READY) */   /* LIVE: data link up.  HIDE: release the screen and exit. */
enum { FS_N = 128, FS_S = 16, FS_SLEN = 48 };

typedef struct {
    unsigned magic;
    unsigned short app, page;
    short focus;                         /* index of the on-screen key that has the knob focus, -1 = none */
    unsigned short flags;
    unsigned seq;
    int n[FS_N];
    char s[FS_S][FS_SLEN];
} fs_state;

/* ---- n[] / s[] layout per app ----------------------------------------------------------------------------
 * TUNING  row r (0..11) at n[8*r]: +0 catalogue index (TR_*), +1 flags (1 hasT, 2 tgtOk, 4 actOk, 8 seen, 16 show),
 *         +2 target, +3 actual, +4 session lo, +5 session hi, +6 scale (1/10/100/1000). Values are value*scale.
 * HEALTH  n[0] scanned, n[1] units with faults, n[2] clean, n[3] no answer, n[4] selected unit (0..22),
 *         n[5] state (0 idle, 1 scanning, 2 done), n[6] codes of the selected unit, n[8+i] per unit i (0..22):
 *         -2 not scanned, -1 no answer, 0 clean, >0 fault count; n[40+k] status byte of code k (0..3);
 *         s[k] code text of code k (0..3), s[4] long name of the selected unit.
 * XDRIVE  n[0] speed km/h (-1), n[1] gear (-1 unknown, 0 N), n[2] rpm (-1), n[3] mode (-1 unknown, 0 RWD, 1 AWD),
 *         n[4] front Nm (-1), n[5] rear Nm (-1), n[6] front % (-1), n[7] ratio x1000 (0), n[8] total Nm (-1),
 *         n[9] ratio source (0 none, 1 measured, 2 gear table).
 * SPORT   n[0] boost centi-psi, n[1] oil C, n[2] torque Nm, n[3] power hp, n[4] long g milli-g, n[5] lateral
 *         milli-g, n[6..9] peaks (boost, oil, torque, power), n[10] g peak milli-g, n[11] valid bits (1 boost,
 *         2 oil, 4 torque, 8 power, 16 g, 32 lateral g available).
 * TRACK   tile i (0..7) at n[4*i]: +0 fill 0..1000, +1 peak 0..1000 (-1 none), +2 ok; s[i] name, s[8+i] "value|unit".
 * ENGINE  n[0] rpm, n[1] torque Nm, n[2] valid bits (1 rpm, 2 torque); tile j (0..5) at n[8+4*j]: +0 fill 0..1000,
 *         +1 ok; s[j] name, s[6+j] "value|unit".
 * --------------------------------------------------------------------------------------------------------------- */

struct fs_buf_tag;
#include "fs_draw.h"
void fs_screen_draw(fs_buf *b, const fs_state *st);   /* draws the whole 1440x540 panel for st->app */
int  fs_screen_keys(int app);                         /* number of on-screen keys of an app's main page */

#ifdef __cplusplus
}
#endif
#endif
