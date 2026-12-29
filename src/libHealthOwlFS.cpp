/* Health Owl FS - V2 full-screen version of HealthOwl (the project notes; clearing faults and pause: package 34, designs
 * work/next_release_design/png 01-11). This file is glue: pages, keys, touch and texts = health_app.c, drawing = fsrender
 * (fs_health.c, fs_screens.c), reading and clearing = health_data.c / health_clear.c on worker threads.
 * Keys: actions 31..35 (+ 6031.. = controller focus). Touch-only areas: actions 200.. (health_owl_gen.py, health_zones.h).
 * The one request that changes something in the car is 14 FF FF FF, sent by health_clear.c hc_send() only. */
#include "plugin_factory.h"
#define OWP_APP_HEALTHOWLFS
#include "owl_pause_ui.h"     /* pause after repeated quick iDrive restarts (package 34) */
#include "hsfz_core.h"
#include "gw_resolve.h"
#include "gw_lease.h"
#include "health_app.h"
#include "health_zones.h"
#include "fs_session.h"
#include <poll.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include "owl_lang.h"   /* counts and special signs in texts; last */
namespace {
const unsigned kPoll = 0x48444632u;          /* "HDF2" */
const unsigned kKeys = 0x48444B32u;          /* "HDK2" */
const unsigned kDataUpdateMessage = 0x40000003u;
const unsigned kGatewayPort = 6801u;
const unsigned kUiPeriodMs = 150u;
const char kRoot[] = "/var/opt/hmi/data/ID5/Plugins/HealthOwlFS";
const char kGatewayFile[] = "/var/opt/hmi/data/ID5/Plugins/HealthOwlFS/gateway-ip.txt";
struct ScanCtx { char host[16]; unsigned port; health_result *res; volatile sig_atomic_t *cancel; int full; };
extern "C" void *healthfs_thread(void *arg) {
    ScanCtx *c = static_cast<ScanCtx *>(arg);
    int lock = gw_reserve();                         /* one diagnostic client at a time */
    if (lock < 0) { c->res->done = 1; }
    else { health_scan_mode(c->full); health_scan_struct(c->host, c->port, c->res, c->cancel); close(lock); }
    delete c;
    return 0;
}
struct RunCtx { char host[16]; unsigned port; health_session *ses; health_result *res; };
/* holds the diagnostic lock from the confirm page to the end of the new scan, so no other app of ours mixes in */
extern "C" void *healthfs_session(void *arg) {
    RunCtx *c = static_cast<RunCtx *>(arg);
    int lock = -1;
    while (c->ses->alive && !c->ses->stop && (lock = gw_reserve()) < 0) poll(0, 0, 300);       /* the other app is asked to let go */
    if (lock >= 0) { health_session_run(c->host, c->port, c->ses, c->res); close(lock); }
    c->ses->done = 1;
    delete c;
    return 0;
}
}  // namespace

class HealthOwlFS : public bmw::PluginApp {
    friend class OwlPauseUi<HealthOwlFS>;
    OwlPauseUi<HealthOwlFS> pause_;
    pthread_t tid_, stid_;
    bool active_, sactive_, visible_, picture_;
    volatile sig_atomic_t cancel_;
    int full_;
    health_result res_;
    health_session ses_;
    health_app app_;
    signed char present_[HS_ECUS];   /* which units this car has (units.prefs): 1 yes, 0 no, -1 not known */
    unsigned generation_, seq_;
    int keyset_, keymask_;           /* what BMW's five buttons are set to */
    bool keyswait_;                  /* the first key alone, for a moment after a page change */
    FsSession session_;
    char txt_[3][96];
    typedef bmw::Delegate<bool, const bmw::Parcel &> Action;

    void pauseStart() { hsfz_bridge_prewarm(); }      /* the cable-free link is opened once at iDrive start; not during a pause */
    void pauseEnter() { showVis(true, true); }
    void pauseRestored() { keymask_ = -1; }

    static uint32_t now() { return (uint32_t)hsfz_mono_ms(); }
    void text(unsigned k, const char *v) {
        if (strncmp(v, txt_[k], sizeof txt_[k]) != 0) {
            updateModel(50u + k, bmw::BasicString<char>(OWL_MENU(v)));
            strncpy(txt_[k], v, sizeof txt_[k] - 1); txt_[k][sizeof txt_[k] - 1] = 0;
        }
    }
    void postPoll() {
        bmw::Parcel d; d.writeUInt32(kPoll); d.writeUInt32(generation_);
        post(bmw::Message(kDataUpdateMessage, d), kUiPeriodMs);
    }

    /* ---- workers ---- */
    void joinDone() {
        if (active_ && res_.done) {
            pthread_join(tid_, 0); active_ = false; health_units_load(present_);
            ha_scan_done(&app_, full_, res_.connected && cancel_, now());
        }
        if (sactive_ && ses_.done) { pthread_join(stid_, 0); sactive_ = false; }
    }
    void stopScan() { cancel_ = 0; if (active_) { pthread_join(tid_, 0); active_ = false; } }
    void closeSession() { ses_.alive = 0; if (sactive_) { pthread_join(stid_, 0); sactive_ = false; } }
    void startScan(int full) {
        if (active_ || sactive_ || pause_.off()) return;     /* one job at a time */
        ScanCtx *c = new ScanCtx; memset(c, 0, sizeof *c);
        gw_resolve(kGatewayFile, c->host);
        c->port = kGatewayPort; c->res = &res_; c->cancel = &cancel_; c->full = full; full_ = full;
        memset(&res_, 0, sizeof res_);
        health_units_load(present_); for (int i = 0; i < HS_ECUS; ++i) res_.count[i] = present_[i] == 0 ? -3 : -2;
        cancel_ = 1;
        if (pthread_create(&tid_, 0, healthfs_thread, c) != 0) { delete c; res_.done = 1; return; }
        active_ = true;
    }
    void openSession() {
        if (active_ || sactive_ || pause_.off()) return;
        RunCtx *c = new RunCtx; memset(c, 0, sizeof *c);
        gw_resolve(kGatewayFile, c->host);
        c->port = kGatewayPort; c->ses = &ses_; c->res = &res_;
        memset(&ses_, 0, sizeof ses_); ses_.alive = 1; ses_.speed = -1; ses_.guard = HG_UNREADABLE;
        hc_prepare(&ses_.run, app_.units, app_.n, res_.count);
        if (pthread_create(&stid_, 0, healthfs_session, c) != 0) { delete c; ses_.done = 1; return; }
        sactive_ = true;
    }
    /* what the page logic asked for */
    void work() {
        const int t = ha_todo(&app_);
        if (t & HA_DO_CLOSE) closeSession();
        if (t & HA_DO_STOP) ses_.stop = 1;
        if (t & HA_DO_STOPSCAN) ses_.stop_scan = 1;
        if (t & (HA_DO_SCAN | HA_DO_FULL)) startScan((t & HA_DO_FULL) != 0);
        if (t & HA_DO_OPEN) openSession();
        if (t & HA_DO_AGAIN) ses_.again = 1;
        if (t & HA_DO_GO) { if (sactive_) ses_.go = 1; }
        ha_tick(&app_, now(), active_, sactive_);
    }

    /* ---- BMW's five buttons: a page starts with the controller on its first key, and keys without a function are skipped ---- */
    void selectable(int mask) {
        for (int k = 0; k < 5; ++k) if (keymask_ < 0 || ((keymask_ ^ mask) >> k) & 1) { bmw::Parcel v(((mask >> k) & 1) != 0); setProperty(700u + k, 2u, v); }
        keymask_ = mask;
    }
    void keys() {
        if (keyset_ != app_.keyset) {
            keyset_ = app_.keyset; keyswait_ = true; selectable(1);         /* BMW moves its focus to the only key left; the others come back a moment later */
            bmw::Parcel d; d.writeUInt32(kKeys); d.writeUInt32((unsigned)keyset_);
            post(bmw::Message(kDataUpdateMessage, d), 300u);
        } else if (!keyswait_ && keymask_ != ha_keymask(&app_)) selectable(ha_keymask(&app_));
    }

    void render() {
        fs_state st; memset(&st, 0, sizeof st);
        char l0[96], l1[96], l2[96];
        joinDone();
        ha_tick(&app_, now(), active_, sactive_);
        ha_fill(&app_, &st); st.seq = ++seq_;
        picture_ = session_.send(kRoot, st);
        ha_lines(&app_, &st, l0, l1, l2);                 /* plain fallback page */
        text(0u, l0); text(1u, l1); text(2u, l2);
        keys();
    }

    void key(int k) { if (!visible_ || pause_.covering()) return; ha_key(&app_, k, now()); work(); render(); }
    void zone(int z) { if (!visible_ || !picture_ || pause_.covering()) return; ha_zone(&app_, z, now()); work(); render(); }      /* touch areas belong to the drawn picture */
    template<int K> bool onKey(const bmw::Parcel &) { key(K); return true; }
    template<int K> bool onFocus(const bmw::Parcel &) { ha_focus(&app_, K); return true; }
    template<int Z> bool onZone(const bmw::Parcel &) { zone(Z); return true; }
    template<int Z, int D> struct Zones { static void add(HealthOwlFS *t) {
        Action a; a.m_obj = t; a.m_exec = &Action::execImpl<HealthOwlFS, &HealthOwlFS::template onZone<Z> >;
        t->addHandler(200u + Z, a); Zones<Z - 1, D>::add(t); } };
    template<int D> struct Zones<-1, D> { static void add(HealthOwlFS *) {} };
    template<int K, int D> struct Keys { static void add(HealthOwlFS *t) {
        Action a; a.m_obj = t;
        a.m_exec = &Action::execImpl<HealthOwlFS, &HealthOwlFS::template onKey<K> >;   t->addHandler(31u + K, a);
        a.m_exec = &Action::execImpl<HealthOwlFS, &HealthOwlFS::template onFocus<K> >; t->addHandler(6031u + K, a); Keys<K - 1, D>::add(t); } };
    template<int D> struct Keys<-1, D> { static void add(HealthOwlFS *) {} };

    bool onVis(const bmw::Parcel &e) {
        bool vis; if (!e.readBool(vis)) return true;
        return showVis(vis, true);
    }
    bool showVis(bool vis, bool entered) {
        if (pause_.hold(vis, entered)) return true;
        if (vis == visible_) return true;
        visible_ = vis; ++generation_;
        if (vis) { ha_enter(&app_, now()); work(); render(); postPoll(); }
        else { ha_leave(&app_); work(); picture_ = false; session_.hide(); }     /* a scan finishes in the background; a clear run stops after the unit in work and scans again */
        return true;
    }

public:
    HealthOwlFS(bmw::IDispatcher &d, bmw::BasicString<char> name, unsigned maj, unsigned min,
                 bmw::RHMIInterfaceVersion vv, const bmw::Bundle &cfg, const bmw::Bundle &res)
        : PluginApp(d, name, maj, min, vv, cfg, res),
          tid_(0), stid_(0), active_(false), sactive_(false), visible_(false), picture_(false), cancel_(1), full_(0), generation_(0), seq_(0), keyset_(-1), keymask_(-1), keyswait_(false) {
        memset(present_, -1, sizeof present_); memset(txt_, 0, sizeof txt_);
        memset(&res_, 0, sizeof res_); memset(&ses_, 0, sizeof ses_);
        ha_init(&app_, &res_, &ses_, present_);
    }
    virtual ~HealthOwlFS() { pause_.destroy(); stopScan(); closeSession(); session_.hide(); }
    virtual bool onFinalize() { pause_.finalize(); stopScan(); closeSession(); session_.hide(); return true; }
    virtual bool onInit() {
        pause_.init(this, OWP_PAGE, true);
        health_dtc_dir(kRoot);
        health_units_load(present_); for (int i = 0; i < HS_ECUS; ++i) if (!app_.started) res_.count[i] = present_[i] == 0 ? -3 : -2;
        Keys<4, 0>::add(this); Zones<HZ_N - 1, 0>::add(this);
        Action a; a.m_obj = this;
        a.m_exec = &Action::execImpl<HealthOwlFS, &HealthOwlFS::onVis>; addHandler(100u, 1u, a);   /* event 1 = page really entered (focus); event 11 is only the menu preview (car 2026-12-04) */
        memset(txt_, 0, sizeof txt_); visible_ = false;
        text(0u, "Health Owl FS: open, then press Scan.");
        if (!pause_.off()) pauseStart();
        return true;
    }
    virtual bool invokeDataUpdate(unsigned key, const bmw::Parcel &data) {
        if (pause_.message(key, data)) return true;
        unsigned v;
        if (key == kKeys) {
            if (data.readUInt32(v) && (int)v == keyset_) { keyswait_ = false; if (visible_) selectable(ha_keymask(&app_)); }
            return true;
        }
        if (key != kPoll) return PluginApp::invokeDataUpdate(key, data);
        if (!data.readUInt32(v)) return false;
        if (v != generation_) return true;
        session_.tick();
        work();
        render();
        if (visible_) postPoll();
        return true;
    }
};

extern "C" {
__attribute__((visibility("default")))
PluginAppInfo pluginAppInfo = {1, "HealthOwlFS", "OwlDrive", 1, create_app<HealthOwlFS>, destroy_app};
}
