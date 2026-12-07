/* Health Owl FS - V2 full-screen version of HealthOwl (the project notes, approved design 2026-12-02).
 * READ-ONLY fault scan (health_scan_struct: UDS 19 02 per unit; nothing is cleared). PRIMARY SCAN asks the twelve main
 * control units, FULL SCAN every unit the car can have (76 candidates, the fitted ones are remembered).
 * Keys: SCAN (action 21) starts a scan on a worker thread; NEXT UNIT (action 22) moves the selection to the next
 * unit that has faults; VEHICLE INFO (action 23) opens page 1 (VIN, readiness, brake pads, read at the end of the
 * scan). On page 1 the keys are SCAN | BACK (the third key is also BACK). The renderer `fsrender` draws the grid + the selected unit's codes; the RHMI page under it
 * is a plain text fallback (models 50-52). */
#include "plugin_factory.h"
#include "hsfz_core.h"
#include "gw_resolve.h"
#include "gw_lease.h"
#include "health_data.h"
#include "fs_session.h"
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

namespace {
const unsigned kPoll = 0x48444632u;          /* "HDF2" */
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
}  // namespace

class HealthOwlFS : public bmw::PluginApp {
    pthread_t tid_;
    bool active_, visible_, started_;
    volatile sig_atomic_t cancel_;
    health_result res_;
    unsigned generation_, seq_;
    int sel_, focus_, page_, off_;   /* off_: first fault shown of the selected unit (4 per view) */
    signed char present_[HS_ECUS];   /* which units this car has (units.prefs): 1 yes, 0 no, -1 not known */
    FsSession session_;
    char txt_[3][96];

    void text(unsigned k, const char *v) {
        if (strncmp(v, txt_[k], sizeof txt_[k]) != 0) {
            updateModel(50u + k, bmw::BasicString<char>(v));
            strncpy(txt_[k], v, sizeof txt_[k] - 1); txt_[k][sizeof txt_[k] - 1] = 0;
        }
    }
    void postPoll() {
        bmw::Parcel d; d.writeUInt32(kPoll); d.writeUInt32(generation_);
        post(bmw::Message(kDataUpdateMessage, d), kUiPeriodMs);
    }
    void joinScan() { if (active_ && res_.done) { pthread_join(tid_, 0); active_ = false; health_units_load(present_); } }
    void stopScan() { cancel_ = 0; if (active_) { pthread_join(tid_, 0); active_ = false; } }

    void render() {
        fs_state st; memset(&st, 0, sizeof st);
        char b[96];
        int scanned = 0, faults = 0, clean = 0, silent = 0, i;
        joinScan();
        int cells = 0, selCell = 0;
        for (i = 0; i < HS_ECUS; ++i) {               /* one tile per unit that is fitted or not yet known (at most 42) */
            int c = res_.count[i];
            if (c == -3) continue;
            if (c == -2 && i >= (int)HU_PRIMARY_N && present_[i] != 1) continue;   /* never asked and not known to be fitted: no tile until a full scan */
            if (c != -2) ++scanned;
            if (c > 0) ++faults; else if (c == 0) ++clean; else if (c == -1) ++silent;
            if (cells < 42) { st.n[8 + cells] = c; st.n[70 + cells] = i; ++cells; }
        }
        st.n[69] = cells;
        if (sel_ < 0 || sel_ >= HS_ECUS || res_.count[sel_] <= 0)            /* keep the selection on a unit with faults */
            for (i = 0; i < HS_ECUS; ++i) if (res_.count[i] > 0) { sel_ = i; break; }
        if (sel_ < 0 || sel_ >= HS_ECUS) sel_ = 0;
        st.magic = FS_MAGIC; st.app = FS_APP_HEALTH; st.focus = (short)(page_ == 1 && focus_ > 2 ? 2 : focus_); st.page = (unsigned short)page_; st.seq = ++seq_;
        st.flags = res_.connected ? FS_FLAG_LIVE : (!started_ ? FS_FLAG_IDLE : 0);
        st.n[0] = scanned; st.n[1] = faults; st.n[2] = clean; st.n[3] = silent; st.n[4] = 0;
        st.n[5] = active_ ? 1 : (started_ ? 2 : 0);
        st.n[6] = res_.count[sel_] > 0 ? res_.count[sel_] : 0;
        { int stored = st.n[6] < HS_CODES ? st.n[6] : HS_CODES;
          if (off_ < 0 || off_ >= stored) off_ = 0;
          st.n[7] = off_; st.n[124] = stored;
          for (i = 0; i < cells; ++i) if (st.n[70 + i] == sel_) selCell = i;
          st.n[4] = selCell;
          for (i = 0; i < 4 && off_ + i < stored; ++i) {
              int j = off_ + i;
              snprintf(st.s[i], FS_SLEN, "%02X%02X%02X", res_.code[sel_][j][0], res_.code[sel_][j][1], res_.code[sel_][j][2]);
              st.n[120 + i] = res_.status[sel_][j];
              { const char *t = res_.text[sel_][j]; unsigned len = (unsigned)strlen(t), cut = len;
                if (len > (unsigned)FS_SLEN - 1u) { cut = (unsigned)FS_SLEN - 1u; while (cut > 20u && t[cut] != ' ') --cut; }
                memcpy(st.s[6 + 2 * i], t, cut); st.s[6 + 2 * i][cut] = 0;
                while (t[cut] == ' ') ++cut;
                strncpy(st.s[7 + 2 * i], t + cut, FS_SLEN - 1); st.s[7 + 2 * i][FS_SLEN - 1] = 0;
                if (strlen(t + cut) > (unsigned)FS_SLEN - 1u) memcpy(st.s[7 + 2 * i] + FS_SLEN - 4, "...", 4); }
          } }
        strncpy(st.s[4], HU_LONG[sel_], FS_SLEN - 1);
        st.n[60] = res_.info; st.n[61] = res_.mil; st.n[62] = res_.obd_dtc; st.n[63] = res_.mon_ready; st.n[64] = res_.mon_total;
        st.n[65] = res_.pad_front; st.n[66] = res_.pad_rear;
        if (res_.info) strncpy(st.s[5], res_.vin, FS_SLEN - 1);
        session_.send(kRoot, st);

        /* plain fallback page */
        if (page_ == 1) {
            static const char *const pad[] = { "n/a", "OK", "WORN", "sensor invalid" };
            if (!res_.info) { text(0u, active_ ? "Vehicle info: scanning..." : "Vehicle info: press Scan first."); text(1u, ""); text(2u, ""); return; }
            snprintf(b, sizeof b, "VIN %s", res_.vin[0] ? res_.vin : "n/a"); text(0u, b);
            if (res_.mil < 0) snprintf(b, sizeof b, "Readiness: n/a");
            else snprintf(b, sizeof b, "Warning lamp %s, %d emission codes, self-tests ready %d of %d", res_.mil ? "ON" : "off", res_.obd_dtc, res_.mon_ready, res_.mon_total);
            text(1u, b);
            snprintf(b, sizeof b, "Brake pads: front %s, rear %s", pad[res_.pad_front + 1], pad[res_.pad_rear + 1]); text(2u, b);
            return;
        }
        if (!started_) { text(0u, "Primary: the main units. Full: all (read-only)."); text(1u, ""); text(2u, ""); return; }
        snprintf(b, sizeof b, "%s %d units: %d with faults, %d clean, %d no answer", active_ ? "Scanning..." : "Scanned", scanned, faults, clean, silent);
        text(0u, b);
        if (st.n[6] > 0) {
            snprintf(b, sizeof b, "# %s: %d code%s", HU_LONG[sel_], st.n[6], st.n[6] == 1 ? "" : "s"); text(1u, b);
            snprintf(b, sizeof b, "%s %s %s %s", st.s[0], st.n[6] > 1 ? st.s[1] : "", st.n[6] > 2 ? st.s[2] : "", st.n[6] > 3 ? st.s[3] : ""); text(2u, b);
        } else { text(1u, faults ? "" : (active_ ? "" : "No fault codes stored.")); text(2u, ""); }
    }

    bool doScan(const bmw::Parcel &) { return startScan(0); }      /* PRIMARY SCAN */
    bool doFull(const bmw::Parcel &) { return startScan(1); }      /* FULL SCAN */
    bool startScan(int full) {
        joinScan();
        if (active_) return true;                    /* one scan at a time */
        ScanCtx *c = new ScanCtx; memset(c, 0, sizeof *c);
        gw_resolve(kGatewayFile, c->host);
        c->port = kGatewayPort; c->res = &res_; c->cancel = &cancel_; c->full = full;
        memset(&res_, 0, sizeof res_);
        health_units_load(present_); for (int i = 0; i < HS_ECUS; ++i) res_.count[i] = present_[i] == 0 ? -3 : -2;
        cancel_ = 1; sel_ = -1; off_ = 0; started_ = true;
        if (pthread_create(&tid_, 0, healthfs_thread, c) != 0) { delete c; res_.done = 1; return true; }
        active_ = true;
        return true;
    }
    bool doNext(const bmw::Parcel &) {
        if (page_ == 1) { page_ = 0; return true; }              /* BACK */
        if (sel_ >= 0 && sel_ < HS_ECUS) {                       /* more faults in this unit: show the next four first */
            int stored = res_.count[sel_] < HS_CODES ? res_.count[sel_] : HS_CODES;
            if (off_ + 4 < stored) { off_ += 4; return true; }
        }
        off_ = 0;
        for (int k = 1; k <= HS_ECUS; ++k) { int i = (sel_ + k) % HS_ECUS; if (res_.count[i] > 0) { sel_ = i; break; } }
        return true;
    }
    bool doInfo(const bmw::Parcel &) { page_ = page_ == 1 ? 0 : 1; return true; }   /* VEHICLE INFO / BACK */
    bool focusInfo(const bmw::Parcel &) { focus_ = 3; return true; }
    bool focusScan(const bmw::Parcel &) { focus_ = 0; return true; }
    bool focusFull(const bmw::Parcel &) { focus_ = 1; return true; }
    bool focusNext(const bmw::Parcel &) { focus_ = 2; return true; }
    bool onVis(const bmw::Parcel &e) {
        bool vis; if (!e.readBool(vis)) return true;
        if (vis == visible_) return true;
        visible_ = vis;
        if (vis) { ++generation_; render(); postPoll(); }
        else { ++generation_; session_.hide(); }     /* a running scan finishes in the background */
        return true;
    }

public:
    HealthOwlFS(bmw::IDispatcher &d, bmw::BasicString<char> name, unsigned maj, unsigned min,
                 bmw::RHMIInterfaceVersion vv, const bmw::Bundle &cfg, const bmw::Bundle &res)
        : PluginApp(d, name, maj, min, vv, cfg, res),
          tid_(0), active_(false), visible_(false), started_(false), cancel_(1), generation_(0), seq_(0), sel_(-1), focus_(0), page_(0), off_(0) {
        memset(present_, -1, sizeof present_);
        memset(&res_, 0, sizeof res_); memset(txt_, 0, sizeof txt_);
        health_units_load(present_); for (int i = 0; i < HS_ECUS; ++i) res_.count[i] = present_[i] == 0 ? -3 : -2;
    }
    virtual ~HealthOwlFS() { stopScan(); session_.hide(); }
    virtual bool onFinalize() { stopScan(); session_.hide(); return true; }
    virtual bool onInit() {
        hsfz_bridge_prewarm();          /* the cable-free link is opened once at iDrive start; apps only attach */
        health_dtc_dir(kRoot);
        typedef bmw::Delegate<bool, const bmw::Parcel &> Action;
        Action a; a.m_obj = this;
        a.m_exec = &Action::execImpl<HealthOwlFS, &HealthOwlFS::doScan>;    addHandler(21u, a);
        a.m_exec = &Action::execImpl<HealthOwlFS, &HealthOwlFS::doFull>;    addHandler(24u, a);
        a.m_exec = &Action::execImpl<HealthOwlFS, &HealthOwlFS::focusFull>; addHandler(6024u, a);
        a.m_exec = &Action::execImpl<HealthOwlFS, &HealthOwlFS::doNext>;    addHandler(22u, a);
        a.m_exec = &Action::execImpl<HealthOwlFS, &HealthOwlFS::focusScan>; addHandler(6021u, a);
        a.m_exec = &Action::execImpl<HealthOwlFS, &HealthOwlFS::focusNext>; addHandler(6022u, a);
        a.m_exec = &Action::execImpl<HealthOwlFS, &HealthOwlFS::doInfo>;    addHandler(23u, a);
        a.m_exec = &Action::execImpl<HealthOwlFS, &HealthOwlFS::focusInfo>; addHandler(6023u, a);
        a.m_exec = &Action::execImpl<HealthOwlFS, &HealthOwlFS::onVis>;     addHandler(100u, 1u, a);   /* event 1 = page really entered (focus); event 11 is only the menu preview (car 2026-12-04) */
        memset(txt_, 0, sizeof txt_); visible_ = false; page_ = 0;
        text(0u, "Health Owl FS: open, then press Scan.");
        return true;
    }
    virtual bool invokeDataUpdate(unsigned key, const bmw::Parcel &data) {
        if (key != kPoll) return PluginApp::invokeDataUpdate(key, data);
        unsigned gen;
        if (!data.readUInt32(gen)) return false;
        if (gen != generation_) return true;
        session_.tick();
        render();
        if (visible_) postPoll();
        return true;
    }
};

extern "C" {
__attribute__((visibility("default")))
PluginAppInfo pluginAppInfo = {1, "HealthOwlFS", "OwlDrive", 1, create_app<HealthOwlFS>, destroy_app};
}
