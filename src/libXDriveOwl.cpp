/* XDriveOwl (FINAL) — NBT Evo HMI plugin (bmw::PluginApp). The non-experimental xDrive for the G30.
 * Supersedes inotbarnacle's experimental XDriveOwl: capability-based (no DSC-index whitelist), G30-correct
 * control+readback (DSC 0x29 DBE1 + routine A155), honest "RWD until next ignition cycle" UX, Park/stationary gated.
 * Diagnostic logic folded IN-PROCESS on a worker thread (xdrive_g30_run) — no separate QNX exe (SDP 6.5 is off-limits).
 * Coexists with the other ID6 apps via the shared 127.0.0.1:42861 gateway lease (gw_lease.h).
 *
 * RHMI (XDriveOwl.xml): raAction 21=Read transfer-case mode · 22=Confirm RWD · 23=Confirm AWD.
 * Model 50 = status/result (Richtext). WRITE app (DSC) — at-car execution is user-gated.
 */
#include "plugin_factory.h"
#define OWP_APP_XDRIVEOWL
#include "owl_pause_ui.h"     /* pause after repeated quick iDrive restarts (package 34) */
#include "diagnostic_gateway.h"   /* DiagnosticGateway */
#include "hsfz_core.h"            /* hsfz_set_cancel */
#include "xdrive_g30.h"          /* xdrive_g30_run, XDRIVE_ACTION_* */
#include "xdrive_live.h"         /* xdrive_live_run — read-only live telemetry poller (blueprint screen) */
#include "gw_lease.h"            /* gw_reserve / gw_release */
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include "owl_lang.h"   /* counts and special signs in texts; last */

namespace {
const unsigned kPoll = 0x58445256u;         /* "XDRV" private poll key */
const unsigned kDataUpdateMessage = 0x40000003u;
const unsigned kGatewayPort = 6801u;
const char kGatewayFile[] = "/var/opt/hmi/data/ID5/Plugins/XDriveOwl/gateway-ip.txt";

struct WorkerCtx {
    char host[16];
    unsigned port;
    int action;                 /* XDRIVE_ACTION_STATUS | XDRIVE_ACTION_SET */
    unsigned value;             /* SET: 0 = RWD, 1 = AWD */
    int writefd;
    volatile sig_atomic_t* cancel;
};

extern "C" void* xdrive_thread(void* arg) {
    WorkerCtx* c = static_cast<WorkerCtx*>(arg);
    char buf[256]; buf[0] = 0;
    int lock = gw_reserve();                 /* coexist with the other diagnostic apps */
    if (lock < 0) {
        strncpy(buf, "Diagnostics busy. Try again.", sizeof buf - 1);
    } else {
        hsfz_set_cancel(c->cancel);          /* abort the HSFZ I/O if the plugin stops us */
        xdrive_g30_run(c->host, c->port, c->action, c->value, buf, sizeof buf);
        close(lock);                         /* release the gateway lease */
    }
    unsigned n = 0; while (n < sizeof buf && buf[n]) ++n;
    if (n) { ssize_t w = write(c->writefd, buf, n); (void)w; }
    close(c->writefd);
    delete c;
    return 0;
}

/* ---- live telemetry monitor (read-only; separate thread from the control worker) ---- */
const unsigned kLivePoll  = 0x584C5649u;    /* "XLVI" live-poll key (distinct from kPoll "XDRV") */
const unsigned kLiveUiMs  = 250u;
/* live view = driveline view (the project notes 4): text on a driveline drawing; the front prop shaft image
 * shows whether the front axle is driven. Front/rear share stays "--" until a real LMV2 source is found. */
const unsigned kShaftOff = 57200u, kShaftOn = 57201u, kRearOn = 57202u;   /* 57200 = nothing drawn */

struct LiveCtx { char host[16]; unsigned port; xdrive_frame *frame; volatile sig_atomic_t *cancel; };
extern "C" void *xdrive_live_thread(void *arg) {
    LiveCtx *c = static_cast<LiveCtx *>(arg);
    xdrive_live_run(c->host, c->port, c->frame, c->cancel);
    delete c;
    return 0;
}
}  // namespace

class XDriveOwlApp : public bmw::PluginApp {
    friend class OwlPauseUi<XDriveOwlApp>;
    OwlPauseUi<XDriveOwlApp> pause_;
    void pauseStart() { hsfz_bridge_prewarm(); }      /* what runs in the background from iDrive start; not during a pause */
    void pauseEnter() {  }
    void pauseRestored() {  }
    pthread_t tid_;
    bool active_;
    int pipe_;
    unsigned generation_;
    volatile sig_atomic_t cancel_;
    char result_[128];
    size_t used_;
    /* --- live monitor (read-only; independent of the control worker) --- */
    pthread_t live_tid_;
    bool live_on_;
    volatile sig_atomic_t live_cancel_;
    unsigned live_gen_;
    xdrive_frame lframe_;
    char lmode_[8], lrpm_[16], lfront_[24], lpct_[40], lrear_[8], lrearnm_[16], lgear_[8], lspeed_[16];
    unsigned lshaft_, lrearimg_;

    void status(const char* v) { updateModel(50u, bmw::BasicString<char>(OWL_MENU(v))); }
    void joinWorker() { if (active_) { pthread_join(tid_, 0); active_ = false; } }
    void stopWorker() {
        ++generation_;
        cancel_ = 0;
        joinWorker();
        if (pipe_ >= 0) { close(pipe_); pipe_ = -1; }
    }
    void postPoll() {
        bmw::Parcel data;
        data.writeUInt32(kPoll);
        data.writeUInt32(generation_);
        post(bmw::Message(kDataUpdateMessage, data), 150u);
    }

    bool runWorker(int action, unsigned value) {
        if (pause_.off()) return true;
        if (active_ || pipe_ >= 0) return true;          /* one request at a time */
        ++generation_;
        int channel[2];
        if (pipe(channel) < 0) { status("Could not start request."); return true; }
        if (fcntl(channel[0], F_SETFL, O_NONBLOCK) < 0) {
            close(channel[0]); close(channel[1]); status("Could not start request."); return true;
        }
        const DiagnosticGateway gateway(kGatewayFile);
        WorkerCtx* c = new WorkerCtx;
        memset(c, 0, sizeof *c);
        strncpy(c->host, gateway.host(), sizeof c->host - 1);
        c->port = kGatewayPort;
        c->action = action;
        c->value = value;
        c->writefd = channel[1];
        cancel_ = 1;
        c->cancel = &cancel_;
        if (pthread_create(&tid_, 0, xdrive_thread, c) != 0) {
            delete c; close(channel[0]); close(channel[1]);
            status("Could not start worker."); return true;
        }
        active_ = true;
        pipe_ = channel[0];
        used_ = 0;
        status(action == XDRIVE_ACTION_STATUS ? "Reading transfer-case mode..."
               : value ? "Restoring all-wheel drive..." : "Switching to rear-wheel drive...");
        postPoll();
        return true;
    }

    bool doRead(const bmw::Parcel&) { return runWorker(XDRIVE_ACTION_STATUS, 0u); }
    bool doRwd(const bmw::Parcel&)  { return runWorker(XDRIVE_ACTION_SET, 0u); }
    bool doAwd(const bmw::Parcel&)  { return runWorker(XDRIVE_ACTION_SET, 1u); }

    /* ---- live monitor: continuous READ-ONLY poll feeding the blueprint screen (hmiState 103) ---- */
    xdrive_frame lsnap() {
        xdrive_frame f; unsigned s0, s1; int t = 0;
        do { s0 = lframe_.seq; f = lframe_; s1 = lframe_.seq; ++t; } while ((s0 & 1u || s0 != s1) && t < 6);
        return f;
    }
    void postLive() {
        bmw::Parcel d; d.writeUInt32(kLivePoll); d.writeUInt32(live_gen_);
        post(bmw::Message(kDataUpdateMessage, d), kLiveUiMs);
    }
    bool startLive() {
        if (pause_.off()) return false;
        if (live_on_) return true;
        const DiagnosticGateway gw(kGatewayFile);
        LiveCtx* c = new LiveCtx; memset(c, 0, sizeof *c);
        strncpy(c->host, gw.host(), sizeof c->host - 1);
        c->port = kGatewayPort; c->frame = &lframe_; c->cancel = &live_cancel_;
        live_cancel_ = 1;
        if (pthread_create(&live_tid_, 0, xdrive_live_thread, c) != 0) { delete c; return false; }
        live_on_ = true;
        return true;
    }
    void stopLive() {
        ++live_gen_;
        live_cancel_ = 0;
        if (live_on_) { pthread_join(live_tid_, 0); live_on_ = false; }
    }
    void pushText(unsigned model, const char* v, char* cache, unsigned cap) {
        if (strncmp(v, cache, cap) != 0) { updateModel(model, bmw::BasicString<char>(OWL_MENU(v))); strncpy(cache, v, cap - 1); cache[cap - 1] = 0; }
    }
    void renderLive() {
        xdrive_frame f = lsnap();
        char b[24];
        int awd = f.connected && (f.valid & 1u) && f.mode;
        const char* m = !f.connected ? "--" : ((f.valid & 1u) ? (f.mode ? "AWD" : "RWD") : "--");
        pushText(86u, m, lmode_, sizeof lmode_);
        /* user 2026-12-03: a power path is yellow ONLY while torque flows through it (not by AWD state) */
        { unsigned image = ((f.valid & 2u) && f.front_show > 0) ? kShaftOn : kShaftOff;
          if (image != lshaft_) { updateModel(81u, bmw::ImageID(image)); lshaft_ = image; }
          image = f.rear_nm > 0 ? kRearOn : kShaftOff;
          if (image != lrearimg_) { updateModel(90u, bmw::ImageID(image)); lrearimg_ = image; } }
        if (f.valid & 4u) snprintf(b, sizeof b, "%u rpm", f.rpm); else strcpy(b, "-- rpm");
        pushText(82u, b, lrpm_, sizeof lrpm_);
        /* front / rear axle torque + share. Front = transfer-case clutch torque; rear and the shares are CALCULATED
         * (xdrive_split: engine torque x gear ratio; user request 2026-11-30). "--" when not computable. */
        if ((f.valid & 2u) && f.front_show >= 0) snprintf(b, sizeof b, "%d Nm", f.front_show); else strcpy(b, "-- Nm");
        pushText(83u, b, lfront_, sizeof lfront_);
        if (f.rear_nm >= 0) snprintf(b, sizeof b, "%d Nm", f.rear_nm); else strcpy(b, "-- Nm");
        pushText(89u, b, lrearnm_, sizeof lrearnm_);
        if (f.front_pct >= 0) snprintf(b, sizeof b, "%d %%", f.front_pct); else strcpy(b, "-- %");
        pushText(87u, b, lpct_, sizeof lpct_);
        if (f.front_pct >= 0) snprintf(b, sizeof b, "%d %%", 100 - f.front_pct); else strcpy(b, "-- %");
        pushText(88u, b, lrear_, sizeof lrear_);
        if (f.valid & 16u) { if (f.gear == 0) strcpy(b, "N"); else snprintf(b, sizeof b, "%d", f.gear); } else strcpy(b, "--");
        pushText(84u, b, lgear_, sizeof lgear_);
        if ((f.valid & 8u) && f.speed_kph >= 0) snprintf(b, sizeof b, "%d km/h", f.speed_kph); else strcpy(b, "-- km/h");
        pushText(85u, b, lspeed_, sizeof lspeed_);
    }
    bool onLiveVis(const bmw::Parcel& e) {
        bool vis; if (!e.readBool(vis)) return true;
        if (vis) {
            if (!live_on_) {
                lmode_[0] = lrpm_[0] = lfront_[0] = lpct_[0] = lrear_[0] = lrearnm_[0] = lgear_[0] = lspeed_[0] = 0; lshaft_ = 0u; lrearimg_ = 0u;
                memset(&lframe_, 0, sizeof lframe_);
                startLive(); renderLive(); postLive();
            }
        } else stopLive();
        return true;
    }

    bool onPage1(const bmw::Parcel& e)  { bool v; if (e.readBool(v)) pause_.hold(v, true);  return true; }
    bool onPage11(const bmw::Parcel& e) { bool v; if (e.readBool(v)) pause_.hold(v, false); return true; }

public:
    XDriveOwlApp(bmw::IDispatcher& d, bmw::BasicString<char> name, unsigned maj, unsigned min,
                     bmw::RHMIInterfaceVersion v, const bmw::Bundle& cfg, const bmw::Bundle& res)
        : PluginApp(d, name, maj, min, v, cfg, res),
          tid_(0), active_(false), pipe_(-1), generation_(0), cancel_(1), used_(0),
          live_tid_(0), live_on_(false), live_cancel_(0), live_gen_(0) {
        memset(&lframe_, 0, sizeof lframe_);
        lmode_[0] = lrpm_[0] = lfront_[0] = lpct_[0] = lrear_[0] = lrearnm_[0] = lgear_[0] = lspeed_[0] = 0; lshaft_ = 0u; lrearimg_ = 0u;
    }
    virtual ~XDriveOwlApp() { pause_.destroy(); stopWorker(); stopLive(); }
    virtual bool onFinalize() { pause_.finalize(); stopWorker(); stopLive(); return true; }

    virtual bool onInit() {
        pause_.init(this, OWP_PAGE, false);
        stopWorker(); stopLive();
        typedef bmw::Delegate<bool, const bmw::Parcel&> Action;
        Action a; a.m_obj = this;
        a.m_exec = &Action::execImpl<XDriveOwlApp, &XDriveOwlApp::onPage1>;  addHandler(100u, 1u, a);
        a.m_exec = &Action::execImpl<XDriveOwlApp, &XDriveOwlApp::onPage11>; addHandler(100u, 11u, a);
        a.m_exec = &Action::execImpl<XDriveOwlApp, &XDriveOwlApp::doRead>; addHandler(21u, a);
        a.m_exec = &Action::execImpl<XDriveOwlApp, &XDriveOwlApp::doRwd>;  addHandler(22u, a);
        a.m_exec = &Action::execImpl<XDriveOwlApp, &XDriveOwlApp::doAwd>;  addHandler(23u, a);
        a.m_exec = &Action::execImpl<XDriveOwlApp, &XDriveOwlApp::onLiveVis>; addHandler(103u, 11u, a);  /* live screen visibility */
        status("");
        if (!pause_.off()) pauseStart();
        return true;
    }

    virtual bool invokeDataUpdate(unsigned key, const bmw::Parcel& data) {
        if (pause_.message(key, data)) return true;
        if (key == kLivePoll) {                       /* live monitor tick */
            unsigned lg;
            if (!data.readUInt32(lg)) return false;
            if (lg != live_gen_) return true;
            renderLive();
            if (live_on_) postLive();
            return true;
        }
        if (key != kPoll) return PluginApp::invokeDataUpdate(key, data);
        unsigned gen;
        if (!data.readUInt32(gen)) return false;
        if (gen != generation_) return true;
        if (pipe_ >= 0) {
            ssize_t n = read(pipe_, result_ + used_, sizeof result_ - 1 - used_);
            if (n > 0) used_ += static_cast<size_t>(n);
            else if (n == 0 || (errno != EINTR && errno != EAGAIN && errno != EWOULDBLOCK)) {
                while (used_ && (result_[used_ - 1] == '\n' || result_[used_ - 1] == '\r')) --used_;
                result_[used_] = 0;
                status(used_ ? result_ : "No result from the diagnostic worker.");
                close(pipe_); pipe_ = -1;
                joinWorker();
                return true;
            }
        }
        if (pipe_ >= 0 || active_) postPoll();
        return true;
    }
};

extern "C" {
__attribute__((visibility("default")))
PluginAppInfo pluginAppInfo = {1, "XDriveOwl", "final", 1,
                              create_app<XDriveOwlApp>, destroy_app};
}
