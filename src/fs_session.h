/* Contains code from ID6 Apps (github.com/inotbarnacle/ID6_apps_prerelease), MIT licence, Copyright (c) 2026 ID6 Apps contributors.
 * Full notice: THIRD-PARTY-NOTICES.md. Adapted for OwlDrive. */
#ifndef FS_SESSION_H
#define FS_SESSION_H
/* FsSession - plugin side of the V2 full-screen apps (the project notes 7). Starts the shared renderer `fsrender`
 * from the plugin's own folder with a pipe on its stdin and sends it fs_state frames. Adapted from upstream
 * iDriveDeck v0.7.19 `surface_session.h` (MIT): same spawn recipe (QNX spawn(), inherited fds, signal reset,
 * read end kept until the child is reaped so a dead renderer cannot raise SIGPIPE inside HmiMain3D).
 * Differences: our frame (fs_state, 2736 bytes since the Dyno Owl pages of 2026-12-21) is larger than PIPE_BUF, so a short non-blocking write is
 * finished with a bounded retry; the panel size comes from screen.txt beside fsrender (written by the installer:
 * "1280 480" or "1920 720"), 1440x540 without it. Header-only, C++98. */
#include "fs_state.h"
#include "owl_pause.h"
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <spawn.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

class FsSession {
    int sender_, reader_;
    pid_t process_;
    fs_state last_;
    unsigned long lastMs_;
    bool has_;

    static unsigned long nowMs() { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t);
                                   return (unsigned long)t.tv_sec * 1000ul + (unsigned long)(t.tv_nsec / 1000000l); }
    void reap() {
        if (process_ <= 0) return;
        const pid_t r = waitpid(process_, 0, WNOHANG);
        if (r == process_ || (r < 0 && errno == ECHILD)) { process_ = -1; closeChannel(); }
    }
    void closeChannel() {
        has_ = false;
        if (sender_ >= 0) { close(sender_); sender_ = -1; }
        if (reader_ >= 0) { close(reader_); reader_ = -1; }
    }
    bool open(const char *root) {
        reap();
        if (sender_ >= 0) return true;
        if (process_ > 0) return false;                       /* old renderer still exiting */
        if (owl_paused()) return false;                        /* the drawing program is paused too (package 34) */
        char path[200]; snprintf(path, sizeof path, "%s/fsrender", root);
        chmod(path, 0755);                                     /* installed by file copy: make sure it can run */
        int fd[2];
        if (pipe(fd) < 0) return false;
        bool ok = fcntl(fd[1], F_SETFL, O_NONBLOCK) == 0 && fcntl(fd[1], F_SETFD, FD_CLOEXEC) == 0;
#ifdef __QNX__
        if (ok) {
            const int null = ::open("/dev/null", O_RDWR);
            if (null >= 0) {
                int fds[] = {fd[0], null, null};
                struct inheritance inh; memset(&inh, 0, sizeof inh);
                inh.flags = SPAWN_SETSIGDEF | SPAWN_SETSIGMASK;
                sigfillset(&inh.sigdefault); sigemptyset(&inh.sigmask);
                char libs[] = "LD_LIBRARY_PATH=/opt/hmi/lib:/opt/sys/lib:/lib:/usr/lib:/boot/lib";
                char w[8] = "1440", h[8] = "540";
                { char sp[220]; snprintf(sp, sizeof sp, "%s/screen.txt", root);
                  FILE *fp = fopen(sp, "r");
                  if (fp) { int a = 0, b = 0;
                            if (fscanf(fp, "%d %d", &a, &b) == 2 && ((a == 1280 && b == 480) || (a == 1920 && b == 720))) {
                                snprintf(w, sizeof w, "%d", a); snprintf(h, sizeof h, "%d", b); }
                            fclose(fp); } }
                char *env[] = {libs, 0};
                char *argv[] = {path, w, h, 0};
                process_ = spawn(path, 3, fds, &inh, argv, env);
                close(null);
            }
        }
#else
        (void)ok;
#endif
        if (process_ < 0) { close(fd[0]); close(fd[1]); return false; }
        reader_ = fd[0]; fcntl(reader_, F_SETFD, FD_CLOEXEC);
        sender_ = fd[1];
        return true;
    }

public:
    FsSession() : sender_(-1), reader_(-1), process_(-1), lastMs_(0), has_(false) {}
    ~FsSession() { closeChannel(); }

    /* Show / refresh the page. Call from the UI tick while the app's page is visible. Unchanged frames are
     * re-sent every 200 ms as a keep-alive (the renderer exits after 1 s of silence). Returns false while the
     * renderer is not available (the plain RHMI page underneath stays usable). */
    bool send(const char *root, const fs_state &st) {
        if (!open(root)) return false;
        unsigned long now = nowMs();
        if (has_ && !memcmp(&last_, &st, sizeof st) && now - lastMs_ < 200ul) return true;
        const char *p = reinterpret_cast<const char *>(&st);
        size_t done = 0; int spins = 0;
        while (done < sizeof st) {
            ssize_t n = write(sender_, p + done, sizeof st - done);
            if (n > 0) { done += (size_t)n; continue; }
            if (n < 0 && (errno == EAGAIN || errno == EINTR)) {
                if (!done) return true;                        /* pipe full, nothing sent: skip this frame */
                if (++spins > 20) break;                       /* half a frame stuck: give up on this renderer */
                struct timespec nap = {0, 1000000}; nanosleep(&nap, 0);
                continue;
            }
            break;
        }
        if (done != sizeof st) { closeChannel(); return false; }
        last_ = st; lastMs_ = now; has_ = true;
        return true;
    }
    /* Release the screen: tell the renderer to exit and drop the pipe. */
    void hide() {
        if (sender_ >= 0) { fs_state bye; memset(&bye, 0, sizeof bye); bye.magic = FS_MAGIC; bye.flags = FS_FLAG_HIDE;
                            ssize_t n = write(sender_, &bye, sizeof bye); (void)n; }
        reap();
        if (sender_ >= 0) { close(sender_); sender_ = -1; }    /* keep reader_ until the child is reaped */
        has_ = false;
    }
    void tick() { reap(); }
};

#endif
