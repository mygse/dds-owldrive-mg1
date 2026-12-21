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
enum { FS_APP_TUNING = 1, FS_APP_HEALTH, FS_APP_XDRIVE, FS_APP_SPORT, FS_APP_TRACK, FS_APP_ENGINE, FS_APP_DYNO };
enum { FS_FLAG_LIVE = 1, FS_FLAG_HIDE = 2, FS_FLAG_IDLE = 4, FS_FLAG_UNVERIFIED = 8, FS_FLAG_FAMILY = 16 };   /* FAMILY: unit type checked in BMW's files, not driven */   /* UNVERIFIED: the engine unit is not one the apps were proven on */   /* IDLE: nothing asked yet (header shows READY) */   /* LIVE: data link up.  HIDE: release the screen and exit. */
enum { FS_N = 128, FS_S = 16, FS_SLEN = 48 };
/* Dyno Owl per-bin curves (2026-12-21): bins of 100 rpm from FS_DB0 * 100 rpm, FS_DB of them (1000 .. 8999 rpm) */
enum { FS_DB = 80, FS_DB0 = 10 };
/* bin flags (fs_dyno.bf) */
enum { FS_B_DATA = 1, FS_B_TQ = 2, FS_B_LIFTED = 4, FS_B_BOOST = 8, FS_B_BTGT = 16, FS_B_TIMING = 32, FS_B_KNOCK = 64 };

/* Appended block used only by Dyno Owl; every other app sends it zeroed. Appended at the END so the fields of the
 * other apps keep their offsets. Run 0 = the shown run, run 1 = the compare run (Compare page only). */
typedef struct {
    short tq[2][FS_DB];                  /* bin torque, whole Nm (rounded) */
    short hp[2][FS_DB];                  /* bin power, hp */
    short boost[FS_DB], btgt[FS_DB];     /* run 0: bin boost actual / target, centi-psi */
    short timing[FS_DB], knock[FS_DB];   /* run 0: bin timing deci-deg; worst knock retard deci-deg (<= 0) */
    unsigned char bf[2][FS_DB];          /* FS_B_* per bin */
} fs_dyno;

typedef struct {
    unsigned magic;
    unsigned short app, page;
    short focus;                         /* index of the on-screen key that has the knob focus, -1 = none */
    unsigned short flags;
    unsigned seq;
    int n[FS_N];
    char s[FS_S][FS_SLEN];
    fs_dyno dy;                          /* 2026-12-21: appended for Dyno Owl (frame 1296 -> 2736 bytes) */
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
 * DYNO    page = FSD_P_* ; n[] indexes = FSD_* below; curves of the shown / compare run in st->dy; s[0] = message line,
 *         s[1..5] = key labels of the five slots ("" = empty slot), s[6] = rejected-run line (Ready page).
 * --------------------------------------------------------------------------------------------------------------- */

/* Dyno Owl (FS_APP_DYNO): pages and n[] indexes. Values in owl_values.h raw units unless said otherwise. */
enum { FSD_P_READY = 0, FSD_P_RESULT, FSD_P_BOOST, FSD_P_COMPARE, FSD_P_RUNS };
enum {
    /* recorder + Ready page */
    FSD_STATE = 0,      /* dyno_rec state: 0 idle, 1 armed, 2 recording, 3 done */
    FSD_MANUAL,         /* 1 = no pedal value on this car: START / STOP keys */
    FSD_REASON,         /* last rejected run's reason (DY_R_*), 0 = none */
    FSD_POINTS,         /* points stored so far (recording) */
    FSD_TENTHS,         /* recording time, tenths of a second */
    FSD_LIVE_OK,        /* bits: 1 rpm, 2 pedal, 4 gear, 8 oil, 16 intake */
    FSD_RPM, FSD_PEDAL, FSD_GEAR, FSD_OIL, FSD_IAT,
    FSD_FULL,           /* full-throttle threshold, deci-% */
    FSD_REF_RUN,        /* number of the newest saved run (0 = none) */
    FSD_REF_IAT,        /* its intake temperature, deci-degC (FSD_NONE = unknown) */
    FSD_REF_GEAR,       /* its gear (0 = unknown) */
    /* shown run (A) */
    FSD_A = 20,         /* 1 = a run is shown */
    FSD_A_NUM, FSD_A_FLAGS /* DY_F_* */, FSD_A_KEEP, FSD_A_GEAR, FSD_A_MS, FSD_A_N, FSD_A_RLO, FSD_A_RHI,
    FSD_A_OIL, FSD_A_IAT,           /* at the start (FSD_NONE = unknown) */
    FSD_A_PWR, FSD_A_PWR_RPM, FSD_A_TQ /* deci-Nm */, FSD_A_TQ_RPM, FSD_A_BOOST, FSD_A_BOOST_RPM, FSD_A_BOOST_TGT /* FSD_NONE */,
    FSD_A_KNOCK, FSD_A_KNOCK_LO, FSD_A_KNOCK_HI,
    FSD_A_REACH_RPM,    /* first bin centre where boost >= target - 0.3 psi, -1 never */
    FSD_A_SHORT, FSD_A_SHORT_RPM,  /* largest shortfall (centi-psi, after the target was reached if it was), -1 rpm none */
    FSD_A_TOP_TIM, FSD_A_TOP_RPM,  /* timing in the highest bin that has one, -1 rpm none */
    FSD_A_AFR_LO, FSD_A_AFR_HI,    /* AFR x100 range over the bins, -1 none */
    FSD_A_REASON,       /* end reason */
    /* compare run (B) */
    FSD_B = 60, FSD_B_NUM, FSD_B_PWR, FSD_B_TQ /* deci-Nm */, FSD_B_GEAR, FSD_B_IAT, FSD_B_FLAGS,
    FSD_OTHERS,         /* saved runs other than the shown one */
    /* run list: newest first */
    FSD_L_COUNT = 70, FSD_L_CURSOR,     /* cursor = display row */
    FSD_L0 = 74         /* row i at n[FSD_L0 + 5 * i]: +0 number, +1 gear | DY_F_* << 8 | keep << 16, +2 hp, +3 deci-Nm, +4 intake deci-degC (FSD_NONE) */
};
enum { FSD_L_MAX = 10 };
#define FSD_NONE (-32768)

struct fs_buf_tag;
#include "fs_draw.h"
void fs_screen_draw(fs_buf *b, const fs_state *st);   /* draws the whole 1440x540 panel for st->app */
int  fs_screen_keys(int app);                         /* number of on-screen keys of an app's main page */

#ifdef __cplusplus
}
#endif
#endif
