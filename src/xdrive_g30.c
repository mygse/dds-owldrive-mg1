/* xdrive_g30.c — FINAL xDrive Owl worker logic for the G30 (folded into the plugin .so; no separate QNX exe).
 *
 * Reverse-engineered from our DSC_G30N SGBD (the project notes, work/sgbd) + the inotbarnacle XDriveOwl app (the project notes).
 * G30 mechanism (DSC @0x29): DBE1 = LMV_FUNKTION = "read/SET activation of the longitudinal-torque-distribution
 * (transfer-case) function, current Klemme-15 cycle" (UDS 2E;22). 2E DBE1 01 = AWD (clutch engaged); 2E DBE1 00 = RWD
 * (clutch open), and it AUTO-RESTORES to AWD on the next ignition cycle (built-in safety). Readback: 22 DBE1
 * (STAT_LMV_FUNKTION_AKTIV 0/1) + routine DID A155 (STAT_IST_VERTEILUNG_LAENGSMOMENT_WERT, actual front-axle Nm).
 *
 * Improvements over the experimental original: CAPABILITY-based (reads 22 DBE1 to detect the transfer-case function
 * instead of a hardcoded DSC-index whitelist that excludes the G30), G30-correct readback (DSC 0x29, not the F-series
 * 0x19 LMV), honest "RWD until next ignition cycle" semantics, Park+stationary gating, read-back confirmation.
 *
 * WRITE app (DSC = forbidden-trio). Development only; at-car execution GATED (stationary + Park + user confirm).
 * Integer-only, soft-FP-free (our rails). READ paths reuse hsfz_core; the one 2E write goes through hsfz_exchange. */
#define _POSIX_C_SOURCE 200809L
#include "hsfz_core.h"
#include "xdrive_g30.h"
#include <string.h>
#include <time.h>

enum { DSC = 0x29, EGS = 0x18, DME = 0x12 };

/* ---- read helpers (return the value byte/word, or <0) ---- */
static int dsc_index(int fd, unsigned *idx) {                      /* 22 F150 -> 3-byte identification index */
    unsigned char r[16]; unsigned nrc = 0;
    const unsigned char req[] = {0x22,0xf1,0x50}, pre[] = {0x62,0xf1,0x50};
    int n = hsfz_exchange(fd, DSC, req, 3, pre, 3, r, sizeof r, 800, &nrc);
    if (n < 6) return n == -2 ? -2 : -1;
    *idx = (unsigned)r[n-3] << 16 | (unsigned)r[n-2] << 8 | r[n-1];
    return 0;
}
static int lmv_active(int fd, unsigned *nrc) {                     /* 22 DBE1 -> STAT_LMV_FUNKTION_AKTIV (0/1); <0 if absent */
    unsigned char r[16];
    const unsigned char req[] = {0x22,0xdb,0xe1}, pre[] = {0x62,0xdb,0xe1};
    int n = hsfz_exchange(fd, DSC, req, 3, pre, 3, r, sizeof r, 800, nrc);
    if (n < 4) return n == -2 ? -2 : -1;
    return r[3] ? 1 : 0;
}
static long actual_split_nm(int fd) {                              /* 22 A155 -> STAT_IST_VERTEILUNG_LAENGSMOMENT_WERT (Nm); <0 if unavailable */
    unsigned char r[32]; unsigned nrc = 0;                          /* layout car-verify (SignalScout): take the first u16 after the 3-byte echo */
    const unsigned char req[] = {0x22,0xa1,0x55}, pre[] = {0x62,0xa1,0x55};
    int n = hsfz_exchange(fd, DSC, req, 3, pre, 3, r, sizeof r, 800, &nrc);
    if (n < 5) return -1;
    return (long)((unsigned)r[3] << 8 | r[4]);                      /* Nm, scale 1.0 (per SGBD); display-only */
}

/* ---- gating: stationary + confirmed Park (write only) ---- */
static int stationary_parked(int fd) {
    unsigned char r[8]; unsigned nrc = 0;
    const unsigned char spd[] = {0x01,0x0d}, spd_a[] = {0x41,0x0d};  /* DME OBD speed km/h */
    const unsigned char prk[] = {0x22,0xda,0x2e}, prk_a[] = {0x62,0xda,0x2e}; /* EGS gear/park: byte @ idx3 (0=sel P), idx4 park-state */
    if (hsfz_exchange(fd, DME, spd, 2, spd_a, 2, r, sizeof r, 350, &nrc) < 3 || r[2] != 0) return 0; /* must be 0 km/h */
    int n = hsfz_exchange(fd, EGS, prk, 3, prk_a, 3, r, sizeof r, 350, &nrc);
    if (n < 5) return 0;
    /* EGS DA2E in Park: reply[3] == 0 (selector). reply[4] differs by gearbox unit:
     *  - 6 (engine off) / 1 (running): the units the upstream rule was written for;
     *  - 0: the development car (EGS 0F21D0), measured 2026-12-08: P = 00 00, R = 01 01, N = 02 02, D = 03 03.
     * Because 00 00 is also what an empty answer would look like, that case needs a second witness: the engine
     * unit's selector position 22 5542, measured on the same car as P = 04 (R = 02, N = 01, D = 05). */
    if (r[3] != 0) return 0;
    if (r[4] == 6 || r[4] == 1) return 1;
    if (r[4] == 0) {
        const unsigned char sel[] = {0x22,0x55,0x42}, sel_a[] = {0x62,0x55,0x42};
        unsigned char q[8];
        if (hsfz_exchange(fd, DME, sel, 3, sel_a, 3, q, sizeof q, 350, &nrc) >= 4 && q[3] == 0x04) return 1;
    }
    return 0;
}

/* ---- public entry: ACTION_STATUS, or ACTION_SET with value 0=RWD / 1=AWD ---- */
int xdrive_g30_run(const char *host, unsigned port, int action, unsigned value, char *out, unsigned cap) {
    unsigned pos = 0; out[0] = 0;
    int fd = hsfz_connect(host, port);      /* cable-free link first, also for the switch (the bridge passes exactly this one command, 2026-12-09) */
    (void)action;
    if (fd < 0) { hsfz_emit(out, cap, &pos, "Diagnostic gateway unavailable."); return -1; }

    unsigned idx = 0, nrc = 0;
    int have_idx = dsc_index(fd, &idx) == 0;
    int act = lmv_active(fd, &nrc);                                 /* capability + current state */
    if (act < 0) {
        hsfz_emit(out, cap, &pos, act == -2 ? "xDrive read refused by the DSC (NRC %02X)."
                                            : "No xDrive transfer-case function (DBE1) on this DSC.", nrc);
        xdrive_close(fd); return -1;
    }

    if (action == XDRIVE_ACTION_STATUS) {
        long nm = actual_split_nm(fd);
        hsfz_emit(out, cap, &pos, "%s", act ? "Transfer case: all-wheel drive." : "Transfer case: rear-wheel drive.");
        if (nm >= 0) hsfz_emit(out, cap, &pos, " Front-axle torque: %ld Nm.", nm);
        if (have_idx) hsfz_emit(out, cap, &pos, " DSC %06X.", idx);
        xdrive_close(fd); return 0;
    }

    /* ACTION_SET */
    if (act == (int)value) {
        hsfz_emit(out, cap, &pos, value ? "Already all-wheel drive." : "Already rear-wheel drive.");
        xdrive_close(fd); return 0;
    }
    if (!stationary_parked(fd)) {
        hsfz_emit(out, cap, &pos, "Needs the car stationary and in Park, ignition fully on.");
        xdrive_close(fd); return -1;
    }
    {
        unsigned char r[16];
        const unsigned char req[] = {0x2e,0xdb,0xe1,(unsigned char)value}, ack[] = {0x6e,0xdb,0xe1};
        const struct timespec pause = {0, 250000000};
        int n = -1, tries, cable = 0, gate = 1;
    again_over_cable:
        for (tries = 0; tries < 6; ++tries) {          /* NRC 21 = busy, repeat the request (car 2026-12-08) */
            const struct timespec again = {0, 500000000};
            /* The first command follows the check above (or the cable check below) directly. Every REPEAT is up to
             * several seconds later, so stationary + Park is confirmed again right before it: a car that started to
             * roll or left Park in between gets no command (2026-12-21). When the check cannot be read (busy link),
             * nothing is sent in this round either. */
            if (tries) { gate = stationary_parked(fd); if (!gate) { nanosleep(&again, 0); continue; } }
            n = hsfz_exchange(fd, DSC, req, 4, ack, 3, r, sizeof r, 2400, &nrc);
            if (!(n == -2 && nrc == 0x21)) break;
            nanosleep(&again, 0);
        }
        if (!gate) { hsfz_emit(out, cap, &pos, "Needs the car stationary and in Park, ignition fully on."); xdrive_close(fd); return -1; }
        if (n == -2 && nrc == 0x21 && !cable && hsfz_on_tunnel(fd)) {      /* busy on the cable-free link: is there a cable? (issue 1, 2026-12-16) */
            int fd2; xdrive_close(fd); fd2 = hsfz_connect_cable(host, port); cable = 1;
            if (fd2 < 0) { hsfz_emit(out, cap, &pos, "Refused (NRC 21). On most cars: engine off, ignition on, then try again."); return -1; }
            fd = fd2;
            if (hsfz_on_tunnel(fd)) { hsfz_emit(out, cap, &pos, "Refused (NRC 21). On most cars: engine off, ignition on, then try again."); xdrive_close(fd); return -1; }
            if (!stationary_parked(fd)) { hsfz_emit(out, cap, &pos, "Needs the car stationary and in Park, ignition fully on."); xdrive_close(fd); return -1; }
            goto again_over_cable;
        }
        if (n == -2 && nrc == 0x21) { hsfz_emit(out, cap, &pos, "DSC refused (NRC 21, %d tries). On most cars: engine off, ignition on, then try again.", tries); xdrive_close(fd); return -1; }
        if (n == -2) { hsfz_emit(out, cap, &pos, "DSC refused the request (NRC %02X).", nrc); xdrive_close(fd); return -1; }
        uint64_t deadline = hsfz_mono_ms() + 2000; int now = -1;
        while (hsfz_mono_ms() < deadline) { now = lmv_active(fd, &nrc); if (now == (int)value) break; nanosleep(&pause, 0); }
        if (now == (int)value)
            hsfz_emit(out, cap, &pos, value ? "Confirmed: all-wheel drive restored."
                                            : "Confirmed: rear-wheel drive until the next ignition cycle.");
        else
            hsfz_emit(out, cap, &pos, n >= 3 ? "DSC accepted; transfer-case state unconfirmed."
                                             : "Request could not be confirmed.");
    }
    xdrive_close(fd); return 0;
}
