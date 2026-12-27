#ifndef OWL_PAUSE_UI_H
#define OWL_PAUSE_UI_H
/* owl_pause_ui.h - the pause notice on an app's main page (hmiState 100) and the plugin side of owl_pause.h (package 34).
 * Every OwlDrive plugin has one OwlPauseUi member. Notice = label 9981 + button 9982, written into the page file by
 * build/pause_page_gen.py, invisible in normal operation; the page's own components are switched off with property 3 while it
 * shows (component lists: owl_pause_pages.h, from the same generator). Texts and places = approved designs 19, 20, 22.
 *
 * What an app has to do:
 *   onInit            pause_.init(this, OWP_PAGE_xxx);  if (!pause_.off()) pauseStart();
 *   page 100 events   if (pause_.hold(visible, entered)) return true;      (entered = event 1, else event 11)
 *   invokeDataUpdate  if (pause_.message(key, data)) return true;
 *   onFinalize        pause_.finalize();
 *   everything that starts a thread, a program or a request: if (pause_.off()) return
 * and offers three functions: pauseStart() = what onInit starts in the background, pauseEnter() = the page was opened while
 * the notice held it and may start now, pauseRestored() = its components are visible again. C++98, header-only. */
#include "owl_pause.h"
#include "plugin_factory.h"
#include "owl_pause_pages.h"

template <class App> class OwlPauseUi {
    enum { NONE = 0, PAUSED, NOTE };
    static unsigned msgKey() { return 0x4F574C50u; }              /* "OWLP" */
    enum { T_NORMAL = 1, T_NOTE = 2, NOTE_MS = 8000, STEP_MS = 10000, STEPS = OWP_HOLD_S / 10 };
    typedef bmw::Delegate<bool, const bmw::Parcel &> Action;

    App *app_;
    const OwlPausePage *pg_;
    owp_marker m_;
    int kind_, count_;
    unsigned noteGen_;
    bool off_, held_, holdNote_;

    void visible(unsigned comp, bool on) { bmw::Parcel v(on); app_->setProperty(comp, 3u, v); }
    void place(unsigned comp, int x, int y) {
        { bmw::Parcel p; p.writeUInt32((unsigned)x); app_->setProperty(comp, 20u, p); }
        { bmw::Parcel p; p.writeUInt32((unsigned)y); app_->setProperty(comp, 21u, p); }
    }
    void tell(unsigned what, unsigned arg, unsigned ms) {
        bmw::Parcel d; d.writeUInt32(msgKey()); d.writeUInt32(what); d.writeUInt32(arg);
        app_->post(bmw::Message(0x40000003u, d), ms);
    }
    void show(int kind) {
        unsigned i;
        const bool button = kind == NOTE || owp_can_resume(count_);
        app_->updateModel((unsigned)OWP_M_TEXT, bmw::BasicString<char>(kind == NOTE ? owp_text_note() : owp_text_paused(count_)));
        app_->updateModel((unsigned)OWP_M_KEY, bmw::BasicString<char>(kind == NOTE ? "Continue" : "Resume"));
        if (kind_ == NONE) {
            for (i = 0; i < pg_->nhide; ++i) visible(pg_->hide[i], false);
            if (pg_->logo) { if (pg_->logoOnly) visible(pg_->logo, true); else place(pg_->logo, 40, 22); }
        }
        visible((unsigned)OWP_C_TEXT, true);
        visible((unsigned)OWP_C_KEY, button);
        kind_ = kind;
    }
    void hide() {
        unsigned i;
        if (kind_ == NONE) return;
        kind_ = NONE; ++noteGen_;
        visible((unsigned)OWP_C_KEY, false);
        visible((unsigned)OWP_C_TEXT, false);
        if (pg_->logo) { if (pg_->logoOnly) visible(pg_->logo, false); else place(pg_->logo, pg_->logoX, pg_->logoY); }
        for (i = 0; i < pg_->nhide; ++i) visible(pg_->hide[i], true);
        app_->pauseRestored();
    }
    void release() { if (held_) { held_ = false; app_->pauseEnter(); } }
    bool onButton(const bmw::Parcel &) {
        if (kind_ == PAUSED) {
            if (!owp_resume()) return true;                      /* at five there is no way round */
            off_ = false; hide(); app_->pauseStart(); release();
        } else if (kind_ == NOTE) { hide(); release(); }
        return true;
    }

public:
    OwlPauseUi() : app_(0), pg_(0), kind_(NONE), count_(0), noteGen_(0), off_(false), held_(false), holdNote_(false) { memset(&m_, 0, sizeof m_); m_.sock = -1; }

    /* holdNote: a full-screen app waits for Continue before it draws; a menu app keeps running under the note */
    void init(App *a, const OwlPausePage &p, bool holdNote) {
        const bool first = app_ == 0;
        app_ = a; pg_ = &p; holdNote_ = holdNote;
        { Action b; b.m_obj = this; b.m_exec = &Action::template execImpl<OwlPauseUi, &OwlPauseUi::onButton>; app_->addHandler((unsigned)OWP_A_KEY, b); }
        if (first && owp_load(&m_)) tell(T_NORMAL, 1u, STEP_MS);
        { int pp, n; owp_ram_read(&pp, &count_, &n); }
        off_ = owl_paused() != 0; held_ = false; kind_ = NONE;
        if (off_) show(PAUSED);
    }
    bool off() const { return off_; }
    bool covering() const { return kind_ != NONE; }

    /* the main page was shown / entered / left; true = the app must not start anything for it now */
    bool hold(bool vis, bool entered) {
        const bool now = owl_paused() != 0;
        if (!vis) { if (kind_ == NOTE) hide(); if (!held_) return false; held_ = false; return true; }
        if (now != off_) {                                       /* resumed from another app, or the marker decided after us */
            off_ = now;
            if (now) { int pp, n; owp_ram_read(&pp, &count_, &n); show(PAUSED); } else { hide(); app_->pauseStart(); }
        }
        if (off_) { held_ = true; return true; }
        if (entered && kind_ == NONE && owp_take_note()) { show(NOTE); tell(T_NOTE, ++noteGen_, NOTE_MS); if (holdNote_) held_ = true; }
        return held_;
    }
    bool message(unsigned key, const bmw::Parcel &d) {
        unsigned what = 0, arg = 0;
        if (key != msgKey()) return false;
        if (!d.readUInt32(what) || !d.readUInt32(arg)) return true;
        if (what == T_NORMAL) {                                  /* six steps of ten seconds; nothing sleeps meanwhile */
            if (arg < (unsigned)STEPS) tell(T_NORMAL, arg + 1u, STEP_MS); else owp_normal_start(&m_);
        } else if (what == T_NOTE && arg == noteGen_ && kind_ == NOTE) { hide(); release(); }
        return true;
    }
    void finalize() { owp_finalize(&m_); }
    void destroy() { owp_join(&m_); }
};

#endif
