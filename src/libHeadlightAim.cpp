/* HeadlightAim — NBT Evo HMI plugin (bmw::PluginApp). FUN TEST / proof-of-concept.
 * Runs FLM2 LWR control IN-PROCESS over HSFZ on a worker thread (headlight_hsfz_run) — no separate
 * QNX executable (that could not be linked offline without the QNX crt). The thread writes its result
 * text into a pipe; the HMI thread drains the pipe through the existing poll loop and shows it.
 * Models the repo's control-app plugin (mhd_maps.cpp) against the ABI-verified K17052I framework.
 *
 * RHMI (HeadlightAim.xml) action ids:
 *   21 read · 22 raise(up) · 23 lower(down) · 25 side Left · 26 side Right · 27 side Both
 * Models: 50 = status/result (Richtext), 51 = selected side (Richtext).
 *
 * NOTE: the LWR move is transient (the FLM auto-re-levels); this is a test tool, not an aim fix.
 */
#include "plugin_factory.h"
#include "diagnostic_gateway.h"    /* DiagnosticGateway */
#include "headlight_hsfz.h"        /* headlight_hsfz_run */
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

namespace {
const unsigned kPoll = 0x484C4149u;         /* "HLAI", private poll key */
const unsigned kDataUpdateMessage = 0x40000003u;
const unsigned kNudgeTenths = 5u;           /* 0.5 deg per up/down press */
const unsigned kGatewayPort = 6801u;        /* HSFZ/TCP diagnostic port */
const char kGatewayFile[] = "/var/opt/hmi/data/ID5/Plugins/HeadlightAim/gateway-ip.txt";

/* Heap context handed to the worker thread; the thread frees it. `cancel` points at the plugin's
 * own member (stable: the plugin joins the thread before it dies), set 0 to abort the HSFZ I/O. */
struct WorkerCtx {
    char host[16];
    unsigned port;
    char ecu[8];
    char cmd[12];
    int value;
    int writefd;
    volatile sig_atomic_t* cancel;
};

extern "C" void* headlight_thread(void* arg) {
    WorkerCtx* c = static_cast<WorkerCtx*>(arg);
    char buf[256];
    headlight_hsfz_run(c->host, c->port, c->ecu, c->cmd, c->value, buf, sizeof buf, c->cancel);
    unsigned n = 0;
    while (n < sizeof buf && buf[n]) ++n;
    if (n) { ssize_t w = write(c->writefd, buf, n); (void)w; }
    close(c->writefd);          /* read end stays open until the HMI joins us -> no EPIPE */
    delete c;
    return 0;
}
}  // namespace

class HeadlightAim : public bmw::PluginApp {
    pthread_t tid_;
    bool active_;
    int pipe_;
    unsigned generation_;
    volatile sig_atomic_t cancel_;
    char result_[128];
    size_t used_;
    char side_[8];                           /* "43" | "44" | "both" */

    void status(const char* v) { updateModel(50u, bmw::BasicString<char>(v)); }
    void sideLabel() {
        char b[32];
        const char* s = !strcmp(side_, "43") ? "Left" : !strcmp(side_, "44") ? "Right" : "Both";
        snprintf(b, sizeof b, "Side: %s", s);
        updateModel(51u, bmw::BasicString<char>(b));
    }
    void joinWorker() { if (active_) { pthread_join(tid_, 0); active_ = false; } }
    void stopWorker() {
        ++generation_;
        cancel_ = 0;                          /* tell the thread's HSFZ loops to abort (<=100 ms) */
        joinWorker();                         /* wait for it to finish + close its write end */
        if (pipe_ >= 0) { close(pipe_); pipe_ = -1; }
    }
    void postPoll() {
        bmw::Parcel data;
        data.writeUInt32(kPoll);
        data.writeUInt32(generation_);
        post(bmw::Message(kDataUpdateMessage, data), 100u);
    }

    bool runWorker(const char* cmd, unsigned value, bool hasValue) {
        if (active_ || pipe_ >= 0) return true;        /* one request at a time */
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
        strncpy(c->ecu, side_, sizeof c->ecu - 1);
        strncpy(c->cmd, cmd, sizeof c->cmd - 1);
        c->value = hasValue ? (int)value : 0;
        c->writefd = channel[1];
        cancel_ = 1;
        c->cancel = &cancel_;
        if (pthread_create(&tid_, 0, headlight_thread, c) != 0) {
            delete c; close(channel[0]); close(channel[1]);
            status("Could not start worker."); return true;
        }
        active_ = true;
        pipe_ = channel[0];                            /* thread owns + closes channel[1] */
        used_ = 0;
        status(!strcmp(cmd, "read") ? "Reading..." : "Sending...");
        postPoll();
        return true;
    }

    bool doRead(const bmw::Parcel&)  { return runWorker("read", 0, false); }
    bool doUp(const bmw::Parcel&)    { return runWorker("up",   kNudgeTenths, true); }
    bool doDown(const bmw::Parcel&)  { return runWorker("down", kNudgeTenths, true); }
    bool setLeft(const bmw::Parcel&) { strcpy(side_, "43");   sideLabel(); return true; }
    bool setRight(const bmw::Parcel&){ strcpy(side_, "44");   sideLabel(); return true; }
    bool setBoth(const bmw::Parcel&) { strcpy(side_, "both"); sideLabel(); return true; }

public:
    HeadlightAim(bmw::IDispatcher& d, bmw::BasicString<char> name, unsigned maj, unsigned min,
                 bmw::RHMIInterfaceVersion v, const bmw::Bundle& cfg, const bmw::Bundle& res)
        : PluginApp(d, name, maj, min, v, cfg, res),
          tid_(0), active_(false), pipe_(-1), generation_(0), cancel_(1), used_(0) { strcpy(side_, "both"); }
    virtual ~HeadlightAim() { stopWorker(); }
    virtual bool onFinalize() { stopWorker(); return true; }

    virtual bool onInit() {
        stopWorker();
        typedef bmw::Delegate<bool, const bmw::Parcel&> Action;
        Action a; a.m_obj = this;
        a.m_exec = &Action::execImpl<HeadlightAim, &HeadlightAim::doRead>;   addHandler(21u, a);
        a.m_exec = &Action::execImpl<HeadlightAim, &HeadlightAim::doUp>;     addHandler(22u, a);
        a.m_exec = &Action::execImpl<HeadlightAim, &HeadlightAim::doDown>;   addHandler(23u, a);
        a.m_exec = &Action::execImpl<HeadlightAim, &HeadlightAim::setLeft>;  addHandler(25u, a);
        a.m_exec = &Action::execImpl<HeadlightAim, &HeadlightAim::setRight>; addHandler(26u, a);
        a.m_exec = &Action::execImpl<HeadlightAim, &HeadlightAim::setBoth>;  addHandler(27u, a);
        status("");
        sideLabel();
        return true;
    }

    virtual bool invokeDataUpdate(unsigned key, const bmw::Parcel& data) {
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
                status(used_ ? result_ : "No result from the worker.");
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
/* The sole exported symbol: the HMI dlsym()s "pluginAppInfo" and calls create/destroy through its
 * pointers. Default-visible so it survives -fvisibility=hidden (everything else stays hidden). */
__attribute__((visibility("default")))
PluginAppInfo pluginAppInfo = {1, "HeadlightAim", "OwlDrive", 1,
                              create_app<HeadlightAim>, destroy_app};
}
