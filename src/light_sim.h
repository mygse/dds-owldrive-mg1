#ifndef LIGHT_SIM_H
#define LIGHT_SIM_H
/* light_sim - two simulated FLM-02 lamps + body controller + the units the standstill guard asks. Used by the host tests
 * and by the EMULATOR-ONLY demo build of the bridge; never part of a car build. Behaviour from flm02_messages.md H1-H6:
 * command timers, clamping, NRC 13 / 22 / 31, drive back to the bus target, thermal levels. It also keeps a log of
 * everything it was sent, so a test can prove what went out and when. */
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef struct { uint32_t t; uint16_t ecu; uint8_t n, b[8]; int res; } ls_log;
typedef struct {
    /* the car */
    int speed, gear;               /* gear 0 P 1 R 2 N 3 D */
    int egs_running;               /* byte 2 of DA2E in Park: 0 (needs the engine unit's witness), 1 or 6 */
    int seg_dead;                  /* 1 = this car's fault: the segment chip is silent, the lamp never confirms high beam */
    int low, high, dist;           /* what the car asks: low beam 1 off 2 on, high beam 1 off 2 on, distribution */
    int ask[2];                    /* 0.01 degree */
    int volt[2], temp[2][2], lev[2][2], ref[2];
    int busy22[2];                 /* > 0: A54F answers NRC 22 this many times */
    int dead;                      /* 1 = nothing answers */
    int mute_ecu;                  /* this unit does not answer (0 = none) */
    int bus_mute[2];
    /* the lamps */
    int pos[2];
    uint32_t aim_end[2], dist_end[2], pwm_end[2][2]; int aim_to[2], dist_nn[2], pwm[2][2];
    uint32_t t_move[2];
    int gaps;                      /* times an active command ran out while the test still wanted it: counted by the tests */
    ls_log log[4096]; unsigned nlog;
} light_sim;
void ls_init(light_sim *s);
/* one request at time t; reply length, or 0 = no answer. Negative answers are the 3 bytes 7F sid nrc. */
int ls_request(light_sim *s, uint32_t t, unsigned ecu, const unsigned char *u, unsigned n, unsigned char *r);
int ls_active(const light_sim *s, uint32_t t, int lamp);    /* 1 = any test command is running on the lamp */
int ls_pos(light_sim *s, uint32_t t, int lamp);
#ifdef __cplusplus
}
#endif
#endif
