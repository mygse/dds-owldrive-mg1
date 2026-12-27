#ifndef LIGHT_IPC_H
#define LIGHT_IPC_H
/* light_ipc.h - messages between the Light Owl plugin (page, keys, touch; inside BMW's HMI process) and `lightworker`
 * (a separate process: all diagnostics, the standstill guard, the command timers). Both directions are pipes with one
 * fixed-size struct per message, smaller than PIPE_BUF, so a write is atomic. Times are the low 32 bits of
 * CLOCK_MONOTONIC in ms (the same clock in both processes); 0 = never.
 *
 * The plugin says WHAT SHOULD BE (lw_intent, several times a second), the worker makes it so or ends it by itself:
 * no intent for 2 s, a closed pipe, a failed guard, 45 s without a key = the lamps are released. */
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

#define LW_MAGIC_I 0x4C4F4931u     /* "LOI1" */
#define LW_MAGIC_S 0x4C4F5332u     /* "LOS2": outputs 2, 7, 9 added 2026-12-25 */

enum { LW_M_OFF = 0, LW_M_LIVE, LW_M_SAFETY, LW_M_AIM, LW_M_DIST, LW_M_BRI };   /* what the open page needs */
enum { LW_L = 1, LW_R = 2 };       /* lamp bits; index 0 = left, 1 = right */

typedef struct {
    uint32_t magic, seq;
    uint32_t user_seq;             /* counts key presses and touches (idle release) */
    uint32_t gen;                  /* counts user actions that ask for a command; a run the worker ended stays ended until gen changes */
    uint8_t  mode;                 /* LW_M_* */
    uint8_t  run;                  /* 1 = the commands below are wanted */
    uint8_t  lamps;                /* AIM: LW_L | LW_R */
    uint8_t  dist;                 /* DIST: NN of LP_DIST */
    uint8_t  outs;                 /* BRI: 1 = output 6, 2 = output 10 (always both lamps) */
    uint8_t  pct[2];               /* BRI: PWM % of output 6 / output 10 */
    uint8_t  pad;
    int16_t  aim;                  /* AIM: angle, 0.01 degree */
    int16_t  pad2;
} lw_intent;

/* per-lamp command state */
enum { LWS_FREE = 0,               /* nothing sent, the lamp follows the car */
       LWS_SENDING, LWS_ACTIVE,    /* asked for / confirmed */
       LWS_REFERENCING,            /* NRC 22, repeated every 3 s */
       LWS_STOPPING,               /* stop sent, not confirmed yet */
       LWS_RELEASED,               /* stop confirmed */
       LWS_TIMED_OUT,              /* the command's own timer has ended it */
       LWS_REFUSED };              /* gave up; released */
/* why the worker ended a run */
enum { LWE_NONE = 0, LWE_DONE, LWE_MOVING, LWE_LINK, LWE_IDLE, LWE_REFUSED, LWE_HOT, LWE_VOLT, LWE_SLOW, LWE_UI, LWE_NOSENSE };
enum { LWG_UNKNOWN = 0, LWG_OK, LWG_MOVING, LWG_LOST };
enum { LW_NOVAL = -32768 };

typedef struct {
    uint32_t t_ans, t_pos, t_stat, t_out, t_temp, t_volt, t_class, t_ref;
    uint32_t t_end;                /* latest moment the lamp can still be under our command (0 = not) */
    int16_t  pos;                  /* 31 03 A54F, 0.01 degree */
    int16_t  ma[2], temp[2];       /* output 6 / 10: mA, degC (LW_NOVAL = no sensor) */
    uint8_t  dist, low, high;      /* 22 D7A7: distribution n, low-beam value, high-beam value (255 = not read) */
    uint8_t  pwm[2], cls[2], lev[2];
    uint8_t  volt;                 /* 0.1 V */
    uint8_t  ref;                  /* 1 = referenced, 0 = not, 255 = not read */
    uint8_t  state, nrc;           /* LWS_*, last refusal */
    uint8_t  pwm2;                 /* output 2 = the extra high-beam light, PWM % (255 = not read, or a forced distribution was running) */
    uint8_t  seg_pwm[2];           /* outputs 7 / 9 = the high-beam segments */
    int16_t  seg_ma[2];
} lw_lamp;

typedef struct {
    uint32_t magic, seq, gen, now;
    lw_lamp  lamp[2];
    uint32_t t_ans, t_d54d, t_d57e, t_d5e6, t_d604;            /* body controller */
    int16_t  h_front, h_rear, pitch, ask[2];                   /* mm, mm, 0.01 degree, 0.01 degree left / right */
    uint8_t  h_src, h_qual, err_lev, err_swi, st_lev, st_swi, heard[2], calib_bad;   /* heard = 22 D5E6 left / right */
    uint8_t  link;                 /* 0 connecting, 1 up */
    uint8_t  tunnel, old_bridge;   /* cable-free link in use; the running link program does not know Light Owl */
    uint32_t t_speed, t_gear, t_guard;                         /* t_guard = last good guard answer */
    int16_t  speed;                /* km/h, -1 = not read */
    uint8_t  gear;                 /* 'P' 'R' 'N' 'D' or 0 */
    uint8_t  guard;                /* LWG_* */
    uint8_t  run;                  /* LW_M_AIM / DIST / BRI while commands are wanted or a lamp may still obey one */
    uint8_t  tt;                   /* command time in use, seconds */
    uint8_t  end_reason, end_lamp, end_out, end_val;           /* LWE_* of generation end_gen */
    uint32_t end_gen;
    uint32_t t_first_end;          /* earliest end of an active command (countdown), 0 = none */
    uint32_t t_idle_end;           /* idle release, 0 = not running */
    uint32_t t_retry;              /* next repeat after NRC 22, 0 = none */
    uint16_t lead_ms;              /* renewed when this much is left */
    uint16_t req_ms;               /* measured time per request */
} lw_snap;

#ifdef __cplusplus
}
#endif
#endif
