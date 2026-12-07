#ifndef SPORT_DATA_H
#define SPORT_DATA_H
#include <signal.h>   /* sig_atomic_t */

/* SportOwl data layer (new app 2026-11-30, the project notes 7 + 13): the iDrive-7-style sport display.
 * READ-ONLY. A LEAN poller (6 reads per cycle, so the bars move quickly even over the cable-free tunnel):
 *   boost     DME 22 4205 (abs hPa, u16*20/256) minus barometric (OBD 01 33)      -> centi-psi
 *   oil temp  DME 22 F075 @5 (s16, deci-Kelvin)                                   -> degC
 *   torque    DME 22 5717 (s16, deci-Nm, delivered)                               -> Nm
 *   rpm       DME 22 4000 @6 (u16 / 2)
 *   power     Nm * rpm / 7121 (same formula as TuningOwl: deci-Nm * rpm / 71210) -> hp
 *   speed     OBD 01 0D (km/h) -> longitudinal g from the speed change over a fixed 250 ms window (coarse;
 *             the real chassis-sensor value is a CDS property whose format is not verified yet).
 * Same DIDs + scalings as tuning_data.c (SGBD-grounded, car-proven for 4205/5717/4000). Integer-only,
 * literal divisors only. Session peaks are tracked here and cleared when *reset changes. */
#ifdef __cplusplus
extern "C" {
#endif

enum { SP_BOOST, SP_OILT, SP_TORQUE, SP_RPM, SP_SPEED, SP_BARO, SP_LAT, SP_N };   /* bit i of valid = value i fresh */

typedef struct {
    volatile unsigned seq;      /* odd = write in progress */
    int connected;
    unsigned valid;
    int boost_cpsi;             /* gauge pressure, centi-psi (negative = vacuum) */
    int oilt_C;
    int torque_Nm;
    unsigned rpm;
    int hp;
    int speed_kph;
    int long_mg;                /* longitudinal acceleration, milli-g (+ = accelerating) */
    int lat_mg;                 /* lateral acceleration, milli-g (DME 22 4812; sign CAR-VERIFY); valid bit SP_LAT */
    int boost_peak_cpsi, torque_peak_Nm, hp_peak, oilt_peak_C, g_peak_mg;   /* session peaks */
    int grouped;                /* 1 = the five plain values came in one request this round */
} sport_frame;

int sport_poll_run(const char *host, unsigned port, sport_frame *frame,
                   volatile sig_atomic_t *running, volatile sig_atomic_t *reset);

/* Bar position 0..SPORT_STEPS for a value on the scale lo..hi (clamped). Literal-free of runtime division
 * by a variable: callers pass the span as a constant via the helpers below. */
enum { SPORT_STEPS = 40 };
unsigned sport_step_boost(int cpsi);     /* 0..50 psi   */
unsigned sport_step_oil(int degC);       /* 50..150 C   */
unsigned sport_step_torque(int nm);      /* 0..800 Nm   */
unsigned sport_step_hp(int hp);          /* 0..800 hp   */
unsigned sport_step_scaled(int v, int hi);  /* 0..hi on any scale (hi > 0) */
unsigned sport_step_g(int mg);           /* -900..+900 milli-g -> 0..40 (20 = centre) */

#ifdef __cplusplus
}
#endif
#endif
