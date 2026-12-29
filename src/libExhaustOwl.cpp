/* ExhaustOwl — NBT Evo HMI plugin (bmw::PluginApp). A card-style Open/Auto/Closed switch for the OEM
 * exhaust flap. Issues the ungated factory UDS 2F 60 FD IOControl @ DME via exhaust_flap_run on a worker
 * thread (folded in-process; no separate QNX exe). Coexists with the other ID6 apps via the 42861 lease.
 *
 * RHMI (ExhaustOwl.xml): raAction 21=Open · 22=Auto · 23=Closed. Model 50 = status (Richtext). Tile image
 * models 81/82/83 swap idle<->active PNGs (set to active only on a CONFIRMED ack). WRITE app (OEM/low-risk).
 */
#include "plugin_factory.h"
#define OWP_APP_EXHAUSTOWL
#include "owl_pause_ui.h"     /* pause after repeated quick iDrive restarts (package 34) */
#include "diagnostic_gateway.h"
#include "hsfz_core.h"
#include "exhaust_flap.h"
#include "gw_lease.h"
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

namespace {
const unsigned kPoll = 0x45584842u;          /* "EXHB" */
const unsigned kDataUpdateMessage = 0x40000003u;
const unsigned kGatewayPort = 6801u;
const char kGatewayFile[] = "/var/opt/hmi/data/ID5/Plugins/ExhaustOwl/gateway-ip.txt";

const unsigned IMG_OPEN_I = 58100u, IMG_OPEN_A = 58101u;
const unsigned IMG_AUTO_I = 58110u, IMG_AUTO_A = 58111u;
const unsigned IMG_CLOSED_I = 58120u, IMG_CLOSED_A = 58121u;

struct WorkerCtx {
    char host[16];
    unsigned port;
    int mode;
    int writefd;
    volatile sig_atomic_t* cancel;
    volatile sig_atomic_t* confirmed;        /* set to 1 when the engine unit has confirmed the request */
};

extern "C" void* exhaust_thread(void* arg) {
    WorkerCtx* c = static_cast<WorkerCtx*>(arg);
    char buf[256]; buf[0] = 0;
    int lock = gw_reserve();                 /* coexist with the other diagnostic apps */
    if (lock < 0) {
        strncpy(buf, "Diagnostics busy. Try again.", sizeof buf - 1);
    } else {
        hsfz_set_cancel(c->cancel);
        if (exhaust_flap_run(c->host, c->port, c->mode, buf, sizeof buf) == 0) *c->confirmed = 1;
        close(lock);
    }
    unsigned n = 0; while (n < sizeof buf && buf[n]) ++n;
    if (n) { ssize_t w = write(c->writefd, buf, n); (void)w; }
    close(c->writefd);
    delete c;
    return 0;
}
}  // namespace

class ExhaustOwlApp : public bmw::PluginApp {
    friend class OwlPauseUi<ExhaustOwlApp>;
    OwlPauseUi<ExhaustOwlApp> pause_;
    void pauseStart() { hsfz_bridge_prewarm(); }      /* what runs in the background from iDrive start; not during a pause */
    void pauseEnter() {  }
    void pauseRestored() {  }
    pthread_t tid_;
    bool active_;
    int pipe_;
    unsigned generation_;
    volatile sig_atomic_t cancel_, confirmed_;
    char result_[160];
    size_t used_;
    int pendingMode_;      /* mode of the in-flight request (tiles go active on its confirmed ack) */

    void status(const char* v) { updateModel(50u, bmw::BasicString<char>(v)); }
    void setTiles(int mode) {
        updateModel(81u, bmw::ImageID(mode == EXHAUST_OPEN   ? IMG_OPEN_A   : IMG_OPEN_I));
        updateModel(82u, bmw::ImageID(mode == EXHAUST_AUTO   ? IMG_AUTO_A   : IMG_AUTO_I));
        updateModel(83u, bmw::ImageID(mode == EXHAUST_CLOSED ? IMG_CLOSED_A : IMG_CLOSED_I));
    }
    void joinWorker() { if (active_) { pthread_join(tid_, 0); active_ = false; } }
    void stopWorker() {
        ++generation_; cancel_ = 0; joinWorker();
        if (pipe_ >= 0) { close(pipe_); pipe_ = -1; }
    }
    void postPoll() {
        bmw::Parcel data; data.writeUInt32(kPoll); data.writeUInt32(generation_);
        post(bmw::Message(kDataUpdateMessage, data), 150u);
    }

    bool runWorker(int mode) {
        if (pause_.off()) return true;
        if (active_ || pipe_ >= 0) return true;      /* one request at a time */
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
        c->mode = mode;
        c->writefd = channel[1];
        cancel_ = 1;
        c->cancel = &cancel_;
        confirmed_ = 0; c->confirmed = &confirmed_;       /* the previous worker has been joined: nobody else writes it */
        if (pthread_create(&tid_, 0, exhaust_thread, c) != 0) {
            delete c; close(channel[0]); close(channel[1]);
            status("Could not start worker."); return true;
        }
        pendingMode_ = mode;
        active_ = true; pipe_ = channel[0]; used_ = 0;
        status(mode == EXHAUST_OPEN ? "Opening exhaust flap..."
               : mode == EXHAUST_CLOSED ? "Closing exhaust flap..." : "Returning flap to auto...");
        postPoll();
        return true;
    }

    bool doOpen(const bmw::Parcel&)   { return runWorker(EXHAUST_OPEN); }
    bool doAuto(const bmw::Parcel&)   { return runWorker(EXHAUST_AUTO); }
    bool doClosed(const bmw::Parcel&) { return runWorker(EXHAUST_CLOSED); }

    bool onPage1(const bmw::Parcel& e)  { bool v; if (e.readBool(v)) pause_.hold(v, true);  return true; }
    bool onPage11(const bmw::Parcel& e) { bool v; if (e.readBool(v)) pause_.hold(v, false); return true; }

public:
    ExhaustOwlApp(bmw::IDispatcher& d, bmw::BasicString<char> name, unsigned maj, unsigned min,
                   bmw::RHMIInterfaceVersion v, const bmw::Bundle& cfg, const bmw::Bundle& res)
        : PluginApp(d, name, maj, min, v, cfg, res),
          tid_(0), active_(false), pipe_(-1), generation_(0), cancel_(1), confirmed_(0), used_(0), pendingMode_(EXHAUST_AUTO) {}
    virtual ~ExhaustOwlApp() { pause_.destroy(); stopWorker(); }
    virtual bool onFinalize() { pause_.finalize(); stopWorker(); return true; }

    virtual bool onInit() {
        pause_.init(this, OWP_PAGE, false);
        stopWorker();
        typedef bmw::Delegate<bool, const bmw::Parcel&> Action;
        Action a; a.m_obj = this;
        a.m_exec = &Action::execImpl<ExhaustOwlApp, &ExhaustOwlApp::onPage1>;  addHandler(100u, 1u, a);
        a.m_exec = &Action::execImpl<ExhaustOwlApp, &ExhaustOwlApp::onPage11>; addHandler(100u, 11u, a);
        a.m_exec = &Action::execImpl<ExhaustOwlApp, &ExhaustOwlApp::doOpen>;   addHandler(21u, a);
        a.m_exec = &Action::execImpl<ExhaustOwlApp, &ExhaustOwlApp::doAuto>;   addHandler(22u, a);
        a.m_exec = &Action::execImpl<ExhaustOwlApp, &ExhaustOwlApp::doClosed>; addHandler(23u, a);
        setTiles(EXHAUST_AUTO);     /* flap defaults to ECU/auto control */
        status("Exhaust flap: auto (ECU control).");
        if (!pause_.off()) pauseStart();
        return true;
    }

    virtual bool invokeDataUpdate(unsigned key, const bmw::Parcel& data) {
        if (pause_.message(key, data)) return true;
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
                if (confirmed_) setTiles(pendingMode_);   /* reflect only a confirmed ack */
                return true;
            }
        }
        if (pipe_ >= 0 || active_) postPoll();
        return true;
    }
};

extern "C" {
__attribute__((visibility("default")))
PluginAppInfo pluginAppInfo = {1, "ExhaustOwl", "OwlDrive", 1,
                              create_app<ExhaustOwlApp>, destroy_app};
}
