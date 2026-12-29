/* health_app.c - see health_app.h. */
#include "health_app.h"
#include "health_zones.h"
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include "owl_lang.h"   /* counts and special signs in texts; last */

/* ------------------------------------------------ shared ------------------------------------------------ */
int hx_faulty(const health_result *r, int *units) { int e, n = 0; for (e = 0; e < HS_ECUS; ++e) if (r->count[e] > 0) units[n++] = e; return n; }
int hx_codes(const health_result *r, const int *units, int n) { int i, c = 0; for (i = 0; i < n; ++i) c += r->count[units[i]] > 0 ? r->count[units[i]] : 0; return c; }
int hx_engine(const int *units, int n) { int i; for (i = 0; i < n; ++i) if (HU_ADDR[units[i]] == 0x12 || HU_ADDR[units[i]] == 0x13) return 1; return 0; }
static int faulty_count(const health_result *r) { int e, n = 0; for (e = 0; e < HS_ECUS; ++e) if (r->count[e] > 0) ++n; return n; }
static int full_fresh(const health_app *a) { return a->full_ok && (uint32_t)(a->now - a->t_full) <= (uint32_t)HA_FRESH_MS; }
static int may_clear(const health_app *a) { return a->started && !a->scanning && !a->open && faulty_count(a->res) > 0; }
/* the live check of the confirm page: standing in Park, answered a moment ago */
static int guard_shown(const health_app *a) { return a->open && a->ses->link == HL_ANSWERS && (int32_t)(a->now - (uint32_t)a->ses->guard_ms) <= HA_GUARD_SHOWN_MS; }
static int ready(const health_app *a) { return !a->go && a->n > 0 && guard_shown(a) && a->ses->guard == HG_OK && a->ses->speed == 0 && a->ses->gear == 'P'; }
/* ended early for a reason the user must see */
static int stop_kind(int end) { return end != HC_END_NONE && end != HC_END_DONE && end != HC_END_STOP; }
static int run_end(const health_app *a) { const int e = a->ses->run.end; return e == HC_END_NONE && !a->open ? HC_END_LOST : e; }

static void page(health_app *a, int p) { a->page = p; a->t_page = a->now; a->focus = 0; a->focus_events = 0; a->loff = 0; ++a->keyset; }
static void fix_sel(health_app *a) {
    int e;
    if (a->sel >= 0 && a->sel < HS_ECUS && a->res->count[a->sel] > 0) return;
    a->off = 0;
    for (e = 0; e < HS_ECUS; ++e) if (a->res->count[e] > 0) { a->sel = e; return; }
    if (a->sel < 0 || a->sel >= HS_ECUS) a->sel = 0;
}
static int next_faulty(const health_app *a, int from, int dir) {
    int k;
    for (k = 1; k <= HS_ECUS; ++k) { const int i = (from + dir * k + HS_ECUS * 2) % (int)HS_ECUS; if (a->res->count[i] > 0) return i; }
    return from;
}
static void pick(health_app *a, int all) {              /* what the confirm page is about: only units that showed faults */
    a->all = all; a->go = 0;
    if (all) a->n = full_fresh(a) ? hx_faulty(a->res, a->units) : 0;
    else { a->units[0] = a->sel; a->n = a->res->count[a->sel] > 0 ? 1 : 0; }
}

void ha_init(health_app *a, health_result *res, health_session *ses, const signed char *present) { memset(a, 0, sizeof *a); a->res = res; a->ses = ses; a->present = present; a->sel = -1; }
static int left_over(const hc_run *r, int *idx);
int ha_todo(health_app *a) { const int t = a->todo; a->todo = 0; return t; }

void ha_enter(health_app *a, uint32_t now) {
    a->now = now;
    if (a->go && (a->open || a->page == FSH_P_RESULT || a->page == FSH_P_STOPPED)) { ++a->keyset; a->focus = 0; a->focus_events = 0; return; }     /* a run goes on, or its result waits */
    page(a, FSH_P_SCAN);
}
void ha_leave(health_app *a) {
    if (a->open) a->todo |= a->go ? HA_DO_STOP : HA_DO_CLOSE;
    if (!a->go) a->page = FSH_P_SCAN;
}
void ha_scan_done(health_app *a, int full, int complete, uint32_t now) {
    a->now = now; a->scanning = 0; a->full_ok = full && complete; a->t_full = now; fix_sel(a);
}

void ha_tick(health_app *a, uint32_t now, int scan_running, int session_running) {
    const hc_run *r = &a->ses->run; const int menu = a->page >= HM_P_CHOOSE; const int was = a->open;
    a->now = now; a->scanning = scan_running;
    if (session_running) a->open = 1;
    if (a->open && !session_running) {                  /* the worker has ended */
        a->open = 0;
        if (r->rescanned) a->t_full = now;              /* it read every unit of the last scan again */
        else if (r->scan_n > 0) a->full_ok = 0;         /* a half new scan: "all units" asks for a full one again */
        fix_sel(a);
    }
    if (!a->go) {
        if ((a->page == HM_P_ONE || a->page == HM_P_ALL) && !a->open && !was && !a->scanning) {      /* the worker of the last visit has finished: ask what is left now */
            pick(a, a->page == HM_P_ALL);
            if (a->n) a->todo |= HA_DO_OPEN;
        }
        return;
    }
    if (menu || (a->page != FSH_P_CONFIRM && a->page != FSH_P_RUN && a->page != FSH_P_RESCAN)) return;
    {
        const int ph = r->phase, end = run_end(a); int p;
        if (!a->open) p = stop_kind(end) ? FSH_P_STOPPED : FSH_P_RESULT;
        else if (ph == HC_PH_PAUSE || ph == HC_PH_RESCAN || ph == HC_PH_OVER) p = stop_kind(r->end) ? FSH_P_STOPPED : FSH_P_RESCAN;
        else p = FSH_P_RUN;
        if (p != a->page) page(a, p);
    }
}

/* ------------------------------------------------ full screen: keys and touch ------------------------------------------------ */
static int did(health_app *a, int what) { return a->what = what; }
static int scan(health_app *a, int full) {
    if (a->scanning || a->open) return did(a, HW_NOTHING);          /* one job at a time */
    a->todo |= full ? HA_DO_FULL : HA_DO_SCAN; a->started = 1; a->sel = -1; a->off = 0; a->full_ok = 0;
    return did(a, full ? HW_FULL : HW_SCAN);
}
static int to_confirm(health_app *a, int all) {
    if (a->open) return did(a, HW_NOTHING);
    pick(a, all);
    if (!a->n) return did(a, HW_NOTHING);
    a->todo |= HA_DO_OPEN; page(a, FSH_P_CONFIRM);
    return did(a, all ? HW_ALL : HW_THIS);
}
static int now_pressed(health_app *a) {
    if (!ready(a) || (uint32_t)(a->now - a->t_page) < (uint32_t)HA_FIRST_MS) return did(a, HW_NOTHING);
    a->go = 1; a->todo |= HA_DO_GO;                                  /* one press = one run */
    return did(a, HW_NOW);
}
static int stop_pressed(health_app *a) { a->todo |= a->page == FSH_P_RESCAN ? HA_DO_STOPSCAN : HA_DO_STOP; return did(a, HW_STOP); }

int ha_keymask(const health_app *a) {
    switch (a->page) {
        case FSH_P_SCAN:    return 15 | (may_clear(a) ? 16 : 0);
        case FSH_P_INFO:    return 7;
        case FSH_P_CHOOSE:  return 15;
        case FSH_P_CONFIRM: return 1 | (ready(a) ? 16 : 0);
        case FSH_P_RESULT:  return 1 | 4 | (may_clear(a) ? 16 : 0);
        default:            return 1;
    }
}

int ha_key(health_app *a, int k, uint32_t now) {
    a->now = now; a->arg = 0;
    if (k < 0 || k > 4 || !((ha_keymask(a) >> k) & 1)) return did(a, HW_NOTHING);
    switch (a->page) {
    case FSH_P_SCAN:
        if (k == 0) return scan(a, 0);
        if (k == 1) return scan(a, 1);
        if (k == 3) { page(a, FSH_P_INFO); return did(a, HW_INFO); }
        if (k == 4) { fix_sel(a); page(a, FSH_P_CHOOSE); return did(a, HW_CLEAR); }
        fix_sel(a);
        if (a->res->count[a->sel] > 0) {                             /* more faults in this unit: the next four first */
            const int stored = a->res->count[a->sel] < HS_CODES ? a->res->count[a->sel] : HS_CODES;
            if (a->off + 4 < stored) { a->off += 4; return did(a, HW_NEXT); }
        }
        a->off = 0; a->sel = next_faulty(a, a->sel, 1);
        return did(a, HW_NEXT);
    case FSH_P_INFO:
        if (k < 2) return scan(a, k);
        page(a, FSH_P_SCAN); return did(a, HW_BACK);
    case FSH_P_CHOOSE:
        if (k == 0) { page(a, FSH_P_SCAN); return did(a, HW_BACK); }
        if (k == 1) { a->off = 0; a->sel = next_faulty(a, a->sel, 1); return did(a, HW_UNIT); }
        if (k == 2) return to_confirm(a, 0);
        if (full_fresh(a)) return to_confirm(a, 1);
        if (scan(a, 1) == HW_NOTHING) return HW_NOTHING;
        page(a, FSH_P_SCAN); return did(a, HW_FULL);
    case FSH_P_CONFIRM:
        if (k == 0) { a->todo |= HA_DO_CLOSE; page(a, FSH_P_CHOOSE); return did(a, HW_BACK); }
        /* a press of the controller counts only when BMW has reported a key focus since the page opened: never the leftover of the page before */
        return a->focus_events ? now_pressed(a) : did(a, HW_NOTHING);
    case FSH_P_RUN: case FSH_P_RESCAN: return stop_pressed(a);
    case FSH_P_RESULT:
        if (k == 0) { a->go = 0; page(a, FSH_P_SCAN); return did(a, HW_BACK); }
        if (k == 4) { a->go = 0; fix_sel(a); page(a, FSH_P_CHOOSE); return did(a, HW_CLEAR); }
        { int idx[HU_N]; const int n = left_over(&a->ses->run, idx); a->loff = a->loff + 3 < n ? a->loff + 3 : 0; }      /* after the last page the first again */
        return did(a, HW_NEXT);
    default:                                                         /* STOPPED: the new scan goes on by itself */
        a->go = 0; page(a, FSH_P_SCAN); return did(a, HW_BACK);
    }
}
void ha_focus(health_app *a, int k) { if (k >= 0 && k < 5) { a->focus = k; ++a->focus_events; } }

/* one tile per unit that is fitted or not yet known (at most 42), as before package 34 */
static int cells(const health_app *a, int *u) {
    int i, n = 0;
    for (i = 0; i < HS_ECUS && n < 42; ++i) {
        const int c = a->res->count[i];
        if (c == -3 || (c == -2 && i >= (int)HU_PRIMARY_N && a->present[i] != 1)) continue;
        u[n++] = i;
    }
    return n;
}
int ha_zone(health_app *a, int z, uint32_t now) {
    a->now = now; a->arg = z;
    if (z < 0 || z >= HZ_N) return did(a, HW_NOTHING);
    if (a->page == FSH_P_SCAN && z < HZ_TILES) {
        int u[42]; const int n = cells(a, u);
        if (z >= n || a->res->count[u[z]] <= 0) return did(a, HW_NOTHING);
        a->sel = u[z]; a->off = 0; return did(a, HW_TILE);
    }
    if (a->page == FSH_P_CHOOSE) {                                   /* the two boxes, y 100 .. 356, lie over tile areas */
        if (z < HZ_TILES && z / 7 < 4 && z % 7 < 4) return to_confirm(a, 0);
        if (z == HZ_ALLEND || (z < HZ_TILES && z / 7 < 4)) return full_fresh(a) ? to_confirm(a, 1) : did(a, HW_NOTHING);
        return did(a, HW_NOTHING);
    }
    if (a->page == FSH_P_CONFIRM && z == HZ_CLEAR) return now_pressed(a);
    if ((a->page == FSH_P_RUN || a->page == FSH_P_RESCAN) && z == HZ_STOP) return stop_pressed(a);
    return did(a, HW_NOTHING);
}

/* ------------------------------------------------ full screen: picture ------------------------------------------------ */
#define PUT(i, ...) snprintf(st->s[i], FS_SLEN, __VA_ARGS__)
static int run_index(const hc_run *r, int u) { int i; for (i = 0; i < r->n; ++i) if (r->unit[i] == u) return i; return -1; }

static void fill_tiles(const health_app *a, fs_state *st) {
    const hc_run *r = &a->ses->run; int u[42], i; const int n = cells(a, u), run = a->page == FSH_P_RUN || a->page == FSH_P_RESCAN || a->page == FSH_P_RESULT;
    st->n[69] = n;
    for (i = 0; i < n; ++i) {
        int t = FSH_T_COUNT;
        if (run) {
            const int k = run_index(r, u[i]);
            if (r->scan_unit == u[i]) t = FSH_T_SCANNING;
            else if (k >= 0 && r->scanned[u[i]]) t = r->after[k] == 0 ? FSH_T_CLEARED : r->after[k] > 0 ? FSH_T_COUNT : FSH_T_SILENT;
            else if (k >= 0) switch (r->res[k]) {
                case HC_WAITING: t = FSH_T_WAITING; break;   case HC_NOW: t = FSH_T_CLEARING; break;
                case HC_ACCEPTED: t = FSH_T_ACCEPTED; break; case HC_NOANSWER: t = FSH_T_SILENT; break;
                case HC_NOTSENT: t = FSH_T_NOTSENT; break;
                default: t = a->go && a->open && r->phase <= HC_PH_CLEAR && k == r->at ? FSH_T_CLEARING : FSH_T_REFUSED;       /* busy: still being tried */
            }
        }
        st->n[8 + i] = a->res->count[u[i]]; st->n[70 + i] = u[i] | t << 8;
    }
}
static void fill_scan(const health_app *a, fs_state *st) {
    int i, *n = st->n; const health_result *r = a->res; int sel = a->sel, off = a->off, stored;
    for (i = 0; i < n[69]; ++i) { const int c = n[8 + i]; if (c != -2) ++n[0]; if (c > 0) ++n[1]; else if (c == 0) ++n[2]; else if (c == -1) ++n[3]; }
    if (sel < 0 || sel >= HS_ECUS || r->count[sel] <= 0) { sel = 0; for (i = 0; i < HS_ECUS; ++i) if (r->count[i] > 0) { sel = i; break; } off = 0; }
    n[5] = a->scanning ? 1 : a->started ? 2 : 0;
    n[6] = r->count[sel] > 0 ? r->count[sel] : 0;
    stored = n[6] < HS_CODES ? n[6] : HS_CODES;
    if (off < 0 || off >= stored) off = 0;
    n[7] = off; n[124] = stored; n[4] = 0;
    for (i = 0; i < n[69]; ++i) if ((n[70 + i] & 0xFF) == sel) n[4] = i;
    for (i = 0; i < 4 && off + i < stored; ++i) {
        const int j = off + i; const char *t = r->text[sel][j]; unsigned len = (unsigned)strlen(t), cut = len;
        PUT(i, "%02X%02X%02X", r->code[sel][j][0], r->code[sel][j][1], r->code[sel][j][2]);
        n[120 + i] = r->status[sel][j];
        if (len > (unsigned)FS_SLEN - 1u) { cut = (unsigned)FS_SLEN - 1u; while (cut > 20u && t[cut] != ' ') --cut; }
        memcpy(st->s[6 + 2 * i], t, cut); st->s[6 + 2 * i][cut] = 0;
        while (t[cut] == ' ') ++cut;
        strncpy(st->s[7 + 2 * i], t + cut, FS_SLEN - 1); st->s[7 + 2 * i][FS_SLEN - 1] = 0;
        if (strlen(t + cut) > (unsigned)FS_SLEN - 1u) memcpy(st->s[7 + 2 * i] + FS_SLEN - 4, "...", 4);
    }
    strncpy(st->s[4], HU_LONG[sel], FS_SLEN - 1);
    n[60] = r->info; n[61] = r->mil; n[62] = r->obd_dtc; n[63] = r->mon_ready; n[64] = r->mon_total; n[65] = r->pad_front; n[66] = r->pad_rear;
    if (r->info) strncpy(st->s[5], r->vin, FS_SLEN - 1);
    n[125] = may_clear(a);                                           /* fifth key */
}
static void question(const health_app *a, char *out, unsigned cap, int upper) {
    const int c = hx_codes(a->res, a->units, a->n);
    const char *one = a->n ? (upper ? HU_SHORT : HU_REPORT)[a->units[0]] : "?";
    if (a->all && upper) snprintf(out, cap, OWL_N(a->n,
        OWL_N(c, "CLEAR %d CODE IN %d UNIT?", "CLEAR %d CODES IN %d UNIT?", "CLEAR %d CODES IN %d UNIT?"),
        OWL_N(c, "CLEAR %d CODE IN %d UNITS?", "CLEAR %d CODES IN %d UNITS?", "CLEAR %d CODES IN %d UNITS?"),
        OWL_N(c, "CLEAR %d CODE IN %d UNITS?", "CLEAR %d CODES IN %d UNITS?", "CLEAR %d CODES IN %d UNITS?")), c, a->n);
    else if (a->all) snprintf(out, cap, OWL_N(a->n,
        OWL_N(c, "Clear %d code in %d unit?", "Clear %d codes in %d unit?", "Clear %d codes in %d unit?"),
        OWL_N(c, "Clear %d code in %d units?", "Clear %d codes in %d units?", "Clear %d codes in %d units?"),
        OWL_N(c, "Clear %d code in %d units?", "Clear %d codes in %d units?", "Clear %d codes in %d units?")), c, a->n);
    else if (upper) snprintf(out, cap, OWL_N(c, "CLEAR %d CODE IN %s?", "CLEAR %d CODES IN %s?", "CLEAR %d CODES IN %s?"), c, one);
    else snprintf(out, cap, OWL_N(c, "Clear %d code in %s?", "Clear %d codes in %s?", "Clear %d codes in %s?"), c, one);
}
static int link_word(const health_app *a) { return !a->open ? 0 : a->ses->link == HL_ANSWERS ? (guard_shown(a) ? 1 : 2) : a->ses->link == HL_CONNECTING ? 0 : a->ses->link == HL_SILENT ? 2 : 3; }

/* units that are not simply clear, in the order: back, refused, no answer, not sent */
static int left_over(const hc_run *r, int *idx) {
    static const int ORDER[4] = {HV_BACK, HV_REFUSED, HV_SILENT, HV_NOTSENT}; int k, i, n = 0;
    for (k = 0; k < 4; ++k) for (i = 0; i < r->n; ++i) if (hc_verdict(r, i) == ORDER[k]) idx[n++] = i;
    return n;
}
static int still(const hc_run *r, int i) { return r->after[i] >= 0 ? r->after[i] : hc_verdict(r, i) == HV_NOTSENT ? r->before[i] : 0; }

static void fill_result(const health_app *a, fs_state *st) {
    const hc_run *r = &a->ses->run; int idx[HU_N], i, n = left_over(r, idx), first = a->loff, *v = st->n;
    for (i = 0; i < r->n; ++i) {
        switch (hc_verdict(r, i)) { case HV_CLEARED: ++v[FSH_ACC]; break; case HV_BACK: ++v[FSH_TOGO]; break; case HV_REFUSED: ++v[FSH_REF]; break; case HV_SILENT: ++v[FSH_SIL]; break; default: ++v[FSH_NSENT]; }
        v[FSH_BEFORE] += r->before[i]; v[FSH_NOW] += still(r, i);
        if (r->after[i] < 0 && hc_verdict(r, i) != HV_NOTSENT) ++v[FSH_UNKNOWN];
    }
    if (first >= n) first = 0;
    v[FSH_LFIRST] = first; v[FSH_LTOTAL] = n;
    for (i = 0; i < 3 && first + i < n; ++i) {
        const int k = idx[first + i], w = hc_verdict(r, k); int *l = &v[FSH_L0 + 4 * i];
        l[0] = r->unit[k]; l[1] = w == HV_BACK ? FSH_K_BACK : w == HV_REFUSED ? FSH_K_REFUSED : w == HV_SILENT ? FSH_K_SILENT : FSH_K_NOTSENT;
        l[2] = r->after[k] >= 0 ? r->after[k] : w == HV_NOTSENT ? r->before[k] : -1; l[3] = r->nrc[k];
        ++v[FSH_LN];
    }
}
static void stop_words(const health_app *a, const char **big, const char **l0, const char **l2) {
    switch (run_end(a)) {
        case HC_END_MOVING:      *big = "STOPPED"; *l0 = "The car moved."; *l2 = "Clearing works only standing still, in Park."; break;
        case HC_END_NOTPARK:     *big = "STOPPED"; *l0 = "The car left Park."; *l2 = "Clearing works only standing still, in Park."; break;
        case HC_END_UNREADABLE:  *big = "STOPPED"; *l0 = "Speed or gear could not be read."; *l2 = "Without that check nothing is sent."; break;
        case HC_END_BUSY:        *big = "LINK IS BUSY"; *l0 = "The car's diagnostic link refused the command."; *l2 = "Then try again."; break;
        case HC_END_OLDLINK:     *big = "NOT POSSIBLE"; *l0 = "An older link program is running."; *l2 = "Install all apps, then restart iDrive."; break;
        case HC_END_REFUSEDLINK: *big = "STOPPED"; *l0 = "Our link program did not pass the command."; *l2 = "Scan again, then try once more."; break;
        default:                 *big = "LINK LOST"; *l0 = "The car stopped answering."; *l2 = "Check the link, then scan again."; break;
    }
}
static void fill_stopped(const health_app *a, fs_state *st) {
    const hc_run *r = &a->ses->run; hc_sum s; const int end = run_end(a); int i, *row = &st->n[FSH_ROW0]; const char *big, *l0, *l2;
    const int sent = (hc_count(r, &s), s.accepted + s.refused + s.silent), open = s.notsent + s.busy;
    stop_words(a, &big, &l0, &l2);
    PUT(5, "%s", big); PUT(6, "%s", l0); PUT(8, "%s", l2);
    st->n[FSH_BIG] = end == HC_END_BUSY || end == HC_END_OLDLINK;
    if (end == HC_END_BUSY) PUT(7, "#1");                /* longer than a frame string: the drawing program has the words */
    else if (end == HC_END_OLDLINK) PUT(7, "It cannot clear faults.");
    else PUT(7, OWL_N(open, "%d unit was not cleared.", "%d units were not cleared.", "%d units were not cleared."), open);
    PUT(9, end == HC_END_BUSY ? "LAST ANSWERS" : "WHY AND WHAT NOW");
#define ROW(k, v, u) do { row[0] = (k); row[1] = (v); row[2] = (u); row += 3; } while (0)
    if (end == HC_END_BUSY) {
        int b[3], nb = 0;
        for (i = r->n - 1; i >= 0 && nb < 3; --i) if (r->res[i] == HC_BUSY) b[nb++] = i;
        while (nb) ROW(FSH_R_BUSY, 0, r->unit[b[--nb]]);
    } else {
        ROW(FSH_R_SPEED, a->open ? a->ses->run.speed : r->speed, 0); ROW(FSH_R_GEAR, r->gear, 0); ROW(FSH_R_ACCEPTED, s.accepted, end == HC_END_MOVING || end == HC_END_NOTPARK);
    }
    ROW(FSH_R_NOTSENT, s.notsent, 0);
#undef ROW
    if (!sent) PUT(10, "#2");
    else if (a->open) PUT(10, "Scanning again now, by itself.");
    else PUT(10, r->rescanned ? "Scanned again: BACK shows the new scan." : "Please scan again.");
}

void ha_fill(const health_app *a, fs_state *st) {
    const hc_run *r = &a->ses->run; hc_sum s; int *n = st->n;
    st->magic = FS_MAGIC; st->app = FS_APP_HEALTH; st->page = (unsigned short)a->page; st->focus = (short)a->focus;
    st->flags = a->open ? (a->ses->link == HL_ANSWERS || a->go ? FS_FLAG_LIVE : 0) : a->res->connected ? FS_FLAG_LIVE : !a->started ? FS_FLAG_IDLE : 0;
    if (a->page <= FSH_P_INFO) { fill_tiles(a, st); fill_scan(a, st); return; }
    switch (a->page) {
    case FSH_P_CHOOSE: {
        int u[HS_ECUS]; const int f = hx_faulty(a->res, u);
        n[FSH_UNIT] = a->sel; n[FSH_CODES] = a->sel >= 0 ? a->res->count[a->sel] : 0; n[FSH_UNITS] = f; n[FSH_TOTAL] = hx_codes(a->res, u, f); n[FSH_FULL] = full_fresh(a);
        PUT(0, "BACK"); PUT(1, "NEXT UNIT"); PUT(2, "THIS UNIT"); PUT(3, n[FSH_FULL] ? "ALL UNITS" : "FULL SCAN");
        break; }
    case FSH_P_CONFIRM: {
        const int lw = link_word(a);
        question(a, st->s[5], FS_SLEN, 1);
        n[FSH_ALL] = a->all; n[FSH_ENGINE] = hx_engine(a->units, a->n); n[FSH_LINK] = lw;
        n[FSH_SPEED] = lw == 1 ? a->ses->speed : -1; n[FSH_GEAR] = lw == 1 ? a->ses->gear : 0; n[FSH_READY] = ready(a);
        PUT(0, "BACK"); if (n[FSH_READY]) PUT(4, "CLEAR NOW");
        break; }
    case FSH_P_RUN: case FSH_P_RESCAN:
        fill_tiles(a, st); hc_count(r, &s);
        n[FSH_ACC] = s.accepted; n[FSH_REF] = s.refused + s.busy; n[FSH_SIL] = s.silent; n[FSH_TOGO] = s.togo; n[FSH_NSENT] = s.notsent;
        if (a->page == FSH_P_RUN) { n[FSH_AT] = r->at + 1; n[FSH_OF] = r->n; n[FSH_NOWUNIT] = r->n ? r->unit[r->at] : -1; n[FSH_BAR] = r->at; n[FSH_STOPPING] = a->ses->stop != 0; }
        else { n[FSH_AT] = r->scan_at < r->scan_n ? r->scan_at + 1 : r->scan_at; n[FSH_OF] = r->scan_n; n[FSH_NOWUNIT] = r->scan_unit; n[FSH_BAR] = r->scan_at;      /* the drawing program divides: no run-time division in a plugin */ n[FSH_STOPPING] = a->ses->stop_scan != 0; }
        PUT(0, "STOP");
        break;
    case FSH_P_RESULT:
        fill_tiles(a, st); fill_result(a, st);
        PUT(0, "BACK"); PUT(2, "NEXT"); if (may_clear(a)) PUT(4, "CLEAR FAULTS");
        break;
    default: fill_stopped(a, st); PUT(0, "BACK");
    }
}

void ha_lines(const health_app *a, const fs_state *st, char l0[96], char l1[96], char l2[96]) {
    static const char *const PAD[] = {"n/a", "OK", "WORN", "sensor invalid"}; const int *n = st->n; int i; unsigned p = 0; hc_sum s;
    l0[0] = l1[0] = l2[0] = 0;
    if (a->page == FSH_P_INFO) {
        const health_result *r = a->res;
        if (!r->info) { snprintf(l0, 96, a->scanning ? "Vehicle info: scanning..." : "Vehicle info: press Scan first."); return; }
        snprintf(l0, 96, "VIN %s", r->vin[0] ? r->vin : "n/a");
        if (r->mil < 0) snprintf(l1, 96, "Readiness: n/a"); else snprintf(l1, 96, "Warning lamp %s, %d emission codes, tests %d of %d", r->mil ? "ON" : "off", r->obd_dtc, r->mon_ready, r->mon_total);
        snprintf(l2, 96, "Brake pads: front %s, rear %s", PAD[r->pad_front + 1], PAD[r->pad_rear + 1]);
        return;
    }
    if (a->page == FSH_P_SCAN) {
        if (!a->started) { snprintf(l0, 96, "Keys: 1 primary scan, 2 full scan (read-only)."); return; }
        snprintf(l0, 96, a->scanning ? "Scanning... %d units: %d with faults, %d clean, %d silent" : "Scanned %d units: %d with faults, %d clean, %d silent", n[0], n[1], n[2], n[3]);
        if (n[6] > 0) { snprintf(l1, 96, OWL_N(n[6], "# %s: %d code", "# %s: %d codes", "# %s: %d codes"), st->s[4], n[6]); snprintf(l2, 96, "%s %s %s %s", st->s[0], st->s[1], st->s[2], st->s[3]); }
        else if (!n[1] && !a->scanning) snprintf(l1, 96, "No fault codes stored.");
        return;
    }
    hc_count(&a->ses->run, &s);
    if (a->page == FSH_P_CHOOSE) { snprintf(l0, 96, "This unit: %s, %d codes", a->sel >= 0 ? HU_REPORT[a->sel] : "-", n[FSH_CODES]); snprintf(l1, 96, n[FSH_FULL] ? "All: %d units, %d codes" : "All: %d units, %d codes (full scan first)", n[FSH_UNITS], n[FSH_TOTAL]); }
    else if (a->page == FSH_P_CONFIRM) { snprintf(l0, 96, "%s", st->s[5]); snprintf(l1, 96, n[FSH_READY] ? "Stands in Park. Faults still present come back." : "Only standing still, in Park."); }
    else if (a->page == FSH_P_RUN || a->page == FSH_P_RESCAN) { snprintf(l0, 96, a->page == FSH_P_RUN ? "Clearing %d of %d" : "Scanning again %d of %d", n[FSH_AT], n[FSH_OF]); snprintf(l1, 96, "Accepted %d, refused %d, no answer %d", s.accepted, s.refused + s.busy, s.silent); }
    else if (a->page == FSH_P_RESULT) { snprintf(l0, 96, "%d cleared, %d back, %d refused, %d no answer", n[FSH_ACC], n[FSH_TOGO], n[FSH_REF], n[FSH_SIL]); snprintf(l1, 96, "%d codes before, %d now", n[FSH_BEFORE], n[FSH_NOW]); }
    else { snprintf(l0, 96, "%s: %s", st->s[5], st->s[6]); snprintf(l1, 96, "%s", st->s[7][0] == '#' ? "Engine off, ignition on may help." : st->s[7]); }
    for (i = 0; i < 5 && p < 90u; ++i) if (st->s[i][0]) p += (unsigned)snprintf(l2 + p, 96 - p, "%d %s  ", i + 1, st->s[i]);
}

/* ------------------------------------------------ BMW's menu page ------------------------------------------------ */
typedef struct { char *o; unsigned p; } sb;
static void add(sb *b, const char *f, ...) {
    va_list ap; int k;
    if (b->p >= HM_TEXT - 1) return;
    va_start(ap, f); k = vsnprintf(b->o + b->p, HM_TEXT - b->p, f, ap); va_end(ap);
    if (k > 0) { b->p += (unsigned)k; if (b->p >= HM_TEXT) b->p = HM_TEXT - 1; }
}

void hm_choose(const health_app *a, char *out) {
    sb b; int u[HS_ECUS], i, at = 0; const int n = hx_faulty(a->res, u);
    b.o = out; b.p = 0; out[0] = 0;
    if (a->scanning) { add(&b, "A scan is running. One moment."); return; }
    if (!n) { add(&b, a->started ? "No unit with faults: nothing to clear." : "Please scan first (BACK, then a scan key)."); return; }
    for (i = 0; i < n; ++i) if (u[i] == a->sel) at = i;
    { const int c = a->res->count[u[at]];
      add(&b, OWL_N(c, "Unit %d of %d with faults: %s, %d code\n", "Unit %d of %d with faults: %s, %d codes\n", "Unit %d of %d with faults: %s, %d codes\n"), at + 1, n, HU_REPORT[u[at]], c); }
    if (full_fresh(a)) {
        const int c = hx_codes(a->res, u, n);
        add(&b, OWL_N(n, OWL_N(c, "All %d unit together: %d code", "All %d unit together: %d codes", "All %d unit together: %d codes"),
                         OWL_N(c, "All %d units together: %d code", "All %d units together: %d codes", "All %d units together: %d codes"),
                         OWL_N(c, "All %d units together: %d code", "All %d units together: %d codes", "All %d units together: %d codes")), n, c);
    }
    else add(&b, "All units: run a Full scan on the main page first.");
}

static void hm_result(const health_app *a, sb *b) {
    const hc_run *r = &a->ses->run; hc_sum s; int idx[HU_N], i, cleared = 0; const int n = left_over(r, idx), show = n > 3 ? 2 : n;
    for (i = 0; i < r->n; ++i) if (hc_verdict(r, i) == HV_CLEARED) ++cleared;
    add(b, OWL_N(r->n, "%s %d of %d unit cleared.\n", "%s %d of %d units cleared.\n", "%s %d of %d units cleared.\n"), r->end == HC_END_STOP ? "Stopped." : "Done.", cleared, r->n);
    for (i = 0; i < show; ++i) {
        const int k = idx[i], c = r->after[k]; const char *u = HU_REPORT[r->unit[k]];
        switch (hc_verdict(r, k)) {
            case HV_BACK:    add(b, OWL_N(c, "%s: %d code is back\n", "%s: %d codes are back\n", "%s: %d codes are back\n"), u, c); break;
            case HV_REFUSED: if (c >= 0) add(b, OWL_N(c, "%s: refused (%02X), %d code remains\n", "%s: refused (%02X), %d codes remain\n", "%s: refused (%02X), %d codes remain\n"), u, r->nrc[k], c); else add(b, "%s: refused (%02X)\n", u, r->nrc[k]); break;
            case HV_SILENT:  add(b, "%s: no answer\n", u); break;
            default:         add(b, "%s: not sent, faults unchanged\n", u);
        }
    }
    if (n > show) add(b, OWL_N(n - show, "and %d more units: see the main page.\n", "and %d more units: see the main page.\n", "and %d more units: see the main page.\n"), n - show);
    hc_count(r, &s);
    add(b, !(s.accepted + s.refused + s.silent) ? "Nothing was sent." : r->rescanned ? "BACK shows the new scan." : "The new scan is not complete: please scan again.");
}

void hm_confirm(const health_app *a, char *out) {
    const hc_run *r = &a->ses->run; hc_sum s; sb b; char q[80];
    b.o = out; b.p = 0; out[0] = 0;
    if (a->go) {
        hc_count(r, &s);
        if (a->open && r->phase <= HC_PH_CLEAR) {
            if (r->phase != HC_PH_CLEAR) { add(&b, "Checking speed, gear and link..."); return; }
            add(&b, "Clearing %d of %d: %s\nAccepted %d, refused %d, no answer %d\n\nStay in Park. BACK stops after this unit.", r->at + 1, r->n, HU_REPORT[r->unit[r->at]], s.accepted, s.refused + s.busy, s.silent);
            return;
        }
        if (stop_kind(run_end(a))) {
            const char *big, *l0, *l2; stop_words(a, &big, &l0, &l2);
            add(&b, "%s\nAccepted %d, refused %d, not sent %d\n%s\n%s", l0, s.accepted, s.refused + s.busy + s.silent, s.notsent, run_end(a) == HC_END_BUSY ? "On some cars this helps: engine off, ignition on." : l2,
                a->open ? "Scanning again now, by itself." : s.accepted + s.refused + s.silent ? "BACK shows the new scan." : "Nothing was cleared.");
            return;
        }
        if (a->open) { add(&b, "Scanning again: %d of %d\nAccepted %d, refused %d, no answer %d\n\nChecks what is really gone.", r->scan_at < r->scan_n ? r->scan_at + 1 : r->scan_at, r->scan_n, s.accepted, s.refused + s.busy, s.silent); return; }
        hm_result(a, &b);
        return;
    }
    if (a->scanning) { add(&b, "A scan is running. Please go back and wait."); return; }
    if (!a->n) {
        if (a->all && faulty_count(a->res) > 0) add(&b, "All units needs a Full scan first.\nPlease go back to the main page.");
        else add(&b, a->started ? "No unit with faults: nothing to clear." : "Please scan first.");
        return;
    }
    if (guard_shown(a) && a->ses->guard != HG_OK) {
        add(&b, "Not possible now.\n%s\n\n", a->ses->guard == HG_UNREADABLE ? "Speed or gear gives no answer." : "The car must stand still, in Park.");
        if (a->ses->speed >= 0) add(&b, "Speed %d km/h, ", a->ses->speed); else add(&b, "Speed --, ");
        if (a->ses->gear) add(&b, "gear %c", a->ses->gear); else add(&b, "gear --");
        return;
    }
    question(a, q, sizeof q, 0); add(&b, "%s\n", q);
    if (a->all || hx_engine(a->units, a->n)) {
        add(&b, "Faults still present come back. Stored details are lost.\n%s\n", hx_engine(a->units, a->n) ? "Emission self-tests start over: not before a test." : "");
        add(&b, a->all ? "Can take up to two minutes. Stay in Park.\n" : "\n");
    } else add(&b, "Faults still present come back.\nStored details are lost.\n\n");
    switch (link_word(a)) {
        case 1:  add(&b, "Car: stands still, in Park. Ready."); break;
        case 3:  add(&b, "No link to the car yet."); break;
        case 2:  add(&b, "The car does not answer."); break;
        default: add(&b, "Asking the car for speed and gear...");
    }
}

void hm_open(health_app *a, int p, uint32_t now) {
    a->now = now;
    if (p < HM_P_ONE) { if (a->open) a->todo |= a->go ? HA_DO_STOP : HA_DO_CLOSE; }
    page(a, p); a->go = 0;
    if (p >= HM_P_CHOOSE) fix_sel(a);
    if (p == HM_P_ONE || p == HM_P_ALL) { pick(a, p == HM_P_ALL); if (a->scanning) a->n = 0; if (a->n && !a->open) a->todo |= HA_DO_OPEN; }
}
void hm_step(health_app *a, int dir) { a->off = 0; fix_sel(a); a->sel = next_faulty(a, a->sel, dir); }
int hm_now(health_app *a, uint32_t now) { a->now = now; return (a->page == HM_P_ONE || a->page == HM_P_ALL) && now_pressed(a) == HW_NOW; }
void hm_again(health_app *a) {
    if (a->page != HM_P_ONE && a->page != HM_P_ALL) return;
    if (!a->go) { if (a->open) a->todo |= HA_DO_AGAIN; return; }
    if (!a->open) hm_open(a, a->page, a->now);                       /* after a run: what is still there, asked again from the start */
}
