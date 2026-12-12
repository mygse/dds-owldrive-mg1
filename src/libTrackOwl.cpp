/* TrackOwl — GRAPHICAL performance gauge cluster for the G30 (the project notes). bmw::PluginApp reusing the
 * proven TrackDeck decode worker (trackdeck_data.c / trackdeck_poll_run, folded on a thread) and rendering
 * TD_TILES (8) image dials with 6 color themes. The sensor in each tile is USER-SELECTABLE on the car
 * (Configure screen; tile i shows catalog sensor slot_[i], catalog = TD_CAT = 12) and persisted to a prefs
 * file. READ-ONLY (standard OBD). Same pattern as libEngineOwl.cpp; the app-specific bits are the worker
 * call (+shift_rpm) and trackdial_render/tables. slot selection + persistence = gauge_prefs.c (host-tested).
 * Graphical API (updateModel(ImageID)/ImageID) is symbol-verified on our K17052I framework. */
#include "plugin_factory.h"
#include "hsfz_core.h"
#include "diagnostic_gateway.h"
#include "trackdeck_data.h"
#include "trackdial_render.h"
#include "trackdial_tables.h"       /* TD_CAT, TD_TILES, TD_NAMES, TD_DEFAULTS, TD_THEMES, TD_STEPS, TD_BAR_FIRST */
#include "gauge_prefs.h"            /* slot selection + persistence, host-tested */
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>

namespace {
const unsigned kPoll = 0x54444C47u;          /* "TDLG" */
const unsigned kDataUpdateMessage = 0x40000003u;
const unsigned kGatewayPort = 6801u;
const unsigned kUiPeriodMs = 250u;
const unsigned kShiftRpm = 6500u;            /* shift-light set point for the worker */
const char kGatewayFile[] = "/var/opt/hmi/data/ID5/Plugins/TrackOwl/gateway-ip.txt";
const char kPrefsFile[]   = "/var/opt/hmi/data/ID5/Plugins/TrackOwl/gauges.prefs";

struct PollCtx {
    char host[16];
    unsigned port;
    track_frame *frame;
    volatile sig_atomic_t *cancel;
    volatile sig_atomic_t *reset;
    unsigned shift;
};
extern "C" void *trackdial_thread(void *arg) {
    PollCtx *c = static_cast<PollCtx *>(arg);
    trackdeck_poll_run(c->host, c->port, c->frame, c->cancel, c->shift, c->reset);
    delete c;
    return 0;
}
}  // namespace

class TrackOwl : public bmw::PluginApp {
    pthread_t tid_;
    bool active_;
    volatile sig_atomic_t cancel_;
    volatile sig_atomic_t resetReq_;
    track_frame frame_;
    unsigned generation_;
    unsigned char slot_[TD_TILES];   /* tile i shows catalog sensor slot_[i] (0..TD_CAT-1) */
    unsigned images_[TD_TILES];
    char labels_[TD_TILES][40];
    unsigned color_;
    unsigned visMask_;               /* visible-state mask (bits: 100 dials / 104 color / 105 config); poll iff != 0 */

    /* HMI visibility (event 11): pause poller + UI loop while off-screen; resume on return. On resume the
     * image/label cache is cleared so render() re-pushes every tile. onInit still starts the poller (safe). */
    bool onVis(const bmw::Parcel &e, unsigned bit) {
        bool vis; if (!e.readBool(vis)) return true;
        unsigned nm = vis ? (visMask_ | bit) : (visMask_ & ~bit);
        if (nm == visMask_) return true;
        visMask_ = nm;
        if (visMask_) {
            if (!active_) {
                for (unsigned i = 0; i < (unsigned)TD_TILES; ++i) { images_[i] = 0; labels_[i][0] = 0; }
                startPoller(); render(); postPoll();
            }
        } else stopPoller();
        return true;
    }
    bool onVisMain(const bmw::Parcel &e) { return onVis(e, 1u); }   /* dials page, hmiState 100 */
    bool onVisCfg (const bmw::Parcel &e) { return onVis(e, 2u); }   /* color page, hmiState 104 */
    bool onVisCfg2(const bmw::Parcel &e) { return onVis(e, 4u); }   /* configure-gauges page, hmiState 105 */

    void setColorLabel() {
        char s[48]; snprintf(s, sizeof s, "Gauge color: %s", TD_THEME_NAMES[color_]);
        updateModel(110u, bmw::BasicString<char>(s));
    }
    void setConfigLabel(unsigned k) {
        char s[48]; snprintf(s, sizeof s, "%u: %s", k + 1u, TD_NAMES[slot_[k]]);
        updateModel(120u + k, bmw::BasicString<char>(s));
    }

    template <unsigned Cc> bool changeColor(const bmw::Parcel &) {
        if (Cc < (unsigned)TD_THEMES) { color_ = Cc; setColorLabel();
            for (unsigned i = 0; i < (unsigned)TD_TILES; ++i) images_[i] = 0;
            render(); }
        return true;
    }
    template <unsigned K> bool cycleSlot(const bmw::Parcel &) {
        if (K < (unsigned)TD_TILES) {
            gauge_slot_cycle(slot_, K, (unsigned)TD_TILES, (unsigned)TD_CAT);
            updateModel(70u + K, bmw::BasicString<char>(TD_NAMES[slot_[K]]));
            setConfigLabel(K);
            images_[K] = 0; labels_[K][0] = 0;
            gauge_prefs_save(kPrefsFile, slot_, (unsigned)TD_TILES);
            render();
        }
        return true;
    }
    bool resetSlots(const bmw::Parcel &) {
        gauge_slots_reset(slot_, TD_DEFAULTS, (unsigned)TD_TILES);
        for (unsigned i = 0; i < (unsigned)TD_TILES; ++i) {
            updateModel(70u + i, bmw::BasicString<char>(TD_NAMES[slot_[i]]));
            setConfigLabel(i);
            images_[i] = 0; labels_[i][0] = 0;
        }
        gauge_prefs_save(kPrefsFile, slot_, (unsigned)TD_TILES);
        render();
        return true;
    }

    track_frame snapshot() {
        track_frame f; unsigned s0, s1; int tries = 0;
        do { s0 = frame_.seq; f = frame_; s1 = frame_.seq; ++tries; }
        while ((s0 & 1u || s0 != s1) && tries < 6);
        return f;
    }
    void postPoll() {
        bmw::Parcel d; d.writeUInt32(kPoll); d.writeUInt32(generation_);
        post(bmw::Message(kDataUpdateMessage, d), kUiPeriodMs);
    }

    void render() {
        track_frame f = snapshot();
        for (unsigned i = 0; i < (unsigned)TD_TILES; ++i) {
            unsigned step = 0; char txt[40];
            trackdial_compute(&f, slot_[i], &step, txt, sizeof txt);        /* tile i -> its assigned catalog sensor */
            unsigned image = (unsigned)TD_BAR_FIRST + (step ? color_ * (unsigned)TD_STEPS + step : 0u);
            if (image != images_[i]) { updateModel(60u + i, bmw::ImageID(image)); images_[i] = image; }
            if (strcmp(txt, labels_[i])) { updateModel(50u + i, bmw::BasicString<char>(txt)); strcpy(labels_[i], txt); }
        }
    }

    bool startPoller() {
        if (active_) return true;
        const DiagnosticGateway gw(kGatewayFile);
        PollCtx *c = new PollCtx;
        memset(c, 0, sizeof *c);
        strncpy(c->host, gw.host(), sizeof c->host - 1);
        c->port = kGatewayPort; c->frame = &frame_; c->cancel = &cancel_; c->reset = &resetReq_; c->shift = kShiftRpm;
        cancel_ = 1;
        if (pthread_create(&tid_, 0, trackdial_thread, c) != 0) { delete c; return false; }
        active_ = true;
        return true;
    }
    void stopPoller() {
        ++generation_;
        cancel_ = 0;
        if (active_) { pthread_join(tid_, 0); active_ = false; }
    }

public:
    TrackOwl(bmw::IDispatcher &d, bmw::BasicString<char> name, unsigned maj, unsigned min,
              bmw::RHMIInterfaceVersion v, const bmw::Bundle &cfg, const bmw::Bundle &res)
        : PluginApp(d, name, maj, min, v, cfg, res),
          tid_(0), active_(false), cancel_(1), resetReq_(0), generation_(0), color_(0), visMask_(0u) {
        memset(&frame_, 0, sizeof frame_);
        gauge_slots_reset(slot_, TD_DEFAULTS, (unsigned)TD_TILES);
        for (unsigned i = 0; i < (unsigned)TD_TILES; ++i) { images_[i] = 0; labels_[i][0] = 0; }
    }
    virtual ~TrackOwl() { stopPoller(); }
    virtual bool onFinalize() { stopPoller(); return true; }

    virtual bool onInit() {
        hsfz_bridge_prewarm();          /* the cable-free link is opened once at iDrive start; apps only attach */
        stopPoller();
        memset(&frame_, 0, sizeof frame_);
        gauge_prefs_load(kPrefsFile, slot_, TD_DEFAULTS, (unsigned)TD_TILES, (unsigned)TD_CAT);
        for (unsigned i = 0; i < (unsigned)TD_TILES; ++i) {
            images_[i] = 0; labels_[i][0] = 0;
            updateModel(70u + i, bmw::BasicString<char>(TD_NAMES[slot_[i]]));
            setConfigLabel(i);
        }
        typedef bmw::Delegate<bool, const bmw::Parcel &> Action;
        typedef bool (*H)(void *, const bmw::Parcel &);
        static const H colorH[8] = {
            &Action::execImpl<TrackOwl, &TrackOwl::changeColor<0> >,
            &Action::execImpl<TrackOwl, &TrackOwl::changeColor<1> >,
            &Action::execImpl<TrackOwl, &TrackOwl::changeColor<2> >,
            &Action::execImpl<TrackOwl, &TrackOwl::changeColor<3> >,
            &Action::execImpl<TrackOwl, &TrackOwl::changeColor<4> >,
            &Action::execImpl<TrackOwl, &TrackOwl::changeColor<5> >,
            &Action::execImpl<TrackOwl, &TrackOwl::changeColor<6> >,
            &Action::execImpl<TrackOwl, &TrackOwl::changeColor<7> > };
        static const H cycleH[8] = {
            &Action::execImpl<TrackOwl, &TrackOwl::cycleSlot<0> >,
            &Action::execImpl<TrackOwl, &TrackOwl::cycleSlot<1> >,
            &Action::execImpl<TrackOwl, &TrackOwl::cycleSlot<2> >,
            &Action::execImpl<TrackOwl, &TrackOwl::cycleSlot<3> >,
            &Action::execImpl<TrackOwl, &TrackOwl::cycleSlot<4> >,
            &Action::execImpl<TrackOwl, &TrackOwl::cycleSlot<5> >,
            &Action::execImpl<TrackOwl, &TrackOwl::cycleSlot<6> >,
            &Action::execImpl<TrackOwl, &TrackOwl::cycleSlot<7> > };
        Action a; a.m_obj = this;
        for (unsigned c = 0; c < (unsigned)TD_THEMES && c < 8u; ++c) { a.m_exec = colorH[c]; addHandler(40u + c, a); }
        for (unsigned k = 0; k < (unsigned)TD_TILES && k < 8u; ++k) { a.m_exec = cycleH[k]; addHandler(90u + k, a); }   /* 90..97: 50..57 are the value texts' numbers, and the HMI then never called these (issue 1, 2026-12-12) */
        a.m_exec = &Action::execImpl<TrackOwl, &TrackOwl::resetSlots>; addHandler(48u, a);
        /* visibility (event 11) on the dials page + the two config sub-pages -> pause polling when off-screen */
        a.m_exec = &Action::execImpl<TrackOwl, &TrackOwl::onVisMain>; addHandler(100u, 11u, a); addHandler(100u, 1u, a);   /* 11 = shown, 1 = entered */
        a.m_exec = &Action::execImpl<TrackOwl, &TrackOwl::onVisCfg>;  addHandler(104u, 11u, a); addHandler(104u, 1u, a);   /* 11 = shown, 1 = entered */
        a.m_exec = &Action::execImpl<TrackOwl, &TrackOwl::onVisCfg2>; addHandler(105u, 11u, a); addHandler(105u, 1u, a);   /* 11 = shown, 1 = entered */
        visMask_ = 0u;          /* reading starts when the page is entered or shown */
        setColorLabel();
        render();
        postPoll();
        return true;
    }

    virtual bool invokeDataUpdate(unsigned key, const bmw::Parcel &data) {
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
