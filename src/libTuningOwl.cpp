/* TuningOwl — NBT Evo HMI plugin (bmw::PluginApp). READ-ONLY live-tuning monitor for the car's Bosch
 * MG1 DME (DME8FF_R, B58). Shows Target/Requested vs Actual (+ session Min/Max) per tuning parameter,
 * over two pages: "Tuning" (air/fuel/spark | power/vitals) and "Knock" (per-cyl knock + misfire).
 * Data runs IN-PROCESS on a reader thread: since package 29 (2026-12-20) the shared demand-driven reader owl_read
 * (owl_read.c over the shared hsfz_core, 42861 lease), told by tr_want() which values the visible page shows.
 * tuning_data.c is linked only for the one-shot DID probe (tuning_debug_report).
 * UDS service 0x22 + OBD 0x01 only — no writes, no actuation. Signal map: the project notes.
 *
 * Redesign 2026-11-30 (the project notes 13): no logging; navigation buttons are on the pages; the 12 main-page
 * rows are customisable (value per row + order) on page 103, persisted in rows.prefs (gauge_prefs).
 * Models: value columns 100 + g*4 + c (g = left/right group, c = target/actual/min/max; 6-line texts),
 *   name image 140+r (row r 0..11) ·
 *   page2 70-75 knock cyl1-6 · 80-85 misfire cyl1-6 · 69 knock alert · 95 probe report ·
 *   customise 159 status, 160-171 row list.
 * Actions: 23 reset session min/max · 26 probe · 28/29 probe prev/next · 60 next row · 61 previous row ·
 *   62 change value · 63 move up · 64 move down · 65 defaults. (24/27/30 are page jumps in the XML.)
 * All values SGBD-authoritative but car-UNVERIFIED until model 50 reports "verified". Integer/fixed-point. */
#include "plugin_factory.h"
#define OWP_APP_TUNINGOWL
#include "owl_pause_ui.h"     /* pause after repeated quick iDrive restarts (package 34) */
#include "hsfz_core.h"
#include "report_pager.h"
#include "gw_resolve.h"
#include "gw_lease.h"            /* 42861 gateway lease for the one-shot DID probe (coexist with other apps) */
#include "tuning_data.h"          /* tuning_debug_report (DID probe page) */
#include "owl_read.h"             /* the shared live reader (package 29) */
#include "tuning_rows.h"
#include "gauge_prefs.h"         /* row selection persistence (host-tested) */
#include "cds_ext.h"
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include "owl_lang.h"   /* counts and special signs in texts; last */

namespace {
const unsigned kPoll = 0x54554E44u;          /* "TUND" */
const unsigned kProbe = 0x50524F42u;         /* "PROB" — DID-probe UI messages */
const unsigned kDataUpdateMessage = 0x40000003u;
const unsigned kGatewayPort = 6801u;
const unsigned kUiPeriodMs = 250u;
const char kGatewayFile[] = "/var/opt/hmi/data/ID5/Plugins/TuningOwl/gateway-ip.txt";
const char kPrefsFile[] = "/var/opt/hmi/data/ID5/Plugins/TuningOwl/rows.prefs";
const unsigned kNameImage0 = 58100u;        /* + TR_* index; build/tuning_art_gen.py */

struct PollCtx {
    char host[16];
    unsigned port;
    owl_frame *frame;
    volatile sig_atomic_t *cancel;
    volatile sig_atomic_t *reset;
    volatile unsigned *want, *wantTgt, *extras;
};

extern "C" void *tuning_thread(void *arg) {
    PollCtx *c = static_cast<PollCtx *>(arg);
    owl_read_run(c->host, c->port, c->frame, c->cancel, c->want, c->wantTgt, c->extras, c->reset);
    delete c;
    return 0;
}

/* one-shot DID-probe worker (read-only): reserve the gateway, run tuning_debug_report, pipe the text back. */
struct DbgCtx {
    char host[16];
    unsigned port;
    int writefd;
    volatile sig_atomic_t *cancel;
};

extern "C" void *tuning_dbg_thread(void *arg) {
    DbgCtx *c = static_cast<DbgCtx *>(arg);
    char buf[4096]; buf[0] = 0;
    int lock = gw_reserve();                  /* one diagnostic client at a time (coexist with other apps) */
    if (lock < 0) strncpy(buf, "Diagnostics busy. Try again.", sizeof buf - 1);
    else { tuning_debug_report(c->host, c->port, buf, sizeof buf, c->cancel); close(lock); }
    unsigned n = 0; while (n < sizeof buf && buf[n]) ++n;
    if (n) { ssize_t w = write(c->writefd, buf, n); (void)w; }
    close(c->writefd);
    delete c;
    return 0;
}

/* One table cell: at most CELL_MAX characters, because a value wider than its column WRAPS onto a second line
 * and shifts every row below it (seen in the emulator 2026-11-30: each column is one 6-line text). A value that
 * is too long loses its decimals (rounded toward zero); if it is still too long it is cut. */
enum { CELL_MAX = 5 };
void fxnum(char *b, unsigned n, int v, int scale);
void cellnum(char *b, unsigned n, int v, int scale) {
    fxnum(b, n, v, scale);
    if (strlen(b) <= (size_t)CELL_MAX) return;
    { int w = scale == 10 ? v / 10 : scale == 100 ? v / 100 : scale == 1000 ? v / 1000 : v;   /* literal divisors */
      snprintf(b, n, "%d", w); }
    if (strlen(b) > (size_t)CELL_MAX) b[CELL_MAX] = 0;
}

/* signed fixed-point integer (v / scale) -> "W.D.."; scale 1=int, 10=.1, 100=.01, 1000=.001 */
void fxnum(char *b, unsigned n, int v, int scale) {
    int a = v < 0 ? -v : v; const char *s = v < 0 ? "-" : "";
    if (scale <= 1)        snprintf(b, n, "%s%d", s, a);
    else if (scale == 10)  snprintf(b, n, "%s%d.%d", s, a / 10, a % 10);
    else if (scale == 100) snprintf(b, n, "%s%d.%02d", s, a / 100, a % 100);
    else                   snprintf(b, n, "%s%d.%03d", s, a / 1000, a % 1000);
}

}  // namespace

class TuningOwl : public bmw::PluginApp {
    friend class OwlPauseUi<TuningOwl>;
    OwlPauseUi<TuningOwl> pause_;
    void pauseStart() { hsfz_bridge_prewarm(); cdsSubscribe(); }      /* what runs in the background from iDrive start; not during a pause */
    void pauseEnter() { showVis(true, 1u, false); }
    void pauseRestored() {  }
    pthread_t tid_;
    bool active_;
    volatile sig_atomic_t cancel_;
    volatile sig_atomic_t resetReq_;
    volatile unsigned want_, wantTgt_, extras_;   /* what the reader reads (tr_want of the visible page) */
    owl_frame frame_;
    unsigned generation_;
    unsigned char slot_[TR_ROWS];            /* catalogue value (TR_*) shown in each row */
    unsigned nameImg_[TR_ROWS];              /* image id last sent per row (0 = none yet) */
    unsigned cursor_;                        /* selected row on the Customise page */
    char colTxt_[8][160];                    /* last text sent per value column (model 100 + k) */
    unsigned visMask_;           /* bit per registered HMI state currently visible; poll iff != 0 (pause-polling) */
    int cdsCoolC_, cdsOilC_;     /* CDS (cable-free) coolant/oil temp, whole degC */
    unsigned cdsGot_;            /* bit0 = coolant seen, bit1 = oil seen */
    bool cdsSub_;                /* subscribed flag */
    pthread_t dtid_;             /* one-shot DID-probe worker (debug page) */
    bool dactive_;
    int dpipe_;
    unsigned dgen_;
    volatile sig_atomic_t dcancel_;
    enum { DRESULT_CAP = 4096 };
    char dresult_[DRESULT_CAP];
    size_t dused_;
    int dpage_;                              /* probe-report page (Prev/Next in the option bar); report_pager.h */
    void showProbePage() {
        char page[1024];
        rp_page(dresult_, dused_, &dpage_, page, sizeof page);
        set(95u, page);
    }
    bool doProbePrev(const bmw::Parcel &) { if (dused_ && dpipe_ < 0) { if (dpage_ > 0) --dpage_; showProbePage(); } return true; }
    bool doProbeNext(const bmw::Parcel &) { if (dused_ && dpipe_ < 0) { ++dpage_; showProbePage(); } return true; }

    void set(unsigned id, const char *v) { updateModel(id, bmw::BasicString<char>(OWL_MENU(v))); }

    /* One value column (k = 0..7) -> model 100 + k; sent only when its text changed. */
    void setcol(unsigned k, const char *v) {
        if (strncmp(v, colTxt_[k], sizeof colTxt_[k]) == 0) return;
        strncpy(colTxt_[k], v, sizeof colTxt_[k] - 1); colTxt_[k][sizeof colTxt_[k] - 1] = 0;
        set(100u + k, v);
    }

    /* CDS push for "engine.temperature" -> cable-free coolant/oil fallback. Push-only (ONE subscribe) = watchdog-safe.
     * Plain aligned-int members: safe to read in render() on whatever thread the push arrives (ARMv7 aligned-word
     * access is atomic; worst case a one-frame-stale temp). No framework calls in the callback. */
    bool onCdsTemp(const bmw::BasicString<unsigned short> &valore) {
        char j[160];
        cdsext::u16_to_ascii(cdsext::u16data(valore), j, sizeof j);
        int c = cdsCoolC_, o = cdsOilC_;
        unsigned g = cdsext::parse_engine_temperature(j, &c, &o);
        if (g & 1u) { cdsCoolC_ = c; cdsGot_ |= 1u; }
        if (g & 2u) { cdsOilC_ = o; cdsGot_ |= 2u; }
        return true;
    }
    void cdsSubscribe() {
        if (cdsSub_) return;
        bmw::BasicString<char> nm("engine.temperature");
        cdsext::CdsDelegate cb; cb.m_obj = this;
        cb.m_exec = &cdsext::CdsDelegate::execImpl<TuningOwl, &TuningOwl::onCdsTemp>;
        cdsext::cdsAddPropertyChangedEventHandler(this, nm, 0u, cb);
        cdsSub_ = true;
    }
    void cdsUnsubscribe() {
        if (!cdsSub_) return;
        bmw::BasicString<char> nm("engine.temperature");
        cdsext::cdsRemovePropertyChangedEventHandler(this, nm);
        cdsSub_ = false;
    }

    bool onResetButton(const bmw::Parcel &) { ++resetReq_; return true; }

    /* HMI visibility (event 11) — pause the poller + UI loop while off-screen; resume on return. onInit still
     * starts the poller, so if event 11 is never delivered on this HU the behaviour is today's always-on (safe).
     * Proven pattern from the shipped BoostDeck/ShiftDeck/RoadJet (addHandler(state,11,...) + readBool). */
    bool onVis(const bmw::Parcel &e, unsigned bit) {
        bool vis; if (!e.readBool(vis)) return true;
        return showVis(vis, bit, false);
    }
    bool showVis(bool vis, unsigned bit, bool entered) {
        if (bit == 1u && pause_.hold(vis, entered)) return true;
        unsigned nm = vis ? (visMask_ | bit) : (visMask_ & ~bit);
        if (nm == visMask_) return true;
        visMask_ = nm;
        updateWant();
        if (visMask_) { if (!active_) { startPoller(); render(); postPoll(); } }
        else stopPoller();
        return true;
    }
    bool onEnterMain(const bmw::Parcel &e) { bool vis; if (!e.readBool(vis)) return true; return showVis(vis, 1u, true); }
    bool onVisMain(const bmw::Parcel &e) { return onVis(e, 1u); }   /* "Tuning" page, hmiState 100 */
    bool onVisMore(const bmw::Parcel &e) { return onVis(e, 2u); }   /* "Knock" sub-page, hmiState 101 */

    /* What the reader reads: the twelve rows while the Tuning page is visible (their targets where a row shows one,
     * the knock data when a "Knock max" row is among them), the knock data while the Knock page is visible. */
    void updateWant() {
        unsigned w = 0u, t = 0u, x = 0u;
        if (visMask_ & 1u) tr_want(slot_, (unsigned)TR_ROWS, &w, &t, &x);
        if (visMask_ & 2u) x |= OWL_X_KNOCK;
        want_ = w; wantTgt_ = t; extras_ = x;
    }

    /* ---- Customise page (103): choose the value of each row and move rows; saved on every change ---- */
    void showNames() {
        for (unsigned r = 0; r < (unsigned)TR_ROWS; ++r) {
            unsigned image = kNameImage0 + slot_[r];
            if (image != nameImg_[r]) { updateModel(140u + r, bmw::ImageID(image)); nameImg_[r] = image; }
        }
    }
    void showCfg(const char *note) {
        char b[64];
        for (unsigned r = 0; r < (unsigned)TR_ROWS; ++r) {
            snprintf(b, sizeof b, "%s %c%u  %s", r == cursor_ ? ">" : "  ", r < 6u ? 'L' : 'R',
                     r < 6u ? r + 1u : r - 5u, TR_NAME[slot_[r] < TR_CAT ? slot_[r] : TR_EMPTY]);
            set(160u + r, b);
        }
        set(159u, note);
    }
    void cfgChanged(const char *note) {
        gauge_prefs_save(kPrefsFile, slot_, (unsigned)TR_ROWS);
        updateWant();
        showNames(); showCfg(note);
    }
    bool cfgNext(const bmw::Parcel &) { cursor_ = cursor_ + 1u >= (unsigned)TR_ROWS ? 0u : cursor_ + 1u; showCfg("Row selected."); return true; }
    bool cfgPrev(const bmw::Parcel &) { cursor_ = cursor_ == 0u ? (unsigned)TR_ROWS - 1u : cursor_ - 1u; showCfg("Row selected."); return true; }
    bool cfgChange(const bmw::Parcel &) {
        gauge_slot_cycle(slot_, cursor_, (unsigned)TR_ROWS, (unsigned)TR_CAT);
        cfgChanged("Value changed and saved.");
        return true;
    }
    bool cfgUp(const bmw::Parcel &)   { cursor_ = tr_move(slot_, cursor_, -1); cfgChanged("Row moved up and saved."); return true; }
    bool cfgDown(const bmw::Parcel &) { cursor_ = tr_move(slot_, cursor_, 1);  cfgChanged("Row moved down and saved."); return true; }
    bool cfgReset(const bmw::Parcel &) {
        gauge_slots_reset(slot_, TR_DEFAULTS, (unsigned)TR_ROWS);
        cursor_ = 0u;
        cfgChanged("Default rows restored and saved.");
        return true;
    }

    owl_frame snapshot() {
        owl_frame f; unsigned s0, s1; int tries = 0;
        do { s0 = frame_.seq; f = frame_; s1 = frame_.seq; ++tries; }
        while ((s0 & 1u || s0 != s1) && tries < 6);
        return f;
    }

    void postPoll() {
        bmw::Parcel d; d.writeUInt32(kPoll); d.writeUInt32(generation_);
        post(bmw::Message(kDataUpdateMessage, d), kUiPeriodMs);
    }

    void render() {
        owl_frame f = snapshot();
        char b[112];
        const int coolOk = (f.fresh >> OV_COOLANT) & 1u, oilOk = (f.fresh >> OV_OIL_TEMP) & 1u;

        /* ---- Page 1: 12 customisable rows. Each value COLUMN of a group is ONE 6-line text (models 100 + g*4 + c;
         *      c = 0 target, 1 actual, 2 min, 3 max): the HMI draws a fixed 49 px per line, matching the name pictures.
         *      An empty cell is a single space so the line is kept. ---- */
        for (unsigned g = 0; g < 2u; ++g) {
            char col[4][160]; unsigned len[4] = {0u, 0u, 0u, 0u};
            for (unsigned k = 0; k < 6u; ++k) {
                unsigned r = g * 6u + k, idx = slot_[r];
                char cell[4][28];
                tr_row w;
                tr_fill(idx, &f, &w);
                cell[0][0] = cell[1][0] = cell[2][0] = cell[3][0] = 0;
                if (w.show) {
                    if (w.hasT) { if (w.tgtOk) cellnum(cell[0], sizeof cell[0], w.tgt, w.scale); else strcpy(cell[0], "--"); }
                    if (w.actOk) cellnum(cell[1], sizeof cell[1], w.act, w.scale); else strcpy(cell[1], "--");
                    if (w.seen) { cellnum(cell[2], sizeof cell[2], w.lo, w.scale); cellnum(cell[3], sizeof cell[3], w.hi, w.scale); }
                    /* CDS cable-free fallback: override the ACTUAL cell when the gateway value is not fresh */
                    if (idx == (unsigned)TR_COOL && !coolOk && (cdsGot_ & 1u)) snprintf(cell[1], sizeof cell[1], "%d*", cdsCoolC_);
                    if (idx == (unsigned)TR_OILT && !oilOk && (cdsGot_ & 2u)) snprintf(cell[1], sizeof cell[1], "%d*", cdsOilC_);
                }
                for (unsigned c = 0; c < 4u; ++c) {
                    int n = snprintf(col[c] + len[c], sizeof col[c] - len[c], "%s%s", cell[c][0] ? cell[c] : " ", k < 5u ? "\n" : "");
                    if (n > 0) len[c] += (unsigned)n;
                    if (len[c] >= sizeof col[c]) len[c] = sizeof col[c] - 1u;
                }
            }
            for (unsigned c = 0; c < 4u; ++c) setcol(g * 4u + c, col[c]);
        }

        /* ---- Page 2: per-cylinder knock + misfire (tr_knock_cell: -1 no fresh value, -2 no such cylinder) ---- */
        if (f.ncyl == 8) {
            /* V8 (two engine units): the page has six lines per column, so the first four carry two cylinders each */
            for (unsigned i = 0; i < 6; ++i) {
                if (i >= 4u) { set(70u + i, " "); set(80u + i, " "); continue; }
                int k1, m1, l1, h1, k2, m2, l2, h2;
                tr_knock_cell(&f, i, &k1, &m1, &l1, &h1); tr_knock_cell(&f, 4u + i, &k2, &m2, &l2, &h2);
                char a1[16], a2[16];
                if (k1 >= 0) snprintf(a1, sizeof a1, "%d.%03d", k1 / 1000, k1 % 1000); else snprintf(a1, sizeof a1, "--");
                if (k2 >= 0) snprintf(a2, sizeof a2, "%d.%03d", k2 / 1000, k2 % 1000); else snprintf(a2, sizeof a2, "--");
                snprintf(b, sizeof b, "Knock cyl%u / %u  %s / %s V*ms", i + 1, i + 5, a1, a2);
                set(70u + i, b);
                if (m1 >= 0) snprintf(a1, sizeof a1, "%d", m1); else snprintf(a1, sizeof a1, "--");
                if (m2 >= 0) snprintf(a2, sizeof a2, "%d", m2); else snprintf(a2, sizeof a2, "--");
                snprintf(b, sizeof b, "Misfire cyl%u / %u  %s / %s", i + 1, i + 5, a1, a2);
                set(80u + i, b);
            }
        } else
        for (unsigned i = 0; i < 6; ++i) {
            int kv, mis, lo, hi;
            tr_knock_cell(&f, i, &kv, &mis, &lo, &hi);
            if (kv == -2) { set(70u + i, " "); set(80u + i, " "); continue; }   /* engine has no such cylinder */
            if (kv >= 0) {
                char mm[40]; mm[0] = 0;
                if (lo >= 0 && hi >= 0) snprintf(mm, sizeof mm, "   [%d.%03d..%d.%03d]", lo / 1000, lo % 1000, hi / 1000, hi % 1000);
                snprintf(b, sizeof b, "Knock cyl%u  %d.%03d V*ms%s", i + 1, kv / 1000, kv % 1000, mm);
            } else snprintf(b, sizeof b, "Knock cyl%u  --", i + 1);
            set(70u + i, b);
            if (mis >= 0) snprintf(b, sizeof b, "Misfire cyl%u  %d", i + 1, mis);
            else snprintf(b, sizeof b, "Misfire cyl%u  --", i + 1);
            set(80u + i, b);
        }
        /* page-2 alert: any knock integral above a conservative attention level, or any misfire counted */
        { int warn = 0, mis = 0; unsigned i;
          for (i = 0; i < 8; ++i) { int kv, mv, lo, hi; tr_knock_cell(&f, i, &kv, &mv, &lo, &hi);
                                    if (kv == -2) continue;
                                    if (kv > 1000) warn = 1;
                                    if (mv > 0) mis = 1; }
          if (warn || mis) snprintf(b, sizeof b, ">> watch: %s%s%s <<", warn ? "KNOCK" : "", warn && mis ? " + " : "", mis ? "MISFIRE" : "");
          else snprintf(b, sizeof b, "Knock/misfire: nominal");
          set(69u, b); }

    }

    bool startPoller() {
        if (pause_.off()) return false;
        if (active_) return true;
        PollCtx *c = new PollCtx;
        memset(c, 0, sizeof *c);
        gw_resolve(kGatewayFile, c->host);   /* file's IP if valid, else "auto" -> hsfz_core HSFZ discovery */
        c->port = kGatewayPort; c->frame = &frame_; c->cancel = &cancel_; c->reset = &resetReq_;
        c->want = &want_; c->wantTgt = &wantTgt_; c->extras = &extras_;
        cancel_ = 1;
        if (pthread_create(&tid_, 0, tuning_thread, c) != 0) { delete c; return false; }
        active_ = true;
        return true;
    }
    void stopPoller() {
        ++generation_;
        cancel_ = 0;
        if (active_) { pthread_join(tid_, 0); active_ = false; }
    }

    /* ---- DID probe (debug page): one-shot, read-only, mirrors HealthOwl's scan ---- */
    void joinDbg() { if (dactive_) { pthread_join(dtid_, 0); dactive_ = false; } }
    void stopDbg() { ++dgen_; dcancel_ = 0; joinDbg(); if (dpipe_ >= 0) { close(dpipe_); dpipe_ = -1; } }
    void postProbe() {
        bmw::Parcel d; d.writeUInt32(kProbe); d.writeUInt32(dgen_);
        post(bmw::Message(kDataUpdateMessage, d), 150u);
    }
    /* "Probe" button (raAction 26): pause the live poller to free the gateway+42861 lease, fire each DID
       once, show the raw reply / NRC per channel, then resume live polling. No writes. */
    bool doProbe(const bmw::Parcel &) {
        if (pause_.off()) return true;
        if (dactive_ || dpipe_ >= 0) return true;        /* one probe at a time */
        stopPoller();
        ++dgen_;
        int channel[2];
        if (pipe(channel) < 0) { set(95u, "Could not start the probe."); return true; }
        if (fcntl(channel[0], F_SETFL, O_NONBLOCK) < 0) {
            close(channel[0]); close(channel[1]); set(95u, "Could not start the probe."); return true;
        }
        DbgCtx *c = new DbgCtx; memset(c, 0, sizeof *c);
        gw_resolve(kGatewayFile, c->host);
        c->port = kGatewayPort; c->writefd = channel[1]; dcancel_ = 1; c->cancel = &dcancel_;
        if (pthread_create(&dtid_, 0, tuning_dbg_thread, c) != 0) {
            delete c; close(channel[0]); close(channel[1]); set(95u, "Could not start the probe."); return true;
        }
        dactive_ = true; dpipe_ = channel[0]; dused_ = 0;
        set(95u, "Probing all DIDs... (read-only)");
        postProbe();
        return true;
    }

public:
    TuningOwl(bmw::IDispatcher &d, bmw::BasicString<char> name, unsigned maj, unsigned min,
               bmw::RHMIInterfaceVersion vv, const bmw::Bundle &cfg, const bmw::Bundle &res)
        : PluginApp(d, name, maj, min, vv, cfg, res),
          tid_(0), active_(false), cancel_(1), resetReq_(0), want_(0u), wantTgt_(0u), extras_(0u), generation_(0), cursor_(0u),
          visMask_(0u), cdsCoolC_(0), cdsOilC_(0), cdsGot_(0), cdsSub_(false),
          dtid_(0), dactive_(false), dpipe_(-1), dgen_(0), dcancel_(1), dused_(0), dpage_(0) {
        memset(&frame_, 0, sizeof frame_);   /* visMask_=1: Tuning page visible at launch */
        memset(nameImg_, 0, sizeof nameImg_);
        memset(colTxt_, 0x7f, sizeof colTxt_);   /* force the first send */
        gauge_slots_reset(slot_, TR_DEFAULTS, (unsigned)TR_ROWS);
    }
    virtual ~TuningOwl() { pause_.destroy(); stopDbg(); stopPoller(); cdsUnsubscribe(); }
    virtual bool onFinalize() { pause_.finalize(); stopDbg(); stopPoller(); cdsUnsubscribe(); return true; }

    virtual bool onInit() {
        pause_.init(this, OWP_PAGE, false);
        stopPoller(); stopDbg();
        typedef bmw::Delegate<bool, const bmw::Parcel &> Action;
        Action a; a.m_obj = this;
        a.m_exec = &Action::execImpl<TuningOwl, &TuningOwl::onResetButton>; addHandler(23u, a);
        a.m_exec = &Action::execImpl<TuningOwl, &TuningOwl::doProbe>;       addHandler(26u, a);
        a.m_exec = &Action::execImpl<TuningOwl, &TuningOwl::doProbePrev>;   addHandler(28u, a);
        a.m_exec = &Action::execImpl<TuningOwl, &TuningOwl::doProbeNext>;   addHandler(29u, a);
        a.m_exec = &Action::execImpl<TuningOwl, &TuningOwl::cfgNext>;       addHandler(60u, a);
        a.m_exec = &Action::execImpl<TuningOwl, &TuningOwl::cfgPrev>;       addHandler(61u, a);
        a.m_exec = &Action::execImpl<TuningOwl, &TuningOwl::cfgChange>;     addHandler(62u, a);
        a.m_exec = &Action::execImpl<TuningOwl, &TuningOwl::cfgUp>;         addHandler(63u, a);
        a.m_exec = &Action::execImpl<TuningOwl, &TuningOwl::cfgDown>;       addHandler(64u, a);
        a.m_exec = &Action::execImpl<TuningOwl, &TuningOwl::cfgReset>;      addHandler(65u, a);
        /* visibility (event 11) on the Tuning page + the Knock sub-page -> pause polling when off-screen */
        a.m_exec = &Action::execImpl<TuningOwl, &TuningOwl::onVisMain>; addHandler(100u, 11u, a);
        a.m_exec = &Action::execImpl<TuningOwl, &TuningOwl::onEnterMain>; addHandler(100u, 1u, a);   /* 11 = shown, 1 = entered */
        a.m_exec = &Action::execImpl<TuningOwl, &TuningOwl::onVisMore>; addHandler(101u, 11u, a); addHandler(101u, 1u, a);   /* 11 = shown, 1 = entered */
        memset(&frame_, 0, sizeof frame_);
        resetReq_ = 0;
        visMask_ = 0u;          /* reading starts when the page is entered or shown */
        gauge_prefs_load(kPrefsFile, slot_, TR_DEFAULTS, (unsigned)TR_ROWS, (unsigned)TR_CAT);
        updateWant();
        memset(nameImg_, 0, sizeof nameImg_);
        memset(colTxt_, 0x7f, sizeof colTxt_);   /* force the first send */
        cursor_ = 0u;
        showNames();
        showCfg("Pick a row, then change its value or move it.");
        set(95u, "Press Probe to read every channel once (read-only).");
        /* cdsSubscribe() is in pauseStart(): cable-free coolant/oil fallback (engine.temperature push) */
        render();           /* reading starts when the page is entered or shown, not at iDrive start */
        if (!pause_.off()) pauseStart();
        return true;
    }

    virtual bool invokeDataUpdate(unsigned key, const bmw::Parcel &data) {
        if (pause_.message(key, data)) return true;
        if (key == kProbe) {
            unsigned gen;
            if (!data.readUInt32(gen)) return false;
            if (gen != dgen_) return true;
            if (dpipe_ >= 0) {
                ssize_t n = read(dpipe_, dresult_ + dused_, sizeof dresult_ - 1 - dused_);
                if (n > 0) dused_ += static_cast<size_t>(n);
                else if (n == 0 || (errno != EINTR && errno != EAGAIN && errno != EWOULDBLOCK)) {
                    while (dused_ && (dresult_[dused_-1] == '\n' || dresult_[dused_-1] == '\r')) --dused_;
                    dresult_[dused_] = 0;
                    if (dused_) { static char scratch[DRESULT_CAP]; rp_wrap(dresult_, &dused_, scratch, sizeof scratch); dpage_ = 0; showProbePage(); }
                    else set(95u, "No result from the probe.");
                    close(dpipe_); dpipe_ = -1; joinDbg();
                    if (!active_) { startPoller(); postPoll(); }   /* resume live polling after the probe */
                    return true;
                }
            }
            if (dpipe_ >= 0 || dactive_) postProbe();
            return true;
        }
        if (key != kPoll) return PluginApp::invokeDataUpdate(key, data);
        unsigned gen;
        if (!data.readUInt32(gen)) return false;
        if (gen != generation_) return true;
        render();
        if (active_) postPoll();
        return true;
    }
};

extern "C" {
__attribute__((visibility("default")))
PluginAppInfo pluginAppInfo = {1, "TuningOwl", "OwlDrive", 1,
                              create_app<TuningOwl>, destroy_app};
}
