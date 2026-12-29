/* TrackOwl (menu page) -- design K (user-approved 2026-12-20; drawing work/trackowl_redesign/k_full/index.html,
 * menu() / menuCfg()). The tapes page before it is libTrackOwl.cpp.tapes_v1, the tiles page libTrackOwl.cpp.tiles_v1.
 * bmw::PluginApp over the shared demand-driven reader owl_read (owl_read.c): it reads only engine speed, road speed,
 * boost, peak boost and the six chosen row values. Page + pictures = build/trackowl_k_gen.py, which also writes
 * trackowl_k_layout.h (picture ids, steps, model / action ids), so page and plugin cannot drift. Picture choice,
 * saved choice and the move from tapes.prefs = trackowl_k_rows.c (host-tested).
 * Every component is updated ONLY when its picture or text changed since the last update (cache below).
 * Picture set revision 2: each gauge = a lit base picture + a dim cover picture drawn over it (page order).
 * Pictures are swapped with updateModel(model, ImageID); the three speed-digit slots and the peak mark are moved
 * with setProperty 20 and the peak mark hidden with property 3 (the same calls the tapes page used;
 * emulator-proven there, NOT on the development car). READ-ONLY. */
#include "plugin_factory.h"
#define OWP_APP_TRACKOWL
#include "owl_pause_ui.h"     /* pause after repeated quick iDrive restarts (package 34) */
#include "hsfz_core.h"
#include "diagnostic_gateway.h"
#include "owl_read.h"
#include "owl_values.h"
#include "trackowl_k_rows.h"
#include "trackowl_k_layout.h"
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include "owl_lang.h"   /* counts and special signs in texts; last */

namespace {
const unsigned kPoll = 0x54444C47u;          /* "TDLG" */
const unsigned kDataUpdateMessage = 0x40000003u;
const unsigned kGatewayPort = 6801u;
const unsigned kUiPeriodMs = 150u;
const char kGatewayFile[] = "/var/opt/hmi/data/ID5/Plugins/TrackOwl/gateway-ip.txt";
const char kRowsFile[]    = "/var/opt/hmi/data/ID5/Plugins/TrackOwl/rows.prefs";     /* design K: six value ids + colour */
const char kTapesFile[]   = "/var/opt/hmi/data/ID5/Plugins/TrackOwl/tapes.prefs";    /* read once, to move the old choice over */
const char *const kThemeName[TK_COLOURS] = {"Amber", "Green", "Cyan", "Magenta", "Purple", "White"};   /* same numbering as the tapes page */
const unsigned kPeakHoldTicks = 3u;          /* after Reset peaks: keep the mark hidden while the reader clears it */

inline unsigned bit(unsigned id) { return 1u << id; }

struct ReadCtx {
    char host[16];
    unsigned port;
    owl_frame *frame;
    volatile sig_atomic_t *running;
    volatile unsigned *want;
    volatile sig_atomic_t *reset;
};
extern "C" void *trackowl_reader(void *arg) {
    ReadCtx *c = static_cast<ReadCtx *>(arg);
    owl_read_run(c->host, c->port, c->frame, c->running, c->want, 0, 0, c->reset);   /* no targets, no extras */
    delete c;
    return 0;
}
}  // namespace

class TrackOwl : public bmw::PluginApp {
    friend class OwlPauseUi<TrackOwl>;
    OwlPauseUi<TrackOwl> pause_;
    void pauseStart() { hsfz_bridge_prewarm(); postPoll(); }      /* what runs in the background from iDrive start; not during a pause */
    void pauseEnter() { showVis(true, 1u, false); }
    void pauseRestored() { invalidate(); render(); }
    pthread_t tid_;
    bool active_;
    volatile sig_atomic_t running_;
    volatile sig_atomic_t resetReq_;
    volatile unsigned want_;
    owl_frame frame_;
    unsigned generation_;
    unsigned char rows_[TK_ROWS];
    unsigned color_;
    unsigned visMask_;               /* visible-state mask (bits: 100 main / 104 colour / 105 configure); read iff != 0 */
    int flash_;                      /* shift flash phase, flips once per screen update above the shift point */
    unsigned peakHold_;

    /* what the page shows now: only differences are sent to the HMI */
    unsigned img_[TKI_N];
    int digX_[3];
    char rpmTxt_[12], boostTxt_[16], rowTxt_[TK_ROWS][16];
    int peakVis_, peakX_;
    void invalidate() {
        for (unsigned i = 0; i < (unsigned)TKI_N; ++i) img_[i] = 0xFFFFFFFFu;
        for (unsigned i = 0; i < 3u; ++i) digX_[i] = -100000;
        for (unsigned k = 0; k < TK_ROWS; ++k) { rowTxt_[k][0] = 1; rowTxt_[k][1] = 0; }
        rpmTxt_[0] = 1; rpmTxt_[1] = 0; boostTxt_[0] = 1; boostTxt_[1] = 0;
        peakVis_ = -1; peakX_ = -100000;
    }
    void updateWant() {
        unsigned w = bit(OV_RPM) | bit(OV_SPEED) | bit(OV_BOOST) | bit(OV_PEAK_BOOST);
        for (unsigned k = 0; k < TK_ROWS; ++k) w |= bit(rows_[k]);
        want_ = w;
    }

    bool onVis(const bmw::Parcel &e, unsigned b) {
        bool vis; if (!e.readBool(vis)) return true;
        return showVis(vis, b, false);
    }
    bool showVis(bool vis, unsigned b, bool entered) {
        if (b == 1u && pause_.hold(vis, entered)) return true;
        unsigned nm = vis ? (visMask_ | b) : (visMask_ & ~b);
        if (nm == visMask_) return true;
        visMask_ = nm;
        if (visMask_) {
            if (!active_) { invalidate(); startReader(); render(); postPoll(); }
        } else stopReader();
        return true;
    }
    bool onEnterMain(const bmw::Parcel &e) { bool vis; if (!e.readBool(vis)) return true; return showVis(vis, 1u, true); }
    bool onVisMain(const bmw::Parcel &e) { return onVis(e, 1u); }
    bool onVisCol (const bmw::Parcel &e) { return onVis(e, 2u); }
    bool onVisCfg (const bmw::Parcel &e) { return onVis(e, 4u); }

    void setColorLabel() {
        char s[48]; snprintf(s, sizeof s, "Gauge color: %s", kThemeName[color_ < TK_COLOURS ? color_ : 0u]);
        updateModel(TK_M_COLOR_LBL, bmw::BasicString<char>(s));
    }
    void setConfigLabel(unsigned k) {
        char s[48]; snprintf(s, sizeof s, "Row %u: %s", k + 1u, OV_DEF[rows_[k] < OV_COUNT ? rows_[k] : 0].name);
        updateModel(TK_M_CFG0 + k, bmw::BasicString<char>(s));
    }
    void save() { tk_prefs_save(kRowsFile, rows_, color_); }

    template <unsigned Cc> bool changeColor(const bmw::Parcel &) {
        if (Cc < TK_COLOURS) { color_ = Cc; save(); setColorLabel(); render(); }
        return true;
    }
    template <unsigned K> bool changeRow(const bmw::Parcel &) {
        if (K < TK_ROWS) { tk_row_change(rows_, K); updateWant(); save(); setConfigLabel(K); render(); }
        return true;
    }
    bool resetDefaults(const bmw::Parcel &) {
        unsigned keep = color_;
        tk_rows_defaults(rows_, 0);
        color_ = keep;                                            /* Reset is about the rows, not the colour */
        updateWant(); save();
        for (unsigned k = 0; k < TK_ROWS; ++k) setConfigLabel(k);
        render();
        return true;
    }
    bool resetPeaks(const bmw::Parcel &) {
        resetReq_ = resetReq_ + 1;                                /* the reader clears min / max and the peak boost */
        peakHold_ = kPeakHoldTicks;
        render();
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

    void showPic(unsigned &was, unsigned model, unsigned image) {
        if (was != image) { updateModel(model, bmw::ImageID(image)); was = image; }
    }
    void showText(char *was, unsigned cap, unsigned model, const char *txt) {
        if (strcmp(was, txt)) { updateModel(model, bmw::BasicString<char>(txt)); strncpy(was, txt, cap - 1); was[cap - 1] = 0; }
    }

    void moveX(int &was, unsigned comp, int x) {
        if (was != x) { bmw::Parcel p; p.writeUInt32((unsigned)x); setProperty(comp, 20u, p); was = x; }
    }

    /* picture choice for every component = tk_page (trackowl_k_rows.c, host-tested); here only the differences */
    void render() {
        if (pause_.covering()) return;            /* the peak mark switches its own visibility: not while the notice shows */
        const owl_frame f = snapshot();
        tk_page_t p;
        if (peakHold_) --peakHold_;
        tk_page(&f, rows_, color_, &flash_, peakHold_ != 0u, &p);
        for (unsigned i = 0; i < (unsigned)TKI_N; ++i) showPic(img_[i], tk_img_model(i), p.img[i]);
        for (unsigned i = 0; i < 3u; ++i) moveX(digX_[i], TK_C_DIG0 + i, p.dig_x[i]);   /* only when the digit count changes */
        if (p.peak_vis) moveX(peakX_, TK_C_PEAK, p.peak_x);
        if (p.peak_vis != peakVis_) { bmw::Parcel v(p.peak_vis != 0); setProperty(TK_C_PEAK, 3u, v); peakVis_ = p.peak_vis; }
        showText(rpmTxt_, sizeof rpmTxt_, TK_M_RPM, p.rpm);
        showText(boostTxt_, sizeof boostTxt_, TK_M_BOOST_TXT, p.boost);
        for (unsigned k = 0; k < TK_ROWS; ++k)
            showText(rowTxt_[k], sizeof rowTxt_[k], TK_M_ROW0 + k * TK_M_ROW_STEP + TK_M_ROW_VALUE, p.row[k]);
    }

    bool startReader() {
        if (pause_.off()) return false;
        if (active_) return true;
        const DiagnosticGateway gw(kGatewayFile);
        ReadCtx *c = new ReadCtx;
        memset(c, 0, sizeof *c);
        strncpy(c->host, gw.host(), sizeof c->host - 1);
        c->port = kGatewayPort; c->frame = &frame_; c->running = &running_; c->want = &want_; c->reset = &resetReq_;
        running_ = 1;
        if (pthread_create(&tid_, 0, trackowl_reader, c) != 0) { delete c; return false; }
        active_ = true;
        return true;
    }
    void stopReader() {
        ++generation_;
        running_ = 0;
        if (active_) { pthread_join(tid_, 0); active_ = false; }
    }

public:
    TrackOwl(bmw::IDispatcher &d, bmw::BasicString<char> name, unsigned maj, unsigned min,
             bmw::RHMIInterfaceVersion v, const bmw::Bundle &cfg, const bmw::Bundle &res)
        : PluginApp(d, name, maj, min, v, cfg, res),
          tid_(0), active_(false), running_(0), resetReq_(0), want_(0u), generation_(0), color_(0), visMask_(0u),
          flash_(0), peakHold_(0u) {
        memset(&frame_, 0, sizeof frame_);
        tk_rows_defaults(rows_, &color_);
        updateWant();
        invalidate();
    }
    virtual ~TrackOwl() { pause_.destroy(); stopReader(); }
    virtual bool onFinalize() { pause_.finalize(); stopReader(); return true; }

    virtual bool onInit() {
        pause_.init(this, OWP_PAGE, false);
        stopReader();
        memset(&frame_, 0, sizeof frame_);
        tk_prefs_load(kRowsFile, kTapesFile, rows_, &color_);   /* rows.prefs, else the tapes page's choice, else defaults */
        updateWant();
        invalidate();
        for (unsigned k = 0; k < TK_ROWS; ++k) setConfigLabel(k);
        typedef bmw::Delegate<bool, const bmw::Parcel &> Action;
        typedef bool (*H)(void *, const bmw::Parcel &);
        static const H colorH[TK_COLOURS] = {
            &Action::execImpl<TrackOwl, &TrackOwl::changeColor<0> >, &Action::execImpl<TrackOwl, &TrackOwl::changeColor<1> >,
            &Action::execImpl<TrackOwl, &TrackOwl::changeColor<2> >, &Action::execImpl<TrackOwl, &TrackOwl::changeColor<3> >,
            &Action::execImpl<TrackOwl, &TrackOwl::changeColor<4> >, &Action::execImpl<TrackOwl, &TrackOwl::changeColor<5> > };
        static const H rowH[TK_ROWS] = {
            &Action::execImpl<TrackOwl, &TrackOwl::changeRow<0> >, &Action::execImpl<TrackOwl, &TrackOwl::changeRow<1> >,
            &Action::execImpl<TrackOwl, &TrackOwl::changeRow<2> >, &Action::execImpl<TrackOwl, &TrackOwl::changeRow<3> >,
            &Action::execImpl<TrackOwl, &TrackOwl::changeRow<4> >, &Action::execImpl<TrackOwl, &TrackOwl::changeRow<5> > };
        Action a; a.m_obj = this;
        for (unsigned c = 0; c < TK_COLOURS; ++c) { a.m_exec = colorH[c]; addHandler(TK_A_COLOUR0 + c, a); }
        for (unsigned k = 0; k < TK_ROWS; ++k) { a.m_exec = rowH[k]; addHandler(TK_A_CHANGE0 + k, a); }   /* 90..95: never data-model numbers */
        a.m_exec = &Action::execImpl<TrackOwl, &TrackOwl::resetDefaults>; addHandler(TK_A_RESET_DEFAULTS, a);
        a.m_exec = &Action::execImpl<TrackOwl, &TrackOwl::resetPeaks>;    addHandler(TK_A_RESET_PEAKS, a);
        a.m_exec = &Action::execImpl<TrackOwl, &TrackOwl::onVisMain>; addHandler(100u, 11u, a);
        a.m_exec = &Action::execImpl<TrackOwl, &TrackOwl::onEnterMain>; addHandler(100u, 1u, a);   /* 11 = shown, 1 = entered */
        a.m_exec = &Action::execImpl<TrackOwl, &TrackOwl::onVisCol>;  addHandler(104u, 11u, a); addHandler(104u, 1u, a);
        a.m_exec = &Action::execImpl<TrackOwl, &TrackOwl::onVisCfg>;  addHandler(105u, 11u, a); addHandler(105u, 1u, a);
        visMask_ = 0u;          /* reading starts when a page is entered or shown */
        setColorLabel();
        render();
        if (!pause_.off()) pauseStart();
        return true;
    }

    virtual bool invokeDataUpdate(unsigned key, const bmw::Parcel &data) {
        if (pause_.message(key, data)) return true;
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
PluginAppInfo pluginAppInfo = {1, "TrackOwl", "OwlDrive", 1,
                              create_app<TrackOwl>, destroy_app};
}
