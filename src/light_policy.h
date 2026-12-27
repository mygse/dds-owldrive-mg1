#ifndef LIGHT_POLICY_H
#define LIGHT_POLICY_H
/* light_policy.h - the ONE list of requests Light Owl may send (the project notes, work/headlight_study/flm02_messages.md H0-H9).
 * light_policy_ok() is called by the app's only send function (light_core.c lw_send) AND, independently, by the cable-free
 * bridge (diagbridge.c) for everything that is not a plain read to the two lamps. It is an allow list: exact unit, service,
 * identifier, length and value range; whatever is not listed is refused before a byte leaves.
 * NEVER to be added: 2E 404C, 2E E3ED, 2E 3000, 2E DA72, 2E 4044 / 4045 / 4052 / 4053, 2E D7AB, 2E D5E6, 31 AFF3 / A549 / A54A /
 * A54D / A550 / A532, 11 xx. Header-only, integer-only, no dependencies: the bridge and the worker compile the same text. */
#ifdef __cplusplus
extern "C" {
#endif

enum { LP_LEFT = 0x43, LP_RIGHT = 0x44, LP_BDC = 0x40, LP_DME = 0x12, LP_EGS = 0x18 };
enum { LP_AIM_MIN = 1650, LP_AIM_MAX = 2250,      /* A54F position: degree x 100 + 2000 (-3.50 .. +2.50) */
       LP_AIM_SPEED_MIN = 2, LP_AIM_SPEED_MAX = 66, /* degree/s x 10; 6.6 deg/s is the motor's own limit */
       LP_TIME_MIN = 1, LP_TIME_MAX = 20,         /* seconds; never 0 (except the D6DC stop), never 255 */
       LP_PWM_MAX = 100, LP_PWM_TIME_MIN = 5, LP_PWM_TIME_MAX = 15,
       LP_OUT_6 = 0x06, LP_OUT_10 = 0x0A };
/* light distributions the DISTRIBUTION page offers: bad weather, town, country road, motorway, high beam */
static const unsigned char LP_DIST[5] = {0x01, 0x03, 0x05, 0x06, 0x0F};

static inline int lp_is_lamp(unsigned ecu) { return ecu == LP_LEFT || ecu == LP_RIGHT; }
static inline int lp_dist_ok(unsigned nn) { unsigned i; for (i = 0; i < sizeof LP_DIST; ++i) if (LP_DIST[i] == nn) return 1; return 0; }

/* 1 = the request may be sent, 0 = refuse */
static inline int light_policy_ok(unsigned ecu, const unsigned char *u, unsigned n) {
    if (!u || n < 2) return 0;
    if (ecu == LP_DME)                                               /* standstill guard */
        return (n == 2 && u[0] == 0x01 && u[1] == 0x0D) || (n == 3 && u[0] == 0x22 && u[1] == 0x55 && u[2] == 0x42);
    if (ecu == LP_EGS) return n == 3 && u[0] == 0x22 && u[1] == 0xDA && u[2] == 0x2E;
    if (ecu == LP_BDC) {
        unsigned did;
        if (n != 3 || u[0] != 0x22) return 0;                        /* the body controller is only ever read */
        did = ((unsigned)u[1] << 8) | u[2];
        return did == 0xD54D || did == 0xD57E || did == 0xD5E6 || did == 0xD604;
    }
    if (!lp_is_lamp(ecu)) return 0;
    if (u[0] == 0x22) {
        unsigned did;
        if (n != 3) return 0;
        did = ((unsigned)u[1] << 8) | u[2];
        return did == 0xD7A7 || did == 0xD6DB || did == 0xE3EE || did == 0xD9F9 || did == 0xD9BC || did == 0xD9FB;
    }
    if (u[0] == 0x2E)                                                /* forced distribution; time 0 = stop */
        return n == 6 && u[1] == 0xD6 && u[2] == 0xDC && u[3] == 0x00 && lp_dist_ok(u[4]) && u[5] <= LP_TIME_MAX;
    if (u[0] == 0x31 && n >= 4 && u[2] == 0xA5) {
        if (u[3] == 0x4F) {                                          /* leveling position */
            unsigned p;
            if (n == 4) return u[1] == 0x02 || u[1] == 0x03;         /* stop, read */
            if (n != 8 || u[1] != 0x01) return 0;
            p = ((unsigned)u[4] << 8) | u[5];
            return p >= LP_AIM_MIN && p <= LP_AIM_MAX && u[6] >= LP_AIM_SPEED_MIN && u[6] <= LP_AIM_SPEED_MAX &&
                   u[7] >= LP_TIME_MIN && u[7] <= LP_TIME_MAX;
        }
        if (u[3] == 0x4B) {                                          /* one output, PWM % */
            if (n == 4) return u[1] == 0x02;                         /* stop */
            return n == 7 && u[1] == 0x01 && (u[4] == LP_OUT_6 || u[4] == LP_OUT_10) && u[5] <= LP_PWM_MAX &&
                   u[6] >= LP_PWM_TIME_MIN && u[6] <= LP_PWM_TIME_MAX;
        }
    }
    return 0;
}

/* 1 = a command that acts on a lamp (needs the standstill guard); stop commands and reads are 0 */
static inline int light_is_act(const unsigned char *u, unsigned n) {
    if (n == 6 && u[0] == 0x2E) return u[5] != 0;
    return n >= 7 && u[0] == 0x31 && u[1] == 0x01;
}

#ifdef __cplusplus
}
#endif
#endif
