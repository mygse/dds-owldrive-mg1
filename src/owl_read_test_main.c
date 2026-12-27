/* Host test driver for owl_read (package 29): runs the shared reader on a thread against the python mock gateway
 * (tools/test_owl_read_gateway.py) with the given request masks, optionally changes the wanted set or bumps the
 * reset counter part-way, then prints the frame for the harness to assert. Host only (gcc + pthread).
 *   --want M --want-tgt M --extras M --secs S [--reset-at S] [--want2 M --switch-at S]  (masks: decimal or 0x..)
 * Also self-checks the value catalogue (owl_values.c): every row filled, short names <= 9, ov_format / ov_step. */
#define _DEFAULT_SOURCE   /* usleep */
#include "owl_read.h"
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
    printf("%s connected=%d dme=%d fresh=%u tfresh=%u seen=%u rate=%d ncyl=%d cyl_absent=%u knock_fresh=%u misfire_fresh=%u\n",
           tag, c.connected, c.dme_verified, c.fresh, c.tfresh, c.seen, c.rate_x10, c.ncyl, c.cyl_absent, c.knock_fresh, c.misfire_fresh);
    printf("%s", tag);
    for (i = 0; i < (unsigned)OV_COUNT; ++i) printf(" v%u=%ld t%u=%ld lo%u=%ld hi%u=%ld", i, c.val[i], i, c.tgt[i], i, c.mn[i], i, c.mx[i]);
    printf("\n%s", tag);
    for (i = 0; i < 8u; ++i) printf(" k%u=%d m%u=%d kl%u=%d kh%u=%d", i + 1, c.knock_mVms[i], i + 1, c.misfire[i], i + 1, c.knock_mn[i], i + 1, c.knock_mx[i]);
    printf("\n");
    fflush(stdout);
}

/* catalogue self-check, printed as cat_ok=1/0 */
static int catalogue_check(void) {
    unsigned i; int ok = 1; char b[32];
    for (i = 0; i < (unsigned)OV_COUNT; ++i) {
        const ov_def_t *d = &OV_DEF[i];
        if (!d->name || !d->short_name || !d->unit || strlen(d->short_name) > 9u || d->hi <= d->lo) { printf("cat row %u bad\n", i); ok = 0; continue; }
        if (!(d->per == 1 || d->per == 10 || d->per == 100 || d->per == 1000)) { printf("cat row %u per\n", i); ok = 0; }
        { const char *p; for (p = d->short_name; *p; ++p) if (*p >= 'a' && *p <= 'z') { printf("cat row %u lower\n", i); ok = 0; } }
        if (ov_step(i, d->lo - 1000000L, 40) != 0u || ov_step(i, d->hi + 1000000L, 40) != 40u) { printf("cat row %u step clamp\n", i); ok = 0; }
    }
#define FMT(id, raw, wu, want_s) do { ov_format(b, sizeof b, id, raw, wu); if (strcmp(b, want_s)) { printf("fmt %s got '%s' want '%s'\n", #id, b, want_s); ok = 0; } } while (0)
    FMT(OV_BOOST, 1450, 1, "14.5 psi");
    FMT(OV_BOOST, -1234, 0, "-12.3");
    FMT(OV_BOOST, -4, 0, "0.0");
    FMT(OV_AFR, 1249, 0, "12.49");
    FMT(OV_LAMBDA, 850, 0, "0.85");
    FMT(OV_LAMBDA, 1005, 0, "1.01");
    FMT(OV_OIL_TEMP, 1104, 1, "110 C");
    FMT(OV_OIL_TEMP, 1105, 0, "111");
    FMT(OV_IAT, -55, 0, "-6");
    FMT(OV_RPM, 6000, 1, "6000 rpm");
    FMT(OV_GEAR, 4, 1, "4");
    FMT(OV_BATTERY, 1400, 1, "14.0 V");
    FMT(OV_ACC_LONG, -102, 1, "-0.10 g");
    FMT(OV_CAM_EX, -1250, 1, "-12.5 deg");
    FMT(OV_OIL_PRESS, 300, 1, "3.0 bar");
    FMT(OV_PEDAL, 732, 1, "73 %");
    FMT(OV_PEDAL, 150, 0, "15");
    if (OV_COUNT != 29 || OV_PEDAL != 28 || OV_DEF[OV_PEDAL].has_tgt || OV_DEF[OV_PEDAL].lo != 0 || OV_DEF[OV_PEDAL].hi != 1000 ||
        OV_DEF[OV_PEDAL].cold != OV_NONE || OV_DEF[OV_PEDAL].hot != OV_NONE) { printf("pedal row\n"); ok = 0; }
    { ov_format(b, sizeof b, OV_COUNT, 5, 1); if (b[0]) { printf("fmt bad id\n"); ok = 0; } }
    { ov_format(b, 4, OV_RPM, 123456, 1); if (strlen(b) != 3u) { printf("fmt cap\n"); ok = 0; } }
    if (ov_step(OV_RPM, 3500, 40) != 20u || ov_step(OV_BOOST, 750, 30) != 15u || ov_step(OV_RPM, 0, 40) != 0u) { printf("step mid\n"); ok = 0; }
    if (OV_DEF[OV_OIL_TEMP].cold != 700 || OV_DEF[OV_OIL_TEMP].hot != 1250 || OV_DEF[OV_COOLANT].hot != 1150 ||
        OV_DEF[OV_TRANS].cold != 600 || OV_DEF[OV_TRANS].hot != 1100 || OV_DEF[OV_RPM].hot != 6500 || OV_DEF[OV_RPM].cold != OV_NONE) { printf("limits\n"); ok = 0; }
    return ok;
}

/* --trace: one line every 100 ms (time, connected, fresh bits), for the dropout test (tools/test_owl_dropout_gateway.py) */
static void trace(unsigned secs) {
    unsigned k;
    for (k = 0; k < secs * 10u; ++k) {
        unsigned s, c, fr; long rpm, tr, afr;
        usleep(100000);
        do { s = F.seq; c = (unsigned)F.connected; fr = F.fresh; rpm = F.val[OV_RPM]; tr = F.val[OV_TRANS]; afr = F.val[OV_AFR]; } while ((s & 1u) || s != F.seq);
        printf("trace ms=%u connected=%u fresh=%u rpm=%ld trans=%ld afr=%ld\n", (k + 1u) * 100u, c, fr, rpm, tr, afr);
    }
}

static unsigned num(const char *s) { return (unsigned)strtoul(s, 0, 0); }

int main(int argc, char **argv) {
    const char *host = "127.0.0.1"; unsigned port = 0, secs = 4, reset_at = 0, switch_at = 0, w2 = 0; int i, has_w2 = 0, tr = 0;
    pthread_t t;
    for (i = 1; i < argc; ++i) {
        if      (!strcmp(argv[i], "--host") && i + 1 < argc) host = argv[++i];
        else if (!strcmp(argv[i], "--port") && i + 1 < argc) port = num(argv[++i]);
        else if (!strcmp(argv[i], "--secs") && i + 1 < argc) secs = num(argv[++i]);
        else if (!strcmp(argv[i], "--reset-at") && i + 1 < argc) reset_at = num(argv[++i]);
        else if (!strcmp(argv[i], "--want") && i + 1 < argc) want = num(argv[++i]);
        else if (!strcmp(argv[i], "--want-tgt") && i + 1 < argc) want_tgt = num(argv[++i]);
        else if (!strcmp(argv[i], "--extras") && i + 1 < argc) extras = num(argv[++i]);
        else if (!strcmp(argv[i], "--want2") && i + 1 < argc) { w2 = num(argv[++i]); has_w2 = 1; }
        else if (!strcmp(argv[i], "--trace")) tr = 1;
        else if (!strcmp(argv[i], "--switch-at") && i + 1 < argc) switch_at = num(argv[++i]);
    }
    printf("cat cat_ok=%d\n", catalogue_check());
    if (!port) return 0;                                   /* catalogue check only */
    strncpy(HOST, host, sizeof HOST - 1); PORT = port;
    memset(&F, 0, sizeof F);
    if (pthread_create(&t, 0, th, 0)) { puts("thread fail"); return 1; }
    if (tr) trace(secs);
    else { unsigned el = 0;
      while (el < secs) {
          sleep(1); ++el;
          if (reset_at && el == reset_at) { snap("pre"); reset_req++; }
          if (has_w2 && el == switch_at) { snap("pre"); want = w2; printf("switched at=%u\n", el); fflush(stdout); }
      } }
    run = 0; pthread_join(t, 0);
    snap("fin");
    return 0;
}
