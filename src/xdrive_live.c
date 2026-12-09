/* xdrive_live.c — READ-ONLY live telemetry poller for the xDrive graphical monitor (folded into the plugin .so).
 * Reads mode (DSC DBE1), front-axle Nm (LMV DB32, else DSC A155), rpm/speed (OBD), gear (DME 564F), engine torque
 * (DME 5717), gearbox shaft speeds (EGS DA2A) and publishes an xdrive_frame incl. the calculated front/rear split.
 * UDS 0x22 + OBD mode-01 ONLY — no 2E/31, nothing writes to the car. Integer-only, soft-FP-free (our rails).
 * Shares hsfz_core with the rest of the apps. See xdrive_live.h for channel provenance / CAR-VERIFY notes. */
#define _POSIX_C_SOURCE 200809L
#include "hsfz_core.h"
#include "xdrive_live.h"
#include <time.h>
#include <unistd.h>

enum { DSC = 0x29, DME = 0x12, LMV = 0x19, EGS = 0x18 };   /* LMV = transfer-case ECU (Laengsmomentenverteilung) */

/* one UDS/OBD exchange; returns response length into r[], or <0 */
static int rd(int fd, int ecu, const unsigned char *req, unsigned rl,
              const unsigned char *pre, unsigned pl, unsigned char *r, unsigned cap) {
    unsigned nrc = 0;
    return hsfz_exchange(fd, ecu, req, rl, pre, pl, r, cap, 600, &nrc);
}

static const int ratio_x1000[9] = { 0, 4714, 3143, 2106, 1667, 1285, 1000, 839, 667 };   /* ZF 8HP50, gears 1..8 */

unsigned xdrive_udiv(unsigned n, unsigned d) {                 /* shift-subtract: no __aeabi_uidiv on the car */
    unsigned q = 0, bit = 1;
    if (!d) return 0;
    while (d <= n && !(d & 0x80000000u)) { d <<= 1; bit <<= 1; }
    while (bit) { if (n >= d) { n -= d; q |= bit; } d >>= 1; bit >>= 1; }
    return q;
}
int xdrive_gear_ratio(int gear) { return (gear >= 1 && gear <= 8) ? ratio_x1000[gear] : 0; }
int xdrive_ratio_from_speeds(int in_rpm, int out_rpm) {
    int r;
    if (in_rpm < 400 || out_rpm < 100 || in_rpm > 10000 || out_rpm > 10000) return 0;   /* standing / implausible */
    r = (int)xdrive_udiv((unsigned)in_rpm * 1000u, (unsigned)out_rpm);
    return (r >= 600 && r <= 5200) ? r : 0;                    /* outside 8th .. 1st (+ margin) = not a locked gear */
}
int xdrive_gear_from_ratio(int r) {
    int g;
    for (g = 1; g <= 8; ++g) { int t = ratio_x1000[g], d = r > t ? r - t : t - r; if (d * 100 <= t * 6) return g; }
    return -1;
}

int xdrive_split(int eng_nm, int ratio, int front_nm, int *total_nm, int *front_show, int *rear_nm, int *front_pct) {
    int total, front, pct = 0, acc;
    *total_nm = -1; *front_show = front_nm; *rear_nm = -1; *front_pct = -1;
    if (eng_nm > -9000 && eng_nm < XD_MIN_ENG_NM) {            /* engine not driving (idle, overrun): nothing flows.
        The transfer-case figure in this state is clutch pre-load, not drive torque (car 2026-12-05). */
        *total_nm = 0; *front_show = front_nm < 0 ? -1 : 0; *rear_nm = 0; *front_pct = -1; return 0; }
    if (front_nm < 0 || ratio <= 0) return 0;
    total = eng_nm * ratio / 1000;                             /* literal divisor */
    if (total <= 0) return 0;
    if (front_nm > total / 2) { front = total / 2; pct = 50; }  /* cap at half */
    else { front = front_nm; acc = total;                      /* pct = front * 100 / total without dividing */
           while (acc <= front * 100 && pct < 50) { ++pct; acc += total; } }
    *total_nm = total; *front_show = front; *rear_nm = total - front; *front_pct = pct;
    return 1;
}

static void publish(xdrive_frame *f, int connected, int mode, int front, unsigned rpm,
                    int spd, int gear, unsigned valid, int eng, int ratio, int src) {
    int total, show, rear, pct;
    xdrive_split((valid & 32u) ? eng : -9999, ratio, (valid & 2u) ? front : -1, &total, &show, &rear, &pct);
    f->seq++;                       /* odd: write in progress */
    f->connected = connected; f->mode = mode; f->front_nm = front;
    f->rpm = rpm; f->speed_kph = spd; f->gear = gear; f->valid = valid;
    f->eng_nm = eng; f->total_nm = total; f->front_show = show; f->rear_nm = rear; f->front_pct = pct;
    f->ratio_x1000 = ratio; f->ratio_src = src;
    f->seq++;                       /* even: done */
}

int xdrive_live_run(const char *host, unsigned port, xdrive_frame *frame, volatile sig_atomic_t *running) {
    const struct timespec gap = {0, 200000000};   /* 200 ms between sweeps */
    hsfz_set_cancel(running);     /* a stop ends the request in flight within 100 ms (car 2026-12-09: stopping the reader
                                     held the HMI thread for a whole sweep, and the full-screen picture went away) */
    for (;;) {
        if (running && !*running) return 0;
        int fd = hsfz_connect(host, port);
        if (fd < 0) { publish(frame, 0, -1, -1, 0, -1, -1, 0u, 0, 0, 0); nanosleep(&gap, 0); continue; }

        while (!running || *running) {
            unsigned char r[48];
            int mode = -1, front = -1, spd = -1, gear = -1, eng = 0; unsigned rpm = 0, valid = 0;
            static int held_ratio, held_gear, held_n;        /* last measured ratio, kept over a gear change */

            { const unsigned char q[] = {0x22,0xdb,0xe1}, a[] = {0x62,0xdb,0xe1};      /* mode (DBE1) */
              int n = rd(fd, DSC, q, 3, a, 3, r, sizeof r); if (n >= 4) { mode = r[3] ? 1 : 0; valid |= 1u; } }

            /* Torque to the front axle. PRIMARY = the transfer-case ECU itself: LMV 0x19, 22 DB32 LMV_MOMENT
             * (SGBD LMV_G11: STAT_ISTMOMENT_WERT s16 /4 Nm "Istwert des Moments zur Vorderachse", then qualifier,
             * setpoint, qualifier) - the source the user pointed to (the project notes 4). CAR-VERIFY on LMV-02.
             * FALLBACK = DSC A155 (scale unverified). */
            { const unsigned char q[] = {0x22,0xdb,0x32}, a[] = {0x62,0xdb,0x32};
              int n = rd(fd, LMV, q, 3, a, 3, r, sizeof r);
              if (n >= 5) { int v = (int)((unsigned)r[3] << 8 | r[4]); if (v >= 0x8000) v -= 0x10000;
                            front = v / 4; if (front < 0) front = 0; valid |= 2u; }
              else { const unsigned char q2[] = {0x22,0xa1,0x55}, a2[] = {0x62,0xa1,0x55};      /* DSC A155 */
                     n = rd(fd, DSC, q2, 3, a2, 3, r, sizeof r);
                     if (n >= 5) { front = (int)((unsigned)r[3] << 8 | r[4]); valid |= 2u; } } }

            { const unsigned char q[] = {0x01,0x0c}, a[] = {0x41,0x0c};                /* rpm: (A*256+B)/4 */
              int n = rd(fd, DME, q, 2, a, 2, r, sizeof r); if (n >= 4) { rpm = ((unsigned)r[2] << 8 | r[3]) / 4u; valid |= 4u; } }

            { const unsigned char q[] = {0x01,0x0d}, a[] = {0x41,0x0d};                /* speed km/h */
              int n = rd(fd, DME, q, 2, a, 2, r, sizeof r); if (n >= 3) { spd = r[2]; valid |= 8u; } }

            /* gear: DME 22 564F GANG_INTERN "current gear incl. neutral and reverse" (u8, service 22 in the SGBD function
             * table). Until 2026-12-05 this read 22 F0D0, which is a test-routine id and was never answered. The
             * coding of N and R is not known, so only 1..8 is taken; the measured ratio below wins while driving. */
            { const unsigned char q[] = {0x22,0x56,0x4f}, a[] = {0x62,0x56,0x4f};
              int n = rd(fd, DME, q, 3, a, 3, r, sizeof r);
              if (n >= 4) { int g = r[3]; if (g >= 1 && g <= 8) { gear = g; valid |= 16u; } } }

            /* engine torque delivered: DME 22 5717, s16 deci-Nm (same DID TuningOwl uses) -> for the split estimate */
            { const unsigned char q[] = {0x22,0x57,0x17}, a[] = {0x62,0x57,0x17};
              int n = rd(fd, DME, q, 3, a, 3, r, sizeof r);
              if (n >= 5) { int v = (int)((unsigned)r[3] << 8 | r[4]); if (v >= 0x8000) v -= 0x10000; eng = v / 10; valid |= 32u; } }

            /* gearbox ratio for the split: MEASURED from the gearbox shaft speeds when the EGS answers
             * (22 DA2A: input rpm, output rpm, two s16), else the DME gear number through the ratio table.
             * With a measured ratio the gear shown is the nearest 8HP gear (the DME gear offset is unverified). */
            { int ratio = 0, src = 0;
              const unsigned char q[] = {0x22,0xda,0x2a}, a[] = {0x62,0xda,0x2a};
              int n = rd(fd, EGS, q, 3, a, 3, r, sizeof r);
              if (n >= 7) { int in = (int)((unsigned)r[3] << 8 | r[4]), out = (int)((unsigned)r[5] << 8 | r[6]);
                            ratio = xdrive_ratio_from_speeds(in, out);
                            if (ratio) { int g = xdrive_gear_from_ratio(ratio); src = 1;
                                         if (g > 0) { gear = g; valid |= 16u; } } }
              if (ratio && src == 1) { held_ratio = ratio; held_gear = gear; held_n = 8; }
              else if (!ratio && held_n > 0) { --held_n; ratio = held_ratio; src = 1; if (held_gear > 0) { gear = held_gear; valid |= 16u; } }
              if (!ratio && (valid & 16u)) { ratio = xdrive_gear_ratio(gear); if (ratio) src = 2; }
              if (running && !*running) { close(fd); return 0; }   /* stopped mid-sweep: the cut-off reads must not be shown */
              publish(frame, 1, mode, front, rpm, spd, gear, valid, eng, ratio, src); }
            nanosleep(&gap, 0);
            if (running && !*running) { close(fd); return 0; }
        }
        close(fd);
    }
}
