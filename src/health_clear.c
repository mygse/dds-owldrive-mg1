/* health_clear.c - see health_clear.h. The request, its limits and the standstill rule: health_policy.h. Integer-only. */
#include "health_clear.h"
#include "health_policy.h"
#include <string.h>

static int go(const hc_io *io) { return !io->run || *io->run; }
static int stopped(const hc_io *io) { return io->stop && *io->stop; }
static void nap(const hc_io *io, unsigned ms) { while (ms && go(io) && !stopped(io)) { const unsigned k = ms > 100 ? 100 : ms; io->nap(io->ctx, k); ms -= k; } }

void hc_guard_read(const hc_io *io, hc_guard *g, int *lost) {
    static const unsigned char q1[2] = {0x01, 0x0D}, a1[2] = {0x41, 0x0D}, q2[3] = {0x22, 0xDA, 0x2E}, a2[3] = {0x62, 0xDA, 0x2E}, q3[3] = {0x22, 0x55, 0x42}, a3[3] = {0x62, 0x55, 0x42};
    unsigned char r[16]; unsigned nrc = 0; int park = 0;
    g->guard = HG_UNREADABLE; g->speed = -1; g->gear = 0;
    if (io->xfer(io->ctx, HP_DME, q1, 2, a1, 2, r, sizeof r, 1000, &nrc, lost) >= 3) g->speed = r[2];
    if (*lost || !go(io)) return;
    if (io->xfer(io->ctx, HP_EGS, q2, 3, a2, 3, r, sizeof r, 1000, &nrc, lost) >= 5) {
        if (r[3] != 0) g->gear = r[3] == 1 ? 'R' : r[3] == 2 ? 'N' : 'D';
        else if (r[4] == 6 || r[4] == 1) park = 1;
        else if (r[4] == 0 && !*lost) {                              /* the development car's Park, but also what an empty answer looks like */
            if (io->xfer(io->ctx, HP_DME, q3, 3, a3, 3, r, sizeof r, 1000, &nrc, lost) >= 4) {
                if (r[3] == 0x04) park = 1; else g->gear = r[3] == 0x02 ? 'R' : r[3] == 0x01 ? 'N' : r[3] == 0x05 ? 'D' : 0;
            }
        }
    }
    if (*lost) return;
    if (park) g->gear = 'P';
    if (g->speed > 0) g->guard = HG_MOVING;
    else if (g->gear && g->gear != 'P') g->guard = HG_NOTPARK;
    else if (g->speed == 0 && park) g->guard = HG_OK;
}

int hc_prepare(hc_run *r, const int *units, int n, const volatile int *count) {
    int i;
    memset(r, 0, sizeof *r);
    r->speed = -1; r->scan_unit = -1;
    for (i = 0; i < n && r->n < (int)HU_N; ++i) {
        const int u = units[i], c = u >= 0 && u < (int)HU_N ? count[u] : 0;
        if (c <= 0) continue;                                        /* clean, silent, not scanned: nothing is sent to it */
        r->unit[r->n] = (unsigned char)u; r->before[r->n] = (short)c; r->after[r->n] = -2; ++r->n;
    }
    return r->n;
}

/* THE ONLY PLACE THAT SENDS A CLEAR. t_guard = when the standstill check that belongs to this request began. */
static int hc_send(const hc_io *io, const hc_run *r, int i, const hc_guard *g, unsigned long t_guard, unsigned *nrc, int *lost) {
    static const unsigned char rq[4] = {0x14, 0xFF, 0xFF, 0xFF}, ack[1] = {0x54};
    unsigned char a[8]; const unsigned ecu = HU_ADDR[r->unit[i]];
    if (!hp_clear_ok(ecu, rq, sizeof rq)) return -3;
    if (g->guard != HG_OK || g->speed != 0 || g->gear != 'P' || io->clock(io->ctx) - t_guard > (unsigned long)HP_FRESH_MS) return -3;
    if (r->before[i] <= 0) return -3;
    return io->xfer(io->ctx, ecu, rq, sizeof rq, ack, 1, a, sizeof a, HC_CLEAR_MS, nrc, lost);
}

/* asks speed and gear until there is a definite answer (at most three times); returns HC_END_NONE when a clear may follow at once */
static int check(const hc_io *io, hc_run *r, hc_guard *g, unsigned long *t) {
    int k, lost = 0;
    for (k = 0; k < HC_GUARD_TRIES; ++k) {
        if (k) nap(io, HC_GUARD_WAIT_MS);
        if (!go(io) || stopped(io)) return HC_END_STOP;
        *t = io->clock(io->ctx);
        hc_guard_read(io, g, &lost);
        if (lost) return HC_END_LOST;
        if (g->speed >= 0) r->speed = g->speed;
        if (g->gear) r->gear = g->gear;
        if (g->guard == HG_MOVING) return HC_END_MOVING;
        if (g->guard == HG_NOTPARK) return HC_END_NOTPARK;
        if (g->guard == HG_OK && io->clock(io->ctx) - *t <= (unsigned long)HP_FRESH_MS - 300u) return HC_END_NONE;     /* a very slow link: too old already, ask again */
    }
    return HC_END_UNREADABLE;
}

int hc_clear(const hc_io *io, hc_run *r) {
    hc_guard g; unsigned long t = 0; int i, end, busy_row = 0;
    r->phase = HC_PH_CHECK; r->at = 0;
    end = check(io, r, &g, &t);
    if (end == HC_END_NONE && io->build && io->build(io->ctx) == 0) end = HC_END_OLDLINK;      /* it would refuse with a number that reads like the unit's own */
    if (io->note) io->note(io->ctx, 1, (unsigned)r->n, (unsigned)end, 0, 0);
    for (i = 0; i < r->n && end == HC_END_NONE; ++i) {
        int tries;
        r->at = i; r->phase = HC_PH_CLEAR; r->res[i] = HC_NOW;
        for (tries = 0; tries < HC_BUSY_TRIES; ++tries) {
            unsigned nrc = 0; int n, lost = 0;
            if (tries) nap(io, HC_BUSY_WAIT_MS);
            if (!go(io) || stopped(io)) { end = HC_END_STOP; break; }
            end = check(io, r, &g, &t);                              /* before EVERY request, also before a repeat */
            if (end != HC_END_NONE) break;
            if (stopped(io)) { end = HC_END_STOP; break; }
            n = hc_send(io, r, i, &g, t, &nrc, &lost);
            if (n == -3) { end = HC_END_REFUSEDLINK; break; }
            if (n >= 1) { r->res[i] = HC_ACCEPTED; break; }
            if (n == -2 && nrc == 0x21) { r->res[i] = HC_BUSY; r->nrc[i] = 0x21; continue; }
            if (n == -2 && (nrc == HP_NRC_GUARD || nrc == HP_NRC_POLICY)) { r->res[i] = HC_WAITING; end = HC_END_REFUSEDLINK; break; }   /* our own link program said no: nothing left */
            if (n == -2 && nrc != 0x25) { r->res[i] = HC_REFUSED; r->nrc[i] = (unsigned char)nrc; break; }
            r->res[i] = HC_NOANSWER; r->nrc[i] = 0;                  /* it may have cleared: never asked again, the new scan decides */
            if (lost) end = HC_END_LOST;
            break;
        }
        if (r->res[i] == HC_NOW) r->res[i] = HC_WAITING;
        busy_row = r->res[i] == HC_BUSY ? busy_row + 1 : 0;
        if (end == HC_END_NONE && busy_row >= HC_BUSY_UNITS) end = HC_END_BUSY;
    }
    for (i = 0; i < r->n; ++i) if (r->res[i] == HC_WAITING) r->res[i] = HC_NOTSENT;
    if (end == HC_END_NONE) end = HC_END_DONE;
    r->end = end;
    if (io->note) { hc_sum s; hc_count(r, &s); io->note(io->ctx, 2, (unsigned)end, (unsigned)s.accepted, (unsigned)(s.refused + s.busy), (unsigned)(s.silent << 8 | s.notsent)); }
    return end;
}

void hc_count(const hc_run *r, hc_sum *s) {
    int i;
    memset(s, 0, sizeof *s);
    for (i = 0; i < r->n; ++i) switch (r->res[i]) {
        case HC_ACCEPTED: ++s->accepted; break;
        case HC_REFUSED:  ++s->refused; break;
        case HC_BUSY:     ++s->busy; break;
        case HC_NOANSWER: ++s->silent; break;
        case HC_NOTSENT:  ++s->notsent; break;
        default:          ++s->togo;
    }
}

int hc_verdict(const hc_run *r, int i) {
    const int a = r->after[i];
    if (r->res[i] == HC_NOTSENT) return HV_NOTSENT;
    if (a == 0) return HV_CLEARED;                                   /* the new scan decides, whatever the answer was */
    if (r->res[i] == HC_REFUSED || r->res[i] == HC_BUSY) return HV_REFUSED;
    if (a < 0) return HV_SILENT;
    return HV_BACK;
}

const char *hc_nrc_text(unsigned nrc) {
    switch (nrc) {
        case 0x22: return "Conditions not correct";
        case 0x33: return "Not allowed by the unit";
        case 0x31: case 0x11: case 0x12: case 0x7F: return "Not supported by the unit";
        case 0x21: return "Busy";
        case 0x78: return "Still working";
        default:   return "Refused by the unit";
    }
}
