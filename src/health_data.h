#ifndef HEALTH_DATA_H
#define HEALTH_DATA_H
#include <signal.h>   /* sig_atomic_t */
#include "health_units.h"   /* candidate units: HU_N, HU_ADDR, names */
#include "health_clear.h"   /* clearing (package 34) */
#ifdef __cplusplus
extern "C" {
#endif
/* Scan a fixed list of ECUs for stored DTCs (UDS 19 02) over HSFZ and append a human-readable report to
 * out (NUL-terminated, <= cap). READ-ONLY — no clear (that is a gated write). Returns 0 on completion
 * (per-ECU errors are reported in the text), <0 on connect failure. *running gates/cancels the I/O. */
int health_scan_run(const char *host, unsigned port, char *out, unsigned cap, volatile sig_atomic_t *running);
/* Which units the next scan asks: 0 = the primary ones (the first HU_PRIMARY_N), 1 = every candidate. Default 1. */
void health_scan_mode(int full);
/* Structured scan (Health Owl FS). count[e]: -3 not fitted to this car (skipped), -2 not scanned yet, -1 no answer,
 * 0 clean, >0 number of fault codes;
 * the first HS_CODES codes (3 bytes each) and their status bytes are kept per ECU. Fields are written one ECU at a
 * time, so the UI may read them while the scan runs. */
enum { HS_ECUS = HU_N, HS_CODES = 16, HS_TLEN = 112 };   /* 16 since 2026-12-04: the full-screen page pages through them, four at a time */
typedef struct {
    volatile int count[HS_ECUS];
    unsigned char code[HS_ECUS][HS_CODES][3];
    unsigned char status[HS_ECUS][HS_CODES];
    char text[HS_ECUS][HS_CODES][HS_TLEN];    /* description, "" when there is no description file / entry */
    volatile int done, connected;
    /* vehicle info, read once at the end of the scan (same read-only requests as the pilot's report):
     * OBD 09 02 VIN, OBD 01 01 readiness, DSC 22 DBDF brake pad wear. -1 = no answer. */
    char vin[18];
    int mil, obd_dtc, mon_ready, mon_total;   /* warning lamp 0/1, stored emission codes, monitors ready / supported */
    int pad_front, pad_rear;                  /* 0 OK, 1 worn, 2 sensor value invalid */
    volatile int info;                        /* 1 = the fields above were read */
} health_result;
int health_scan_struct(const char *host, unsigned port, health_result *out, volatile sig_atomic_t *running);
/* Description of a fault code of the unit at addr (dtc_<AA>.txt beside the app); 1 = found. */
int health_dtc_text(unsigned addr, unsigned code, char *out, unsigned cap);
void health_dtc_dir(const char *dir);        /* the app's own folder: descriptions are looked up there first and
                                                units.prefs (which units this car has) is kept there */
/* Which candidate units this car has: 1 fitted, 0 not fitted, -1 not known yet. Filled from units.prefs. */
void health_units_load(signed char present[HS_ECUS]);
/* ---- package 34 ---- */
/* the text scan also fills this result (menu page); 0 = no */
void health_scan_capture(health_result *r);
/* the menu page's report text from a structured result: summary line, the units with faults, their codes */
void health_report(const health_result *r, int full, char *out, unsigned cap);

/* One visit to the confirm page: the worker connects, shows speed and gear live, and on `go` clears the prepared units and
 * scans again. The caller holds the diagnostic lock (gw_lease.h) for the whole time. */
enum { HL_CONNECTING = 0, HL_ANSWERS, HL_SILENT, HL_NOLINK };
typedef struct {
    volatile sig_atomic_t alive;                /* 0 = give up at once (app closed) */
    volatile sig_atomic_t stop;                 /* 1 = finish the unit in work, then the new scan */
    volatile sig_atomic_t stop_scan;            /* 1 = end the new scan too (STOP pressed during it) */
    volatile sig_atomic_t go;                   /* the one press on CLEAR NOW */
    volatile sig_atomic_t again;                /* Check again: read speed and gear now */
    volatile int link, guard, speed, gear;      /* HL_*, HG_*, km/h (-1), letter (0) */
    volatile unsigned guard_seq;                /* counts finished standstill checks */
    volatile unsigned long guard_ms;            /* when the last good or bad answer came (hsfz_mono_ms, low word) */
    volatile int done;                          /* 1 = the worker has ended */
    hc_run run;
} health_session;
void health_session_run(const char *host, unsigned port, health_session *s, health_result *res);
#ifdef __cplusplus
}
#endif
#endif
