#ifndef LIGHT_CORE_H
#define LIGHT_CORE_H
/* light_core - what `lightworker` does: one request at a time, in the order that keeps the lamps safe.
 *   1 stop commands   2 standstill guard   3 commands and their renewals (earliest end first)   4 values for the page
 * The transport and the clock are passed in, so the host tests run it against simulated lamps with a simulated clock. */
#include "light_ipc.h"
#ifdef __cplusplus
extern "C" {
#endif

/* returns the reply length (> 0, UDS bytes), -2 = negative answer (*nrc), -1 = no answer */
typedef int (*lc_xfer)(void *ctx, unsigned ecu, const unsigned char *req, unsigned n, unsigned char *rsp, unsigned cap,
                       unsigned timeout_ms, unsigned *nrc);
typedef uint32_t (*lc_clock)(void *ctx);

enum { LC_READS = 16 };
enum { LC_GUARD_MS = 2000,        /* the next guard request goes out at most this long after the last guard answer */
       LC_GUARD_FAST_MS = 1000,   /* quick link (car 2026-12-25: 60 ms per request): speed AND gear are each renewed inside this */
       LC_GUARD_IDLE_MS = 2500,   /* test page open, nothing running (quick link: LC_GUARD_FAST_MS) */
       LC_GUARD_LOST_MS = 4000,   /* no good guard answer for this long: stop */
       LC_VALUE_MAX_MS = 8000,    /* speed and gear are read alternately; neither may be older than this */
       LC_VALUE_FAST_MS = 4000,   /* the same on a quick link */
       LC_FAST_MS = 150,          /* slowest of the last eight requests under this = quick link */
       LC_IDLE_MS = 45000, LC_UI_MS = 2000, LC_RETRY22_MS = 3000, LC_GIVEUP22_MS = 15000, LC_LEAD_MS = 5000,
       LC_START_MS = 12000,       /* a run that could not send its first command by then is given up */
       LC_TEMP_MAX_MS = 60000, LC_VOLT_MAX_MS = 90000,   /* BRIGHTNESS runs only on lamp temperatures / supply younger than this */
       LC_MIN_VOLT = 115, LC_AIM_SPEED = 20 };

typedef struct {
    uint8_t want, live, acked, val_ok;       /* live = the lamp may be obeying it */
    int16_t want_val, val;
    uint32_t gen, t_send, exp_min, exp_max;  /* exp_min from the send time (renewal deadline), exp_max from the answer time */
    uint32_t t22, t_retry;
} lc_item;

typedef struct {
    lc_xfer xfer; lc_clock clock; void *ctx;
    lw_intent in; uint32_t t_intent, t_user; int have_intent;
    lw_snap s;
    lc_item it[2][2];                        /* lamp, output (BRIGHTNESS) or 0 */
    uint8_t kind[2];                         /* LW_M_* of what is live on the lamp */
    uint8_t last_nn[2];                      /* D6DC: the number to stop */
    uint32_t stop_retry[2], t_dist_off[2];   /* t_dist_off: a command on this lamp ended */
    int gate, gate_ok;                       /* full check before a start: 0 idle, 1 speed, 2 gearbox, 3 engine-unit selector */
    int witness;                             /* 1 = this car's Park is confirmed by the engine unit's selector value */
    int need_witness, last_was_guard;
    uint32_t t_run, t_guard_try;
    uint32_t rd_try[LC_READS], rd_hold[LC_READS]; uint8_t rd_fail[LC_READS], rd_ok[LC_READS];
    uint16_t dur[8]; unsigned ndur;
    unsigned no_answer;                      /* requests in a row without any answer (the caller reconnects) */
    unsigned refused_local;                  /* requests stopped by light_policy.h or by the guard: must stay 0 */
    unsigned late;                           /* renewals answered after the previous command's end: must stay 0 */
} light_core;

void lc_init(light_core *c, lc_xfer x, lc_clock k, void *ctx);
void lc_intent(light_core *c, const lw_intent *in);
void lc_link(light_core *c, int up, int tunnel);
int  lc_step(light_core *c);                 /* at most one request; returns ms to wait before the next call (0 = none) */
int  lc_busy(const light_core *c);           /* 1 = a lamp may still be under our command */
void lc_snapshot(light_core *c, lw_snap *out);
/* the only function that hands a request to the transport; exposed for the tests. -3 = refused here, nothing sent */
int  lc_send(light_core *c, unsigned ecu, const unsigned char *req, unsigned n, unsigned char *rsp, unsigned cap, unsigned *nrc);

/* decoders (reply incl. the 62 / 71 echo); return 1 when the reply had the expected shape */
int lc_dec_d54d(lw_snap *s, const unsigned char *r, int n);
int lc_dec_d57e(lw_snap *s, const unsigned char *r, int n);
int lc_dec_d5e6(lw_snap *s, const unsigned char *r, int n);
int lc_dec_d604(lw_snap *s, const unsigned char *r, int n);
int lc_dec_pos(lw_lamp *l, const unsigned char *r, int n);
int lc_dec_d7a7(lw_lamp *l, int right, const unsigned char *r, int n);
int lc_dec_d6db(lw_lamp *l, const unsigned char *r, int n);
int lc_dec_d9f9(lw_lamp *l, const unsigned char *r, int n);
int lc_dec_d9bc(lw_lamp *l, const unsigned char *r, int n);
int lc_dec_d9fb(lw_lamp *l, const unsigned char *r, int n);
int lc_dec_e3ee(lw_lamp *l, const unsigned char *r, int n);

#ifdef __cplusplus
}
#endif
#endif
