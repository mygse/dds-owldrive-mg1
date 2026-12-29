/* LaunchOwl — NBT Evo HMI plugin (bmw::PluginApp). READ-ONLY Draggy-style acceleration timer for the
 * car's Bosch MG1 DME (B58, G30): 0-100 & 100-200 km/h plus 0-60 & 60-130 mph, with standing-start
 * refinement and rolling-start crossing interpolation. Speed runs IN-PROCESS on a poller thread
 * (launch_data.c over the shared hsfz_core, 42861 lease) reading OBD PID 0x0D — no separate QNX worker
 * exe, no UDP. Best/last/previous per mode persist to /var/opt/hmi/data/ID5/launchdeck.prefs (OUTSIDE
 * the Plugins folder, so a reinstall keeps records). OBD service 0x01 reads only — NO writes to any ECU.
 *
 * RHMI (LaunchOwl.xml): one screen (hmiState 100). Richtext models 50 status · 51 big time · 52 speed ·
 *   53 records · 54 split · 56 mode. Static baked art (set via XML, never swapped at runtime, so this .so
 *   imports no image symbols): model 60 header wordmark (60000) + model 61 progress frame (60001).
 *   Option bar (raActions): 41=0-100 · 42=100-200 · 43=0-60 · 44=60-130 · 45=clear records.
 *
 * HONEST CAVEAT: BMW OBD road speed (PID 0x0D) reads a few % optimistic vs GPS, so these times flatter a
 * GPS Draggy slightly — great for A/B consistency, not a GPS-exact figure. Precision is bounded by the
 * 1 km/h quantization, mitigated by the crossing interpolation. Integer-only; no __aeabi/soft-FP libcalls. */
#include "plugin_factory.h"
#define OWP_APP_LAUNCHOWL
#include "owl_pause_ui.h"     /* pause after repeated quick iDrive restarts (package 34) */
#include "hsfz_core.h"
#include "gw_resolve.h"
#include "launch_data.h"
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include "owl_lang.h"   /* counts and special signs in texts; last */

namespace {
const unsigned kPoll = 0x4C4E4348u;          /* "LNCH" */
const unsigned kDataUpdateMessage = 0x40000003u;
const unsigned kGatewayPort = 6801u;
const unsigned kUiPeriodMs = 120u;           /* live display refresh while visible (worker samples at 50 ms) */
const char kGatewayFile[] = "/var/opt/hmi/data/ID5/Plugins/LaunchOwl/gateway-ip.txt";
const char kPrefsFile[] = "/var/opt/hmi/data/ID5/launchdeck.prefs";   /* OUTSIDE Plugins: survives reinstall */

const char *modeName(int m) {
    switch (m) {
        case LT_0_100:   return "0 - 100 KM/H";
        case LT_100_200: return "100 - 200 KM/H";
        case LT_0_60:    return "0 - 60 MPH";
        case LT_60_130:  return "60 - 130 MPH";
        default:         return "";
    }
}
int isMetric(int m) { return m == LT_0_100 || m == LT_100_200; }
int isStanding(int m) { return m == LT_0_100 || m == LT_0_60; }

struct PollCtx {
    char host[16];
    unsigned port;
    const char *prefs;
    launch_frame *frame;
    volatile sig_atomic_t *cancel;
    volatile sig_atomic_t *mode;
    volatile sig_atomic_t *clear;
};

extern "C" void *launch_thread(void *arg) {
    PollCtx *c = static_cast<PollCtx *>(arg);
    launch_poll_run(c->host, c->port, c->prefs, c->frame, c->cancel, c->mode, c->clear);
    delete c;
    return 0;
}
}  // namespace

class LaunchOwl : public bmw::PluginApp {
    friend class OwlPauseUi<LaunchOwl>;
    OwlPauseUi<LaunchOwl> pause_;
    void pauseStart() { hsfz_bridge_prewarm(); postPoll(); }      /* what runs in the background from iDrive start; not during a pause */
    void pauseEnter() { showVis(true, false); }
    void pauseRestored() {  }
    pthread_t tid_;
    bool active_;
    volatile sig_atomic_t cancel_;
    volatile sig_atomic_t mode_;      /* desired lt_mode (worker reads each tick) */
    volatile sig_atomic_t clear_;     /* counter: bump to clear the current mode's records */
    launch_frame frame_;
    unsigned generation_;
    unsigned visMask_;                /* 1 = screen visible -> poll + refresh; 0 = hidden -> paused */

    void set(unsigned id, const char *v) { updateModel(id, bmw::BasicString<char>(v)); }

    void recfmt(char *out, unsigned ms) {
        if (ms) lt_format_seconds(ms, out, 12);
        else { out[0] = '-'; out[1] = '-'; out[2] = 0; }
    }

    launch_frame snapshot() {
        launch_frame f; unsigned s0, s1; int tries = 0;
        do { s0 = frame_.seq; f = frame_; s1 = frame_.seq; ++tries; }
        while ((s0 & 1u || s0 != s1) && tries < 6);
        return f;
    }

    void postPoll() {
        bmw::Parcel d; d.writeUInt32(kPoll); d.writeUInt32(generation_);
        post(bmw::Message(kDataUpdateMessage, d), kUiPeriodMs);
    }

    void render() {
        launch_frame f = snapshot();
        char b[160], big[16], spd[32], rec[128];
        int m = f.mode;

        set(56u, modeName(m));

        /* ---- status line ---- */
        if (!f.connected) {
            set(50u, "Gateway: connecting...");
        } else {
            switch (f.state) {
                case LT_ARMED:
                    if (isStanding(m)) snprintf(b, sizeof b, "READY  -  launch from a standstill");
                    else               snprintf(b, sizeof b, "READY  -  accelerate up through the start speed");
                    break;
                case LT_RUNNING:
                    snprintf(b, sizeof b, "RUNNING   %d%%", f.bar_permille / 10);
                    break;
                case LT_DONE: {
                    char tt[16]; lt_format_seconds(f.elapsed_ms, tt, sizeof tt);
                    snprintf(b, sizeof b, "%s   %s s", f.new_best ? "NEW BEST!" : "FINISHED", tt);
                    break;
                }
                case LT_ABORTED:
                    snprintf(b, sizeof b, "ABORTED  -  lift-off, stop, or 60 s timeout");
                    break;
                default: /* LT_IDLE */
                    if (isStanding(m)) snprintf(b, sizeof b, "Come to a standstill to arm");
                    else               snprintf(b, sizeof b, "Slow below the start speed to arm");
                    break;
            }
            set(50u, b);
        }

        /* ---- big hero time (live while running, result when done, else 0.00) ---- */
        lt_format_seconds(f.elapsed_ms, big, sizeof big);
        set(51u, big);

        /* ---- current speed ---- */
        if (f.current_speed < 0) strcpy(spd, "--");
        else snprintf(spd, sizeof spd, "%d %s", f.current_speed, isMetric(m) ? "km/h" : "mph");
        set(52u, spd);

        /* ---- records (this mode) ---- */
        { char bb[12], ll[12], pp[12];
          recfmt(bb, f.best_ms); recfmt(ll, f.last_ms); recfmt(pp, f.prev_ms);
          snprintf(rec, sizeof rec, "BEST  %s      LAST  %s      PREV  %s", bb, ll, pp);
          set(53u, rec); }

        /* ---- 30 mph / 48 km/h split (standing modes only) ---- */
        if (isStanding(m) && f.split_ms) {
            char ss[16]; lt_format_seconds(f.split_ms, ss, sizeof ss);
            snprintf(b, sizeof b, "%s split:  %s s", isMetric(m) ? "48 km/h" : "30 mph", ss);
            set(54u, b);
        } else {
            set(54u, isMetric(m) ? "48 km/h split:  --" : "30 mph split:  --");
        }
    }

    bool setMode(int m) {
        mode_ = m;
        set(56u, modeName(m));         /* instant label feedback; the frame catches up next tick */
        return true;
    }
    bool doMode0100(const bmw::Parcel &)   { return setMode(LT_0_100); }
    bool doMode100200(const bmw::Parcel &) { return setMode(LT_100_200); }
    bool doMode060(const bmw::Parcel &)    { return setMode(LT_0_60); }
    bool doMode60130(const bmw::Parcel &)  { return setMode(LT_60_130); }
    /* Clear the records of the selected mode. The reader handles the request while it runs. While it is stopped
     * (page not shown, e.g. behind the option menu) it would start with this request already counted as done
     * (launch_poll_run takes the counter's current value as its baseline), so the clear is done here. 2026-12-19. */
    bool doClear(const bmw::Parcel &) {
        ++clear_;
        if (!active_) {
            launch_records r[LT_MODE_COUNT];
            int m = (int)mode_;
            launch_prefs_load(kPrefsFile, 0, r);                 /* zeroes r first; a missing file leaves zeros */
            if (m >= 0 && m < LT_MODE_COUNT) {
                r[m].best_ms = r[m].last_ms = r[m].prev_ms = 0;
                launch_prefs_save(kPrefsFile, m, r);
            }
            frame_.best_ms = frame_.last_ms = frame_.prev_ms = 0; frame_.new_best = 0;
            render();
        }
        return true;
    }

    bool onEnter(const bmw::Parcel &e) { bool vis; if (!e.readBool(vis)) return true; return showVis(vis, true); }
    bool onVis(const bmw::Parcel &e) {
        bool vis; if (!e.readBool(vis)) return true;
        return showVis(vis, false);
    }
    bool showVis(bool vis, bool entered) {
        if (pause_.hold(vis, entered)) return true;
        unsigned nm = vis ? 1u : 0u;
        if (nm == visMask_) return true;
        visMask_ = nm;
        if (visMask_) { if (!active_) { startPoller(); render(); postPoll(); } }
        else stopPoller();
        return true;
    }

    bool startPoller() {
        if (pause_.off()) return false;
        if (active_) return true;
        PollCtx *c = new PollCtx;
        memset(c, 0, sizeof *c);
        gw_resolve(kGatewayFile, c->host);     /* file's pinned IP if valid, else "auto" -> HSFZ discovery */
        c->port = kGatewayPort; c->prefs = kPrefsFile; c->frame = &frame_;
        c->cancel = &cancel_; c->mode = &mode_; c->clear = &clear_;
        cancel_ = 1;
        if (pthread_create(&tid_, 0, launch_thread, c) != 0) { delete c; return false; }
        active_ = true;
        return true;
    }
    void stopPoller() {
        ++generation_;
        cancel_ = 0;
        if (active_) { pthread_join(tid_, 0); active_ = false; }
    }

public:
    LaunchOwl(bmw::IDispatcher &d, bmw::BasicString<char> name, unsigned maj, unsigned min,
               bmw::RHMIInterfaceVersion vv, const bmw::Bundle &cfg, const bmw::Bundle &res)
        : PluginApp(d, name, maj, min, vv, cfg, res),
          tid_(0), active_(false), cancel_(1), mode_(LT_0_100), clear_(0), generation_(0), visMask_(0u) {
        memset(&frame_, 0, sizeof frame_);
    }
    virtual ~LaunchOwl() { pause_.destroy(); stopPoller(); }
    virtual bool onFinalize() { pause_.finalize(); stopPoller(); return true; }

    virtual bool onInit() {
        pause_.init(this, OWP_PAGE, false);
        stopPoller();
        int sm = LT_0_100;
        launch_records tmp[LT_MODE_COUNT];
        if (launch_prefs_load(kPrefsFile, &sm, tmp) && sm >= 0 && sm < LT_MODE_COUNT) mode_ = sm;
        else mode_ = LT_0_100;
        clear_ = 0;
        memset(&frame_, 0, sizeof frame_);

        typedef bmw::Delegate<bool, const bmw::Parcel &> Action;
        Action a; a.m_obj = this;
        a.m_exec = &Action::execImpl<LaunchOwl, &LaunchOwl::doMode0100>;   addHandler(41u, a);
        a.m_exec = &Action::execImpl<LaunchOwl, &LaunchOwl::doMode100200>; addHandler(42u, a);
        a.m_exec = &Action::execImpl<LaunchOwl, &LaunchOwl::doMode060>;    addHandler(43u, a);
        a.m_exec = &Action::execImpl<LaunchOwl, &LaunchOwl::doMode60130>;  addHandler(44u, a);
        a.m_exec = &Action::execImpl<LaunchOwl, &LaunchOwl::doClear>;      addHandler(45u, a);
        a.m_exec = &Action::execImpl<LaunchOwl, &LaunchOwl::onVis>;        addHandler(100u, 11u, a);
        a.m_exec = &Action::execImpl<LaunchOwl, &LaunchOwl::onEnter>;      addHandler(100u, 1u, a);   /* 11 = shown, 1 = entered */

        visMask_ = 0u;          /* reading starts when the page is entered or shown */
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
PluginAppInfo pluginAppInfo = {1, "LaunchOwl", "OwlDrive", 1,
                              create_app<LaunchOwl>, destroy_app};
}
