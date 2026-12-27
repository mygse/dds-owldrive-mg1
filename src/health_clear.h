#ifndef HEALTH_CLEAR_H
#define HEALTH_CLEAR_H
/* health_clear.h - clearing fault memories, one unit at a time (package 34; plan part A). No I/O of its own: requests, clock and
 * waiting come in through hc_io, so the same code runs in the app (health_data.c) and in the host tests with a simulated car. */
#include <signal.h>
#include "health_addr.h"
#ifdef __cplusplus
extern "C" {
#endif

/* request -> reply length, -2 = negative answer (*nrc), -1 = no answer / link gone (*lost = 1 when the connection is gone) */
typedef int (*hc_xfer)(void *ctx, unsigned ecu, const unsigned char *u, unsigned n, const unsigned char *pre, unsigned pn,
                       unsigned char *r, unsigned cap, unsigned timeout_ms, unsigned *nrc, int *lost);
typedef struct {
    hc_xfer xfer;
    unsigned long (*clock)(void *ctx);          /* ms */
    void (*nap)(void *ctx, unsigned ms);
    int (*build)(void *ctx);                    /* link program: its build number, 0 = an old one that does not answer, -1 = no link program (cable) */
    void (*note)(void *ctx, unsigned code, unsigned a, unsigned b, unsigned c, unsigned d);      /* a line for the link program's log; may be 0 */
    void *ctx;
    volatile sig_atomic_t *run;                 /* 0 = give up at once (the app is being closed) */
    volatile sig_atomic_t *stop;                /* 1 = finish the unit in work, then stop (STOP, BACK, page left) */
} hc_io;

/* what became of a unit */
enum { HC_WAITING = 0, HC_NOW, HC_ACCEPTED, HC_REFUSED, HC_NOANSWER, HC_NOTSENT, HC_BUSY };
/* why a run ended */
enum { HC_END_NONE = 0, HC_END_DONE, HC_END_STOP, HC_END_MOVING, HC_END_NOTPARK, HC_END_UNREADABLE, HC_END_BUSY, HC_END_LOST, HC_END_OLDLINK, HC_END_REFUSEDLINK, HC_END_NOLINK };
enum { HC_PH_IDLE = 0, HC_PH_CHECK, HC_PH_CLEAR, HC_PH_PAUSE, HC_PH_RESCAN, HC_PH_OVER };
enum { HC_BUSY_TRIES = 5, HC_BUSY_WAIT_MS = 1000, HC_BUSY_UNITS = 3, HC_GUARD_TRIES = 3, HC_GUARD_WAIT_MS = 500, HC_CLEAR_MS = 5000, HC_RESCAN_WAIT_MS = 2000 };
enum { HG_OK = 0, HG_MOVING, HG_NOTPARK, HG_UNREADABLE };

/* shared with the page: written by the worker, read by the screen. Single integers, the page may look at any time. */
typedef struct {
    volatile int phase, end;                    /* HC_PH_*, HC_END_* */
    volatile int n, at;                         /* units in the run, index of the unit in work */
    unsigned char unit[HU_N];                   /* index into HU_ADDR, in the order they are asked */
    volatile unsigned char res[HU_N], nrc[HU_N];/* by position in the run */
    short before[HU_N];                         /* fault codes before */
    volatile short after[HU_N];                 /* after the new scan; -1 no answer, -2 not scanned again (yet) */
    volatile int speed, gear;                   /* last guard values: km/h (-1 unknown), letter (0 unknown) */
    volatile int scan_at, scan_n;               /* new scan: units done so far, units to scan */
    volatile int scan_unit;                     /* unit being scanned (HU index), -1 none */
    unsigned char scanned[HU_N];                /* by HU index: 1 = the new scan has read it */
    volatile int rescanned;                     /* 1 = the new scan is complete */
} hc_run;

typedef struct { int guard, speed, gear; } hc_guard;

/* speed 0 and Park, asked now (engine unit, gearbox, and the engine unit's selector position where the gearbox says 00 00) */
void hc_guard_read(const hc_io *io, hc_guard *g, int *lost);
/* fills a run with the given units (HU index), their fault counts in count[] by HU index; units without faults are left out.
 * Returns the number of units. */
int hc_prepare(hc_run *r, const int *units, int n, const volatile int *count);
/* clears the prepared units; returns HC_END_*. Never asks a silent unit twice, never sends without a fresh standstill check. */
int hc_clear(const hc_io *io, hc_run *r);

typedef struct { int accepted, refused, silent, notsent, busy, togo; } hc_sum;
void hc_count(const hc_run *r, hc_sum *s);
/* verdict of a unit after the new scan */
enum { HV_CLEARED = 0, HV_BACK, HV_REFUSED, HV_SILENT, HV_NOTSENT };
int hc_verdict(const hc_run *r, int i);
const char *hc_nrc_text(unsigned nrc);          /* short reason for a refusal number */
#ifdef __cplusplus
}
#endif
#endif
