#ifndef LIGHT_SESSION_H
#define LIGHT_SESSION_H
/* LightSession - plugin side of `lightworker`: starts it from the plugin's folder with a pipe in each direction, sends
 * lw_intent messages, takes the newest lw_snap. Same spawn recipe as fs_session.h (adapted there from ID6 Apps, MIT, see
 * THIRD-PARTY-NOTICES.md). Nothing here ever waits: closing the pipe is the whole goodbye, the worker then releases the
 * lamps and exits by itself. Our copy of the pipe's read end stays open so a dead worker cannot raise SIGPIPE in the HMI. */
#include "owl_pause.h"
#include "light_ipc.h"
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <spawn.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <time.h>
#include <unistd.h>

class LightSession {
    int to_, toRead_, from_;
    unsigned char buf_[sizeof(lw_snap)];
    unsigned have_;
    unsigned long startedMs_, sentMs_;
    lw_intent last_;
public:
    static unsigned long nowMs() { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t);
                                   return (unsigned long)t.tv_sec * 1000ul + (unsigned long)(t.tv_nsec / 1000000l); }
    LightSession() : to_(-1), toRead_(-1), from_(-1), have_(0), startedMs_(0), sentMs_(0) { memset(&last_, 0, sizeof last_); }
    ~LightSession() { stop(); }
    bool up() const { return to_ >= 0; }
    void stop() {
        if (to_ >= 0) close(to_);
        if (toRead_ >= 0) close(toRead_);
        if (from_ >= 0) close(from_);
        to_ = toRead_ = from_ = -1; have_ = 0;
    }
    bool start(const char *root, const char *host, unsigned port) {
        if (to_ >= 0) return true;
        if (owl_paused()) return false;                        /* self-pause (package 34) */
        const unsigned long now = nowMs();
        if (startedMs_ && now - startedMs_ < 2000ul) return false;       /* never more often than every 2 s */
        startedMs_ = now ? now : 1ul;
        char path[200], pt[12];
        snprintf(path, sizeof path, "%s/lightworker", root); snprintf(pt, sizeof pt, "%u", port);
        chmod(path, 0755);
        int a[2], b[2], child = -1;
        if (pipe(a) < 0) return false;
        if (pipe(b) < 0) { close(a[0]); close(a[1]); return false; }
        bool ok = true;
        for (int i = 0; i < 2; ++i) ok = fcntl(a[i], F_SETFD, FD_CLOEXEC) == 0 && fcntl(b[i], F_SETFD, FD_CLOEXEC) == 0 && ok;
        ok = ok && fcntl(a[1], F_SETFL, O_NONBLOCK) == 0 && fcntl(b[0], F_SETFL, O_NONBLOCK) == 0;
#ifdef __QNX__
        if (ok) {
            const int null = ::open("/dev/null", O_RDWR);
            if (null >= 0) {
                int fds[] = {a[0], b[1], null};
                struct inheritance inh; memset(&inh, 0, sizeof inh);
                inh.flags = SPAWN_SETSIGDEF | SPAWN_SETSIGMASK | SPAWN_NOZOMBIE;
                sigfillset(&inh.sigdefault); sigemptyset(&inh.sigmask);
                char libs[] = "LD_LIBRARY_PATH=/lib:/usr/lib:/boot/lib:/opt/sys/lib:/opt/car/lib";
                char h[20]; strncpy(h, host, sizeof h - 1); h[sizeof h - 1] = 0;
                char *env[] = {libs, 0}, *argv[] = {path, h, pt, 0};
                child = spawn(path, 3, fds, &inh, argv, env);
                close(null);
            }
        }
#else
        (void)host;
#endif
        close(b[1]);                                                     /* only the worker writes snapshots */
        if (!ok || child <= 0) { close(a[0]); close(a[1]); close(b[0]); return false; }
        to_ = a[1]; toRead_ = a[0]; from_ = b[0]; have_ = 0; sentMs_ = 0;
        return true;
    }
    /* unchanged messages are repeated every 250 ms: the worker releases the lamps when it hears nothing for 2 s */
    void send(const lw_intent &in) {
        if (to_ < 0) return;
        const unsigned long now = nowMs();
        lw_intent m = in; m.seq = last_.seq;
        if (sentMs_ && !memcmp(&m, &last_, sizeof m) && now - sentMs_ < 250ul) return;
        ++m.seq;
        const ssize_t k = write(to_, &m, sizeof m);
        if (k == (ssize_t)sizeof m) { last_ = m; sentMs_ = now ? now : 1ul; }
        else if (k < 0 && errno != EAGAIN && errno != EINTR) stop();
    }
    /* newest complete snapshot; false = none this time. A worker that is gone is noticed here (end of file). */
    bool receive(lw_snap *out) {
        bool got = false; int rounds = 0;
        while (from_ >= 0 && rounds++ < 64) {
            const ssize_t k = read(from_, buf_ + have_, sizeof buf_ - have_);
            if (k == 0) { stop(); break; }
            if (k < 0) { if (errno == EINTR) continue; if (errno != EAGAIN) stop(); break; }
            have_ += (unsigned)k;
            if (have_ < sizeof buf_) continue;
            have_ = 0;
            lw_snap s; memcpy(&s, buf_, sizeof s);
            if (s.magic != LW_MAGIC_S) { stop(); break; }
            *out = s; got = true;
        }
        return got;
    }
};
#endif
