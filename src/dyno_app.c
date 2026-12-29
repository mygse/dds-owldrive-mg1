/* dyno_app.c — page / key / recording logic of Dyno Owl FS (see dyno_app.h). 2026-12-21.
 * Integer only; the only '/' are by literal constants. */
#define _POSIX_C_SOURCE 200112L
#include "dyno_app.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include "owl_lang.h"   /* counts and special signs in texts; last */

#define BIT(id) (1u << (id))
#define WANT_RUN  (BIT(OV_RPM) | BIT(OV_TORQUE) | BIT(OV_BOOST) | BIT(OV_TIMING) | BIT(OV_KNOCK_RETARD) | BIT(OV_AFR) | \
                   BIT(OV_PEDAL) | BIT(OV_GEAR) | BIT(OV_OIL_TEMP) | BIT(OV_IAT) | BIT(OV_AMBIENT))
#define WANT_READY (BIT(OV_RPM) | BIT(OV_PEDAL) | BIT(OV_GEAR) | BIT(OV_OIL_TEMP) | BIT(OV_IAT))
enum { REACH_TOL = 30 };   /* boost counts as "at target" within 0.3 psi (centi-psi) */

static int busy(const dyno_app *d) { const int s = dyno_state(&d->rec); return s == DY_ARMED || s == DY_RECORDING; }
static int nm_of(int dnm) { return dnm >= 0 ? (dnm + 5) / 10 : -((-dnm + 5) / 10); }

/* intake temperature (start, else end) from the H line of a run file; FSD_NONE when unknown */
static int iat_of(const char *dir, uint32_t number) {
    char p[256], ln[256]; FILE *f; long v[14]; int k = 0; const char *q;
    snprintf(p, sizeof p, "%s/dyno_%lu.txt", dir, (unsigned long)number);
    f = fopen(p, "r");
    if (!f) return FSD_NONE;
    if (!fgets(ln, sizeof ln, f) || !fgets(ln, sizeof ln, f) || ln[0] != 'H') { fclose(f); return FSD_NONE; }
    fclose(f);
    q = ln + 1;
    while (k < 14) {
        char *e; long x;
        while (*q == ' ') ++q;
        x = strtol(q, &e, 10);
        if (e == q) break;
        v[k++] = x; q = e;
    }
    if (k != 14) return FSD_NONE;
    /* H number keep gear duration n rpm_lo rpm_hi oil_s oil_e iat_s iat_e ambient flags reason */
    if (v[12] & DY_F_IAT_S) return (int)v[9];
    if (v[12] & DY_F_IAT_E) return (int)v[10];
    return FSD_NONE;
}

void da_refresh_list(dyno_app *d) {
    unsigned i;
    d->nlist = dyno_list(d->dir, d->list, DY_MAX_RUNS);
    for (i = 0; i < d->nlist; ++i) d->liat[i] = iat_of(d->dir, d->list[i].number);
    if (d->cursor >= (int)d->nlist) d->cursor = d->nlist ? (int)d->nlist - 1 : 0;
    if (d->cursor < 0) d->cursor = 0;
}

static int list_index(const dyno_app *d, uint32_t number) {
    unsigned i;
    for (i = 0; i < d->nlist; ++i) if (d->list[i].number == number) return (int)i;
    return -1;
}

void da_init(dyno_app *d, const char *dir) {
    memset(d, 0, sizeof *d);
    strncpy(d->dir, dir, sizeof d->dir - 1);
    dyno_init(&d->rec, 0);
    d->page = FSD_P_READY; d->back_page = FSD_P_READY;
    mkdir(d->dir, 0755);                                   /* outside the Plugins folder; EEXIST is fine */
    da_refresh_list(d);
}

void da_enter(dyno_app *d, uint32_t now_ms) {
    d->manual = 0; d->pedal_seen = 0; d->want_on = 0; d->want_t0 = now_ms;
    d->rec.cfg.manual = 0;
    d->have_seq = 0; d->connected = 0; d->live_ok = 0;
    d->page = FSD_P_READY; d->back_page = FSD_P_READY;   /* opening the app shows the Ready page */
    mkdir(d->dir, 0755);
    da_refresh_list(d);
}

void da_leave(dyno_app *d) {
    if (busy(d)) dyno_disarm(&d->rec);                      /* no reader while the page is not shown */
    d->have_seq = 0; d->connected = 0; d->want_on = 0;
}

void da_want(const dyno_app *d, unsigned *want, unsigned *want_tgt) {
    if (busy(d)) { *want = WANT_RUN; *want_tgt = BIT(OV_BOOST); return; }
    *want_tgt = 0u;
    *want = d->page == FSD_P_READY ? WANT_READY : 0u;
}

static void set_manual(dyno_app *d) {
    d->manual = 1;
    d->rec.cfg.manual = 1;                                   /* dyno_rec reads cfg on every call; no run is in progress */
}

/* the recorder ended a run: save and show it, or remember why it was rejected */
static void after_feed(dyno_app *d, int before) {
    const int now = dyno_state(&d->rec);
    if (before == DY_RECORDING && now == DY_DONE) {
        uint32_t pruned = 0; int pk = 0, ib, ia;
        mkdir(d->dir, 0755);
        if (dyno_save(d->dir, &d->rec.run, &pruned, &pk) == 0) { d->msg = DA_MSG_SAVE_FAILED; d->msg_num = 0; d->rec.run.number = 0; }
        else { d->msg = DA_MSG_NONE; ++d->saves; }
        ib = d->have_b ? (int)d->b.number : -1;
        memcpy(&d->a, &d->rec.run, sizeof d->a); d->have_a = 1;
        d->reason = DY_R_NONE;
        da_refresh_list(d);
        ia = list_index(d, d->a.number);
        if (ib >= 0 && list_index(d, (uint32_t)ib) < 0) d->have_b = 0;   /* the compare run was pruned */
        if (ia >= 0) d->cursor = (int)d->nlist - 1 - ia;
        d->page = FSD_P_RESULT;
    } else if (before == DY_RECORDING && now != DY_RECORDING) {
        d->reason = dyno_reason(&d->rec);                  /* DY_R_SHORT (also "lost with nothing usable"), cancel */
        if (d->reason == DY_R_CANCEL) d->reason = DY_R_NONE;
    }
}

static void feed(dyno_app *d, const dyno_in *in) {
    const int before = dyno_state(&d->rec);
    dyno_feed(&d->rec, in);
    after_feed(d, before);
}

void da_frame(dyno_app *d, const owl_frame *f, uint32_t now_ms) {
    const unsigned fr = f->connected ? f->fresh : 0u, tf = f->connected ? f->tfresh : 0u;
    unsigned want, wt;
    d->connected = f->connected != 0;
    /* live values for the Ready page */
    d->live_ok = 0;
    if (fr & BIT(OV_RPM))      { d->live[0] = (int)f->val[OV_RPM];      d->live_ok |= 1u; }
    if (fr & BIT(OV_PEDAL))    { d->live[1] = (int)f->val[OV_PEDAL];    d->live_ok |= 2u; }
    if ((fr & BIT(OV_GEAR)) && f->val[OV_GEAR] > 0) { d->live[2] = (int)f->val[OV_GEAR]; d->live_ok |= 4u; }
    if (fr & BIT(OV_OIL_TEMP)) { d->live[3] = (int)f->val[OV_OIL_TEMP]; d->live_ok |= 8u; }
    if (fr & BIT(OV_IAT))      { d->live[4] = (int)f->val[OV_IAT];      d->live_ok |= 16u; }

    /* manual mode: no fresh pedal value within DA_PEDAL_WAIT_MS of link up while the pedal is asked for */
    if (fr & BIT(OV_PEDAL)) d->pedal_seen = 1;
    da_want(d, &want, &wt);
    if (!d->manual && !d->pedal_seen) {
        if (d->connected && (want & BIT(OV_PEDAL))) {
            if (!d->want_on) { d->want_on = 1; d->want_t0 = now_ms; }
            else if (now_ms - d->want_t0 >= (uint32_t)DA_PEDAL_WAIT_MS && dyno_state(&d->rec) != DY_RECORDING) set_manual(d);
        } else d->want_on = 0;
    }

    /* one sample per new frame */
    if (!d->have_seq) { d->have_seq = 1; d->last_seq = f->seq; d->last_new_t = now_ms; d->last_gap_t = now_ms; return; }
    if (f->seq != d->last_seq) {
        dyno_in in; memset(&in, 0, sizeof in);
        d->last_seq = f->seq; d->last_new_t = now_ms; d->last_gap_t = now_ms;
        in.t_ms = now_ms;
        if (fr & BIT(OV_RPM))           { in.valid |= DY_V_RPM;    in.rpm = (int)f->val[OV_RPM]; }
        if (fr & BIT(OV_TORQUE))        { in.valid |= DY_V_TQ;     in.torque = (int)f->val[OV_TORQUE]; }
        if (fr & BIT(OV_BOOST))         { in.valid |= DY_V_BOOST;  in.boost = (int)f->val[OV_BOOST]; }
        if (tf & BIT(OV_BOOST))         { in.valid |= DY_V_BTGT;   in.boost_tgt = (int)f->tgt[OV_BOOST]; }
        if (fr & BIT(OV_TIMING))        { in.valid |= DY_V_TIMING; in.timing = (int)f->val[OV_TIMING]; }
        if (fr & BIT(OV_KNOCK_RETARD))  { in.valid |= DY_V_KNOCK;  in.knock = (int)f->val[OV_KNOCK_RETARD]; }
        if (fr & BIT(OV_AFR))           { in.valid |= DY_V_AFR;    in.afr = (int)f->val[OV_AFR]; }
        if (fr & BIT(OV_PEDAL))         { in.valid |= DY_V_PEDAL;  in.pedal = (int)f->val[OV_PEDAL]; }
        if (fr & BIT(OV_OIL_TEMP))      { in.valid |= DY_V_OIL;    in.oil = (int)f->val[OV_OIL_TEMP]; }
        if (fr & BIT(OV_IAT))           { in.valid |= DY_V_IAT;    in.iat = (int)f->val[OV_IAT]; }
        if (fr & BIT(OV_AMBIENT))       { in.valid |= DY_V_AMB;    in.ambient = (int)f->val[OV_AMBIENT]; }
        in.gear = (fr & BIT(OV_GEAR)) && f->val[OV_GEAR] > 0 && f->val[OV_GEAR] < 100 ? (int)f->val[OV_GEAR] : 0;
        feed(d, &in);
        return;
    }
    /* no new frame: while recording, a silent link becomes empty samples so the "data lost" rule can end the run */
    if (dyno_state(&d->rec) == DY_RECORDING && (now_ms - d->last_new_t >= (uint32_t)DA_GAP_MS || !d->connected) &&
        now_ms - d->last_gap_t >= (uint32_t)DA_GAP_STEP_MS) {
        dyno_in in; memset(&in, 0, sizeof in);
        in.t_ms = now_ms; d->last_gap_t = now_ms;
        feed(d, &in);
    }
}

/* ------------------------------------------------------------------ keys */
static void record_again(dyno_app *d) {
    if (!busy(d)) { dyno_arm(&d->rec); d->reason = DY_R_NONE; }
    d->msg = DA_MSG_NONE;
    d->page = FSD_P_READY;
}
static void toggle_keep(dyno_app *d, uint32_t number) {
    int i = list_index(d, number), on, rc;
    if (!number || i < 0) return;
    on = d->list[i].keep ? 0 : 1;
    rc = dyno_keep(d->dir, number, on);
    if (rc != 0) { d->msg = DA_MSG_KEEP_FAILED; d->msg_num = number; return; }
    if (d->have_a && d->a.number == number) d->a.keep = on;
    if (d->have_b && d->b.number == number) d->b.keep = on;
    d->msg = DA_MSG_NONE;
    da_refresh_list(d);
}
/* other saved runs than the shown one, newest first: index into list of the k-th, -1 when none */
static int other_count(const dyno_app *d) {
    unsigned i; int n = 0;
    for (i = 0; i < d->nlist; ++i) if (!d->have_a || d->list[i].number != d->a.number) ++n;
    return n;
}
static int load_b(dyno_app *d, uint32_t number) {
    if (dyno_load(d->dir, number, &d->b) != 0) { d->have_b = 0; d->msg = DA_MSG_LOAD_FAILED; d->msg_num = number; return -1; }
    d->have_b = 1;
    return 0;
}
/* step = 0: keep the current compare run if it is still valid, else take the newest other; step = 1: next older other
 * run, wrapping to the newest */
static void pick_b(dyno_app *d, int step) {
    int start, i, n = (int)d->nlist, tries;
    if (!other_count(d)) { d->have_b = 0; return; }
    if (!step && d->have_b && list_index(d, d->b.number) >= 0 && (!d->have_a || d->b.number != d->a.number)) return;
    start = d->have_b ? list_index(d, d->b.number) : -1;
    if (start < 0 || !step) start = n;                   /* from the newest */
    i = start;
    for (tries = 0; tries < n; ++tries) {
        i = i - 1 < 0 ? n - 1 : i - 1;
        if (d->have_a && d->list[i].number == d->a.number) continue;
        if (load_b(d, d->list[i].number) == 0) return;
    }
    d->have_b = 0;
}

void da_key(dyno_app *d, int k, uint32_t now_ms) {
    const int st = dyno_state(&d->rec);
    (void)now_ms;
    if (d->msg != DA_MSG_SAVE_FAILED) d->msg = DA_MSG_NONE;
    switch (d->page) {
    case FSD_P_READY:
        if (k == 0) {
            if (!d->manual) {
                if (st == DY_ARMED || st == DY_RECORDING) { dyno_disarm(&d->rec); d->reason = DY_R_NONE; }
                else { dyno_arm(&d->rec); d->reason = DY_R_NONE; d->msg = DA_MSG_NONE; }
            } else {
                if (st == DY_RECORDING) { dyno_stop(&d->rec); after_feed(d, DY_RECORDING); }
                else if (st == DY_ARMED && d->rec.start_req) dyno_disarm(&d->rec);
                else { if (st != DY_ARMED) dyno_arm(&d->rec); dyno_start(&d->rec); d->reason = DY_R_NONE; d->msg = DA_MSG_NONE; }
            }
        } else if (k == 1) { d->back_page = FSD_P_READY; d->page = FSD_P_RUNS; da_refresh_list(d); }
        break;
    case FSD_P_RESULT: case FSD_P_BOOST: case FSD_P_COMPARE:
        if (k == 0) record_again(d);
        else if (k == 1) d->page = d->page == FSD_P_RESULT ? FSD_P_BOOST : FSD_P_RESULT;
        else if (k == 2) {
            if (d->page != FSD_P_COMPARE) { d->page = FSD_P_COMPARE; da_refresh_list(d); pick_b(d, 0); }
            else pick_b(d, 1);
        }
        else if (k == 3) { d->back_page = d->page; d->page = FSD_P_RUNS; da_refresh_list(d);
                           if (d->have_a) { int i = list_index(d, d->a.number); if (i >= 0) d->cursor = (int)d->nlist - 1 - i; } }
        else if (k == 4 && d->have_a) toggle_keep(d, d->a.number);
        break;
    case FSD_P_RUNS:
        if (k == 0) { if (d->nlist) d->cursor = d->cursor + 1 >= (int)d->nlist ? 0 : d->cursor + 1; }
        else if (k == 1 && d->nlist) {
            const uint32_t num = d->list[d->nlist - 1 - (unsigned)d->cursor].number;
            if (dyno_load(d->dir, num, &d->a) == 0) { d->have_a = 1; d->page = FSD_P_RESULT; if (d->have_b && d->b.number == num) d->have_b = 0; }
            else { d->have_a = 0; d->msg = DA_MSG_LOAD_FAILED; d->msg_num = num; }
        }
        else if (k == 2 && d->nlist) toggle_keep(d, d->list[d->nlist - 1 - (unsigned)d->cursor].number);
        else if (k == 3) d->page = (d->back_page != FSD_P_RUNS && (d->back_page == FSD_P_READY || d->have_a)) ? d->back_page : FSD_P_READY;
        break;
    default: d->page = FSD_P_READY; break;
    }
}

int da_key_count(const dyno_app *d) {
    switch (d->page) { case FSD_P_READY: return 2; case FSD_P_RUNS: return 4; default: return 5; }
}
const char *da_key_label(const dyno_app *d, int k) {
    const int st = dyno_state(&d->rec);
    const int kept = d->have_a && d->a.keep;
    switch (d->page) {
    case FSD_P_READY:
        if (k == 0) {
            if (d->manual) return (st == DY_RECORDING || (st == DY_ARMED && d->rec.start_req)) ? "STOP" : "START";
            return (st == DY_ARMED || st == DY_RECORDING) ? "CANCEL" : "ARM";
        }
        return k == 1 ? "RUNS" : "";
    case FSD_P_RESULT: case FSD_P_BOOST: case FSD_P_COMPARE: {
        static const char *const lab[3][5] = { {"RECORD", "BOOST + TIMING", "COMPARE", "RUNS", "KEEP"},
                                               {"RECORD", "RESULT", "COMPARE", "RUNS", "KEEP"},
                                               {"RECORD", "RESULT", "OTHER RUN", "RUNS", "KEEP"} };
        if (k < 0 || k > 4) return "";
        if (k == 4) return kept ? "UNKEEP" : "KEEP";
        return lab[d->page - FSD_P_RESULT][k]; }
    case FSD_P_RUNS: {
        static const char *const lab[4] = {"NEXT", "OPEN", "KEEP", "BACK"};
        if (k == 2 && d->nlist && d->list[d->nlist - 1 - (unsigned)d->cursor].keep) return "UNKEEP";
        return k >= 0 && k < 4 ? lab[k] : ""; }
    default: return "";
    }
}

/* ------------------------------------------------------------------ renderer state */
static void put_bins(const dyno_run *r, fs_dyno *dy, int which) {
    int i;
    for (i = 0; i < FS_DB; ++i) {
        const dyno_bin *bn = &r->bin[FS_DB0 + i];
        unsigned char f = 0;
        if (!bn->n) { dy->bf[which][i] = 0; continue; }
        f |= FS_B_DATA;
        if (bn->have & DY_H_TQ) { f |= FS_B_TQ; dy->tq[which][i] = (short)nm_of(bn->torque); dy->hp[which][i] = bn->power; }
        if (bn->lifted) f |= FS_B_LIFTED;
        if (!which) {
            if (bn->have & DY_H_BOOST)  { f |= FS_B_BOOST; dy->boost[i] = bn->boost; }
            if (bn->have & DY_H_BTGT)   { f |= FS_B_BTGT; dy->btgt[i] = bn->boost_tgt; }
            if (bn->have & DY_H_TIMING) { f |= FS_B_TIMING; dy->timing[i] = bn->timing; }
            if ((bn->have & DY_H_KNOCK) && bn->knock_worst < 0) { f |= FS_B_KNOCK; dy->knock[i] = bn->knock_worst; }
        }
        dy->bf[which][i] = f;
    }
}

static void run_figures(const dyno_run *r, int *n) {
    int b, reach = -1, sh = 0, shr = -1, first = 1, top = -1, afr_lo = -1, afr_hi = -1;
    n[FSD_A] = 1;
    n[FSD_A_NUM] = (int)r->number; n[FSD_A_FLAGS] = (int)r->flags; n[FSD_A_KEEP] = r->keep ? 1 : 0; n[FSD_A_GEAR] = r->gear;
    n[FSD_A_MS] = (int)r->duration_ms; n[FSD_A_N] = (int)r->n; n[FSD_A_RLO] = r->rpm_lo; n[FSD_A_RHI] = r->rpm_hi;
    n[FSD_A_OIL] = (r->flags & DY_F_OIL_S) ? r->oil_start : (r->flags & DY_F_OIL_E) ? r->oil_end : FSD_NONE;
    n[FSD_A_IAT] = (r->flags & DY_F_IAT_S) ? r->iat_start : (r->flags & DY_F_IAT_E) ? r->iat_end : FSD_NONE;
    n[FSD_A_PWR] = r->pk_power; n[FSD_A_PWR_RPM] = r->pk_power_rpm; n[FSD_A_TQ] = r->pk_torque; n[FSD_A_TQ_RPM] = r->pk_torque_rpm;
    n[FSD_A_BOOST] = r->pk_boost; n[FSD_A_BOOST_RPM] = r->pk_boost_rpm;
    n[FSD_A_BOOST_TGT] = FSD_NONE;
    if (r->pk_boost_rpm > 0) { const dyno_bin *bn = &r->bin[r->pk_boost_rpm / 100]; if (bn->have & DY_H_BTGT) n[FSD_A_BOOST_TGT] = bn->boost_tgt; }
    n[FSD_A_KNOCK] = r->pk_knock; n[FSD_A_KNOCK_LO] = r->pk_knock_lo; n[FSD_A_KNOCK_HI] = r->pk_knock_hi;
    for (b = 0; b < DY_BINS; ++b) {
        const dyno_bin *bn = &r->bin[b];
        if (!bn->n) continue;
        if (reach < 0 && (bn->have & DY_H_BOOST) && (bn->have & DY_H_BTGT) && bn->boost >= bn->boost_tgt - REACH_TOL) reach = b;
        if (bn->have & DY_H_TIMING) top = b;
        if (bn->have & DY_H_AFR) {
            if (afr_lo < 0 || bn->afr < afr_lo) afr_lo = bn->afr;
            if (afr_hi < 0 || bn->afr > afr_hi) afr_hi = bn->afr;
        }
    }
    for (b = reach < 0 ? 0 : reach; b < DY_BINS; ++b) {            /* shortfall after the target was first reached */
        const dyno_bin *bn = &r->bin[b];
        if (!bn->n || !(bn->have & DY_H_SHORT)) continue;
        if (first || bn->short_worst > sh) { sh = bn->short_worst; shr = b * 100 + 50; }
        first = 0;
    }
    n[FSD_A_REACH_RPM] = reach < 0 ? -1 : reach * 100 + 50;
    n[FSD_A_SHORT] = sh; n[FSD_A_SHORT_RPM] = shr;
    n[FSD_A_TOP_TIM] = top < 0 ? 0 : r->bin[top].timing; n[FSD_A_TOP_RPM] = top < 0 ? -1 : top * 100 + 50;
    n[FSD_A_AFR_LO] = afr_lo; n[FSD_A_AFR_HI] = afr_hi;
    n[FSD_A_REASON] = r->reason;
}

static void cpy(char *d, const char *s) { strncpy(d, s, FS_SLEN - 1); d[FS_SLEN - 1] = 0; }

void da_fill(const dyno_app *d, fs_state *st) {
    int *n = st->n, i;
    const int state = dyno_state(&d->rec);
    memset(n, 0, sizeof st->n); memset(st->s, 0, sizeof st->s); memset(&st->dy, 0, sizeof st->dy);
    st->page = (unsigned short)d->page;
    n[FSD_STATE] = state; n[FSD_MANUAL] = d->manual; n[FSD_REASON] = d->reason;
    n[FSD_POINTS] = (int)dyno_count(&d->rec);
    n[FSD_TENTHS] = state == DY_RECORDING && d->rec.run.n ? (int)d->rec.run.s[d->rec.run.n - 1].t / 100 : 0;
    n[FSD_LIVE_OK] = (int)d->live_ok;
    n[FSD_RPM] = d->live[0]; n[FSD_PEDAL] = d->live[1]; n[FSD_GEAR] = d->live[2]; n[FSD_OIL] = d->live[3]; n[FSD_IAT] = d->live[4];
    n[FSD_FULL] = d->rec.cfg.full_dpct;
    n[FSD_REF_IAT] = FSD_NONE;
    if (d->nlist) { n[FSD_REF_RUN] = (int)d->list[d->nlist - 1].number; n[FSD_REF_IAT] = d->liat[d->nlist - 1]; n[FSD_REF_GEAR] = d->list[d->nlist - 1].gear; }
    if (d->have_a) { run_figures(&d->a, n); put_bins(&d->a, &st->dy, 0); }
    n[FSD_OTHERS] = 0;
    for (i = 0; i < (int)d->nlist; ++i) if (!d->have_a || d->list[i].number != d->a.number) ++n[FSD_OTHERS];
    if (d->have_b && d->page == FSD_P_COMPARE) {
        n[FSD_B] = 1; n[FSD_B_NUM] = (int)d->b.number; n[FSD_B_PWR] = d->b.pk_power; n[FSD_B_TQ] = d->b.pk_torque;
        n[FSD_B_GEAR] = d->b.gear; n[FSD_B_FLAGS] = (int)d->b.flags;
        n[FSD_B_IAT] = (d->b.flags & DY_F_IAT_S) ? d->b.iat_start : (d->b.flags & DY_F_IAT_E) ? d->b.iat_end : FSD_NONE;
        put_bins(&d->b, &st->dy, 1);
    }
    n[FSD_L_COUNT] = (int)d->nlist; n[FSD_L_CURSOR] = d->cursor;
    for (i = 0; i < (int)d->nlist && i < FSD_L_MAX; ++i) {
        const unsigned li = d->nlist - 1 - (unsigned)i;        /* newest first */
        const dyno_entry *e = &d->list[li];
        int *row = &n[FSD_L0 + 5 * i];
        row[0] = (int)e->number;
        row[1] = (e->gear & 0xFF) | (int)((e->flags & 0xFFu) << 8) | (e->keep ? 1 << 16 : 0);
        row[2] = e->pk_power; row[3] = e->pk_torque; row[4] = d->liat[li];
    }
    /* s[0] message, s[1..5] key labels, s[6] reason line */
    if (d->msg == DA_MSG_SAVE_FAILED) cpy(st->s[0], "The run could not be saved.");
    else if (d->msg == DA_MSG_LOAD_FAILED) snprintf(st->s[0], FS_SLEN, "Run %lu could not be read.", (unsigned long)d->msg_num);
    else if (d->msg == DA_MSG_KEEP_FAILED) snprintf(st->s[0], FS_SLEN, "Run %lu: the KEEP mark was not saved.", (unsigned long)d->msg_num);
    for (i = 0; i < 5; ++i) cpy(st->s[1 + i], i < da_key_count(d) ? da_key_label(d, i) : "");
    if (d->reason == DY_R_SHORT) cpy(st->s[6], "Last pull too short or no usable data.");
    else if (d->reason) snprintf(st->s[6], FS_SLEN, "Last pull: %s.", dyno_reason_text(d->reason));
}
