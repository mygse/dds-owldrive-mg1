/* xDrive Owl FS - full-screen view of the driveline (the project notes) + the AWD / RWD request (added 2026-12-05 after
 * the car visit; hand-maintained from now on, build/fs/gen_xdrive_fs.py no longer produces this file).
 *
 * Live data: xdrive_live.c (READ-ONLY).  Request: the SAME worker as the pilot app, xdrive_g30_run(), which itself
 * refuses unless the car is stationary and in Park, writes DSC 2E DBE1 and reads the state back (host-tested,
 * the project notes). Two steps on screen: choose the mode, then CONFIRM (the knob focus lands on CANCEL for RWD).
 * Over the cable-free tunnel the bridge refuses writes to the DSC, so the request currently needs the ENET cable;
 * the worker's message says what happened.
 *
 * Keys: actions 31 / 32 (+ 6031 / 6032 = knob focus).  page 0: REAR-WHEEL DRIVE, ALL-WHEEL DRIVE.
 *       page 1 (confirm): CANCEL, CONFIRM. */
#include "plugin_factory.h"
#define OWP_APP_XDRIVEOWLFS
#include "owl_pause_ui.h"     /* pause after repeated quick iDrive restarts (package 34) */
#include "gw_resolve.h"
#include "gw_lease.h"
#include "xdrive_live.h"
#include "xdrive_g30.h"
#include "hsfz_core.h"
#include "fs_session.h"
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include "owl_lang.h"   /* counts and special signs in texts; last */

namespace {
const unsigned kPoll = 0x58444632u;          /* "XDF2" */
const unsigned kDataUpdateMessage = 0x40000003u;
const unsigned kGatewayPort = 6801u;
const unsigned kUiPeriodMs = 60u;
const int kMsgTicks = 130;                   /* result stays ~8 s */
const char kRoot[] = "/var/opt/hmi/data/ID5/Plugins/XDriveOwlFS";
const char kGatewayFile[] = "/var/opt/hmi/data/ID5/Plugins/XDriveOwlFS/gateway-ip.txt";

struct PollCtx { char host[16]; unsigned port; xdrive_frame *frame; volatile sig_atomic_t *cancel; };
extern "C" void *xdrivefs_thread(void *arg) {
    PollCtx *c = static_cast<PollCtx *>(arg);
    xdrive_live_run(c->host, c->port, c->frame, c->cancel);
    delete c;
    return 0;
}

/* the request worker; the context is a member of the plugin and outlives the thread (joined before reuse) */
struct ReqCtx { char host[16]; unsigned port; unsigned value; char out[200]; volatile sig_atomic_t done; volatile sig_atomic_t *cancel; };
extern "C" void *xdrivefs_request(void *arg) {
    ReqCtx *c = static_cast<ReqCtx *>(arg);
    int lock = gw_reserve();                 /* one diagnostic client at a time, as in the pilot app */
    if (lock < 0) { strncpy(c->out, "Diagnostics busy. Try again.", sizeof c->out - 1); }
    else {
        hsfz_set_cancel(c->cancel);
        xdrive_g30_run(c->host, c->port, XDRIVE_ACTION_SET, c->value, c->out, sizeof c->out);
        close(lock);
    }
    c->done = 1;
    return 0;
}
}  // namespace

class XDriveOwlFS : public bmw::PluginApp {
    friend class OwlPauseUi<XDriveOwlFS>;
    OwlPauseUi<XDriveOwlFS> pause_;
    void pauseStart() { hsfz_bridge_prewarm(); }      /* what runs in the background from iDrive start; not during a pause */
    void pauseEnter() { showVis(true, true); }
    void pauseRestored() {  }
    pthread_t tid_, rtid_;
    bool active_, visible_, ractive_;
    volatile sig_atomic_t cancel_, rcancel_;
    xdrive_frame frame_;
    ReqCtx req_;
    unsigned generation_, seq_;
    int page_, focus_, want_, msgTicks_, noCase_;   /* noCase_: UI frames with engine data but no transfer-case answer */     /* page 0 live, 1 confirm; want_ 0 RWD / 1 AWD */
    char msg_[200];
    FsSession session_;
    char txt_[3][96];

    void text(unsigned k, const char *v) {
        if (strncmp(v, txt_[k], sizeof txt_[k]) != 0) {
            updateModel(50u + k, bmw::BasicString<char>(OWL_MENU(v)));
            strncpy(txt_[k], v, sizeof txt_[k] - 1); txt_[k][sizeof txt_[k] - 1] = 0;
        }
    }
    xdrive_frame snapshot() {
        xdrive_frame f; unsigned s0, s1; int tries = 0;
        do { s0 = frame_.seq; f = frame_; s1 = frame_.seq; ++tries; } while ((s0 & 1u || s0 != s1) && tries < 6);
        return f;
    }
    void postPoll() {
        bmw::Parcel d; d.writeUInt32(kPoll); d.writeUInt32(generation_);
        post(bmw::Message(kDataUpdateMessage, d), kUiPeriodMs);
    }
    /* a message as two lines of at most FS_SLEN-1 characters, broken at a space */
    static void twoLines(const char *t, char *a, char *b) {
        unsigned len = (unsigned)strlen(t), cut = len;
        if (len > (unsigned)FS_SLEN - 1u) { cut = (unsigned)FS_SLEN - 1u; while (cut > 16u && t[cut] != ' ') --cut; }
        memcpy(a, t, cut); a[cut] = 0;
        while (t[cut] == ' ') ++cut;
        strncpy(b, t + cut, FS_SLEN - 1); b[FS_SLEN - 1] = 0;
    }

    void render() {
        xdrive_frame f = snapshot();
        fs_state st; memset(&st, 0, sizeof st);
        char b[96];
        st.magic = FS_MAGIC; st.app = FS_APP_XDRIVE; st.seq = ++seq_;
        st.page = (unsigned short)page_; st.focus = (short)focus_;
        st.flags = (f.connected || ractive_) ? FS_FLAG_LIVE : 0;
        st.n[0] = (f.valid & 8u) ? f.speed_kph : -1;
        st.n[1] = (f.valid & 16u) ? f.gear : -1;
        st.n[2] = (f.valid & 4u) ? (int)f.rpm : -1;
        st.n[3] = (f.connected && (f.valid & 1u)) ? f.mode : -1;
        st.n[4] = (f.valid & 2u) ? f.front_show : -1;
        st.n[5] = f.rear_nm; st.n[6] = f.front_pct; st.n[7] = f.ratio_x1000; st.n[8] = f.total_nm; st.n[9] = f.ratio_src;
        st.n[10] = want_; st.n[11] = ractive_ ? 1 : 0;
        if (f.connected && (f.valid & 4u) && !(f.valid & 3u)) { if (noCase_ < 1000) ++noCase_; } else noCase_ = 0;
        if (ractive_) twoLines(want_ ? "Restoring all-wheel drive..." : "Switching to rear-wheel drive...", st.s[0], st.s[1]);
        else if (msgTicks_ > 0) twoLines(msg_, st.s[0], st.s[1]);
        else if (noCase_ > 80) twoLines("No xDrive transfer case answers on this car.", st.s[0], st.s[1]);   /* ~5 s without an answer */
        session_.send(kRoot, st);

        /* plain fallback page */
        if (ractive_) { text(0u, want_ ? "Restoring all-wheel drive..." : "Switching to rear-wheel drive..."); text(1u, ""); text(2u, ""); return; }
        if (page_ == 1) {
            text(0u, want_ ? "Restore all-wheel drive?" : "Switch to rear-wheel drive until the next ignition cycle?");
            text(1u, "Only when the car is stationary and in Park."); text(2u, "First key = Cancel, second key = Confirm."); return;
        }
        if (msgTicks_ > 0) { text(0u, msg_); text(1u, ""); text(2u, ""); return; }
        if (!f.connected) { text(0u, "Gateway: connecting..."); text(1u, ""); text(2u, ""); return; }
        snprintf(b, sizeof b, "%s    %d km/h    %u rpm", st.n[3] == 1 ? "AWD" : st.n[3] == 0 ? "RWD" : "--", f.speed_kph < 0 ? 0 : f.speed_kph, f.rpm); text(0u, b);
        if (st.n[4] >= 0 && st.n[5] >= 0) snprintf(b, sizeof b, "Front %d Nm    Rear %d Nm", st.n[4], st.n[5]);
        else if (st.n[4] >= 0) snprintf(b, sizeof b, "Front %d Nm    Rear -- Nm", st.n[4]);
        else snprintf(b, sizeof b, "Front -- Nm    Rear -- Nm");
        text(1u, b);
        if (st.n[6] >= 0) snprintf(b, sizeof b, "Split %d %% front / %d %% rear", st.n[6], 100 - st.n[6]); else snprintf(b, sizeof b, "Split --");
        text(2u, b);
    }

    bool startPoller() {
        if (pause_.off()) return false;
        if (active_) return true;
        PollCtx *c = new PollCtx; memset(c, 0, sizeof *c);
        gw_resolve(kGatewayFile, c->host);
        c->port = kGatewayPort; c->frame = &frame_; c->cancel = &cancel_;
        cancel_ = 1;
        if (pthread_create(&tid_, 0, xdrivefs_thread, c) != 0) { delete c; return false; }
        active_ = true;
        return true;
    }
    void stopPoller() {
        cancel_ = 0;
        if (active_) { pthread_join(tid_, 0); active_ = false; }
    }
    void stopRequest() {
        rcancel_ = 0;
        if (ractive_) { pthread_join(rtid_, 0); ractive_ = false; }
    }
    void startRequest() {
        if (pause_.off()) return;
        if (ractive_) return;                         /* one request at a time */
        stopPoller();                                 /* the request needs the diagnostic link for itself */
        memset(&frame_, 0, sizeof frame_);
        memset(&req_, 0, sizeof req_);
        gw_resolve(kGatewayFile, req_.host);
        req_.port = kGatewayPort; req_.value = (unsigned)want_; req_.cancel = &rcancel_;
        rcancel_ = 1;
        if (pthread_create(&rtid_, 0, xdrivefs_request, &req_) != 0) {
            strncpy(msg_, "Could not start the request.", sizeof msg_ - 1); msgTicks_ = kMsgTicks;
            if (visible_) startPoller();
            return;
        }
        ractive_ = true;
    }
    void finishRequest() {                            /* called from the UI tick once the worker is done */
        pthread_join(rtid_, 0); ractive_ = false;
        strncpy(msg_, req_.out[0] ? req_.out : "No result from the diagnostic worker.", sizeof msg_ - 1); msg_[sizeof msg_ - 1] = 0;
        msgTicks_ = kMsgTicks;
        if (visible_) startPoller();
    }

    void key(int k) {
        if (pause_.off()) return;
        if (ractive_) return;
        if (page_ == 0) { want_ = k ? 1 : 0; page_ = 1; msgTicks_ = 0; }
        else {                                                 /* 0 = CANCEL, 1 = CONFIRM */
            page_ = 0;
            if (k == 1) {
                xdrive_frame f = snapshot();
                if ((f.valid & 8u) && f.speed_kph > 0) {        /* moving: say so at once, no request, the reader keeps running */
                    strncpy(msg_, "Only when the car is stationary and in Park.", sizeof msg_ - 1); msg_[sizeof msg_ - 1] = 0;
                    msgTicks_ = kMsgTicks;
                } else startRequest();
            }
        }
    }
    template<int K> bool onKey(const bmw::Parcel &) { key(K); return true; }
    template<int K> bool onFocus(const bmw::Parcel &) { focus_ = K; return true; }
    bool onVis(const bmw::Parcel &e) {
        bool vis; if (!e.readBool(vis)) return true;
        return showVis(vis, true);
    }
    bool showVis(bool vis, bool entered) {
        if (pause_.hold(vis, entered)) return true;
        if (vis == visible_) return true;
        visible_ = vis;
        if (vis) { page_ = 0; if (!active_ && !ractive_) { startPoller(); render(); ++generation_; postPoll(); } }
        else { ++generation_; stopRequest(); stopPoller(); page_ = 0; msgTicks_ = 0; session_.hide(); }
        return true;
    }

public:
    XDriveOwlFS(bmw::IDispatcher &d, bmw::BasicString<char> name, unsigned maj, unsigned min,
                bmw::RHMIInterfaceVersion vv, const bmw::Bundle &cfg, const bmw::Bundle &res)
        : PluginApp(d, name, maj, min, vv, cfg, res),
          tid_(0), rtid_(0), active_(false), visible_(false), ractive_(false), cancel_(1), rcancel_(1),
          generation_(0), seq_(0), page_(0), focus_(0), want_(1), msgTicks_(0), noCase_(0) {
        memset(&frame_, 0, sizeof frame_); memset(txt_, 0, sizeof txt_); memset(&req_, 0, sizeof req_); msg_[0] = 0;
    }
    virtual ~XDriveOwlFS() { pause_.destroy(); stopRequest(); stopPoller(); session_.hide(); }
    virtual bool onFinalize() { pause_.finalize(); ++generation_; stopRequest(); stopPoller(); session_.hide(); return true; }

    virtual bool onInit() {
        pause_.init(this, OWP_PAGE, true);
        stopRequest(); stopPoller();
        typedef bmw::Delegate<bool, const bmw::Parcel &> Action;
        Action a; a.m_obj = this;
        a.m_exec = &Action::execImpl<XDriveOwlFS, &XDriveOwlFS::onKey<0> >;   addHandler(31u, a);
        a.m_exec = &Action::execImpl<XDriveOwlFS, &XDriveOwlFS::onKey<1> >;   addHandler(32u, a);
        a.m_exec = &Action::execImpl<XDriveOwlFS, &XDriveOwlFS::onFocus<0> >; addHandler(6031u, a);
        a.m_exec = &Action::execImpl<XDriveOwlFS, &XDriveOwlFS::onFocus<1> >; addHandler(6032u, a);
        a.m_exec = &Action::execImpl<XDriveOwlFS, &XDriveOwlFS::onVis>;       addHandler(100u, 1u, a);   /* event 1 = page really entered */
        memset(&frame_, 0, sizeof frame_); memset(txt_, 0, sizeof txt_);
        visible_ = false; page_ = 0; focus_ = 0; msgTicks_ = 0;
        text(0u, "xDrive Owl FS: open to start.");
        if (!pause_.off()) pauseStart();
        return true;                                  /* nothing runs until the page is entered */
    }

    virtual bool invokeDataUpdate(unsigned key, const bmw::Parcel &data) {
        if (pause_.message(key, data)) return true;
        if (key != kPoll) return PluginApp::invokeDataUpdate(key, data);
        unsigned gen;
        if (!data.readUInt32(gen)) return false;
        if (gen != generation_) return true;
        if (ractive_ && req_.done) finishRequest();
        if (msgTicks_ > 0) --msgTicks_;
        session_.tick();
        render();
        if (visible_ && (active_ || ractive_)) postPoll();
        return true;
    }
};

extern "C" {
__attribute__((visibility("default")))
PluginAppInfo pluginAppInfo = {1, "XDriveOwlFS", "OwlDrive", 1,
                              create_app<XDriveOwlFS>, destroy_app};
}
