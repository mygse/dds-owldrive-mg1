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
enum { FS_APP_TUNING = 1, FS_APP_HEALTH, FS_APP_XDRIVE, FS_APP_SPORT, FS_APP_TRACK, FS_APP_ENGINE, FS_APP_DYNO, FS_APP_LIGHT };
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

/* Light Owl (FS_APP_LIGHT, 2026-12-25): pages and n[] indexes. Angles in 0.01 degree, ages in seconds (-1 = never read),
 * FSL_NONE = no value. s[0..5] = key labels ("" = empty slot), s[6] = state word, s[7] / s[8] = the two lines under it
 * (BRIGHTNESS: one line made of s[7] s[8] s[11]), s[9] / s[10] = note beside the left / right lamp's name, its colour = n[FSL_NOTE0 / 1]. */
enum { FSL_P_LIVE = 0, FSL_P_SAFETY, FSL_P_AIM, FSL_P_DIST, FSL_P_BRI, FSL_P_MOVING, FSL_P_LOST };
enum {
    FSL_RUN = 0,        /* 1 = a test runs (header) */
    FSL_FROM,           /* MOVING / LOST: the page they replace (FSL_P_*) */
    FSL_STATEC,         /* colour of the state word: 0 white, 1 amber, 2 blue, 3 red */
    FSL_AGE_L, FSL_AGE_B, FSL_AGE_R,
    FSL_ASK0, FSL_ASK1, FSL_POS0, FSL_POS1,
    FSL_HEARD0, FSL_HEARD1,                    /* distribution as the car hears it from the lamps (22 D5E6) */
    FSL_DIST0, FSL_DIST1,
    FSL_PWM0, FSL_PWM1, FSL_PWM2, FSL_PWM3,    /* left out 6, left out 10, right out 6, right out 10; same order below */
    FSL_MA0, FSL_MA1, FSL_MA2, FSL_MA3,
    FSL_CLS0, FSL_CLS1, FSL_CLS2, FSL_CLS3,
    FSL_TEMP0, FSL_TEMP1, FSL_TEMP2, FSL_TEMP3,
    FSL_LEV0, FSL_LEV1, FSL_LEV2, FSL_LEV3,
    FSL_LOW0, FSL_LOW1, FSL_HIGH0, FSL_HIGH1, FSL_REF0, FSL_REF1,   /* 1 on, 0 off, -1 unknown; HIGH 2 = on, not confirmed by the lamp */
    FSL_VOLT0, FSL_VOLT1,                      /* 0.1 V, -1 unknown */
    FSL_HF, FSL_HR, FSL_QUAL, FSL_PITCH, FSL_STLEV, FSL_ERRLEV, FSL_STSWI, FSL_ERRSWI, FSL_CALIB,
    FSL_SEL,            /* AIM: 0 both, 1 left, 2 right.  BRIGHTNESS: 0 both linked, 1 output 6, 2 output 10 */
    FSL_ANG,            /* AIM: your angle */
    FSL_SENT,           /* AIM: 1 = sent, 0 = start angle, 2 = last angle, released */
    FSL_HOLD,           /* command left, 0.1 s; -1 = none */
    FSL_HOLDMAX, FSL_LEAD,                     /* command time, renewal point, seconds */
    FSL_IDLE,           /* seconds to the idle release, -1 none */
    FSL_CODE0, FSL_CODE1, FSL_CLAMP,           /* high-beam code 0..255 (-1 none); bit 0 / 1 = the code's range ends before the angle */
    FSL_WHY,            /* why no code: 0 there is one, 1 high beam off, 2 not known */
    FSL_DRUN, FSL_DNOW, FSL_DSAME,             /* DISTRIBUTION: running column (-1), the car's column (-1), 1 same as table 2 differs 0 unknown */
    FSL_SET0, FSL_SET1,                        /* BRIGHTNESS: big numbers */
    FSL_SPEED, FSL_GEAR,                       /* km/h (-1), letter (0) */
    FSL_C0, FSL_C1, FSL_C2, FSL_C3, FSL_C4,    /* SAFETY: 1 green, 0 amber */
    FSL_LS0, FSL_LS1,                          /* MOVING / LOST: 0 never driven, 1 stop confirmed, 2 stop sent, not confirmed, 3 ended by its timer */
    FSL_ENDS,           /* LOST: seconds until a running test has ended by itself, 0 = none running */
    FSL_SPWM0, FSL_SPWM1, FSL_SPWM2, FSL_SPWM3,   /* high-beam segments: left output 7, 9, right 7, 9: PWM % */
    FSL_SMA0, FSL_SMA1, FSL_SMA2, FSL_SMA3,       /* the same, mA */
    FSL_NOTE0, FSL_NOTE1,                         /* AIM: what the note beside the lamp's name says, FSL_W_*  (2026-12-28) */
    FSL_COUNT
};
enum { FSL_W_HOLDING = 0, FSL_W_REFERENCING, FSL_W_REFUSED, FSL_W_RELEASED };
#define FSL_NONE (-32768)
enum { FSL_KEYS = 6 };

/* Health Owl (package 34): pages. SCAN and INFO keep the layout described at the top. On the pages with tiles n[8 + i] = fault count,
 * n[70 + i] = unit | FSH_T_* << 8 (what the tile says), n[69] = number of tiles. New pages: s[0..4] = key labels. */
enum { FSH_P_SCAN = 0, FSH_P_INFO, FSH_P_CHOOSE, FSH_P_CONFIRM, FSH_P_RUN, FSH_P_RESCAN, FSH_P_RESULT, FSH_P_STOPPED };
enum { FSH_T_COUNT = 0, FSH_T_ACCEPTED, FSH_T_WAITING, FSH_T_CLEARING, FSH_T_REFUSED, FSH_T_SILENT, FSH_T_CLEARED, FSH_T_SCANNING, FSH_T_NOTSENT };
enum { FSH_K_BACK = 0, FSH_K_REFUSED, FSH_K_SILENT, FSH_K_NOTSENT };                      /* a line of the result list */
enum { FSH_R_NONE = 0, FSH_R_SPEED, FSH_R_GEAR, FSH_R_ACCEPTED, FSH_R_NOTSENT, FSH_R_BUSY }; /* a row of the STOPPED page */
enum {
    FSH_ACC = 0, FSH_REF, FSH_SIL, FSH_TOGO, FSH_NSENT,                   /* RUN / RESCAN header; RESULT: cleared, refused, no answer, came back, not sent */
    FSH_UNIT = 50, FSH_CODES, FSH_UNITS, FSH_TOTAL, FSH_FULL,             /* CHOOSE */
    FSH_ALL = 50, FSH_ENGINE, FSH_SPEED, FSH_GEAR, FSH_LINK, FSH_READY,   /* CONFIRM; FSH_LINK: 0 connecting, 1 answers, 2 silent, 3 no link, 4 other app */
    FSH_AT = 50, FSH_OF, FSH_NOWUNIT, FSH_BAR, FSH_STOPPING,              /* RUN / RESCAN; bar = units done */
    FSH_LN = 50, FSH_LFIRST, FSH_LTOTAL, FSH_BEFORE, FSH_NOW, FSH_UNKNOWN, FSH_L0 = 56,   /* RESULT: line i at FSH_L0 + 4 * i: unit, FSH_K_*, count, number (NRC) */
    FSH_BIG = 50, FSH_ROW0 = 51                                           /* STOPPED: colour of the big word (0 red, 1 amber); row i at FSH_ROW0 + 3 * i: FSH_R_*, value, unit */
};
/* STOPPED: s[5] big word, s[6..8] three lines, s[9] panel title, s[10] foot line. CONFIRM: s[5] question. */

struct fs_buf_tag;
#include "fs_draw.h"
void fs_screen_draw(fs_buf *b, const fs_state *st);   /* draws the whole 1440x540 panel for st->app */
void fs_light_draw(fs_buf *b, const fs_state *st);    /* fs_light.c */
void fs_health_draw(fs_buf *b, const fs_state *st);   /* fs_health.c: the pages of package 34 (FSH_P_CHOOSE ..) */
void fs_health_tiles(fs_buf *b, const fs_state *st, int sel);      /* the grid of control units */
void fs_page_frame(fs_buf *b, const fs_state *st, const char *name, const char *page);
void fs_page_keys(fs_buf *b, const fs_state *st, const char *const *list, int count);
int  fs_screen_keys(int app);                         /* number of on-screen keys of an app's main page */

#ifdef __cplusplus
}
#endif
#endif
