/* Dyno Owl FS - full-screen pull recorder (2026-12-21), REPLACES Engine Owl FS (same menu slot, Etch id 136).
 * READ-ONLY: live values from the shared demand-driven reader owl_read (services 22 / 01 only). One full-throttle pull
 * in one gear per run: ARM, recording starts at full throttle and ends on lift / gear change / no more gain / 60 s;
 * saved once at the end to /var/opt/hmi/data/ID5/dynoowl (outside the Plugins folder, last ten runs, KEEP protects).
 * Page / key / recording logic = dyno_app.c (host-tested), recorder = dyno_rec.c, drawing = fsrender (fs_screens.c).
 * Template = libTuningOwlFS.cpp: fsrender session + plain RHMI fallback text (models 50-52) + five invisible buttons. */
#include "plugin_factory.h"
#define OWP_APP_DYNOOWLFS
#include "owl_pause_ui.h"     /* pause after repeated quick iDrive restarts (package 34) */
#include "gw_resolve.h"
#include "owl_read.h"
#include "dyno_app.h"
#include "fs_session.h"
#include "hsfz_core.h"     /* hsfz_dme_verified, hsfz_mono_ms, hsfz_bridge_prewarm */
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include "owl_lang.h"   /* counts and special signs in texts; last */

namespace {
const unsigned kPoll = 0x44594632u;          /* "DYF2" */
const unsigned kDataUpdateMessage = 0x40000003u;
const unsigned kGatewayPort = 6801u;
const unsigned kUiFastMs = 40u;              /* armed / recording: catch every reader round (rounds take >= 120 ms) */
const unsigned kUiSlowMs = 120u;
const char kRoot[] = "/var/opt/hmi/data/ID5/Plugins/DynoOwlFS";
const char kGatewayFile[] = "/var/opt/hmi/data/ID5/Plugins/DynoOwlFS/gateway-ip.txt";
const char kRunsDir[] = "/var/opt/hmi/data/ID5/dynoowl";    /* OUTSIDE Plugins: survives reinstall (as Launch Owl's file) */

struct PollCtx { char host[16]; unsigned port; owl_frame *frame; volatile sig_atomic_t *cancel;
                 volatile unsigned *want, *wantTgt, *extras; };
extern "C" void *dynofs_thread(void *arg) {
    PollCtx *c = static_cast<PollCtx *>(arg);
    owl_read_run(c->host, c->port, c->frame, c->cancel, c->want, c->wantTgt, c->extras, 0);
    delete c;
    return 0;
}
}  // namespace

class DynoOwlFS : public bmw::PluginApp {
    friend class OwlPauseUi<DynoOwlFS>;
    OwlPauseUi<DynoOwlFS> pause_;
    void pauseStart() { hsfz_bridge_prewarm(); }      /* what runs in the background from iDrive start; not during a pause */
    void pauseEnter() { showVis(true, true); }
    void pauseRestored() {  }
    pthread_t tid_;
    bool active_, visible_, inited_;
    volatile sig_atomic_t cancel_;
    volatile unsigned want_, wantTgt_, extras_;
    owl_frame frame_;
    unsigned generation_, seq_;
    int focus_;
    FsSession session_;
    char txt_[3][96];
    dyno_app app_;

    static uint32_t now() { return (uint32_t)hsfz_mono_ms(); }
    void text(unsigned k, const char *v) {
        if (strncmp(v, txt_[k], sizeof txt_[k]) != 0) {
            updateModel(50u + k, bmw::BasicString<char>(OWL_MENU(v)));
            strncpy(txt_[k], v, sizeof txt_[k] - 1); txt_[k][sizeof txt_[k] - 1] = 0;
        }
    }
    owl_frame snapshot() {
        owl_frame f; unsigned s0, s1; int tries = 0;
        do { s0 = frame_.seq; f = frame_; s1 = frame_.seq; ++tries; } while ((s0 & 1u || s0 != s1) && tries < 6);
        return f;
    }
    bool busy() const { const int s = dyno_state(&app_.rec); return s == DY_ARMED || s == DY_RECORDING; }
    void postPoll() {
        bmw::Parcel d; d.writeUInt32(kPoll); d.writeUInt32(generation_);
        post(bmw::Message(kDataUpdateMessage, d), busy() ? kUiFastMs : kUiSlowMs);
    }
    void updateWant() { unsigned w, t; da_want(&app_, &w, &t); want_ = w; wantTgt_ = t; extras_ = OWL_X_STRICT; }   /* a held reading would be a wrong point in a run */

    void render(bool fromFrame) {
        owl_frame f = snapshot();
        if (fromFrame) da_frame(&app_, &f, now());
        updateWant();
        fs_state st; memset(&st, 0, sizeof st);
        st.magic = FS_MAGIC; st.app = FS_APP_DYNO; st.focus = (short)focus_; st.seq = ++seq_;
        da_fill(&app_, &st);
        st.flags = (unsigned short)((f.connected ? FS_FLAG_LIVE : 0) | (hsfz_dme_verified() == 0 ? FS_FLAG_UNVERIFIED : 0) |
                                    (hsfz_dme_verified() == 2 ? FS_FLAG_FAMILY : 0));
        session_.send(kRoot, st);

        /* plain fallback page: state / last run / reason or message */
        char b[96]; const int s = dyno_state(&app_.rec);
        if (!f.connected) snprintf(b, sizeof b, "%s", s == DY_ARMED ? "Dyno Owl: no link to the engine unit (armed)" : "Dyno Owl: no link to the engine unit");
        else if (s == DY_RECORDING) { const int t = st.n[FSD_TENTHS]; snprintf(b, sizeof b, OWL_N(st.n[FSD_POINTS], "RECORDING %d.%d s, %d points", "RECORDING %d.%d s, %d points", "RECORDING %d.%d s, %d points"), t / 10, t % 10, st.n[FSD_POINTS]); }
        else if (s == DY_ARMED) snprintf(b, sizeof b, "%s", app_.manual ? "ARMED: press START, STOP at the end" : "ARMED: full throttle starts the recording");
        else snprintf(b, sizeof b, "%s", app_.manual ? "READY (no pedal value: START / STOP)" : "READY: press ARM");
        text(0u, b);
        if (app_.have_a) {
            const int tq = app_.a.pk_torque, tqn = tq >= 0 ? (tq + 5) / 10 : -((-tq + 5) / 10);
            snprintf(b, sizeof b, "Run %lu: %d hp at %d rpm, %d Nm at %d rpm", (unsigned long)app_.a.number, app_.a.pk_power,
                     app_.a.pk_power_rpm, tqn, app_.a.pk_torque_rpm);
        } else snprintf(b, sizeof b, OWL_N((int)app_.nlist, "%u runs stored", "%u runs stored", "%u runs stored"), app_.nlist);
        text(1u, b);
        if (st.s[0][0]) text(2u, st.s[0]);
        else if (st.s[6][0]) text(2u, st.s[6]);
        else text(2u, " ");
    }

    bool startPoller() {
        if (pause_.off()) return false;
        if (active_) return true;
        PollCtx *c = new PollCtx; memset(c, 0, sizeof *c);
        gw_resolve(kGatewayFile, c->host);
        c->port = kGatewayPort; c->frame = &frame_; c->cancel = &cancel_;
        c->want = &want_; c->wantTgt = &wantTgt_; c->extras = &extras_;
        cancel_ = 1;
        if (pthread_create(&tid_, 0, dynofs_thread, c) != 0) { delete c; return false; }
        active_ = true;
        return true;
    }
    void stopPoller() {
        ++generation_;
        cancel_ = 0;
        if (active_) { pthread_join(tid_, 0); active_ = false; }
    }

    template<int K> bool onKey(const bmw::Parcel &) {
        if (!visible_) return true;
        da_key(&app_, K, now());
        render(false);
        return true;
    }
    template<int K> bool onFocus(const bmw::Parcel &) { focus_ = K; return true; }
    bool onVis(const bmw::Parcel &e) {
        bool vis; if (!e.readBool(vis)) return true;
        return showVis(vis, true);
    }
    bool showVis(bool vis, bool entered) {
        if (pause_.hold(vis, entered)) return true;
        if (vis == visible_) return true;
        visible_ = vis;
        if (vis) {
            if (!inited_) { da_init(&app_, kRunsDir); inited_ = true; }
            da_enter(&app_, now());
            memset(&frame_, 0, sizeof frame_);
            updateWant();
            if (!active_) { startPoller(); render(false); postPoll(); }
        } else {
            da_leave(&app_);
            stopPoller();
            session_.hide();
        }
        return true;
    }

public:
    DynoOwlFS(bmw::IDispatcher &d, bmw::BasicString<char> name, unsigned maj, unsigned min,
              bmw::RHMIInterfaceVersion vv, const bmw::Bundle &cfg, const bmw::Bundle &res)
        : PluginApp(d, name, maj, min, vv, cfg, res),
          tid_(0), active_(false), visible_(false), inited_(false), cancel_(1), want_(0u), wantTgt_(0u), extras_(0u),
          generation_(0), seq_(0), focus_(0) {
        memset(&frame_, 0, sizeof frame_); memset(txt_, 0, sizeof txt_); memset(&app_, 0, sizeof app_);
    }
    virtual ~DynoOwlFS() { pause_.destroy(); stopPoller(); session_.hide(); }
    virtual bool onFinalize() { pause_.finalize(); stopPoller(); session_.hide(); return true; }

    virtual bool onInit() {
        pause_.init(this, OWP_PAGE, true);
        stopPoller();
        typedef bmw::Delegate<bool, const bmw::Parcel &> Action;
        Action a; a.m_obj = this;
        a.m_exec = &Action::execImpl<DynoOwlFS, &DynoOwlFS::onKey<0> >;   addHandler(31u, a);
        a.m_exec = &Action::execImpl<DynoOwlFS, &DynoOwlFS::onKey<1> >;   addHandler(32u, a);
        a.m_exec = &Action::execImpl<DynoOwlFS, &DynoOwlFS::onKey<2> >;   addHandler(33u, a);
        a.m_exec = &Action::execImpl<DynoOwlFS, &DynoOwlFS::onKey<3> >;   addHandler(34u, a);
        a.m_exec = &Action::execImpl<DynoOwlFS, &DynoOwlFS::onKey<4> >;   addHandler(35u, a);
        a.m_exec = &Action::execImpl<DynoOwlFS, &DynoOwlFS::onFocus<0> >; addHandler(6031u, a);
        a.m_exec = &Action::execImpl<DynoOwlFS, &DynoOwlFS::onFocus<1> >; addHandler(6032u, a);
        a.m_exec = &Action::execImpl<DynoOwlFS, &DynoOwlFS::onFocus<2> >; addHandler(6033u, a);
        a.m_exec = &Action::execImpl<DynoOwlFS, &DynoOwlFS::onFocus<3> >; addHandler(6034u, a);
        a.m_exec = &Action::execImpl<DynoOwlFS, &DynoOwlFS::onFocus<4> >; addHandler(6035u, a);
        a.m_exec = &Action::execImpl<DynoOwlFS, &DynoOwlFS::onVis>;      addHandler(100u, 1u, a);   /* event 1 = page really entered */
        memset(&frame_, 0, sizeof frame_); memset(txt_, 0, sizeof txt_);
        visible_ = false; focus_ = 0;
        text(0u, "Dyno Owl: open to start.");
        if (!pause_.off()) pauseStart();
        return true;                                  /* nothing runs until the page is visible */
    }

    virtual bool invokeDataUpdate(unsigned key, const bmw::Parcel &data) {
        if (pause_.message(key, data)) return true;
        if (key != kPoll) return PluginApp::invokeDataUpdate(key, data);
        unsigned gen;
        if (!data.readUInt32(gen)) return false;
        if (gen != generation_) return true;
        session_.tick();
        render(true);
        if (active_) postPoll();
        return true;
    }
};

extern "C" {
__attribute__((visibility("default")))
PluginAppInfo pluginAppInfo = {1, "DynoOwlFS", "OwlDrive", 1,
                              create_app<DynoOwlFS>, destroy_app};
}
