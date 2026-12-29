/* owl_pause_test_main.c - host tests of the self-pause (package 34). A "start" of iDrive is a real process (fork) that runs the
 * real code of owl_pause.h with twenty plugins, so the port, the process id, the helper threads and the files are the real thing;
 * only the 60 s are not waited for: the test calls owp_normal_start itself. BMW's own counter is simulated beside it.
 * Usage: owl_pause_test <scratch folder> */
#define OWP_TEST
#include "owl_pause.h"
#include <sys/wait.h>

static int fails, checks; static char F[300], RAM[300];
#define CHECK(c, ...) do { ++checks; if (!(c)) { ++fails; printf("  FAIL %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)
enum { NP = 20 };
enum { SHORT = 0, NORMAL, FINAL };              /* how a start ends: crash before 60 s, after 60 s, orderly closing before 60 s */
typedef struct { int paused, count, note, writes, others, markers, resumed; } rep;

static void put(const char *p, const void *b, size_t n) { int fd = open(p, O_WRONLY | O_CREAT | O_TRUNC, 0644); if (fd >= 0) { ssize_t k = write(fd, b, n); (void)k; close(fd); } }
static int state(int *note) { int c, n; if (!owp_read(&c, &n, 0)) return -1; if (note) *note = n; return c; }
static void set(int c, int n) { owp_write(c, n); }
static void wipe(void) { chmod(F, 0644); unlink(F); rmdir(F); unlink(RAM); }

/* one start of iDrive. first = which plugin loads first; resume = the user presses RESUME; take = he opens an app (note) */
static rep start(int how, int first, int resume, int take) {
    rep r; int p[2], st; pid_t c;
    memset(&r, 0, sizeof r);
    if (pipe(p)) exit(2);
    fflush(stdout); c = fork();
    if (!c) {
        static owp_marker m[NP]; int i, mk = -1, n;
        owp_writes = 0; for (i = 0; i < NP; ++i) m[i].sock = -1;
        for (i = 0; i < NP; ++i) { const int k = (first + i) % NP; if (owp_load(&m[k])) { mk = k; ++r.markers; } if (i == 0) r.paused = owl_paused(); else if (owl_paused() != r.paused) ++r.others; }
        { int q; owp_ram_read(&q, &r.count, &r.note); }
        if (resume) r.resumed = owp_resume() && !owl_paused();
        if (take) { n = owp_take_note(); r.note = n * 2 + owp_take_note(); }
        if (mk >= 0) { owp_join(&m[mk]); if (how == NORMAL) { owp_normal_start(&m[mk]); owp_join(&m[mk]); } }
        if (how == FINAL) for (i = 0; i < NP; ++i) owp_finalize(&m[i]);
        r.writes = owp_writes;
        { ssize_t k = write(p[1], &r, sizeof r); (void)k; } _exit(0);
    }
    close(p[1]); if (read(p[0], &r, sizeof r) != (ssize_t)sizeof r) CHECK(0, "the start did not report"); close(p[0]); waitpid(c, &st, 0);
    CHECK(r.markers == 1 || r.markers == 0, "%d markers", r.markers); CHECK(!r.others, "plugins disagree"); CHECK(r.writes <= 3, "%d writes in one start", r.writes);
    return r;
}

static void t_record(void) {
    char b[40], g[25]; int c, n, i, k;
    printf("the record\n");
    for (c = 0; c <= 5; ++c) for (n = 0; n < 2; ++n) { int c2, n2; owp_encode(b, c, n); CHECK(strlen(b) == 24 && owp_decode(b, 24, &c2, &n2) && c2 == c && n2 == n, "round trip %d %d", c, n); }
    owp_encode(g, 3, 1); for (i = 0; i < 24; ++i) for (k = 0; k < 256; ++k) { int c2, n2; if ((char)k == g[i]) continue; memcpy(b, g, 24); b[i] = (char)k; CHECK(!owp_decode(b, 24, &c2, &n2) && !c2, "byte %d = %02X accepted", i, k); }
    for (i = 0; i < 40; ++i) if (i != 24) { int c2, n2; memset(b, '0', sizeof b); memcpy(b, g, 24); CHECK(!owp_decode(b, i, &c2, &n2), "length %d accepted", i); }
}
static void t_rule(void) {
    rep r; int i, n;
    printf("the rule\n");
    wipe();
    for (i = 0; i < 3; ++i) { r = start(SHORT, i, 0, 0); CHECK(!r.paused && r.count == i && r.writes == 1, "short start %d", i + 1); }
    CHECK(state(0) == 3, "counter %d", state(0)); r = start(NORMAL, 5, 0, 0); CHECK(r.paused && r.count == 3 && r.writes == 2 && state(&n) == 2 && n == 1, "fourth start is paused, then ends by itself: %d %d", r.paused, state(0));
    r = start(NORMAL, 0, 0, 1); CHECK(!r.paused && r.note == 2 && state(&n) == 1 && !n, "running again, said exactly once: %d", r.note); r = start(NORMAL, 0, 0, 1); CHECK(!r.paused && !r.note && state(0) == 0, "and forgotten");
    r = start(NORMAL, 0, 0, 0); CHECK(state(0) == 0 && r.writes == 2, "never below 0");
    /* the note is not lost when nobody opens an app before the start ends early; after a pause of 4 or 5 it comes only when it is over */
    set(4, 0); r = start(NORMAL, 0, 0, 0); CHECK(r.paused && state(&n) == 3 && !n, "from 4: still paused next time"); r = start(NORMAL, 0, 0, 0); CHECK(r.paused && state(&n) == 2 && n, "then over");
    set(5, 0); r = start(SHORT, 0, 1, 0); CHECK(r.paused && !r.resumed && state(0) == 5, "at five: no RESUME, never above 5"); CHECK(owp_normal_needed(3) == 1 && owp_normal_needed(4) == 2 && owp_normal_needed(5) == 3 && !owp_normal_needed(2), "normal starts needed");
    CHECK(strstr(owp_text_paused(3), "after one\nnormal start of iDrive, or now:") && strstr(owp_text_paused(4), "after two\nnormal starts") && strstr(owp_text_paused(5), "after three\nnormal starts of iDrive.") && !strstr(owp_text_paused(5), "now"), "texts");
    /* RESUME */
    set(3, 0); r = start(SHORT, 0, 1, 0); CHECK(r.paused && r.resumed && r.writes == 1 && state(0) == 4, "RESUME, then a crash: 4"); r = start(SHORT, 0, 1, 0); CHECK(r.paused && r.resumed && state(0) == 5, "again: 5"); r = start(SHORT, 0, 1, 0); CHECK(r.paused && !r.resumed, "no third time");
    set(3, 0); r = start(NORMAL, 0, 1, 0); CHECK(r.resumed && state(&n) == 2 && !n && r.writes == 2, "RESUME and a normal start: over, no note");
    /* two short + one normal, repeated: must reach the pause, not run away */
    wipe(); for (i = 0, n = 0; i < 12 && !n; ++i) { r = start(i % 3 == 2 ? NORMAL : SHORT, 0, 0, 0); if (r.paused) n = i + 1; } CHECK(n > 0 && n <= 6, "two short, one normal: paused at start %d", n); printf("  two short + one normal, repeated: paused at start %d\n", n);
    /* an orderly closing before 60 s counts neither way */
    set(2, 0); for (i = 0; i < 6; ++i) { r = start(FINAL, i, 0, 0); CHECK(!r.paused && state(0) == 2 && r.writes == 2, "short trip %d: %d", i, state(0)); } set(2, 1); start(FINAL, 0, 0, 0); CHECK(state(&n) == 2 && n, "the note survives a short trip");
}
static void t_doubt(void) {
    rep r; char b[64]; int i, n;
    printf("doubt = as if it did not exist\n");
    wipe(); r = start(NORMAL, 0, 0, 0); CHECK(!r.paused && state(0) == 0, "no file");
    for (i = 0; i < 24; ++i) { owp_encode(b, 3, 0); put(F, b, (size_t)i); r = start(SHORT, 0, 0, 0); CHECK(!r.paused && r.count == 0 && state(0) == 1, "cut after %d bytes: %d", i, state(0)); }
    memset(b, 'x', sizeof b); owp_encode(b, 4, 0); put(F, b, 60); r = start(SHORT, 0, 0, 0); CHECK(!r.paused && state(0) == 1, "too long, and repaired"); { struct stat st; stat(F, &st); CHECK(st.st_size == 24, "size %ld", (long)st.st_size); }
    /* power cut inside either of the two writes */
    for (i = 0; i <= 24; ++i) { set(2, 0); owp_cut = i; r = start(SHORT, 0, 0, 0); owp_cut = -1; n = state(0); CHECK(n == -1 || n == 2 || n == 3 || n == 0, "cut mark at %d: %d", i, n); r = start(SHORT, 0, 0, 0); CHECK(r.paused == (n == 3), "after the cut at %d", i); }
    for (i = 0; i <= 24; ++i) { set(3, 0); owp_cut = i; start(NORMAL, 0, 0, 0); owp_cut = -1; r = start(SHORT, 0, 0, 0); CHECK(r.count <= 4 && (!r.paused || r.count >= 3), "cut end at %d", i); }
    /* read-only, or the path is a folder, or the folder is missing: never pauses */
    if (getuid() == 0) {      /* root ignores file modes: make it unwritable another way */
        wipe(); mkdir(F, 0755); for (i = 0; i < 5; ++i) { r = start(SHORT, 0, 0, 0); CHECK(!r.paused && !r.count, "cannot write"); } rmdir(F);
    }
    { const char *old = getenv("OWLPAUSE_FILE"); char keep[300]; strcpy(keep, old); setenv("OWLPAUSE_FILE", "/nonexistent/x/owlpause.state", 1); for (i = 0; i < 5; ++i) { r = start(SHORT, 0, 0, 0); CHECK(!r.paused, "no folder"); } setenv("OWLPAUSE_FILE", keep, 1); }
    { char cmd[700]; set(4, 0); snprintf(cmd, sizeof cmd, "chattr +i '%s' 2>/dev/null", F); if (system(cmd) == 0) { r = start(SHORT, 0, 0, 0); CHECK(!r.paused && r.count == 4, "a read-only file that says 4: a pause nobody could end must not start"); snprintf(cmd, sizeof cmd, "chattr -i '%s'", F); CHECK(system(cmd) == 0, "chattr"); } else printf("  (read-only file: not testable on this file system)\n"); }
    /* RAM file: unwritable, damaged, from another process */
    { char keep[300]; strcpy(keep, RAM); set(5, 0); setenv("OWLPAUSE_RAM", "/nonexistent/owl_pause", 1); r = start(SHORT, 0, 0, 0); CHECK(!r.paused, "the decision cannot be published"); setenv("OWLPAUSE_RAM", keep, 1); }
    put(RAM, "OWLP1 0000999999 1 3 0\n", 23); CHECK(!owl_paused(), "left over from a process that is gone"); put(RAM, "OWLP1 0000000000 1 3 0\n", 23); CHECK(!owl_paused(), "process 0"); put(RAM, "OWLP1 00000", 11); CHECK(!owl_paused(), "half"); put(RAM, "", 0); CHECK(!owl_paused(), "empty"); unlink(RAM); CHECK(!owl_paused(), "none");
    snprintf(b, sizeof b, "OWLP1 %010u 1 3 0\n", (unsigned)getppid()); put(RAM, b, 23); CHECK(owl_paused(), "another program (the link program) sees the pause of the running HMI"); unlink(RAM);
    {   /* package 35: the marker is never read or written through a link, a second name is no reason to refuse (QNX /tmp) */
        char other[320], good[40]; struct stat st; int q, c2, n2;
        snprintf(other, sizeof other, "%s.other", RAM); snprintf(good, sizeof good, "OWLP1 %010u 1 3 0\n", (unsigned)getpid());
        unlink(RAM); put(other, good, 23); CHECK(symlink(other, RAM) == 0, "symlink made");
        CHECK(!owl_paused() && !owp_ram_read(&q, &c2, &n2), "a link that points to a valid marker is not read");
        CHECK(!owp_ram_write(1, 3, 0), "nothing is written through a link"); { char rb[24] = {0}; int f = open(other, O_RDONLY); (void)!read(f, rb, 23); close(f); CHECK(!memcmp(rb, good, 23), "the file behind the link is untouched"); }
        unlink(RAM); unlink(other); CHECK(symlink("/nonexistent/owl_pause_target", RAM) == 0, "dangling link made");
        CHECK(!owp_ram_write(1, 3, 0) && lstat("/nonexistent/owl_pause_target", &st) != 0, "a dangling link creates nothing");
        unlink(RAM); put(other, good, 23); CHECK(link(other, RAM) == 0, "second name made");
        CHECK(owl_paused() && owp_ram_write(0, 3, 0) && !owl_paused(), "a file with a second name works as a plain file: the head unit's /tmp reports 2 links for every file");
        unlink(RAM); unlink(other); mkdir(RAM, 0755); CHECK(!owl_paused() && !owp_ram_write(1, 3, 0), "a folder in its place"); rmdir(RAM);
        CHECK(owp_ram_write(1, 3, 0) && owl_paused() && owp_ram_write(0, 3, 0) && !owl_paused(), "a plain file still works: made new, then written in place");
        unlink(RAM);
    }
    /* the port is taken by something else: never pauses */
    { int s = socket(AF_INET, SOCK_DGRAM, 0); struct sockaddr_in a; memset(&a, 0, sizeof a); a.sin_family = AF_INET; a.sin_port = htons((unsigned short)owp_port()); a.sin_addr.s_addr = htonl(0x7f000001u); CHECK(bind(s, (struct sockaddr *)&a, sizeof a) == 0, "bind"); set(4, 0); unlink(RAM); r = start(SHORT, 0, 0, 0); CHECK(!r.paused && !r.markers && !r.writes && state(0) == 4, "port taken"); close(s); }
    /* the installer resets the counter while a start is running: the 60 s mark must not bring the old number back */
    { int c, m2; owp_marker m; memset(&m, 0, sizeof m); set(4, 0); owp_load(&m); owp_join(&m); CHECK(m.paused && state(0) == 5, "mark"); set(0, 0); owp_normal_start(&m); owp_join(&m); CHECK(owp_read(&c, &m2, 0) && c == 0, "reset kept: %d", c); if (m.sock >= 0) close(m.sock); unlink(RAM); }
}
/* every order of short and normal starts (length 9), beside BMW's counter: +5 for a bad one, -5 for a good one, action at 30 */
static void t_bmw(void) {
    static const int B0[4] = {0, 5, 10, 15}; int b0, s, top[4] = {0, 0, 0, 0}, topr[4] = {0, 0, 0, 0};
    printf("beside BMW's own crash counter (rule only, every order of twelve starts)\n");
    for (b0 = 0; b0 < 4; ++b0) for (s = 0; s < 1 << 12; ++s) {
        int res; for (res = 0; res < 2; ++res) {
            int c = 0, bm = B0[b0], i, used = 0;
            for (i = 0; i < 12; ++i) {
                const int paused = owp_is_pause(c), resume = res && paused && owp_can_resume(c) && used < 2; int crash = (s >> i) & 1;
                if (resume) ++used;
                if (paused && !resume) crash = 0;                    /* premise: our apps cause it, and they do not run */
                if (crash) { c = owp_short(c); bm += 5; } else { c = owp_normal(c); bm = bm > 5 ? bm - 5 : 0; }
                if (!res && bm > top[b0]) top[b0] = bm;
                if (res && bm > topr[b0]) topr[b0] = bm;
            }
        }
    }
    for (b0 = 0; b0 < 4; ++b0) printf("  BMW's counter begins at %2d: highest %d, with two RESUMEs that crash again %d (it acts at 30)\n", B0[b0], top[b0], topr[b0]);
    CHECK(top[0] <= 15 && top[2] <= 25 && topr[0] <= 25, "limits of the plan");
}

int main(int argc, char **argv) {
    if (argc < 2) return 2;
    snprintf(F, sizeof F, "%s/owlpause.state", argv[1]); snprintf(RAM, sizeof RAM, "%s/owl_pause", argv[1]);
    setenv("OWLPAUSE_FILE", F, 1); setenv("OWLPAUSE_RAM", RAM, 1); setenv("OWLPAUSE_PORT", "42992", 1);
    t_record(); t_rule(); t_doubt(); t_bmw(); wipe();
    printf("self-pause: %d/%d checks passed%s\n", checks - fails, checks, fails ? "  -- CHECK(S) FAILED" : "");
    return fails != 0;
}
