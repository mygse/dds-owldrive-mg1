#ifndef OWL_PAUSE_H
#define OWL_PAUSE_H
/* owl_pause.h - self-pause of the OwlDrive apps after repeated quick iDrive restarts (package 34, 2026-12-27; plan =
 * work/next_release_design/PLAN.md part B, user decisions = the project notes). Header-only C99 / C++98, integer-only.
 *
 * THE RULE. A start of BMW's screen process that ends within 60 s of loading our plugins counts one up, a normal start takes
 * ONE step off (never below 0, never above 5). At 3 or more the next start is PAUSED: the plugins show a notice and start
 * nothing. RESUME starts the apps in the running start; it does not touch the counter. At 5 there is no RESUME.
 *
 * WHO WRITES. All our plugins live in one process. The first one that binds UDP 127.0.0.1:42882 is the marker (the method of
 * hsfz_bridge_prewarm, port 42881). It reads the counter file, decides, and publishes the decision in RAM (/tmp/owl_pause,
 * with the process id). A helper thread writes the +1; BMW's screen thread never waits for the flash. After 60 s a posted
 * message lets the helper take the +1 back and one step more. So a start writes the file twice at most (RESUME: RAM only).
 *
 * DOUBT = BEHAVE AS IF THIS FILE DID NOT EXIST: missing, damaged or read-only counter file, no RAM file, process id that does
 * not run any more, failed bind, no message after 60 s ... never pause because of it, never wait, never loop, never restart
 * anything. No clock is read. BMW's own files are never opened here. */
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

enum { OWP_LIMIT = 3, OWP_MAX = 5, OWP_LEN = 24, OWP_RAM_LEN = 23, OWP_PORT = 42882, OWP_HOLD_S = 60 };

static inline const char *owp_file(void) {              /* outside Plugins: survives a reinstall of the apps */
#ifndef __QNX__
    const char *e = getenv("OWLPAUSE_FILE"); if (e) return e;      /* host tests */
#endif
    return "/var/opt/hmi/data/ID5/owlpause.state";
}
static inline const char *owp_ram(void) {
#ifndef __QNX__
    const char *e = getenv("OWLPAUSE_RAM"); if (e) return e;
#endif
    return "/tmp/owl_pause";
}
static inline unsigned owp_port(void) {
#ifndef __QNX__
    const char *e = getenv("OWLPAUSE_PORT"); if (e && atoi(e) > 0) return (unsigned)atoi(e);
#endif
    return OWP_PORT;
}

/* ---- the rule, as plain functions ---- */
static inline int owp_is_pause(int count)  { return count >= OWP_LIMIT; }
static inline int owp_can_resume(int count){ return count < OWP_MAX; }
static inline int owp_short(int count)     { return count >= OWP_MAX ? OWP_MAX : count + 1; }        /* written at load, stays when the start ends early */
static inline int owp_normal(int count)    { return count > 0 ? count - 1 : 0; }                     /* written after 60 s */
static inline int owp_normal_needed(int count) { return count >= OWP_LIMIT ? count - OWP_LIMIT + 1 : 0; }  /* normal starts until the pause ends */
/* 1 = tell the user at the next start that the pause has ended by itself */
static inline int owp_note_next(int count, int resumed) { return owp_is_pause(count) && !owp_is_pause(owp_normal(count)) && !resumed; }

/* ---- the notice (approved designs 19, 20, 22): one line of the text = one line on the page, at most 1200 px ---- */
static inline const char *owp_text_paused(int count) {
    if (count >= 5) return "Our apps are paused.\niDrive restarted several times, each time\nwithin a minute. They start again after three\nnormal starts of iDrive.";
    if (count == 4) return "Our apps are paused.\niDrive restarted several times, each time\nwithin a minute. They start again after two\nnormal starts of iDrive, or now:";
    return "Our apps are paused.\niDrive restarted several times, each time\nwithin a minute. They start again after one\nnormal start of iDrive, or now:";
}
static inline const char *owp_text_note(void) {
    return "Our apps are running again.\nThey were paused after several quick iDrive restarts.\nThe last start was normal.";
}

/* ---- the 24-byte record: "OWLPAUSE01 c n ssssssss\n", s = FNV-1a over the first 15 bytes ---- */
static inline unsigned owp_sum(const char *b, unsigned n) {
    unsigned h = 2166136261u, i;
    for (i = 0; i < n; ++i) { h ^= (unsigned char)b[i]; h *= 16777619u; }
    return h & 0xFFFFFFFFu;
}
static inline void owp_encode(char out[OWP_LEN + 1], int count, int note) {
    static const char HEX[] = "0123456789ABCDEF"; unsigned s; int i;
    memcpy(out, "OWLPAUSE01 0 0 ", 15);
    out[11] = (char)('0' + (count < 0 ? 0 : count > OWP_MAX ? OWP_MAX : count)); out[13] = note ? '1' : '0';
    s = owp_sum(out, 15);
    for (i = 0; i < 8; ++i) out[15 + i] = HEX[(s >> (28 - 4 * i)) & 15u];
    out[23] = '\n'; out[24] = 0;
}
static inline int owp_decode(const char *b, long n, int *count, int *note) {
    char want[OWP_LEN + 1];
    *count = 0; *note = 0;
    if (n != OWP_LEN || b[11] < '0' || b[11] > '0' + OWP_MAX || (b[13] != '0' && b[13] != '1')) return 0;
    owp_encode(want, b[11] - '0', b[13] == '1');
    if (memcmp(want, b, OWP_LEN)) return 0;
    *count = b[11] - '0'; *note = b[13] == '1';
    return 1;
}
/* *writable = the file could be opened for writing (a pause that can never be ended must not start) */
static inline int owp_read(int *count, int *note, int *writable) {
    char b[OWP_LEN + 8]; long n = 0; ssize_t k; int fd = open(owp_file(), O_RDWR);
    *count = 0; *note = 0; if (writable) *writable = fd >= 0;
    if (fd < 0) fd = open(owp_file(), O_RDONLY);
    if (fd < 0) return 0;
    while (n < (long)sizeof b && (k = read(fd, b + n, sizeof b - (size_t)n)) > 0) n += k;
    close(fd);
    return owp_decode(b, n, count, note);
}
#ifdef OWP_TEST
static int owp_writes, owp_cut = -1;      /* tests: number of writes; cut = write only that many bytes ("power cut") */
#endif
static inline int owp_write(int count, int note) {
    char b[OWP_LEN + 1]; struct stat st; int ok, fd; size_t len = OWP_LEN;
    owp_encode(b, count, note);
    fd = open(owp_file(), O_WRONLY | O_CREAT, 0644);              /* in place, no truncation: one fixed block, nothing grows */
    if (fd < 0) return 0;
#ifdef OWP_TEST
    ++owp_writes; if (owp_cut >= 0) len = (size_t)owp_cut;
#endif
    ok = write(fd, b, len) == (ssize_t)len;
    if (ok && fstat(fd, &st) == 0 && st.st_size > OWP_LEN) ok = ftruncate(fd, OWP_LEN) == 0;
    fsync(fd); close(fd);
    return ok;
}

/* ---- the decision of this start, in RAM: "OWLP1 pppppppppp s c n\n" (s 1 = paused, c = counter at load, n 1 = note waiting) ---- */
/* Opens the marker without ever going through a link (package 35). QNX 6.5 has no O_NOFOLLOW, so: look at the name itself
 * (lstat), open it, and require that the open file is the very object lstat saw. A new file is made with O_EXCL, which never
 * follows a link. A link or a folder is refused: then nobody pauses (write) / nobody is paused (read). */
static inline int owp_ram_open(int wr) {
    const char *p = owp_ram(); int tries;
    for (tries = 0; tries < 2; ++tries) {
        struct stat a, b; int fd;
        if (lstat(p, &a) != 0) {
            if (!wr || errno != ENOENT) return -1;
            fd = open(p, O_WRONLY | O_CREAT | O_EXCL, 0644);
            if (fd >= 0) return fd;
            if (errno != EEXIST) return -1;
            continue;                                                /* another plugin made it just now: take that one */
        }
        if (S_ISLNK(a.st_mode) || S_ISDIR(a.st_mode)) return -1;      /* no link-count test: QNX reports 2 links for an ordinary object in /tmp (= /dev/shmem), seen in the HMI emulator 2026-12-28; that test switched the pause off (package 35) */
        fd = open(p, wr ? O_WRONLY : O_RDONLY);
        if (fd < 0) return -1;
        if (fstat(fd, &b) != 0 || b.st_dev != a.st_dev || b.st_ino != a.st_ino || S_ISDIR(b.st_mode)) { close(fd); return -1; }
        return fd;
    }
    return -1;
}
static inline int owp_ram_write(int paused, int count, int note) {
    char b[40]; int fd, ok;
    snprintf(b, sizeof b, "OWLP1 %010u %d %d %d\n", (unsigned)getpid(), paused ? 1 : 0, count, note ? 1 : 0);
    fd = owp_ram_open(1);
    if (fd < 0) return 0;
    ok = write(fd, b, OWP_RAM_LEN) == OWP_RAM_LEN;
    close(fd);
    return ok;
}
/* 1 = readable and written by a process that still runs */
static inline int owp_ram_read(int *paused, int *count, int *note) {
    char b[OWP_RAM_LEN + 1]; ssize_t n; int fd = owp_ram_open(0), i; unsigned pid = 0;
    *paused = *count = *note = 0;
    if (fd < 0) return 0;
    n = read(fd, b, OWP_RAM_LEN); close(fd);
    if (n != OWP_RAM_LEN || memcmp(b, "OWLP1 ", 6) || b[16] != ' ' || b[18] != ' ' || b[20] != ' ' || b[22] != '\n') return 0;
    for (i = 6; i < 16; ++i) { if (b[i] < '0' || b[i] > '9') return 0; pid = pid * 10u + (unsigned)(b[i] - '0'); }
    if (b[17] < '0' || b[17] > '1' || b[19] < '0' || b[19] > '0' + OWP_MAX || b[21] < '0' || b[21] > '1') return 0;
    if (!pid || pid > 0x7FFFFFFFu) return 0;
    if ((pid_t)pid != getpid() && kill((pid_t)pid, 0) != 0 && errno != EPERM) return 0;       /* left over from a process that is gone */
    *paused = b[17] == '1'; *count = b[19] - '0'; *note = b[21] == '1';
    return 1;
}
/* THE question every program asks before it starts something. Doubt = 0. */
static inline int owl_paused(void) { int p, c, n; return owp_ram_read(&p, &c, &n) && p; }
/* RESUME: 1 = the apps may start now */
static inline int owp_resume(void) {
    int p, c, n;
    if (!owp_ram_read(&p, &c, &n) || !p) return 1;
    if (!owp_can_resume(c)) return 0;
    return owp_ram_write(0, c, 0);
}
/* 1 = this caller shows the "running again" note (once per start, first app opened) */
static inline int owp_take_note(void) {
    int p, c, n;
    if (!owp_ram_read(&p, &c, &n) || p || !n) return 0;
    owp_ram_write(0, c, 0);
    return 1;
}

/* ---- the marker ---- */
typedef struct { int state; int sock; int count, note, paused; pthread_t th; int th_on; } owp_marker;
enum { OWP_ST_NEW = 0, OWP_ST_OTHER, OWP_ST_MARKED, OWP_ST_DONE };        /* OTHER: another plugin is the marker */

static inline void *owp_th_mark(void *a) {
    owp_marker *m = (owp_marker *)a;
    if (!owp_write(owp_short(m->count), 0) && m->paused) owp_ram_write(0, m->count, 0);     /* cannot count: then no pause either */
    return 0;
}
static inline void *owp_th_normal(void *a) {
    owp_marker *m = (owp_marker *)a; int p = 0, c = 0, n = 0, fc, fn, valid;
    const int resumed = m->paused && !(owp_ram_read(&p, &c, &n) && p);
    valid = owp_read(&fc, &fn, 0);
    if (valid && (fc != owp_short(m->count) || fn)) return 0;                     /* not our mark any more: the installer reset it */
    owp_write(owp_normal(m->count), owp_note_next(m->count, resumed));
    return 0;
}
static inline void owp_join(owp_marker *m) { if (m->th_on) { pthread_join(m->th, 0); m->th_on = 0; } }

/* Every plugin, once, at load. Returns 1 when this plugin is the marker (it then calls owp_normal_start after 60 s). */
static inline int owp_load(owp_marker *m) {
    struct sockaddr_in a; int writable = 0;
    if (m->state != OWP_ST_NEW) return 0;
    m->state = OWP_ST_OTHER;
    m->sock = socket(AF_INET, SOCK_DGRAM, 0);
    if (m->sock < 0) return 0;
    fcntl(m->sock, F_SETFD, FD_CLOEXEC);
    memset(&a, 0, sizeof a); a.sin_family = AF_INET; a.sin_port = htons((uint16_t)owp_port()); a.sin_addr.s_addr = htonl(0x7f000001u);
    if (bind(m->sock, (struct sockaddr *)&a, sizeof a) < 0) { close(m->sock); m->sock = -1; return 0; }
    /* the lock is held for the life of the process: it disappears with it, nothing stale is left after a crash */
    owp_read(&m->count, &m->note, &writable);
    m->paused = owp_is_pause(m->count) && writable;
    if (!owp_ram_write(m->paused, m->count, m->note && !m->paused)) m->paused = 0;            /* cannot publish it: nobody pauses */
    m->state = OWP_ST_MARKED;
    if (pthread_create(&m->th, 0, owp_th_mark, m) == 0) m->th_on = 1;
    return 1;
}
/* the start has lasted 60 s */
static inline void owp_normal_start(owp_marker *m) {
    if (m->state != OWP_ST_MARKED) return;
    owp_join(m); m->state = OWP_ST_DONE;
    if (pthread_create(&m->th, 0, owp_th_normal, m) == 0) m->th_on = 1;
}
/* the plugin is closed in an orderly way. Before the 60 s: this start counts neither way (a short trip is no crash). */
static inline void owp_finalize(owp_marker *m) {
    owp_join(m);
    if (m->state == OWP_ST_MARKED) {
        int p, c, n = 0, fc, fn;
        m->state = OWP_ST_DONE;
        if (!owp_ram_read(&p, &c, &n)) n = 0;
        if (owp_read(&fc, &fn, 0) && fc == owp_short(m->count) && !fn) owp_write(m->count, n);
    }
}
#endif
