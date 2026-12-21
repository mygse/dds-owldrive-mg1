/* Host test driver for Tuning Owl on the shared reader (package 29, 2026-12-20). Replaces the driver of the old
 * poller (tuning_poll_run, no longer used by the apps; previous driver = tuning_test_main.c.pre_owl).
 * Runs owl_read on a thread against the python mock gateway (tools/test_owl_read_gateway.py, driven by
 * tools/test_tuning_owl_gateway.py) with the request masks the PLUGINS compute (tr_want over the rows), then prints
 * tr_fill() of every catalogue entry and the knock-page cells, so the harness checks what the pages would show.
 *   args (as test_owl_read_gateway.run passes them): --host H --port P --secs S --want M --want-tgt M --extras M
 *                                                   [--reset-at S]   (--want2 / --switch-at are ignored)
 *   env TUNING_ROWS = "all" (every catalogue entry) or a comma list of catalogue numbers: the rows of the page;
 *                     their tr_want() masks are OR-ed with --want / --want-tgt / --extras.
 *   env TUNING_PROBE = 1: run the one-shot DID probe (tuning_debug_report) instead and print its report.
 * Output lines "pre" / "fin": connected=, want=, wtgt=, ext=, per entry i: s<i> h<i> to<i> t<i> ao<i> a<i> se<i>
 * lo<i> hi<i> sc<i>, per cylinder c (1..8): kc<c> mc<c> kl<c> kh<c>. Host only (gcc + pthread). */
#include "tuning_data.h"
#include "tuning_rows.h"
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static owl_frame F;
static volatile sig_atomic_t run = 1, reset_req = 0;
static volatile unsigned want, want_tgt, extras;
static char HOST[64]; static unsigned PORT;

static void *th(void *a) { (void)a; owl_read_run(HOST, PORT, &F, &run, &want, &want_tgt, &extras, &reset_req); return 0; }

static void snap(const char *tag) {
    owl_frame c; unsigned i, s;
    do { s = F.seq; memcpy(&c, (const void *)&F, sizeof c); } while ((s & 1u) || s != F.seq);   /* seqlock read */
    printf("%s connected=%d want=%u wtgt=%u ext=%u ncyl=%d rate=%d\n", tag, c.connected, want, want_tgt, extras, c.ncyl, c.rate_x10);
    for (i = 0; i < (unsigned)TR_CAT; ++i) {
        tr_row r; tr_fill(i, &c, &r);
        printf("%s s%u=%d h%u=%d to%u=%d t%u=%d ao%u=%d a%u=%d se%u=%d lo%u=%d hi%u=%d sc%u=%d\n", tag,
               i, r.show, i, r.hasT, i, r.tgtOk, i, r.tgt, i, r.actOk, i, r.act, i, r.seen, i, r.lo, i, r.hi, i, r.scale);
    }
    printf("%s", tag);
    for (i = 0; i < 8u; ++i) { int k, m, lo, hi; tr_knock_cell(&c, i, &k, &m, &lo, &hi);
                               printf(" kc%u=%d mc%u=%d kl%u=%d kh%u=%d", i + 1, k, i + 1, m, i + 1, lo, i + 1, hi); }
    printf("\n");
    fflush(stdout);
}

static unsigned num(const char *s) { return (unsigned)strtoul(s, 0, 0); }

int main(int argc, char **argv) {
    const char *host = "127.0.0.1", *rows = getenv("TUNING_ROWS"), *probe = getenv("TUNING_PROBE");
    unsigned port = 0, secs = 4, reset_at = 0, w = 0, wt = 0, x = 0; int i;
    pthread_t t;
    for (i = 1; i < argc; ++i) {
        if      (!strcmp(argv[i], "--host") && i + 1 < argc) host = argv[++i];
        else if (!strcmp(argv[i], "--port") && i + 1 < argc) port = num(argv[++i]);
        else if (!strcmp(argv[i], "--secs") && i + 1 < argc) secs = num(argv[++i]);
        else if (!strcmp(argv[i], "--reset-at") && i + 1 < argc) reset_at = num(argv[++i]);
        else if (!strcmp(argv[i], "--want") && i + 1 < argc) w = num(argv[++i]);
        else if (!strcmp(argv[i], "--want-tgt") && i + 1 < argc) wt = num(argv[++i]);
        else if (!strcmp(argv[i], "--extras") && i + 1 < argc) x = num(argv[++i]);
    }
    if (rows && rows[0]) {                                   /* the page's rows -> masks, exactly as the plugins do */
        unsigned char list[TR_CAT]; unsigned n = 0;
        if (!strcmp(rows, "all")) { for (n = 0; n < (unsigned)TR_CAT; ++n) list[n] = (unsigned char)n; }
        else { const char *p = rows; while (*p && n < (unsigned)TR_CAT) { list[n++] = (unsigned char)strtoul(p, (char **)&p, 10); if (*p == ',') ++p; } }
        tr_want(list, n, &w, &wt, &x);
    }
    want = w; want_tgt = wt; extras = x;
    strncpy(HOST, host, sizeof HOST - 1); PORT = port;
    if (!port) { printf("fin want=%u wtgt=%u ext=%u\n", want, want_tgt, extras); return 0; }   /* masks only */
    if (probe && probe[0] == '1') {                          /* the at-car DID probe against the mock */
        static char buf[4096]; buf[0] = 0;                   /* the apps' buffer size: the report must fit */
        printf("probe rc=%d\n", tuning_debug_report(HOST, PORT, buf, sizeof buf, &run));
        fputs(buf, stdout);
        return 0;
    }
    memset(&F, 0, sizeof F);
    if (pthread_create(&t, 0, th, 0)) { puts("thread fail"); return 1; }
    { unsigned el = 0;
      while (el < secs) { sleep(1); ++el; if (reset_at && el == reset_at) { snap("pre"); reset_req++; } } }
    run = 0; pthread_join(t, 0);
    snap("fin");
    return 0;
}
