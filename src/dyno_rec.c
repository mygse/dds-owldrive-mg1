/* dyno_rec.c — pull recorder of Dyno Owl (see dyno_rec.h). 2026-12-21.
 * Integer only. NO division or modulo by a run-time value: averages go through dyno_udiv32 (shift-subtract long
 * division, as launch_timer.c lt_udiv32); the only '/' are by literal constants (100, 71210), which the compiler turns
 * into multiplications. 64-bit arithmetic is not used (a 64-bit division would need __aeabi_ldivmod). */
#define _POSIX_C_SOURCE 200112L
#include "dyno_rec.h"
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

enum { T_MAX_MS = 60000, T_LIFT_MS = 300, T_LOST_MS = 1500, T_NOACC_MS = 2000, GEAR_DROP_RPM = 300, SPAN_MIN_RPM = 1500 };
#define FAST_BITS (DY_V_RPM | DY_V_TQ | DY_V_BOOST | DY_V_BTGT | DY_V_TIMING | DY_V_KNOCK | DY_V_AFR | DY_V_PEDAL)

/* ============================== maths ============================== */
uint32_t dyno_udiv32(uint32_t num, uint32_t den) {
    uint32_t q = 0, rem = 0;
    int i;
    if (!den) return 0;
    for (i = 31; i >= 0; --i) {
        rem = (rem << 1) | ((num >> i) & 1u);
        if (rem >= den) { rem -= den; q |= (uint32_t)1u << i; }
    }
    return q;
}

int dyno_avg(int32_t sum, uint32_t n) {
    uint32_t a, q;
    if (!n) return 0;
    a = sum < 0 ? (uint32_t)(-(sum + 1)) + 1u : (uint32_t)sum;
    q = dyno_udiv32(a + (n >> 1), n);                  /* half away from zero */
    return sum < 0 ? -(int)q : (int)q;
}

int dyno_power_hp(int tq, int rpm) {
    if (tq > 32767) tq = 32767;
    if (tq < -32768) tq = -32768;
    if (rpm < 0) rpm = 0;
    if (rpm > 20000) rpm = 20000;                      /* |tq x rpm| < 2^31 */
    return (int)((long)tq * (long)rpm / DY_POWER_DIV);
}

static int16_t sat16(int v) { return (int16_t)(v > 32767 ? 32767 : v < -32768 ? -32768 : v); }

enum { C_TQ, C_BOOST, C_BTGT, C_TIM, C_AFR, C_N };

void dyno_compute(dyno_run *run) {
    int32_t sum[DY_BINS][C_N];
    uint16_t cnt[DY_BINS][C_N];
    unsigned i, b, k;
    int lo = 0, hi = 0, any = 0, first;
    memset(run->bin, 0, sizeof run->bin);
    memset(sum, 0, sizeof sum); memset(cnt, 0, sizeof cnt);
    run->flags &= ~(unsigned)DY_F_LIFTED;
    for (i = 0; i < run->n && i < DY_CAP; ++i) {
        const dyno_sample *s = &run->s[i];
        dyno_bin *bn;
        if (s->flags & DY_S_LIFTED) run->flags |= DY_F_LIFTED;
        if (!(s->flags & DY_V_RPM) || s->rpm < 0) continue;
        if (!any || s->rpm < lo) lo = s->rpm;
        if (!any || s->rpm > hi) hi = s->rpm;
        any = 1;
        b = (unsigned)s->rpm / 100u;
        if (b >= DY_BINS) b = DY_BINS - 1;
        bn = &run->bin[b];
        bn->n++;
        if (s->flags & DY_S_LIFTED) bn->lifted = 1;
        if (s->flags & DY_V_TQ)     { sum[b][C_TQ] += s->torque;       cnt[b][C_TQ]++; }
        if (s->flags & DY_V_BOOST)  { sum[b][C_BOOST] += s->boost;     cnt[b][C_BOOST]++; }
        if (s->flags & DY_V_BTGT)   { sum[b][C_BTGT] += s->boost_tgt;  cnt[b][C_BTGT]++; }
        if (s->flags & DY_V_TIMING) { sum[b][C_TIM] += s->timing;      cnt[b][C_TIM]++; }
        if (s->flags & DY_V_AFR)    { sum[b][C_AFR] += s->afr;         cnt[b][C_AFR]++; }
        if (s->flags & DY_V_KNOCK) {
            if (!(bn->have & DY_H_KNOCK) || s->knock < bn->knock_worst) bn->knock_worst = s->knock;
            bn->have |= DY_H_KNOCK;
        }
        if ((s->flags & DY_V_BOOST) && (s->flags & DY_V_BTGT)) {
            const int sh = (int)s->boost_tgt - (int)s->boost;
            if (!(bn->have & DY_H_SHORT) || sh > bn->short_worst) bn->short_worst = sat16(sh);
            bn->have |= DY_H_SHORT;
        }
    }
    run->rpm_lo = any ? lo : 0; run->rpm_hi = any ? hi : 0;
    run->duration_ms = run->n ? (uint32_t)run->s[run->n - 1].t - run->s[0].t : 0;
    for (b = 0; b < DY_BINS; ++b) {
        dyno_bin *bn = &run->bin[b];
        static const uint16_t hv[C_N] = { DY_H_TQ, DY_H_BOOST, DY_H_BTGT, DY_H_TIMING, DY_H_AFR };
        int av[C_N];
        if (!bn->n) continue;
        for (k = 0; k < C_N; ++k) { av[k] = cnt[b][k] ? dyno_avg(sum[b][k], cnt[b][k]) : 0; if (cnt[b][k]) bn->have |= hv[k]; }
        bn->torque = sat16(av[C_TQ]); bn->boost = sat16(av[C_BOOST]); bn->boost_tgt = sat16(av[C_BTGT]);
        bn->timing = sat16(av[C_TIM]); bn->afr = sat16(av[C_AFR]);
        if (bn->have & DY_H_TQ) bn->power = sat16(dyno_power_hp(bn->torque, (int)b * 100 + 50));
    }
    /* peaks from the bins */
    run->pk_power = run->pk_power_rpm = run->pk_torque = run->pk_torque_rpm = 0;
    run->pk_boost = run->pk_boost_rpm = run->pk_knock = run->pk_knock_lo = run->pk_knock_hi = run->pk_short = 0;
    first = 1;
    for (b = 0; b < DY_BINS; ++b) {
        const dyno_bin *bn = &run->bin[b];
        if (!bn->n || !(bn->have & DY_H_TQ)) continue;
        if (first || bn->power > run->pk_power) { run->pk_power = bn->power; run->pk_power_rpm = (int)b * 100 + 50; }
        first = 0;
    }
    first = 1;
    for (b = 0; b < DY_BINS; ++b) {
        const dyno_bin *bn = &run->bin[b];
        if (!bn->n || !(bn->have & DY_H_TQ)) continue;
        if (first || bn->torque > run->pk_torque) { run->pk_torque = bn->torque; run->pk_torque_rpm = (int)b * 100 + 50; }
        first = 0;
    }
    first = 1;
    for (b = 0; b < DY_BINS; ++b) {
        const dyno_bin *bn = &run->bin[b];
        if (!bn->n || !(bn->have & DY_H_BOOST)) continue;
        if (first || bn->boost > run->pk_boost) { run->pk_boost = bn->boost; run->pk_boost_rpm = (int)b * 100 + 50; }
        first = 0;
    }
    first = 1;
    for (b = 0; b < DY_BINS; ++b) {
        const dyno_bin *bn = &run->bin[b];
        if (!bn->n) continue;
        if ((bn->have & DY_H_KNOCK) && bn->knock_worst < run->pk_knock) run->pk_knock = bn->knock_worst;
        if ((bn->have & DY_H_KNOCK) && bn->knock_worst < 0) {
            if (!run->pk_knock_hi) run->pk_knock_lo = (int)b * 100;
            run->pk_knock_hi = (int)b * 100 + 100;
        }
        if (bn->have & DY_H_SHORT) { if (first || bn->short_worst > run->pk_short) run->pk_short = bn->short_worst; first = 0; }
    }
}

/* ============================== recorder ============================== */
void dyno_cfg_defaults(dyno_cfg *c) { c->full_dpct = 900; c->lift_dpct = 500; c->manual = 0; c->rearm = 1; }

void dyno_init(dyno_rec *r, const dyno_cfg *c) {
    memset(r, 0, sizeof *r);
    if (c) r->cfg = *c; else dyno_cfg_defaults(&r->cfg);
    r->state = DY_IDLE; r->reason = DY_R_NONE;
}

int dyno_arm(dyno_rec *r) {
    if (r->state != DY_IDLE && r->state != DY_DONE) return -1;
    r->state = DY_ARMED; r->reason = DY_R_NONE; r->start_req = 0; r->run.n = 0;
    return 0;
}

void dyno_disarm(dyno_rec *r) {
    if (r->state == DY_RECORDING) r->reason = DY_R_CANCEL;
    r->state = DY_IDLE; r->start_req = 0; r->run.n = 0;
}

int dyno_start(dyno_rec *r) {
    if (!r->cfg.manual || r->state != DY_ARMED) return -1;
    r->start_req = 1;
    return 0;
}

static void finish(dyno_rec *r, int reason, unsigned keep_n);

int dyno_stop(dyno_rec *r) {
    if (!r->cfg.manual || r->state != DY_RECORDING) return -1;
    finish(r, DY_R_STOP, r->run.n);
    return 0;
}

int dyno_state(const dyno_rec *r) { return r->state; }
int dyno_reason(const dyno_rec *r) { return r->reason; }
const dyno_run *dyno_result(const dyno_rec *r) { return r->state == DY_DONE ? &r->run : 0; }
unsigned dyno_count(const dyno_rec *r) { return (r->state == DY_RECORDING || r->state == DY_DONE) ? r->run.n : 0u; }

const char *dyno_reason_text(int reason) {
    switch (reason) {
    case DY_R_LIFT:    return "lift";
    case DY_R_GEAR:    return "gear change";
    case DY_R_NOACCEL: return "no longer accelerating";
    case DY_R_TIME:    return "time limit";
    case DY_R_LOST:    return "data lost";
    case DY_R_STOP:    return "stopped";
    case DY_R_SHORT:   return "run too short";
    case DY_R_CANCEL:  return "cancelled";
    default:           return "";
    }
}

static void finish(dyno_rec *r, int reason, unsigned keep_n) {
    dyno_run *u = &r->run;
    if (keep_n < u->n) u->n = keep_n;
    u->reason = reason;
    u->flags &= (unsigned)DY_F_MANUAL;
    if (r->slow_s & DY_V_OIL) { u->oil_start = r->oil_s; u->flags |= DY_F_OIL_S; }
    if (r->slow_s & DY_V_IAT) { u->iat_start = r->iat_s; u->flags |= DY_F_IAT_S; }
    if (r->slow_ok & DY_V_OIL) { u->oil_end = r->oil; u->flags |= DY_F_OIL_E; }
    if (r->slow_ok & DY_V_IAT) { u->iat_end = r->iat; u->flags |= DY_F_IAT_E; }
    if (r->slow_s & DY_V_AMB) { u->ambient = r->amb_s; u->flags |= DY_F_AMB; }
    else if (r->slow_ok & DY_V_AMB) { u->ambient = r->amb; u->flags |= DY_F_AMB; }   /* first known during the run */
    u->gear = r->gear_ref;
    dyno_compute(u);
    if (!u->n || u->rpm_hi - u->rpm_lo < SPAN_MIN_RPM) {
        u->n = 0; r->reason = DY_R_SHORT;
        r->state = r->cfg.rearm ? DY_ARMED : DY_IDLE;
        return;
    }
    r->reason = reason; r->state = DY_DONE;
}

static void begin(dyno_rec *r, const dyno_in *in) {
    memset(&r->run, 0, sizeof r->run);
    if (r->cfg.manual) r->run.flags |= DY_F_MANUAL;
    r->state = DY_RECORDING; r->start_req = 0;
    r->t0 = in->t_ms;
    r->max_rpm = -1; r->max_t = in->t_ms; r->max_idx = 0;
    r->prev_rpm_ok = 0; r->prev_rpm = 0; r->gear_ref = 0;
    r->below_on = 0; r->bad_on = 0;
    r->slow_s = r->slow_ok; r->oil_s = r->oil; r->iat_s = r->iat; r->amb_s = r->amb;
}

static void record(dyno_rec *r, const dyno_in *in) {
    dyno_run *u = &r->run;
    const uint32_t t = in->t_ms, dt = t - r->t0;
    const int rpm_ok = (in->valid & DY_V_RPM) != 0, tq_ok = (in->valid & DY_V_TQ) != 0;
    const int ped_ok = !r->cfg.manual && (in->valid & DY_V_PEDAL);
    unsigned idx; dyno_sample *s;

    if (dt >= (uint32_t)T_MAX_MS) { finish(r, DY_R_TIME, u->n); return; }
    if (in->gear > 0 && r->gear_ref > 0 && in->gear != r->gear_ref) { finish(r, DY_R_GEAR, u->n); return; }
    if (in->gear <= 0 && rpm_ok && r->prev_rpm_ok && r->prev_rpm - in->rpm >= GEAR_DROP_RPM) { finish(r, DY_R_GEAR, u->n); return; }

    idx = u->n++;
    s = &u->s[idx];
    s->t = (uint16_t)dt;
    s->flags = (uint16_t)(in->valid & FAST_BITS);
    if (ped_ok && in->pedal < r->cfg.full_dpct) s->flags |= DY_S_LIFTED;
    s->rpm = sat16(in->rpm); s->torque = sat16(in->torque); s->boost = sat16(in->boost); s->boost_tgt = sat16(in->boost_tgt);
    s->timing = sat16(in->timing); s->knock = sat16(in->knock); s->afr = sat16(in->afr); s->pedal = sat16(in->pedal);
    s->gear = (int8_t)(in->gear > 0 && in->gear < 100 ? in->gear : 0); s->pad = 0;

    if (in->gear > 0 && !r->gear_ref) r->gear_ref = in->gear;
    if (rpm_ok) {
        r->prev_rpm_ok = 1; r->prev_rpm = in->rpm;
        if (in->rpm > r->max_rpm) { r->max_rpm = in->rpm; r->max_t = t; r->max_idx = idx; }
    }
    if (ped_ok) {
        if (in->pedal < r->cfg.lift_dpct) { if (!r->below_on) { r->below_on = 1; r->below_t = t; r->below_idx = idx; } }
        else r->below_on = 0;
    }
    if (!rpm_ok || !tq_ok) { if (!r->bad_on) { r->bad_on = 1; r->bad_t = t; r->bad_idx = idx; } }
    else r->bad_on = 0;

    if (r->below_on && t - r->below_t >= (uint32_t)T_LIFT_MS)        finish(r, DY_R_LIFT, r->below_idx);
    else if (r->bad_on && t - r->bad_t >= (uint32_t)T_LOST_MS)       finish(r, DY_R_LOST, r->bad_idx);
    else if (r->max_rpm >= 0 && t - r->max_t >= (uint32_t)T_NOACC_MS) finish(r, DY_R_NOACCEL, r->max_idx + 1u);
    else if (u->n >= DY_CAP)                                         finish(r, DY_R_TIME, u->n);
}

int dyno_feed(dyno_rec *r, const dyno_in *in) {
    if (r->state == DY_ARMED || r->state == DY_RECORDING) {
        if (in->valid & DY_V_OIL) { r->oil = in->oil; r->slow_ok |= DY_V_OIL; }
        if (in->valid & DY_V_IAT) { r->iat = in->iat; r->slow_ok |= DY_V_IAT; }
        if (in->valid & DY_V_AMB) { r->amb = in->ambient; r->slow_ok |= DY_V_AMB; }
    }
    if (r->state == DY_ARMED) {
        if (!(in->valid & DY_V_RPM)) return r->state;
        if (r->cfg.manual) { if (!r->start_req) return r->state; }
        else if (!(in->valid & DY_V_PEDAL) || in->pedal < r->cfg.full_dpct) return r->state;
        begin(r, in);
        record(r, in);
    } else if (r->state == DY_RECORDING) record(r, in);
    return r->state;
}

/* ============================== files ============================== */
static void path_of(char *p, unsigned cap, const char *dir, uint32_t n, const char *ext) {
    snprintf(p, cap, "%s/dyno_%lu.%s", dir, (unsigned long)n, ext);
}

/* "dyno_<digits>.txt" -> number, else 0 */
static uint32_t name_number(const char *nm) {
    uint32_t v = 0; const char *p;
    if (strncmp(nm, "dyno_", 5)) return 0;
    p = nm + 5;
    if (*p < '1' || *p > '9') return 0;
    while (*p >= '0' && *p <= '9') { if (v > 400000000u) return 0; v = v * 10u + (uint32_t)(*p - '0'); ++p; }
    return strcmp(p, ".txt") ? 0 : v;
}

enum { SCAN_MAX = 256 };
/* every run number in dir, ascending; returns the count */
static unsigned scan(const char *dir, uint32_t *nums, unsigned max) {
    DIR *d = opendir(dir); struct dirent *e; unsigned n = 0, i, j;
    if (!d) return 0;
    while ((e = readdir(d)) != 0) {
        uint32_t v = name_number(e->d_name);
        if (v && n < max) nums[n++] = v;
    }
    closedir(d);
    for (i = 1; i < n; ++i) { uint32_t x = nums[i]; for (j = i; j > 0 && nums[j - 1] > x; --j) nums[j] = nums[j - 1]; nums[j] = x; }
    return n;
}

static int write_run(const char *dir, const dyno_run *u, uint32_t number) {
    char tmp[512], fin[512]; FILE *f; unsigned i, nb = 0; int bad;
    path_of(tmp, sizeof tmp, dir, number, "tmp"); path_of(fin, sizeof fin, dir, number, "txt");
    f = fopen(tmp, "w");
    if (!f) return -1;
    fprintf(f, "OWLDYNO %d\n", DY_FILE_VERSION);
    fprintf(f, "H %lu %d %d %lu %u %d %d %d %d %d %d %d %u %d\n", (unsigned long)number, u->keep ? 1 : 0, u->gear,
            (unsigned long)u->duration_ms, u->n, u->rpm_lo, u->rpm_hi, u->oil_start, u->oil_end, u->iat_start, u->iat_end,
            u->ambient, u->flags, u->reason);
    fprintf(f, "P %d %d %d %d %d %d %d %d %d %d\n", u->pk_power, u->pk_power_rpm, u->pk_torque, u->pk_torque_rpm,
            u->pk_boost, u->pk_boost_rpm, u->pk_knock, u->pk_knock_lo, u->pk_knock_hi, u->pk_short);
    for (i = 0; i < DY_BINS; ++i) {
        const dyno_bin *b = &u->bin[i];
        if (!b->n) continue;
        ++nb;
        fprintf(f, "B %u %u %u %d %d %d %d %d %d %d %d %u\n", i, b->n, b->have, b->torque, b->boost, b->boost_tgt, b->timing,
                b->afr, b->knock_worst, b->short_worst, b->power, b->lifted);
    }
    for (i = 0; i < u->n && i < DY_CAP; ++i) {
        const dyno_sample *s = &u->s[i];
        fprintf(f, "S %u %u %d %d %d %d %d %d %d %d %d\n", s->t, s->flags, s->rpm, s->torque, s->boost, s->boost_tgt,
                s->timing, s->knock, s->afr, s->pedal, s->gear);
    }
    fprintf(f, "E %u %u\n", nb, u->n);
    bad = ferror(f) != 0;
    if (fflush(f) != 0) bad = 1;
    if (!bad && fsync(fileno(f)) != 0) bad = 1;
    if (fclose(f) != 0) bad = 1;
    if (bad || rename(tmp, fin) != 0) { remove(tmp); return -1; }
    return 0;
}

/* numbers after the tag character; the whole line must be numbers. Returns the count (at most max), -1 on junk. */
static int nums_of(const char *line, long *v, int max) {
    const char *p = line; char *e; int n = 0;
    for (;;) {
        while (*p == ' ') ++p;
        if (*p == '\n' || *p == '\r' || *p == 0) return n;
        if (n >= max) return -1;
        v[n] = strtol(p, &e, 10);
        if (e == p) return -1;
        if (*e != ' ' && *e != '\n' && *e != '\r' && *e != 0) return -1;
        ++n; p = e;
    }
}

static int fits16(long v) { return v >= -32768 && v <= 32767; }

/* read one line; 0 = EOF, -1 = too long, 1 = ok */
static int get_line(FILE *f, char *b, unsigned cap) {
    size_t l;
    if (!fgets(b, (int)cap, f)) return 0;
    l = strlen(b);
    if (l && b[l - 1] != '\n' && !feof(f)) return -1;
    return 1;
}

static int parse_head(FILE *f, uint32_t number, dyno_run *u) {
    char ln[256]; long v[16];
    if (get_line(f, ln, sizeof ln) != 1 || strcmp(ln, "OWLDYNO 1\n")) return -2;
    if (get_line(f, ln, sizeof ln) != 1 || ln[0] != 'H' || nums_of(ln + 1, v, 16) != 14) return -2;
    if ((uint32_t)v[0] != number || (v[1] != 0 && v[1] != 1) || v[4] < 0 || v[4] > DY_CAP) return -2;
    u->number = number; u->keep = (int)v[1]; u->gear = (int)v[2]; u->duration_ms = (uint32_t)v[3]; u->n = (unsigned)v[4];
    u->rpm_lo = (int)v[5]; u->rpm_hi = (int)v[6]; u->oil_start = (int)v[7]; u->oil_end = (int)v[8];
    u->iat_start = (int)v[9]; u->iat_end = (int)v[10]; u->ambient = (int)v[11]; u->flags = (unsigned)v[12]; u->reason = (int)v[13];
    if (get_line(f, ln, sizeof ln) != 1 || ln[0] != 'P' || nums_of(ln + 1, v, 16) != 10) return -2;
    u->pk_power = (int)v[0]; u->pk_power_rpm = (int)v[1]; u->pk_torque = (int)v[2]; u->pk_torque_rpm = (int)v[3];
    u->pk_boost = (int)v[4]; u->pk_boost_rpm = (int)v[5]; u->pk_knock = (int)v[6]; u->pk_knock_lo = (int)v[7];
    u->pk_knock_hi = (int)v[8]; u->pk_short = (int)v[9];
    return 0;
}

int dyno_load(const char *dir, uint32_t number, dyno_run *u) {
    char p[512], ln[256]; long v[16]; FILE *f; unsigned nb = 0, ns = 0, want_n; int r, k, ended = 0;
    path_of(p, sizeof p, dir, number, "txt");
    f = fopen(p, "r");
    if (!f) return -1;
    memset(u, 0, sizeof *u);
    r = parse_head(f, number, u);
    want_n = u->n;
    while (r == 0 && (k = get_line(f, ln, sizeof ln)) != 0) {
        if (k < 0 || ended) { r = -2; break; }
        if (ln[0] == 'B') {
            dyno_bin *b;
            if (nums_of(ln + 1, v, 16) != 12 || v[0] < 0 || v[0] >= DY_BINS || v[1] <= 0 || v[1] > DY_CAP || v[2] < 0 || v[2] > 0x7F ||
                v[11] < 0 || v[11] > 1) { r = -2; break; }
            for (k = 3; k <= 10; ++k) if (!fits16(v[k])) { r = -2; break; }
            if (r) break;
            b = &u->bin[v[0]];
            if (b->n) { r = -2; break; }                                  /* a bin twice */
            b->n = (uint16_t)v[1]; b->have = (uint16_t)v[2]; b->torque = (int16_t)v[3]; b->boost = (int16_t)v[4];
            b->boost_tgt = (int16_t)v[5]; b->timing = (int16_t)v[6]; b->afr = (int16_t)v[7]; b->knock_worst = (int16_t)v[8];
            b->short_worst = (int16_t)v[9]; b->power = (int16_t)v[10]; b->lifted = (uint8_t)v[11];
            ++nb;
        } else if (ln[0] == 'S') {
            dyno_sample *s;
            if (ns >= want_n || nums_of(ln + 1, v, 16) != 11 || v[0] < 0 || v[0] > 65535 || v[1] < 0 || v[1] > 65535 ||
                v[10] < 0 || v[10] > 99) { r = -2; break; }
            for (k = 2; k <= 9; ++k) if (!fits16(v[k])) { r = -2; break; }
            if (r) break;
            s = &u->s[ns++];
            s->t = (uint16_t)v[0]; s->flags = (uint16_t)v[1]; s->rpm = (int16_t)v[2]; s->torque = (int16_t)v[3];
            s->boost = (int16_t)v[4]; s->boost_tgt = (int16_t)v[5]; s->timing = (int16_t)v[6]; s->knock = (int16_t)v[7];
            s->afr = (int16_t)v[8]; s->pedal = (int16_t)v[9]; s->gear = (int8_t)v[10]; s->pad = 0;
        } else if (ln[0] == 'E') {
            if (nums_of(ln + 1, v, 16) != 2 || (unsigned long)v[0] != nb || (unsigned long)v[1] != ns || ns != want_n) { r = -2; break; }
            ended = 1;
        } else { r = -2; break; }
    }
    fclose(f);
    if (r == 0 && !ended) r = -2;                                         /* cut short */
    if (r) memset(u, 0, sizeof *u);
    return r;
}

unsigned dyno_list(const char *dir, dyno_entry *out, unsigned max) {
    uint32_t nums[SCAN_MAX]; unsigned n = scan(dir, nums, SCAN_MAX), i, k = 0;
    static dyno_run h;                     /* header only is filled; static: keeps 16 KB off the caller's stack */
    for (i = 0; i < n && k < max; ++i) {
        char p[512]; FILE *f; int r;
        path_of(p, sizeof p, dir, nums[i], "txt");
        f = fopen(p, "r");
        if (!f) continue;
        r = parse_head(f, nums[i], &h);
        fclose(f);
        if (r) continue;
        out[k].number = h.number; out[k].keep = h.keep; out[k].gear = h.gear; out[k].reason = h.reason; out[k].flags = h.flags;
        out[k].n = h.n; out[k].duration_ms = h.duration_ms; out[k].rpm_lo = h.rpm_lo; out[k].rpm_hi = h.rpm_hi;
        out[k].pk_power = h.pk_power; out[k].pk_power_rpm = h.pk_power_rpm; out[k].pk_torque = h.pk_torque;
        out[k].pk_torque_rpm = h.pk_torque_rpm; out[k].pk_boost = h.pk_boost; out[k].pk_knock = h.pk_knock;
        ++k;
    }
    return k;
}

/* header KEEP flag of a file: 1 / 0, -1 unreadable header */
static int keep_of(const char *dir, uint32_t number) {
    static dyno_run h; char p[512]; FILE *f; int r;
    path_of(p, sizeof p, dir, number, "txt");
    f = fopen(p, "r");
    if (!f) return -1;
    r = parse_head(f, number, &h);
    fclose(f);
    return r ? -1 : h.keep;
}

uint32_t dyno_save(const char *dir, dyno_run *u, uint32_t *pruned, int *pruned_kept) {
    uint32_t nums[SCAN_MAX], number; unsigned n, i;
    if (pruned) *pruned = 0;
    if (pruned_kept) *pruned_kept = 0;
    n = scan(dir, nums, SCAN_MAX);
    number = n ? nums[n - 1] + 1u : 1u;
    if (write_run(dir, u, number)) return 0;
    u->number = number;
    for (;;) {
        uint32_t victim = 0; int vk = 0;
        n = scan(dir, nums, SCAN_MAX);
        if (n <= DY_MAX_RUNS) break;
        for (i = 0; i < n && !victim; ++i) if (nums[i] != number && keep_of(dir, nums[i]) != 1) victim = nums[i];   /* oldest not kept */
        if (!victim) for (i = 0; i < n && !victim; ++i) if (nums[i] != number) { victim = nums[i]; vk = 1; }        /* all kept */
        if (!victim) break;
        { char p[512]; path_of(p, sizeof p, dir, victim, "txt"); if (remove(p) != 0) break; }
        if (pruned && !*pruned) { *pruned = victim; if (pruned_kept) *pruned_kept = vk; }
    }
    return number;
}

int dyno_keep(const char *dir, uint32_t number, int on) {
    char src[512], tmp[512], ln[256]; long v[16]; FILE *f, *g; int k, line = 0, ended = 0, bad = 0;
    path_of(src, sizeof src, dir, number, "txt"); path_of(tmp, sizeof tmp, dir, number, "tmp");
    f = fopen(src, "r");
    if (!f) return -1;
    g = fopen(tmp, "w");
    if (!g) { fclose(f); return -2; }
    while ((k = get_line(f, ln, sizeof ln)) != 0) {
        ++line;
        if (k < 0 || ended) { bad = -1; break; }
        if (line == 1 && strcmp(ln, "OWLDYNO 1\n")) { bad = -1; break; }
        if (line == 2) {
            const char *p = ln + 1; int c;
            if (ln[0] != 'H' || nums_of(ln + 1, v, 16) != 14 || (uint32_t)v[0] != number) { bad = -1; break; }
            /* rewrite the H line with field 2 (KEEP) replaced, every other field as read */
            fprintf(g, "H %ld %d", v[0], on ? 1 : 0);
            for (c = 2; c < 14; ++c) fprintf(g, " %ld", v[c]);
            fputc('\n', g); (void)p;
            continue;
        }
        if (ln[0] == 'E') ended = 1;
        fputs(ln, g);
    }
    fclose(f);
    if (!bad && !ended) bad = -1;
    if (!bad) {
        if (ferror(g) || fflush(g) != 0 || fsync(fileno(g)) != 0) bad = -2;
    }
    if (fclose(g) != 0 && !bad) bad = -2;
    if (bad || rename(tmp, src) != 0) { remove(tmp); return bad ? bad : -2; }
    return 0;
}
