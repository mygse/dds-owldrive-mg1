#ifndef XDRIVE_LIVE_H
#define XDRIVE_LIVE_H
#include <signal.h>   /* sig_atomic_t */

/* Live telemetry for the xDrive graphical monitor (the "Live Inspection" blueprint screen).
 * READ-ONLY: UDS 0x22 reads + OBD mode-01 only — NOTHING here writes to the car (the RWD/AWD
 * write path stays in xdrive_g30.c, untouched). Integer fixed-point so the ARM build is soft-FP-free.
 * `seq` is bumped before and after each publish (odd = write in progress) for a torn-read guard.
 *
 * Channel provenance (the project notes DID-hunt, our SGBD dumps):
 *   mode      DSC 0x29  22 DBE1   STAT_LMV_FUNKTION_AKTIV (0/1)           [solid]
 *   front_nm  DSC 0x29  22 A155   STAT_IST_VERTEILUNG_LAENGSMOMENT (Nm)   [DID solid; scale CAR-VERIFY]
 *   rpm       DME 0x12  01 0C     OBD engine rpm                          [solid]
 *   speed     DME 0x12  01 0D     OBD vehicle speed (km/h)                [solid]
 *   gear      DME 0x12  22 F0D0   STAT_GANGI (payload offset 18)          [CAR-VERIFY offset+encoding]
 * (A true front/rear split % and an actual engine-torque-in-Nm are NOT exposed on this car — see
 *  the project notes — so the UI shows front-axle Nm + a capacity-scaled bias bar, never a fabricated %.)
 */
#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    volatile unsigned seq;
    int connected;     /* 1 once HSFZ is up */
    int mode;          /* -1 unknown · 0 = RWD (clutch open) · 1 = AWD (DBE1 active) */
    int front_nm;      /* front-axle longitudinal torque, Nm; <0 = n/a */
    unsigned rpm;      /* engine rpm */
    int speed_kph;     /* vehicle speed, km/h; <0 = n/a */
    int gear;          /* 1..8 engaged · 0 = neutral · <0 = unknown */
    unsigned valid;    /* bit0 mode · bit1 front_nm · bit2 rpm · bit3 speed · bit4 gear · bit5 engine torque */
    /* --- calculated front/rear split (user request 2026-11-30; an ESTIMATE, see xdrive_split) --- */
    int eng_nm;        /* engine torque delivered, Nm (DME 22 5717) */
    int total_nm;      /* torque into the transfer case = engine torque x gear ratio; <0 = not computable */
    int front_show;    /* front-axle Nm to display (capped at half of the total when the split is known) */
    int rear_nm;       /* total - front; <0 = n/a */
    int front_pct;     /* front share 0..50 %; <0 = n/a (rear share = 100 - front_pct) */
    int ratio_x1000;   /* gearbox ratio used for the split, x1000; 0 = unknown */
    int ratio_src;     /* 0 none · 1 measured shaft speeds (EGS) · 2 DME gear number + table */
} xdrive_frame;

/* Front/rear split estimate. total = engine torque x gearbox ratio; the front share is the transfer-case
 * clutch torque over that total, capped at 50 % (a clutch-type xDrive cannot send more than half forward; the
 * reported clutch torque can exceed what really flows). Not computable (returns 0, outputs -1) when the engine
 * torque is below XD_MIN_ENG_NM (coasting / light throttle), the ratio is unknown, or the front torque is
 * unknown. Known weakness: with the torque converter open (pulling away) the real total is higher, so the front
 * share reads too high. Integer-only, no division by a variable (xdrive_udiv is a shift-subtract divide).
 *
 * Ratio sources (ratio_x1000, <= 0 = unknown):
 *   PRIMARY  = MEASURED: gearbox input / output shaft speed, EGS 0x18 22 DA2A (SGBD GSZFBCE: two s16, 1/min)
 *              -> xdrive_ratio_from_speeds(); the gear shown is the nearest 8HP gear (xdrive_gear_from_ratio).
 *   FALLBACK = the DME gear number (22 F0D0, offset unverified) through the ZF 8HP50 ratio table
 *              -> xdrive_gear_ratio(). */
enum { XD_MIN_ENG_NM = 40 };
unsigned xdrive_udiv(unsigned n, unsigned d);                  /* n / d, 0 when d == 0 */
int xdrive_gear_ratio(int gear);                               /* gear 1..8 -> ratio x1000, else 0 */
int xdrive_ratio_from_speeds(int in_rpm, int out_rpm);         /* ratio x1000, 0 when not plausible */
int xdrive_gear_from_ratio(int ratio_x1000);                   /* nearest gear 1..8 within 6 %, else -1 */
int xdrive_split(int eng_nm, int ratio_x1000, int front_nm, int *total_nm, int *front_show, int *rear_nm, int *front_pct);


/* Poll loop: connect host:port, continuously read the telemetry into *frame until *running == 0
 * (NULL = run forever). Reuses hsfz_core; reconnects on drop. Returns 0 on clean stop. */
int xdrive_live_run(const char *host, unsigned port, xdrive_frame *frame, volatile sig_atomic_t *running);

#ifdef __cplusplus
}
#endif
#endif
