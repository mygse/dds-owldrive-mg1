/* HealthOwl - NBT Evo HMI plugin (bmw::PluginApp): fault scanner over BMW's menu page. A scan button runs health_scan_run() on a
 * worker thread (UDS 19 02) and shows the report, seven lines per page. Since package 34 the pages 101 to 103 clear fault memories
 * (14 FF FF FF, one unit at a time, standing in Park only): page logic and texts = health_app.c (hm_*), requests =
 * health_data.c / health_clear.c on a second worker. During a run both buttons do nothing; leaving the page stops after the unit in work. */
#include "plugin_factory.h"
#define OWP_APP_HEALTHOWL
#include "owl_pause_ui.h"     /* pause after repeated quick iDrive restarts (package 34) */
#include "hsfz_core.h"
#include "diagnostic_gateway.h"
#include "health_app.h"
#include "gw_lease.h"            /* 42861 gateway lease: coexist with the inotbarnacle apps */
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include "owl_lang.h"   /* counts and special signs in texts; last */

namespace {
const unsigned kPoll = 0x484C5448u;          /* "HLTH" */
const unsigned kRun = 0x484C5243u;           /* "HLRC": pages 101..103 */
const unsigned kDataUpdateMessage = 0x40000003u;
const unsigned kGatewayPort = 6801u;
/* Measured in BMW's real HMI (IDEmu render of HmiMain3D, 2026-11-30, the project notes 9d/9e): a Richtext label
 * draws ~49 px per line and WRAPS at its width (~21 px per character => ~56 characters in the 1200 px report
 * label). The 386 px report label therefore shows 7 lines: 1 page header + 6 report lines. The earlier value
 * of 14 put half of every page below the label (the "long DTC list is cut off" seen at the car). */
enum { LINES_PER_PAGE = 6, WRAP_COLS = 56 };  /* literals -> no __aeabi_idiv */
const char kGatewayFile[] = "/var/opt/hmi/data/ID5/Plugins/HealthOwl/gateway-ip.txt";

struct ScanCtx {
    char host[16];
    unsigned port;
    int writefd;
    volatile sig_atomic_t *cancel;
 int full; };

extern "C" void *health_thread(void *arg) {
    ScanCtx *c = static_cast<ScanCtx *>(arg);
    char buf[6144]; buf[0] = 0;   /* full-vehicle scan (23 ECUs) can be long if many faults are stored */
    int lock = gw_reserve();                 /* one diagnostic client at a time (coexist with other apps) */
    if (lock < 0) {
        strncpy(buf, "Diagnostics busy. Try again.", sizeof buf - 1);
    } else {
        health_scan_mode(c->full);
        health_scan_run(c->host, c->port, buf, sizeof buf, c->cancel);
        close(lock);                         /* release the gateway lease */
    }
    unsigned n = 0; while (n < sizeof buf && buf[n]) ++n;
    if (n) { ssize_t w = write(c->writefd, buf, n); (void)w; }
    close(c->writefd);
    delete c;
    return 0;
}
struct RunCtx { char host[16]; unsigned port; health_session *ses; health_result *res; };
/* holds the diagnostic lock from the confirm page to the end of the new scan, so no other app of ours mixes in */
extern "C" void *health_session_thread(void *arg) {
    RunCtx *c = static_cast<RunCtx *>(arg);
    int lock = -1;
    while (c->ses->alive && !c->ses->stop && (lock = gw_reserve()) < 0) poll(0, 0, 300);       /* the other app is asked to let go */
    if (lock >= 0) { health_session_run(c->host, c->port, c->ses, c->res); close(lock); }
    c->ses->done = 1;
    delete c;
    return 0;
}
}  // namespace

class HealthOwl : public bmw::PluginApp {
    friend class OwlPauseUi<HealthOwl>;
    OwlPauseUi<HealthOwl> pause_;
    void pauseStart() { hsfz_bridge_prewarm(); }      /* the cable-free link is opened once at iDrive start; not during a pause */
    void pauseEnter() {}
    void pauseRestored() {}
    pthread_t tid_;
    bool active_;
    int pipe_;
    unsigned generation_;
    volatile sig_atomic_t cancel_;
    enum { RESULT_CAP = 6144 };
    char result_[RESULT_CAP];
    size_t used_;
    /* ---- clearing ---- */
    health_result res_;
    health_session ses_;
    health_app app_;
    signed char present_[HS_ECUS];
    pthread_t stid_;
    bool sactive_;
    int cur_, fullScan_;                     /* open page 101..103, 0 = none of them; kind of the running / last scan */
    unsigned rgen_;
    char shown_[3][HM_TEXT];                 /* last text sent to models 51..53 */
    int page_;                               /* current report page (paginated scroll via Prev/Next) */

    void status(const char *v) { updateModel(50u, bmw::BasicString<char>(OWL_MENU(v))); }

    /* Show LINES_PER_PAGE lines of the stored scan report starting at page_, with a "page X/Y" header.
     * The report (23 ECUs) can be far longer than the on-screen label, and the label does not scroll,
     * so Prev/Next page through it. page_ is clamped to [0, pages-1]. */
    void showPage() {
        if (!used_) { status("Primary scan: the main units. Full scan: all."); return; }
        int total = 1, i;
        for (i = 0; i < (int)used_; ++i) if (result_[i] == '\n') ++total;
        int pages = (total + (LINES_PER_PAGE - 1)) / LINES_PER_PAGE;   /* literal divisor */
        if (pages < 1) pages = 1;
        if (page_ >= pages) page_ = pages - 1;
        if (page_ < 0) page_ = 0;
        /* skip to the first line of this page */
        int startLine = page_ * LINES_PER_PAGE, line = 0; size_t p = 0;
        while (p < used_ && line < startLine) { if (result_[p] == '\n') ++line; ++p; }
        char page[4096]; int pl = 0, shown = 0;
        int h = snprintf(page, sizeof page, "-- page %d of %d --\n", page_ + 1, pages);
        if (h > 0) pl = h;
        while (p < used_ && shown < LINES_PER_PAGE && pl < (int)sizeof page - 1) {
            char ch = result_[p++];
            page[pl++] = ch;
            if (ch == '\n') ++shown;
        }
        page[pl] = 0;
        status(page);
    }
    /* Hard-wrap the finished report to WRAP_COLS so every stored line is exactly one line on screen and the
     * fixed LINES_PER_PAGE paging stays true (the HMI would otherwise wrap long lines itself and push the
     * rest of the page out of the label). In place via a scratch copy; truncates if the buffer is full. */
    void wrapReport() {
        static char tmp[RESULT_CAP];
        size_t i, o = 0; int col = 0; long sp = -1;        /* sp: position in tmp of the last space of this line */
        for (i = 0; i < used_ && o < sizeof tmp - 2; ++i) {
            char ch = result_[i];
            if (ch == '\n') { tmp[o++] = ch; col = 0; sp = -1; continue; }
            if (col >= WRAP_COLS) {                        /* break at a word boundary (fault descriptions), else hard */
                if (sp >= 0 && ch != ' ') { tmp[sp] = '\n'; col = (int)(o - (size_t)sp - 1); sp = -1; }
                else { tmp[o++] = '\n'; col = 0; sp = -1; if (o >= sizeof tmp - 2) break; if (ch == ' ') continue; }
            }
            if (ch == ' ' && col > 8) sp = (long)o;
            tmp[o++] = ch; ++col;
        }
        memcpy(result_, tmp, o); used_ = o; result_[used_] = 0;
    }
    bool doPrev(const bmw::Parcel &) { if (page_ > 0) --page_; showPage(); return true; }
    bool doNext(const bmw::Parcel &) { ++page_; showPage(); return true; }   /* showPage clamps the top */

    static uint32_t now() { return (uint32_t)hsfz_mono_ms(); }
    bool scanning() const { return active_ || pipe_ >= 0; }
    void closeSession() { ses_.alive = 0; if (sactive_) { pthread_join(stid_, 0); sactive_ = false; } }
    void openSession() {
        if (scanning() || sactive_ || pause_.off()) return;
        const DiagnosticGateway gw(kGatewayFile);
        RunCtx *c = new RunCtx; memset(c, 0, sizeof *c);
        strncpy(c->host, gw.host(), sizeof c->host - 1);
        c->port = kGatewayPort; c->ses = &ses_; c->res = &res_;
        memset(&ses_, 0, sizeof ses_); ses_.alive = 1; ses_.speed = -1; ses_.guard = HG_UNREADABLE;
        hc_prepare(&ses_.run, app_.units, app_.n, res_.count);
        if (pthread_create(&stid_, 0, health_session_thread, c) != 0) { delete c; ses_.done = 1; return; }
        sactive_ = true;
    }
    void postRun() {
        bmw::Parcel d; d.writeUInt32(kRun); d.writeUInt32(rgen_);
        post(bmw::Message(kDataUpdateMessage, d), 200u);
    }
    void say(unsigned k, const char *v) {
        if (strncmp(shown_[k], v, sizeof shown_[k]) != 0) { updateModel(51u + k, bmw::BasicString<char>(OWL_MENU(v))); strncpy(shown_[k], v, sizeof shown_[k] - 1); shown_[k][sizeof shown_[k] - 1] = 0; }
    }
    /* workers and texts of the clear pages */
    void step() {
        char b[HM_TEXT];
        if (sactive_ && ses_.done) {
            pthread_join(stid_, 0); sactive_ = false;
            if (ses_.run.scan_n > 0 && !scanning()) {                    /* the main page shows the new scan */
                health_report(&res_, fullScan_, result_, sizeof result_);
                used_ = strlen(result_); while (used_ && result_[used_ - 1] == '\n') result_[--used_] = 0;
                wrapReport(); page_ = 0; showPage();
            }
        }
        ha_tick(&app_, now(), scanning(), sactive_);
        const int t = ha_todo(&app_);
        if (t & HA_DO_CLOSE) closeSession();
        if (t & HA_DO_STOP) ses_.stop = 1;
        if (t & HA_DO_OPEN) openSession();
        if (t & HA_DO_AGAIN) ses_.again = 1;
        if ((t & HA_DO_GO) && sactive_) ses_.go = 1;
        if (t) ha_tick(&app_, now(), scanning(), sactive_);
        if (cur_ == HM_P_CHOOSE) { hm_choose(&app_, b); say(0u, b); }
        else if (cur_ == HM_P_ONE || cur_ == HM_P_ALL) { hm_confirm(&app_, b); say(cur_ == HM_P_ONE ? 1u : 2u, b); }
    }
    void pageEvent(int p, const bmw::Parcel &e) {
        bool vis; if (!e.readBool(vis)) return;
        if (vis) { cur_ = p; hm_open(&app_, p, now()); }
        else if (cur_ == p) { cur_ = 0; hm_open(&app_, 100, now()); }           /* a run stops after the unit in work, then the new scan */
        else return;
        step(); ++rgen_; postRun();
    }
    bool onMain1(const bmw::Parcel &e)   { bool v; if (e.readBool(v)) pause_.hold(v, true);  return true; }
    bool onMain11(const bmw::Parcel &e)  { bool v; if (e.readBool(v)) pause_.hold(v, false); return true; }
    bool onChoose(const bmw::Parcel &e)  { pageEvent(HM_P_CHOOSE, e); return true; }
    bool onOne(const bmw::Parcel &e)     { pageEvent(HM_P_ONE, e); return true; }
    bool onAll(const bmw::Parcel &e)     { pageEvent(HM_P_ALL, e); return true; }
    bool prevUnit(const bmw::Parcel &)   { hm_step(&app_, -1); step(); return true; }
    bool nextUnit(const bmw::Parcel &)   { hm_step(&app_, 1); step(); return true; }
    bool checkAgain(const bmw::Parcel &) { hm_again(&app_); step(); return true; }
    bool clearNow(const bmw::Parcel &)   { hm_now(&app_, now()); step(); return true; }

    void joinWorker() { if (active_) { pthread_join(tid_, 0); active_ = false; } }
    void stopWorker() {
        ++generation_;
        cancel_ = 0;
        joinWorker();
        if (pipe_ >= 0) { close(pipe_); pipe_ = -1; }
    }
    void postPoll() {
        bmw::Parcel d; d.writeUInt32(kPoll); d.writeUInt32(generation_);
        post(bmw::Message(kDataUpdateMessage, d), 150u);
    }

    bool doScan(const bmw::Parcel &) { return startScan(0); }      /* Primary scan */
    bool doFull(const bmw::Parcel &) { return startScan(1); }      /* Full scan */
    bool startScan(int full) {
        if (scanning() || pause_.off()) return true;         /* one scan at a time */
        if (sactive_) { status("Clearing or scanning again: one moment."); return true; }
        ++generation_;
        int channel[2];
        if (pipe(channel) < 0) { status("Could not start the scan."); return true; }
        if (fcntl(channel[0], F_SETFL, O_NONBLOCK) < 0) {
            close(channel[0]); close(channel[1]); status("Could not start the scan."); return true;
        }
        const DiagnosticGateway gw(kGatewayFile);
        ScanCtx *c = new ScanCtx; memset(c, 0, sizeof *c);
        c->full = full;
        strncpy(c->host, gw.host(), sizeof c->host - 1);
        c->port = kGatewayPort; c->writefd = channel[1]; cancel_ = 1; c->cancel = &cancel_;
        memset(&res_, 0, sizeof res_); for (int i = 0; i < HS_ECUS; ++i) res_.count[i] = -2;
        health_scan_capture(&res_);
        if (pthread_create(&tid_, 0, health_thread, c) != 0) {
            delete c; close(channel[0]); close(channel[1]); status("Could not start the scan."); return true;
        }
        active_ = true; pipe_ = channel[0]; used_ = 0; fullScan_ = full; app_.started = 1; app_.full_ok = 0; app_.sel = -1;
        status("Scanning...");
        postPoll();
        return true;
    }

public:
    HealthOwl(bmw::IDispatcher &d, bmw::BasicString<char> name, unsigned maj, unsigned min,
               bmw::RHMIInterfaceVersion v, const bmw::Bundle &cfg, const bmw::Bundle &res)
        : PluginApp(d, name, maj, min, v, cfg, res),
          tid_(0), active_(false), pipe_(-1), generation_(0), cancel_(1), used_(0),
          stid_(0), sactive_(false), cur_(0), fullScan_(0), rgen_(0), page_(0) {
        memset(&res_, 0, sizeof res_); memset(&ses_, 0, sizeof ses_); memset(present_, -1, sizeof present_); memset(shown_, 0, sizeof shown_);
        for (int i = 0; i < HS_ECUS; ++i) res_.count[i] = -2;
        ha_init(&app_, &res_, &ses_, present_);
    }
    virtual ~HealthOwl() { pause_.destroy(); stopWorker(); closeSession(); }
    virtual bool onFinalize() { pause_.finalize(); stopWorker(); closeSession(); return true; }

    virtual bool onInit() {
        pause_.init(this, OWP_PAGE, false);
        stopWorker();
        health_dtc_dir("/var/opt/hmi/data/ID5/Plugins/HealthOwl");
        typedef bmw::Delegate<bool, const bmw::Parcel &> Action;
        Action a; a.m_obj = this;
        a.m_exec = &Action::execImpl<HealthOwl, &HealthOwl::doScan>; addHandler(21u, a);
        { Action f; f.m_obj = this; f.m_exec = &Action::execImpl<HealthOwl, &HealthOwl::doFull>; addHandler(24u, f); }
        { Action p; p.m_obj = this; p.m_exec = &Action::execImpl<HealthOwl, &HealthOwl::doPrev>; addHandler(22u, p); }
        { Action nx; nx.m_obj = this; nx.m_exec = &Action::execImpl<HealthOwl, &HealthOwl::doNext>; addHandler(23u, nx); }
        { Action c; c.m_obj = this;
          c.m_exec = &Action::execImpl<HealthOwl, &HealthOwl::prevUnit>;   addHandler(25u, c);
          c.m_exec = &Action::execImpl<HealthOwl, &HealthOwl::nextUnit>;   addHandler(26u, c);
          c.m_exec = &Action::execImpl<HealthOwl, &HealthOwl::checkAgain>; addHandler(27u, c);
          c.m_exec = &Action::execImpl<HealthOwl, &HealthOwl::clearNow>;   addHandler(28u, c);
          c.m_exec = &Action::execImpl<HealthOwl, &HealthOwl::onMain1>;    addHandler(100u, 1u, c);      /* 1 = entered, 11 = shown */
          c.m_exec = &Action::execImpl<HealthOwl, &HealthOwl::onMain11>;   addHandler(100u, 11u, c);
          c.m_exec = &Action::execImpl<HealthOwl, &HealthOwl::onChoose>;   addHandler(101u, 1u, c);      /* event 1 only: a focused page button already shows a preview of its page */
          c.m_exec = &Action::execImpl<HealthOwl, &HealthOwl::onOne>;      addHandler(102u, 1u, c);
          c.m_exec = &Action::execImpl<HealthOwl, &HealthOwl::onAll>;      addHandler(103u, 1u, c); }
        status("Primary scan: the main units. Full scan: all.");
        if (!pause_.off()) pauseStart();
        return true;
    }

    virtual bool invokeDataUpdate(unsigned key, const bmw::Parcel &data) {
        if (pause_.message(key, data)) return true;
        if (key == kRun) {
            unsigned g;
            if (!data.readUInt32(g)) return false;
            if (g != rgen_) return true;
            step();
            if (cur_ || sactive_) postRun();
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
                while (used_ && (result_[used_-1] == '\n' || result_[used_-1] == '\r')) --used_;
                result_[used_] = 0;
                wrapReport();
                page_ = 0;
                if (used_) showPage(); else status("No result from the scan.");
                close(pipe_); pipe_ = -1; joinWorker();
                ha_scan_done(&app_, fullScan_, res_.connected && cancel_, now());
                return true;
            }
        }
        if (pipe_ >= 0 || active_) postPoll();
        return true;
    }
};

extern "C" {
__attribute__((visibility("default")))
PluginAppInfo pluginAppInfo = {1, "HealthOwl", "OwlDrive", 1,
                              create_app<HealthOwl>, destroy_app};
}
