#ifndef HEALTH_POLICY_H
#define HEALTH_POLICY_H
/* health_policy.h - the ONE clear request of Health Owl and when it may leave (package 34, plan work/next_release_design/PLAN.md A5).
 * hp_clear_ok() is called by the app's only send function (health_clear.c hc_send) AND, independently, by the cable-free link
 * program (diagbridge.c) for EVERY request with service 14. It is an allow list: exactly 14 FF FF FF, exactly four bytes, only to
 * an address Health Owl knows. Everything else with service 14 is refused before a byte leaves.
 * NEVER to be added: 31 01 0F 06 (BMW's hidden info memory, user decision 2026-12-27), 14 FF FF 33 and other groups,
 * 31 .. 10 60 (permanent emission faults), any broadcast address.
 *
 * hp_guard = the link program's own standstill check. It cannot see which app is calling, so it lets a clear pass only on a
 * connection that has itself just been told "speed 0" and "Park" by the car (it sees those answers go by). Each pair of answers
 * is good for ONE clear and for four seconds. Rule = xdrive_g30.c stationary_parked. Header-only, integer-only. */
#include "health_addr.h"

enum { HP_DME = 0x12, HP_EGS = 0x18, HP_FRESH_MS = 4000,
       HP_LAMP_FRESH_MS = 9000,   /* lamp commands (Light Owl): its worker lets 'speed 0' and 'Park' be up to 8 s old on a slow link (light_core.h LC_VALUE_MAX_MS) */
       HP_NRC_GUARD = 0xFB,       /* the link program's own refusals of a clear; not used by ISO 14229 for a control unit's answer to 14 */
       HP_NRC_POLICY = 0xFA };
/* HSFZ control word of our own link program: it answers with its build number. Older ones ignore it. Never sent to the car. */
enum { HP_CTRL = 0x4F57, HP_Q_BUILD = 1, HP_NOTE = 2, HP_BUILD_MIN = 1 };

static inline int hp_known(unsigned ecu) { unsigned i; for (i = 0; i < (unsigned)HU_N; ++i) if (HU_ADDR[i] == ecu) return 1; return 0; }
static inline int hp_clear_ok(unsigned ecu, const unsigned char *u, unsigned n) {
    return u && n == 4 && u[0] == 0x14 && u[1] == 0xFF && u[2] == 0xFF && u[3] == 0xFF && ecu <= 0xFFu && hp_known(ecu);
}

/* routines that clear more than the normal fault memory: refused for every unit, also the engine unit */
static inline int hp_never(const unsigned char *u, unsigned n) {
    return n >= 4 && u[0] == 0x31 && ((u[2] == 0x0F && u[3] == 0x06) || (u[2] == 0x10 && u[3] == 0x60));
}

/* speed0 / park: for a clear; set to 0 by a missing answer and used up by one clear.
 * l_speed0 / l_park: for lamp commands (package 35); the last GOOD answer, kept while an answer is missing (it only grows old),
 * set to 0 by any answer that is not 'speed 0' / 'Park' and by a car that moves. Not used up: a lamp command is renewed every few seconds.
 * l_wit: this connection has shown that the gearbox answers 00 00 in Park and the engine unit's selector says Park. From then on
 * Light Owl's worker asks only the selector (light_core.c guard_poll), so for lamp commands the selector alone renews Park. */
typedef struct { unsigned long speed0, park, p00, l_speed0, l_park; int l_wit; } hp_guard;       /* when the answer came, ms + 1; 0 = no (valid) answer */
static inline int hp_recent(unsigned long now, unsigned long t) { return t && now + 1 - t <= (unsigned long)HP_FRESH_MS; }
/* one request and the car's answer (r, rn; a refusal or nothing counts as "not known"). *moved is set when the car is not standing in Park. */
static inline void hp_guard_see(hp_guard *g, unsigned long now, unsigned ecu, const unsigned char *u, unsigned n, const unsigned char *r, unsigned rn, int *moved) {
    if (ecu == HP_DME && n == 2 && u[0] == 0x01 && u[1] == 0x0D) {
        g->speed0 = 0;
        if (rn >= 3 && r[0] == 0x41 && r[1] == 0x0D) { if (r[2] == 0) g->speed0 = g->l_speed0 = now + 1; else { g->l_speed0 = 0; *moved = 1; } }
    } else if (ecu == HP_EGS && n == 3 && u[0] == 0x22 && u[1] == 0xDA && u[2] == 0x2E) {
        g->park = g->p00 = 0;
        if (rn >= 5 && r[0] == 0x62 && r[1] == 0xDA && r[2] == 0x2E) {
            if (r[3] != 0) { g->l_park = 0; *moved = 1; }
            else if (r[4] == 6 || r[4] == 1) { g->park = g->l_park = now + 1; g->l_wit = 0; }
            else if (r[4] == 0) g->p00 = now + 1;                    /* 00 00 may also be an empty answer: needs the engine unit's word */
            else g->l_park = 0;
        }
    } else if (ecu == HP_DME && n == 3 && u[0] == 0x22 && u[1] == 0x55 && u[2] == 0x42) {
        if (rn >= 4 && r[0] == 0x62 && r[1] == 0x55 && r[2] == 0x42) {
            if (r[3] == 0x04) {
                if (hp_recent(now, g->p00)) { g->park = g->p00; g->l_park = now + 1; g->l_wit = 1; }
                else if (g->l_wit) g->l_park = now + 1;
            } else g->park = g->l_park = 0;
        }
        g->p00 = 0;
    }
}
static inline int hp_guard_ok(const hp_guard *g, unsigned long now) { return hp_recent(now, g->speed0) && hp_recent(now, g->park); }
static inline void hp_guard_clear(hp_guard *g) { g->speed0 = g->park = g->p00 = 0; }                    /* one check, one clear */
/* lamp commands: 'speed 0' and 'Park' both seen on this connection, neither older than HP_LAMP_FRESH_MS */
static inline int hp_lamp_ok(const hp_guard *g, unsigned long now) {
    return g->l_speed0 && g->l_park && now + 1 - g->l_speed0 <= (unsigned long)HP_LAMP_FRESH_MS && now + 1 - g->l_park <= (unsigned long)HP_LAMP_FRESH_MS;
}
static inline void hp_guard_moved(hp_guard *g) { g->speed0 = g->park = g->p00 = g->l_speed0 = g->l_park = 0; g->l_wit = 0; }   /* the car moves: nothing stays valid */

#endif
