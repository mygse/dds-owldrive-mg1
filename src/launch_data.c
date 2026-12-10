/* launch_data.c — in-process OBD speed poller + launch timer for LaunchOwl. Connects via the shared
 * hsfz_core (42861 gateway lease, so it coexists with the other diagnostic apps), reads OBD PID 0x0D
 * (road speed, km/h = the single payload byte) from the DME (0x12) at ~50 ms, feeds the pure launch
 * state machine, persists best/last/previous per mode OUTSIDE the Plugins folder, and publishes a
 * seqlock frame. READ-ONLY: OBD service 0x01 reads only — never a write to any ECU. Reconnects on drop
 * and honours the cancel flag exactly like tuning_data.c. Integer-only; constant divisors (no soft-FP). */
#define _POSIX_C_SOURCE 200112L
#include "launch_data.h"
#include "launch_timer.h"
#include "hsfz_core.h"
#include "gw_session.h"
#include <poll.h>
#include <stdio.h>
#include <string.h>

enum { DME = 0x12, SPEED_PID = 0x0D };
enum { TICK_MS = 50, STALE_MS = 1500, DEAD_MS = 4000 };

/* ---- persistence: one text file, "LD2 <selmode>" then 4 lines of "<best> <last> <prev>" ---- */
int launch_prefs_load(const char *path, int *selmode, launch_records recs[LT_MODE_COUNT]) {
    FILE *f;
    char tag[8];
    int sm = -1, i, ok = 1;
    launch_records tmp[LT_MODE_COUNT];
    for (i = 0; i < LT_MODE_COUNT; ++i) { recs[i].best_ms = recs[i].last_ms = recs[i].prev_ms = 0; }
    f = fopen(path, "r");
    if (!f) return 0;
    if (fscanf(f, "%7s %d", tag, &sm) != 2 || strcmp(tag, "LD2") != 0 || sm < 0 || sm >= LT_MODE_COUNT)
        ok = 0;
    for (i = 0; ok && i < LT_MODE_COUNT; ++i) {
        unsigned b, l, p;
        if (fscanf(f, "%u %u %u", &b, &l, &p) != 3 ||
            b > LT_TIMEOUT_MS || l > LT_TIMEOUT_MS || p > LT_TIMEOUT_MS) { ok = 0; break; }
        tmp[i].best_ms = b; tmp[i].last_ms = l; tmp[i].prev_ms = p;
    }
    fclose(f);
    if (!ok) return 0;
    for (i = 0; i < LT_MODE_COUNT; ++i) recs[i] = tmp[i];
    if (selmode) *selmode = sm;
    return 1;
}

int launch_prefs_save(const char *path, int selmode, const launch_records recs[LT_MODE_COUNT]) {
    FILE *f;
    int i;
    if (selmode < 0 || selmode >= LT_MODE_COUNT) selmode = 0;
    f = fopen(path, "w");
    if (!f) return 0;
    fprintf(f, "LD2 %d\n", selmode);
    for (i = 0; i < LT_MODE_COUNT; ++i)
        fprintf(f, "%u %u %u\n", (unsigned)recs[i].best_ms, (unsigned)recs[i].last_ms, (unsigned)recs[i].prev_ms);
    fclose(f);
    return 1;
}

/* progress 0..1000 from start_mkph toward finish — per-mode LITERAL divisor (no runtime division). */
static int bar_permille(int mode, int kph, unsigned start_mkph, int done) {
    unsigned value, num;
    if (done) return 1000;
    if (kph <= 0 || (unsigned)kph * 1000u <= start_mkph) return 0;
    value = (unsigned)kph * 1000u - start_mkph;      /* < span <= 112654 */
    num = value * 1000u;                             /* <= 1.13e8, fits 32 bits */
    switch (mode) {
        case LT_0_60:    return num >= 96561000u  ? 1000 : (int)(num / 96561u);   /* span 96561 */
        case LT_60_130:  return num >= 112654000u ? 1000 : (int)(num / 112654u);  /* span 112654 */
        default:         return num >= 100000000u ? 1000 : (int)(num / 100000u);  /* 0-100 & 100-200 */
    }
}

static void publish(launch_frame *fr, const launch_timer *T, const launch_records *r,
                    int mode, int kph, int connected, uint64_t now, int new_best) {
    int done = (T->state == LT_DONE);
    int speed = (mode == LT_0_100 || mode == LT_100_200) ? kph : lt_mph_from_kph(kph);
    fr->seq++;
    fr->connected = connected;
    fr->mode = mode;
    fr->state = (int)T->state;
    fr->current_kph = kph;
    fr->current_speed = speed;
    fr->elapsed_ms = lt_elapsed(T, now);
    fr->split_ms = T->split30_ms;
    fr->best_ms = r->best_ms;
    fr->last_ms = r->last_ms;
    fr->prev_ms = r->prev_ms;
    fr->new_best = new_best;
    fr->bar_permille = bar_permille(mode, kph, T->start_mkph, done);
    fr->seq++;
}

int launch_poll_run(const char *host, unsigned port, const char *prefs_path, launch_frame *frame,
                    volatile sig_atomic_t *running, volatile sig_atomic_t *mode_req,
                    volatile sig_atomic_t *clear_req) {
    launch_timer T;
    launch_records recs[LT_MODE_COUNT];
    int cur_mode, i, new_best = 0, yielded = 0, fd;
    sig_atomic_t last_clear = clear_req ? *clear_req : 0;
    gw_session S;

    for (i = 0; i < LT_MODE_COUNT; ++i) { recs[i].best_ms = recs[i].last_ms = recs[i].prev_ms = 0; }
    launch_prefs_load(prefs_path, 0, recs);          /* records for display; 0-fallback if absent */
    cur_mode = mode_req ? (int)*mode_req : LT_0_100;
    if (cur_mode < 0 || cur_mode >= LT_MODE_COUNT) cur_mode = LT_0_100;
    lt_set_mode(&T, (enum lt_mode)cur_mode);
    hsfz_set_cancel(running);
    publish(frame, &T, &recs[cur_mode], cur_mode, -1, 0, 0, 0);

    while (hsfz_run_ok()) {
        frame->seq++; frame->connected = 0; frame->seq++;
        fd = gw_session_open(&S, host, port);        /* lease + connect, retry until held or cancelled */
        if (fd < 0) return 0;                         /* cancelled */

        { uint64_t last_ok = hsfz_mono_ms(), last_sample = 0;
          while (hsfz_run_ok()) {
            uint64_t now = hsfz_mono_ms();
            unsigned char b[8];
            int want, n, kph = -1, ev;

            /* mode change requested by the HMI */
            want = mode_req ? (int)*mode_req : cur_mode;
            if (want < 0 || want >= LT_MODE_COUNT) want = cur_mode;
            if (want != cur_mode) {
                cur_mode = want;
                lt_set_mode(&T, (enum lt_mode)cur_mode);
                new_best = 0;
                last_sample = 0;
                launch_prefs_save(prefs_path, cur_mode, recs);   /* persist last-used mode */
            }
            /* clear-records requested */
            if (clear_req && *clear_req != last_clear) {
                last_clear = *clear_req;
                recs[cur_mode].best_ms = recs[cur_mode].last_ms = recs[cur_mode].prev_ms = 0;
                launch_prefs_save(prefs_path, cur_mode, recs);
                lt_set_mode(&T, (enum lt_mode)cur_mode);
                new_best = 0;
            }

            /* read road speed (OBD 01 0D) — km/h is the single payload byte */
            n = hsfz_read_obd(fd, DME, SPEED_PID, b, sizeof b);
            if (n >= 1) { kph = (int)b[0]; last_sample = now; last_ok = now; }
            else if (hsfz_link_dead(now, last_ok, DEAD_MS)) break;             /* link dead -> reconnect */

            /* feed the state machine: real sample, or -1 (unavailable) once a run has gone stale */
            if (n >= 1) ev = lt_update(&T, now, kph);
            else if (last_sample && now - last_sample > STALE_MS) ev = lt_update(&T, now, -1);
            else ev = LT_EV_NONE;

            if (ev == LT_EV_STARTED) new_best = 0;
            if (ev == LT_EV_FINISHED) {
                new_best = record_finish(&recs[cur_mode], T.result_ms);
                launch_prefs_save(prefs_path, cur_mode, recs);
            }

            publish(frame, &T, &recs[cur_mode], cur_mode, kph, 1, now, new_best);

            if (gw_session_pinged(&S)) { yielded = 1; break; }   /* another app wants the gateway */
            { uint64_t el = hsfz_mono_ms() - now; int idle = el < TICK_MS ? (int)(TICK_MS - el) : 2; poll(0, 0, idle); }
          }
        }
        gw_session_close(&S);
        if (!hsfz_run_ok()) return 0;
        frame->seq++; frame->connected = 0; frame->seq++;
        if (yielded) { yielded = 0; gw_session_backoff(); }
    }
    return 0;
}
