/* fs_screens.c - the six approved V2 screens (spec = work/v2_design/deck-v2-designs.html, approved 2026-12-02).
 * Coordinates are the spec's 1440x540 panel pixels. Stateless: draws one full frame from an fs_state. */
#include "fs_state.h"
#include "fs_versions.h"   /* every app's own version, generated from build/deploy/versions.json */
#include <stdio.h>
#include <string.h>
#include "../owl_lang.h"   /* counts and special signs in texts; last */

enum { BG = 0x06080a, PANEL = 0x0e1317, LINE = 0x232c34, INK = 0xe9edf0, DIM = 0x7d8a94, FAINT = 0x3a454e,
       AMBER = 0xffb224, BLUE = 0x63b3f4, RED = 0xff5a36, OKC = 0x58c283, TRACK = 0x161d23, WHITE = 0xffffff };
const char fs_renderer_build[] = FS_RENDERER_BUILD;   /* written to the renderer's log at start */
extern const fs_img fs_img_logo;      /* DDS Performance wordmark, in the header of every page */
extern const fs_img fs_img_xdrive, fs_img_xdrive_front, fs_img_xdrive_rear;
extern const int fs_xd_front_x, fs_xd_front_y, fs_xd_rear_x, fs_xd_rear_y;

static void fx(char *b, unsigned n, int v, int scale) {                 /* v / scale as text, literal divisors */
    int a = v < 0 ? -v : v; const char *s = v < 0 ? "-" : "";
    if (scale == 10) snprintf(b, n, "%s%d.%d", s, a / 10, a % 10);
    else if (scale == 100) snprintf(b, n, "%s%d.%02d", s, a / 100, a % 100);
    else if (scale == 1000) snprintf(b, n, "%s%d.%03d", s, a / 1000, a % 1000);
    else snprintf(b, n, "%s%d", s, a);
}
#if OWL_LANG                                                   /* one-byte code pages: 1254 Turkish, 1251 Russian */
static char up1(char ch) {
    const unsigned c = (unsigned char)ch;
#if OWL_LANG == 1
    if (c == 'i') return (char)0xDD;                            /* i -> I with dot */
    if (c == 0xFD) return 'I';                                  /* dotless i -> I */
    if (c >= 0xE0 && c <= 0xFE && c != 0xF7) return (char)(c - 32);
#else
    if (c >= 0xE0) return (char)(c - 32);
    if (c == 0xB8) return (char)0xA8;                           /* io */
#endif
    return c >= 'a' && c <= 'z' ? (char)(c - 32) : ch;
}
static void upper(char *d, const char *s, unsigned n) { unsigned i; for (i = 0; s[i] && i + 1 < n; ++i) d[i] = up1(s[i]); d[i] = 0; }
#else
static void upper(char *d, const char *s, unsigned n) {
    unsigned i; for (i = 0; s[i] && i + 1 < n; ++i) d[i] = (s[i] >= 'a' && s[i] <= 'z') ? (char)(s[i] - 32) : s[i]; d[i] = 0; }
#endif
static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

static void frame(fs_buf *b, const fs_state *st, const char *name, const char *page) {
    char u[40]; int w;
    fs_fill(b, 0, 0, b->w, b->h, BG);
    int x0 = 28 + fs_img_logo.w + 18;                 /* brand first, then a thin divider, then the app name */
    fs_image(b, 28, (44 - fs_img_logo.h) / 2, &fs_img_logo);
    fs_fill(b, x0 - 1, 10, 1, 24, LINE); x0 += 17;
    upper(u, name, sizeof u); w = fs_text(b, x0, 30, u, 22, INK, FS_LEFT);
    if (page && page[0]) { upper(u, page, sizeof u); fs_text(b, x0 + w + 24, 30, u, 19, DIM, FS_LEFT); }
    fs_disc(b, 1272, 23, 5, (st->flags & FS_FLAG_LIVE) ? OKC : FAINT, 255);
    fs_text(b, 1284, 30, (st->flags & FS_FLAG_LIVE) ? "LIVE" : (st->flags & FS_FLAG_IDLE) ? "READY" : "NO LINK", 19, DIM, FS_LEFT);
    fs_text(b, 1412, 30, fs_app_version(st->app), 19, DIM, FS_RIGHT);
    if (st->flags & FS_FLAG_UNVERIFIED) fs_text(b, 1240, 29, "ENGINE UNIT NOT VERIFIED \267 VALUES MAY BE WRONG", 15, AMBER, FS_RIGHT);
    else if (st->flags & FS_FLAG_FAMILY) fs_text(b, 1240, 29, "ENGINE UNIT CHECKED IN FILES ONLY \267 NOT YET DRIVEN", 15, DIM, FS_RIGHT);
    fs_fill(b, 0, 44, 1440, 1, LINE);
}
/* The key row. Every app has ONE fixed row of slots, shared by the drawn keys and by the invisible BMW buttons under
 * the picture (build/carfix_18.py): a touch on a drawn key lands on its own button. Slot i = key i on every page; a
 * page with fewer keys leaves the right slots empty. The row is centred (x 316..1124): BMW's frame is left of x 180,
 * and in the emulator taps right of about x 1140 reached no button. */
static int key_slots(const fs_state *st) {
    switch (st->app) {
    case FS_APP_TUNING: return 5;     /* package 29: the SPEED key is gone, its slot stays (empty on the main page) */
    case FS_APP_HEALTH: return 5;     /* package 34: fifth key CLEAR FAULTS */
    case FS_APP_XDRIVE: return 2;
    case FS_APP_SPORT:  return 1;
    case FS_APP_DYNO:   return 5;     /* Dyno Owl (2026-12-21) */
    case FS_APP_LIGHT:  return FSL_KEYS;   /* Light Owl (2026-12-25) */
    default:            return 3;     /* Track Owl, Engine Owl */
    }
}
static void keys(fs_buf *b, const fs_state *st, const char *const *list, int count) {
    const int slots = key_slots(st);
    int i, w = slots == 1 ? 372 : 808 / slots, x00 = slots == 1 ? (1440 - 360) / 2 : 316;   /* a single key is centred */
    fs_fill(b, 0, 484, 1440, 1, LINE);
    for (i = 0; i < count && i < slots; ++i) {
        int x = x00 + i * w;
        if (i == st->focus) fs_frame(b, x, 494, w - 12, 36, 2, AMBER);
        fs_text(b, x + (w - 12) / 2, 519, list[i], 19, i == st->focus ? INK : DIM, FS_CENTER);
    }
}

void fs_page_frame(fs_buf *b, const fs_state *st, const char *name, const char *page) { frame(b, st, name, page); }
void fs_page_keys(fs_buf *b, const fs_state *st, const char *const *list, int count) { keys(b, st, list, count); }

/* ------------------------------------------------ TuningOwl ------------------------------------------------ */
/* catalogue order = tuning_rows.h TR_*; bar range in display units (x100 = 1: lo / hi in hundredths of the unit).
 * 0..15 unchanged; 16..29 (package 29) take their range from OV_DEF (owl_values.c). */
enum { TR_N = 31 };   /* 30 = accelerator pedal (2026-12-21), range from OV_DEF 0..100 % */
static const struct { const char *name, *unit; int lo, hi, x100; } TR[TR_N] = {
    {"Boost", "psi", -15, 30, 0}, {"Intake temp", "\260C", 0, 80, 0}, {"AFR", "", 10, 18, 0}, {"Rail", "bar", 0, 250, 0},
    {"Timing", "\260", -10, 40, 0}, {"Knock retard", "\260", -8, 2, 0}, {"Torque", "Nm", 0, 800, 0}, {"RPM", "", 0, 7000, 0},
    {"Power", "hp", 0, 600, 0}, {"Coolant", "\260C", 40, 130, 0}, {"Oil press", "bar", 0, 7, 0}, {"Oil temp", "\260C", 40, 150, 0},
    {"Battery", "V", 10, 16, 0}, {"Knock max", "V\267ms", 0, 5, 0}, {"", "", 0, 1, 0}, {"Trans temp", "\260C", 20, 130, 0},
    {"Road speed", "km/h", 0, 300, 0}, {"Gear", "", 0, 8, 0}, {"Air mass", "kg/h", 0, 1000, 0}, {"Throttle", "%", 0, 100, 0},
    {"Engine load", "%", 0, 100, 0}, {"Ambient", "hPa", 800, 1100, 0}, {"Lambda", "", 70, 130, 1},
    {"Fuel trim short", "%", -25, 25, 0}, {"Fuel trim long", "%", -25, 25, 0}, {"Accel forward", "g", -1, 1, 0},
    {"Accel sideways", "g", -1, 1, 0}, {"Intake cam", "\260", -60, 60, 0}, {"Exhaust cam", "\260", -60, 60, 0},
    {"Peak boost", "psi", -15, 30, 0}, {"Pedal", "%", 0, 100, 0} };
/* v2.00: Knock / DID probe / Customise stay in the pilot app; only the key that works is drawn */
static const char *const K_TUNING[] = {"RESET MIN/MAX", "KNOCK", "CUSTOMISE", "DID PROBE"};

/* second cut: pages. Key labels per page, in the order the plugin's key(k) handles them. */
static const char *const K_TUNING_KNOCK[] = {"BACK", "RESET MIN/MAX"};
static const char *const K_TUNING_CUST[] = {"NEXT ROW", "CHANGE VALUE", "MOVE UP", "MOVE DOWN", "BACK"};

/* Knock page, one layout for every engine (user 2026-12-07): two columns with half of the cylinders in each, rows as
 * tall as the page allows; a cylinder the engine does not have (-2) is left out; bank headers only with eight.
 * Cylinders 1-6 at n[100..] (knock) / n[106..] (misfire), 7-8 at n[120..] / n[122..]. */
static void draw_tuning_knock(fs_buf *b, const fs_state *st) {
    int cyl[8], kv[8], mv[8], n = 0, g, i, left, rowh; char t[48];
    for (i = 0; i < 8; ++i) {
        const int k = i < 6 ? st->n[100 + i] : st->n[120 + i - 6], m = i < 6 ? st->n[106 + i] : st->n[122 + i - 6];
        if (k == -2 && m == -2) continue;                 /* no such cylinder on this engine */
        cyl[n] = i + 1; kv[n] = k; mv[n] = m; ++n;
    }
    frame(b, st, "Tuning Owl", "Knock");
    fs_fill(b, 720, 56, 1, 420, LINE);
    if (n > 0) {
        left = (n + 1) / 2; rowh = 384 / left;
        for (g = 0; g < 2; ++g) {
            const int x = g ? 736 : 28, first = g ? left : 0, cnt = g ? n - left : left;
            if (cnt <= 0) continue;
            if (n == 8) snprintf(t, sizeof t, "BANK %d %s CYLINDERS %d - %d", g + 1, OWL_DOT, cyl[first], cyl[first + cnt - 1]);
            else if (cnt > 1) snprintf(t, sizeof t, "CYLINDERS %d - %d", cyl[first], cyl[first + cnt - 1]);
            else snprintf(t, sizeof t, "CYLINDER %d", cyl[first]);
            fs_text(b, x, 74, t, 17, DIM, FS_LEFT);
            fs_text(b, x + 372, 74, "KNOCK V\267ms", 15, AMBER, FS_RIGHT);
            fs_text(b, x + 676, 74, "MISFIRES", 15, DIM, FS_RIGHT);
            for (i = 0; i < cnt; ++i) {
                const int c = first + i, y = 92 + i * rowh, mid = y + rowh / 2, k = kv[c], m = mv[c];
                fs_fill(b, x, y, 676, 1, LINE);
                snprintf(t, sizeof t, "Cylinder %d", cyl[c]);
                fs_text(b, x, mid + 12, t, 30, INK, FS_LEFT);
                if (k >= 0) fx(t, sizeof t, k, 1000); else strcpy(t, "--");
                fs_text(b, x + 372, mid + 18, t, 52, k > 1000 ? RED : INK, FS_RIGHT);
                fs_fill(b, x + 392, mid - 4, 150, 8, TRACK);
                if (k > 0) fs_fill(b, x + 392, mid - 4, 150 * clampi(k, 0, 5000) / 5000, 8, k > 1000 ? RED : AMBER);
                if (m >= 0) snprintf(t, sizeof t, "%d", m); else strcpy(t, "--");
                fs_text(b, x + 676, mid + 18, t, 52, m > 0 ? RED : INK, FS_RIGHT);
            }
        }
    }
    keys(b, st, K_TUNING_KNOCK, 2);
}
static void draw_tuning_customise(fs_buf *b, const fs_state *st) {
    int i, cur = clampi(st->n[112], 0, 11); char t[16];
    frame(b, st, "Tuning Owl", "Customise");
    fs_text(b, 28, 74, "LEFT GROUP", 17, DIM, FS_LEFT); fs_text(b, 736, 74, "RIGHT GROUP", 17, DIM, FS_LEFT);
    fs_fill(b, 720, 56, 1, 420, LINE);
    for (i = 0; i < 12; ++i) {
        int x = i < 6 ? 28 : 736, y = 92 + (i % 6) * 64, idx = clampi(st->n[8 * i], 0, TR_N - 1);
        fs_fill(b, x, y, 676, 1, LINE);
        if (i == cur) { fs_fill(b, x, y + 8, 676, 50, PANEL); fs_frame(b, x, y + 8, 676, 50, 2, AMBER); }
        snprintf(t, sizeof t, "%d", i % 6 + 1); fs_text(b, x + 18, y + 44, t, 26, DIM, FS_LEFT);
        fs_text(b, x + 70, y + 44, TR[idx].name[0] ? TR[idx].name : "(empty)", 30, i == cur ? INK : DIM, FS_LEFT);
        if (TR[idx].unit[0]) fs_text(b, x + 660, y + 44, TR[idx].unit, 19, DIM, FS_RIGHT);
    }
    keys(b, st, K_TUNING_CUST, 5);
}

static const char *const K_TUNING_PROBE[] = {"PROBE", "NEXT PAGE", "BACK"};
static void draw_tuning_probe(fs_buf *b, const fs_state *st) {
    int i; char t[48];
    frame(b, st, "Tuning Owl", "DID probe");
    if (st->n[115] == 1) fs_text(b, 28, 76, "READING EVERY CHANNEL ONCE (READ-ONLY)...", 17, AMBER, FS_LEFT);
    else if (st->n[115] == 2) { snprintf(t, sizeof t, "RESULT  PAGE %d OF %d", st->n[113] + 1, st->n[114] > 0 ? st->n[114] : 1); fs_text(b, 28, 76, t, 17, DIM, FS_LEFT); }
    else fs_text(b, 28, 76, "PRESS PROBE: EACH VALUE IS READ ONCE AND ITS RAW REPLY OR REFUSAL CODE IS LISTED", 17, DIM, FS_LEFT);
    for (i = 0; i < 12; ++i)
        if (st->s[i][0]) fs_text(b, i < 6 ? 28 : 736, 122 + (i % 6) * 58, st->s[i], 26, INK, FS_LEFT);
    fs_fill(b, 720, 92, 1, 380, LINE);
    keys(b, st, K_TUNING_PROBE, 3);
}

static void draw_tuning(fs_buf *b, const fs_state *st) {
    int g, i;
    if (st->page == 3) { draw_tuning_probe(b, st); return; }
    if (st->page == 1) { draw_tuning_knock(b, st); return; }
    if (st->page == 2) { draw_tuning_customise(b, st); return; }
    { char pg[40];                                    /* measured refresh rate beside the page name */
      if (st->n[117] > 0) snprintf(pg, sizeof pg, "Live %s %d.%d/s", OWL_DOT, st->n[117] / 10, st->n[117] % 10); else strcpy(pg, "Live");
      frame(b, st, "Tuning Owl", pg); }
    for (g = 0; g < 2; ++g) {
        int x = g ? 736 : 28;
        fs_text(b, x, 74, g ? "POWER \267 VITALS" : "AIR \267 FUEL \267 SPARK", 17, DIM, FS_LEFT);
        fs_text(b, x + 300, 74, "TARGET", 15, BLUE, FS_RIGHT);
        fs_text(b, x + 420, 74, "ACTUAL", 15, AMBER, FS_RIGHT);
        fs_text(b, x + 450, 74, "SESSION RANGE", 15, DIM, FS_LEFT);
    }
    fs_fill(b, 720, 56, 1, 420, LINE);
    for (i = 0; i < 12; ++i) {
        const int *r = &st->n[8 * i]; int idx = clampi(r[0], 0, TR_N - 1), fl = r[1], sc = r[6] > 0 ? r[6] : 1;
        const int los = TR[idx].x100 ? TR[idx].lo * sc / 100 : TR[idx].lo * sc;      /* bar start in value*scale units */
        int x = i < 6 ? 28 : 736, y = 92 + (i % 6) * 64, bx = x + 450, bw = 226,
            span = TR[idx].x100 ? (TR[idx].hi - TR[idx].lo) * sc / 100 : (TR[idx].hi - TR[idx].lo) * sc;
        char t[24];
        fs_fill(b, x, y, 676, 1, LINE);
        if (!(fl & 16)) continue;
        fs_text(b, x, y + 40, TR[idx].name, 26, INK, FS_LEFT);
        if (TR[idx].unit[0]) fs_text(b, x, y + 58, TR[idx].unit, 15, DIM, FS_LEFT);
        if (fl & 1) { if (fl & 2) fx(t, sizeof t, r[2], sc); else strcpy(t, "--"); fs_text(b, x + 300, y + 42, t, 30, BLUE, FS_RIGHT); }
        if (fl & 4) fx(t, sizeof t, r[3], sc); else strcpy(t, "--");
        fs_text(b, x + 420, y + 46, t, 42, INK, FS_RIGHT);
#define PX(v) (bx + clampi(((v) - los) * bw / (span > 0 ? span : 1), 0, bw))
        fs_fill(b, bx, y + 28, bw, 6, TRACK);
        if (fl & 8) {
            fs_fill(b, PX(r[4]), y + 28, PX(r[5]) - PX(r[4]) + 1, 6, FAINT);
            if (PX(r[5]) - PX(r[4]) < 64) {                 /* marks close together: ONE label, never two on top of each other */
                char t2[24]; int cx = clampi((PX(r[4]) + PX(r[5])) / 2, bx + 44, bx + bw - 44);
                fx(t, sizeof t, r[4], sc); fx(t2, sizeof t2, r[5], sc);
                if (r[4] != r[5]) { strncat(t, " - ", sizeof t - strlen(t) - 1); strncat(t, t2, sizeof t - strlen(t) - 1); }
                fs_text(b, cx, y + 58, t, 15, DIM, FS_CENTER);
            } else {
                fx(t, sizeof t, r[4], sc); fs_text(b, clampi(PX(r[4]), bx + 18, bx + bw - 18), y + 58, t, 15, DIM, FS_CENTER);
                fx(t, sizeof t, r[5], sc); fs_text(b, clampi(PX(r[5]), bx + 18, bx + bw - 18), y + 58, t, 15, DIM, FS_CENTER);
            }
        }
        if ((fl & 3) == 3) fs_fill(b, PX(r[2]) - 1, y + 20, 2, 22, BLUE);
        if (fl & 4) fs_fill(b, PX(r[3]) - 2, y + 22, 4, 18, AMBER);
#undef PX
    }
    keys(b, st, K_TUNING, 4);                         /* package 29: no SPEED key (the shared reader picks its request form); fifth slot empty */
}

/* ------------------------------------------------ HealthOwl ------------------------------------------------ */
#include "../health_units.h"   /* HU_SHORT: the candidate control units */
static const char *const K_HEALTH[] = {"PRIMARY SCAN", "FULL SCAN", "NEXT", "VEHICLE INFO", "CLEAR FAULTS"};

static const char *const K_HEALTH_INFO[] = {"PRIMARY SCAN", "FULL SCAN", "BACK"};
static void info_row(fs_buf *b, int y, const char *label, const char *value, unsigned colour) {
    fs_fill(b, 28, y - 44, 1384, 1, LINE);
    fs_text(b, 28, y, label, 19, DIM, FS_LEFT);
    fs_text(b, 420, y + 4, value, 34, colour, FS_LEFT);
}
static void draw_health_info(fs_buf *b, const fs_state *st) {
    static const char *const pad[] = {"NO ANSWER", "OK", "WORN - REPLACE", "SENSOR VALUE INVALID"};
    char t[64]; const int *n = st->n;
    frame(b, st, "Health Owl", "Vehicle info");
    if (!n[60]) {
        fs_text(b, 28, 100, n[5] == 1 ? "Scanning... the vehicle info is read at the end of the scan." : "Press a scan key: the vehicle info is read together with the fault memories.", 22, DIM, FS_LEFT);
        keys(b, st, K_HEALTH_INFO, 3); return;
    }
    info_row(b, 112, "VEHICLE NUMBER (VIN)", st->s[5][0] ? st->s[5] : "NO ANSWER", st->s[5][0] ? INK : DIM);
    info_row(b, 182, "ENGINE WARNING LAMP", n[61] < 0 ? "NO ANSWER" : n[61] ? "ON" : "OFF", n[61] < 0 ? DIM : n[61] ? RED : INK);
    if (n[61] < 0) strcpy(t, "NO ANSWER"); else snprintf(t, sizeof t, "%d", n[62]);
    info_row(b, 252, "EMISSION FAULT CODES", t, n[61] < 0 ? DIM : n[62] ? RED : INK);
    if (n[64] < 0) strcpy(t, "NO ANSWER"); else snprintf(t, sizeof t, "%d OF %d READY", n[63], n[64]);
    info_row(b, 322, "EMISSION SELF-TESTS", t, n[64] < 0 ? DIM : n[63] < n[64] ? AMBER : INK);
    info_row(b, 392, "BRAKE PADS FRONT", pad[clampi(n[65], -1, 2) + 1], n[65] == 1 ? RED : n[65] == 0 ? INK : DIM);
    info_row(b, 462, "BRAKE PADS REAR", pad[clampi(n[66], -1, 2) + 1], n[66] == 1 ? RED : n[66] == 0 ? INK : DIM);
    keys(b, st, K_HEALTH_INFO, 3);
}
static void draw_health(fs_buf *b, const fs_state *st) {
    char t[64]; int i, x, cells = clampi(st->n[69], 0, 42), sel = clampi(st->n[4], 0, 41), selu = clampi(st->n[70 + sel] & 0xFF, 0, HU_N - 1);
    if (st->page == 1) { draw_health_info(b, st); return; }
    if (st->page > 1) { fs_health_draw(b, st); return; }
    frame(b, st, "Health Owl", st->n[5] == 1 ? "Scanning" : "Fault scan");
    snprintf(t, sizeof t, "%d", st->n[0]); x = 28 + fs_text(b, 28, 80, t, 34, INK, FS_LEFT) + 10;
    x += fs_text(b, x, 80, OWL_N(st->n[0], "CONTROL UNITS", "CONTROL UNITS", "CONTROL UNITS"), 17, DIM, FS_LEFT) + 36;
    snprintf(t, sizeof t, "%d", st->n[1]); x += fs_text(b, x, 80, t, 34, st->n[1] ? RED : INK, FS_LEFT) + 10;
    x += fs_text(b, x, 80, "WITH FAULTS", 17, DIM, FS_LEFT) + 36;
    snprintf(t, sizeof t, "%d", st->n[2]); x += fs_text(b, x, 80, t, 34, INK, FS_LEFT) + 10;
    x += fs_text(b, x, 80, "CLEAN", 17, DIM, FS_LEFT) + 36;
    snprintf(t, sizeof t, "%d", st->n[3]); x += fs_text(b, x, 80, t, 34, DIM, FS_LEFT) + 10;
    fs_text(b, x, 80, "NO ANSWER", 17, DIM, FS_LEFT);
    fs_health_tiles(b, st, sel);
    fs_fill(b, 912, 56, 1, 420, LINE);
    if (st->n[5] == 0) fs_text(b, 936, 88, "PRIMARY SCAN: the main units. FULL SCAN: all.", 22, DIM, FS_LEFT);
    else if (st->n[5] == 1 && !(st->n[8 + sel] > 0 && cells > 0)) fs_text(b, 936, 88, "Scanning...", 22, DIM, FS_LEFT);
    else if (st->n[8 + sel] > 0 && cells > 0) {              /* also while the scan is still running (car 2026-12-09) */
        x = 936 + fs_text(b, 936, 88, HU_SHORT[selu], 30, INK, FS_LEFT) + 16;
        snprintf(t, sizeof t, OWL_N(st->n[6], "%s %s %d CODE", "%s %s %d CODES", "%s %s %d CODES"), st->s[4], OWL_DOT, st->n[6]); fs_text(b, x, 88, t, 17, DIM, FS_LEFT);
        for (i = 0; i < 4 && st->n[7] + i < (st->n[124] ? st->n[124] : st->n[6]); ++i) {
            int y = 112 + i * 84, sb = st->n[120 + i];
            fs_fill(b, 936, y, 476, 1, LINE);
            if (st->s[6 + 2 * i][0]) {                       /* with description: code + flags, then the text on two lines */
                fs_text(b, 936, y + 30, st->s[i], 26, RED, FS_LEFT);
                snprintf(t, sizeof t, "%s %s %s%s%s", (sb & 0x01) ? "PRESENT NOW" : "NOT PRESENT NOW", OWL_DOT, (sb & 0x08) ? "CONFIRMED" : "PENDING",
                         (sb & 0x80) ? " " OWL_DOT " " : "", (sb & 0x80) ? "LAMP" : "");
                fs_text(b, 1046, y + 28, t, 15, DIM, FS_LEFT);
                fs_text(b, 936, y + 54, st->s[6 + 2 * i], 21, INK, FS_LEFT);
                fs_text(b, 936, y + 77, st->s[7 + 2 * i], 21, INK, FS_LEFT);
                continue;
            }
            fs_text(b, 936, y + 36, st->s[i], 30, RED, FS_LEFT);
            snprintf(t, sizeof t, "%s %s %s%s%s", (sb & 0x01) ? "PRESENT NOW" : "NOT PRESENT NOW", OWL_DOT, (sb & 0x08) ? "CONFIRMED" : "PENDING",
                     (sb & 0x80) ? " " OWL_DOT " " : "", (sb & 0x80) ? "WARNING LAMP" : "");
            fs_text(b, 1060, y + 26, t, 17, INK, FS_LEFT);
            snprintf(t, sizeof t, "STATUS %02X", sb & 0xFF); fs_text(b, 1060, y + 52, t, 15, DIM, FS_LEFT);
        }
        if (st->n[124] > 4) { int a = st->n[7] + 1, z = st->n[7] + 4 < st->n[124] ? st->n[7] + 4 : st->n[124];
                              snprintf(t, sizeof t, z < st->n[124] ? "%d-%d OF %d   NEXT SHOWS MORE" : "%d-%d OF %d   NEXT SHOWS THE NEXT UNIT", a, z, st->n[6]);
                              fs_text(b, 936, 468, t, 17, DIM, FS_LEFT); }
    } else fs_text(b, 936, 88, st->n[1] ? "Press NEXT to pick a unit with faults." : "No fault codes stored.", 22, DIM, FS_LEFT);
    keys(b, st, K_HEALTH, st->n[125] ? 5 : 4);         /* CLEAR FAULTS only when a finished scan found some */
}

/* -------------------------------------------------- xDrive -------------------------------------------------- */
static const char *const K_XDRIVE[] = {"REAR-WHEEL DRIVE", "ALL-WHEEL DRIVE"};
static const char *const K_XDRIVE_CONFIRM[] = {"CANCEL", "CONFIRM"};
static void nm_box(fs_buf *b, int cx, const char *label, int nm, unsigned colour) {   /* centred under an axle */
    char t[24];
    fs_fill(b, cx - 105, 392, 210, 46, PANEL); fs_frame(b, cx - 105, 392, 210, 46, 2, colour);   /* label inside: the key row needs the space below */
    if (nm >= 0) snprintf(t, sizeof t, "%d Nm", nm); else strcpy(t, "-- Nm");
    fs_text(b, cx - 93, 422, label, 15, DIM, FS_LEFT);
    fs_text(b, cx + 93, 426, t, 34, INK, FS_RIGHT);
}
static void draw_xdrive(fs_buf *b, const fs_state *st) {
    char t[24]; const int *n = st->n; int w;
    frame(b, st, "xDrive Owl", "Live");
    /* our illustration (front of the car = left, front axle x 567, rear axle x 916); each power path is
       filled amber only while torque flows through it */
    fs_image(b, 372, 56, &fs_img_xdrive);
    if (n[4] > 0) fs_image(b, 372 + fs_xd_front_x, 56 + fs_xd_front_y, &fs_img_xdrive_front);
    if (n[5] > 0) fs_image(b, 372 + fs_xd_rear_x, 56 + fs_xd_rear_y, &fs_img_xdrive_rear);
    nm_box(b, 567, "FRONT", n[4], n[4] > 0 ? AMBER : FAINT); nm_box(b, 916, "REAR", n[5], n[5] > 0 ? AMBER : FAINT);
    fs_text(b, 28, 92, "SPEED", 17, DIM, FS_LEFT);
    if (n[0] >= 0) snprintf(t, sizeof t, "%d", n[0]); else strcpy(t, "--");
    w = fs_text(b, 28, 150, t, 64, INK, FS_LEFT); fs_text(b, 28 + w + 10, 150, "km/h", 22, DIM, FS_LEFT);
    fs_text(b, 28, 206, "GEAR", 17, DIM, FS_LEFT);
    if (n[1] > 0) snprintf(t, sizeof t, "%d", n[1]); else strcpy(t, n[1] == 0 ? "N" : "--");
    fs_text(b, 28, 264, t, 64, INK, FS_LEFT);
    fs_text(b, 28, 320, "ENGINE", 17, DIM, FS_LEFT);
    if (n[2] >= 0) snprintf(t, sizeof t, "%d", n[2]); else strcpy(t, "--");
    w = fs_text(b, 28, 378, t, 64, INK, FS_LEFT); fs_text(b, 28 + w + 10, 378, "rpm", 22, DIM, FS_LEFT);
    fs_text(b, 1412, 92, "DRIVE", 17, DIM, FS_RIGHT);
    { unsigned c = n[3] == 1 ? OKC : n[3] == 0 ? AMBER : FAINT;
      fs_frame(b, 1300, 108, 112, 50, 2, c); fs_text(b, 1356, 146, n[3] == 1 ? "AWD" : n[3] == 0 ? "RWD" : "--", 34, c, FS_CENTER); }
    fs_text(b, 1412, 206, "RATIO", 17, DIM, FS_RIGHT);
    if (n[7] > 0) fx(t, sizeof t, n[7], 1000); else strcpy(t, "--");
    fs_text(b, 1412, 252, t, 42, INK, FS_RIGHT);
    fs_text(b, 1412, 276, n[9] == 1 ? "MEASURED" : n[9] == 2 ? "FROM GEAR" : "", 15, DIM, FS_RIGHT);
    fs_text(b, 1412, 320, "TOTAL", 17, DIM, FS_RIGHT);
    if (n[8] >= 0) snprintf(t, sizeof t, "%d Nm", n[8]); else strcpy(t, "-- Nm");
    fs_text(b, 1412, 366, t, 42, INK, FS_RIGHT);
    /* split bar, filled from the middle: the rear half is full whenever torque flows, the front half grows
       outward and is full at 50 % */
    fs_fill(b, 520, 454, 400, 12, FAINT);
    if (n[6] >= 0) {
        int f = 200 * clampi(n[6], 0, 50) / 50;
        if (n[8] > 0) fs_fill(b, 720, 454, 200, 12, 0xC9D1D9);
        if (f > 0) fs_fill(b, 720 - f, 454, f, 12, AMBER);
        snprintf(t, sizeof t, "FRONT %d %%", n[6]); fs_text(b, 506, 467, t, 19, n[6] > 0 ? AMBER : DIM, FS_RIGHT);
        snprintf(t, sizeof t, "REAR %d %%", 100 - n[6]); fs_text(b, 934, 467, t, 19, INK, FS_LEFT);
    } else { fs_text(b, 506, 467, "FRONT -- %", 19, DIM, FS_RIGHT); fs_text(b, 934, 467, "REAR -- %", 19, DIM, FS_LEFT); }
    fs_fill(b, 719, 448, 2, 24, DIM);
    /* v2.12: AWD / RWD request in two steps (the plugin runs the same gated worker as the pilot app).
       page 1 = confirm panel over the left column; s[0], s[1] = progress / result message of the request */
    if (st->page == 1) {
        fs_fill(b, 20, 292, 344, 176, PANEL); fs_frame(b, 20, 292, 344, 176, 2, AMBER);
        fs_text(b, 36, 326, n[10] ? "RESTORE ALL-WHEEL DRIVE?" : "SWITCH TO REAR-WHEEL DRIVE?", 19, INK, FS_LEFT);
        fs_text(b, 36, 358, n[10] ? "The transfer case is engaged again." : "Stays until the next ignition cycle.", 17, DIM, FS_LEFT);
        fs_text(b, 36, 386, "Only when the car is stationary", 17, DIM, FS_LEFT);
        fs_text(b, 36, 410, "and in Park.", 17, DIM, FS_LEFT);
        keys(b, st, K_XDRIVE_CONFIRM, 2);
    } else {
        if (st->s[0][0]) {
            fs_fill(b, 20, 404, 344, 64, PANEL); fs_frame(b, 20, 404, 344, 64, 1, n[11] ? AMBER : LINE);
            fs_text(b, 32, 430, st->s[0], 15, INK, FS_LEFT); fs_text(b, 32, 454, st->s[1], 15, INK, FS_LEFT);
        }
        keys(b, st, K_XDRIVE, 2);
    }
}

/* ------------------------------------------------- SportOwl ------------------------------------------------ */
static const char *const K_SPORT[] = {"RESET PEAKS"};
static void sbar(fs_buf *b, int x0, int y, int lo, int hi, int step, const char *unit, const char *name,
                 int val, int pk, int ok, const char *show) {
    int w = 400, h = 22, sk = 18, t; char u[16];
#define PX(v) (x0 + w * clampi((v) - lo, 0, hi - lo) / (hi - lo))
    fs_text(b, x0, y - 20, name, 17, DIM, FS_LEFT);
    fs_text(b, x0 + w + sk, y - 14, ok ? show : "--", 52, INK, FS_RIGHT);
    fs_slant(b, x0, y, w, h, sk, TRACK);
    if (ok) fs_slant(b, x0, y, PX(val) - x0, h, sk, AMBER);
    fs_fill(b, PX(pk) + sk - 2, y - 9, 4, 9, ok ? RED : FAINT);      /* a remembered peak beside "--" is drawn dim */
    fs_fill(b, x0, y + h + 6, w, 2, DIM);
    for (t = lo; t <= hi; t += step) { fs_fill(b, PX(t) - 1, y + h + 6, 2, 8, DIM); snprintf(u, sizeof u, "%d", t); fs_text(b, PX(t), y + h + 38, u, 19, DIM, FS_CENTER); }
    fs_text(b, x0 + w + 22, y + h + 38, unit, 19, DIM, FS_LEFT);
#undef PX
}
static void draw_sport(fs_buf *b, const fs_state *st) {
    const int *n = st->n; char t[32], p[16]; int cx = 720, cy = 262, R = 168, v = n[11], gx, gy, a;
    frame(b, st, "Sport Owl", "");
    fx(t, sizeof t, n[0] / 10, 10); { int hi = n[12] > 0 ? n[12] : 40; sbar(b, 40, 140, 0, hi, hi == 25 ? 5 : 10, "psi", "BOOST", n[0] / 100, n[6] / 100, v & 1, t); }
    snprintf(t, sizeof t, "%d", n[1]); sbar(b, 40, 340, 50, 150, 25, "\260C", "OIL TEMPERATURE", n[1], n[7], v & 2, t);
    snprintf(t, sizeof t, "%d", n[2]); { int hi = n[13] > 0 ? n[13] : 700; sbar(b, 960, 140, 0, hi, hi == 700 ? 100 : hi / 4, "Nm", "TORQUE", n[2], n[8], v & 4, t); }
    snprintf(t, sizeof t, "%d", n[3]); { int hi = n[14] > 0 ? n[14] : 600; sbar(b, 960, 340, 0, hi, hi / 4, "hp", "POWER", n[3], n[9], v & 8, t); }
    fs_fill(b, cx - R - 16, cy, 2 * R + 32, 1, FAINT); fs_fill(b, cx, cy - R - 16, 1, 2 * R + 32, FAINT);
    fs_ring(b, cx, cy, R, 2, 0, 360, DIM); fs_ring(b, cx, cy, R * 2 / 3, 2, 0, 360, DIM); fs_ring(b, cx, cy, R / 3, 2, 0, 360, FAINT);
    fs_text(b, cx + 8, cy - R + 20, "0.9", 17, DIM, FS_LEFT); fs_text(b, cx + 8, cy - R * 2 / 3 + 20, "0.6", 17, DIM, FS_LEFT);
    fs_text(b, cx + 8, cy - R / 3 + 20, "0.3", 17, DIM, FS_LEFT);
    gx = cx + clampi((v & 32) ? n[5] : 0, -900, 900) * R / 900; gy = cy + clampi(n[4], -900, 900) * R / 900;   /* the dot moves AGAINST the acceleration: down when accelerating (car test 2026-12-05) */
    { /* fading trail: the renderer remembers the last dot positions itself (each frame is otherwise stateless) */
      static int tx[6], ty[6], tn; int k;
      if (!(v & 16)) tn = 0;
      else if (!tn || (tx[tn - 1] - gx) * (tx[tn - 1] - gx) + (ty[tn - 1] - gy) * (ty[tn - 1] - gy) >= 16) {
          if (tn == 6) { for (k = 1; k < 6; ++k) { tx[k - 1] = tx[k]; ty[k - 1] = ty[k]; } tn = 5; }
          tx[tn] = gx; ty[tn] = gy; ++tn;
      }
      for (k = 0; k + 1 < tn; ++k) fs_disc(b, tx[k], ty[k], 7, AMBER, 40 + 30 * k); }
    fs_disc(b, gx, gy, 12, (v & 16) ? RED : FAINT, 255);
    a = n[4] < 0 ? -n[4] : n[4]; fx(t, sizeof t, a / 10, 100); strcat(t, " g");
    fs_text(b, cx, 470, (v & 16) ? t : "-- g", 34, INK, FS_CENTER);
    fx(p, sizeof p, n[10] / 10, 100); snprintf(t, sizeof t, "PEAK %s", p); fs_text(b, cx + 74, 470, t, 17, DIM, FS_LEFT);
    keys(b, st, K_SPORT, 1);
}

/* ----------------------------------------------- Track / Engine --------------------------------------------- */
/* v2.00 first cut: the dials show the tiles chosen in the PILOT app (its gauges.prefs); configure / colour keys
   come with the full-screen sub-pages, so only keys that work are drawn. */
/* accent colours of the dials (same six as the pilot dials); state n[121] selects one, default amber */
static const unsigned ACCENT[6] = {0xff4f1a, 0x58ceff, 0x6cdb93, 0xff4545, 0x20f1e6, 0xffb224};
static const char *const K_TRACK[] = {"RESET PEAKS", "CONFIGURE", "COLOUR"};
static const char *const K_TRACK_CFG[] = {"NEXT GAUGE", "CHANGE VALUE", "BACK"};
static const char *const K_ENGINE[] = {"CONFIGURE", "COLOUR"};
static const char *const K_ENGINE_CFG[] = {"NEXT VALUE", "CHANGE VALUE", "BACK"};
static void split(const char *vu, char *val, char *unit) {                /* "18.4|psi" */
    int i = 0, j = 0; while (vu[i] && vu[i] != '|' && i < 23) { val[i] = vu[i]; ++i; } val[i] = 0;
    if (vu[i] == '|') { ++i; while (vu[i] && j < 15) unit[j++] = vu[i++]; } unit[j] = 0;
}
static void draw_track(fs_buf *b, const fs_state *st) {
    int i;
    frame(b, st, "Track Owl", st->page == 1 ? "Configure" : "");
    for (i = 0; i < 8; ++i) {
        const int *n = &st->n[4 * i]; int cx = 180 + (i % 4) * 360, cy = 172 + (i / 4) * 212, R = 84, a0 = -125, x0, y0, x1, y1;
        char val[24], unit[16], nm[40];
        fs_ring(b, cx, cy, R, 14, a0, 125, TRACK);
        if (n[2] && n[0] > 0) fs_ring(b, cx, cy, R, 14, a0, a0 + 250 * clampi(n[0], 0, 1000) / 1000, ACCENT[clampi(st->n[121], 0, 5)]);
        if (n[1] >= 0) { int pa = a0 + 250 * clampi(n[1], 0, 1000) / 1000;
                         fs_polar(cx, cy, R - 12, pa, &x0, &y0); fs_polar(cx, cy, R + 12, pa, &x1, &y1); fs_line(b, x0, y0, x1, y1, 4, RED); }
        split(st->s[8 + i], val, unit);
        fs_text(b, cx, cy + 16, n[2] ? val : "--", 52, INK, FS_CENTER);
        fs_text(b, cx, cy + 42, unit, 19, DIM, FS_CENTER);
        upper(nm, st->s[i], sizeof nm); fs_text(b, cx, cy + 86, nm, 19, st->page == 1 && i == st->n[120] ? INK : DIM, FS_CENTER);
        if (st->page == 1 && i == st->n[120]) fs_frame(b, cx - 160, cy - 104, 320, 204, 2, AMBER);   /* gauge being configured */
    }
    if (st->page == 1) keys(b, st, K_TRACK_CFG, 3); else keys(b, st, K_TRACK, 3);
}
static void draw_engine(fs_buf *b, const fs_state *st) {
    const int *n = st->n; int cx = 300, cy = 286, R = 186, a0 = -130, k, j; char t[24];
    const int top = (n[4] == 8000 || n[4] == 9000) ? n[4] : 7000;      /* ring size: grows with the car */
    frame(b, st, "Engine Owl", st->page == 1 ? "Configure" : "");
    fs_ring(b, cx, cy, R, 22, a0, 130, TRACK);
    if ((n[2] & 1) && n[0] > 0) fs_ring(b, cx, cy, R, 22, a0, a0 + 260 * clampi(n[0], 0, top) / top, ACCENT[clampi(n[121], 0, 5)]);
    fs_ring(b, cx, cy, R, 22, a0 + 260 * (top - 500) / top, 130, RED);
    for (k = 0; k <= top / 1000; ++k) { int x, y; fs_polar(cx, cy, R - 40, a0 + 260 * k * 1000 / top, &x, &y); snprintf(t, sizeof t, "%d", k); fs_text(b, x, y + 8, t, 22, DIM, FS_CENTER); }
    if ((n[2] & 3) == 3) snprintf(t, sizeof t, "%d", n[3]); else strcpy(t, "--");     /* centre = calculated power; the ring is the rev counter */
    fs_text(b, cx, cy + 14, t, 84, INK, FS_CENTER); fs_text(b, cx, cy + 48, "HP", 19, DIM, FS_CENTER);
    if (n[2] & 2) snprintf(t, sizeof t, "%d Nm", n[1]); else strcpy(t, "-- Nm");
    fs_text(b, cx, cy + 112, t, 34, INK, FS_CENTER); fs_text(b, cx, cy + 136, "TORQUE", 15, DIM, FS_CENTER);
    for (j = 0; j < 6; ++j) {
        int x = 620 + (j % 2) * 404, y = 76 + (j / 2) * 134; char val[24], unit[16], nm[40];
        fs_fill(b, x, y, 380, 1, LINE);
        upper(nm, st->s[j], sizeof nm); fs_text(b, x, y + 34, nm, 19, DIM, FS_LEFT);
        split(st->s[6 + j], val, unit);
        fs_text(b, x + 380, y + 74, n[8 + 4 * j + 1] ? val : "--", 64, INK, FS_RIGHT); fs_text(b, x, y + 74, unit, 19, DIM, FS_LEFT);
        fs_fill(b, x, y + 92, 380, 10, TRACK);
        if (n[8 + 4 * j + 1]) fs_fill(b, x, y + 92, 380 * clampi(n[8 + 4 * j], 0, 1000) / 1000, 10, ACCENT[clampi(n[121], 0, 5)]);
        if (st->page == 1 && j == n[120]) fs_frame(b, x - 12, y + 6, 404, 112, 2, AMBER);   /* value being configured */
    }
    if (st->page == 1) keys(b, st, K_ENGINE_CFG, 3); else keys(b, st, K_ENGINE, 2);
}

/* ------------------------------------------------- Dyno Owl ------------------------------------------------ */
/* 2026-12-21. Five pages (FSD_P_*), layout of n[] = fs_state.h FSD_*, curves in st->dy, key labels in s[1..5] (the
 * plugin's dyno_app.c decides them), s[0] = message, s[6] = rejected-run line. Drawing = work/engineowl_recorder
 * (approved), with the renderer's own header and key row. No division by a run-time value: sdiv(). */
enum { AMBER_DIM = 0x7a5614, INK_DIM = 0x5d6266, BLUE_DIM = 0x2f5574 };
static int sdiv(int num, int den) {                       /* num / den, truncated toward zero; den <= 0 -> 0 */
    unsigned q = 0, rem = 0, a = (unsigned)(num < 0 ? -num : num), d = (unsigned)den; int i;
    if (den <= 0) return 0;
    for (i = 31; i >= 0; --i) { rem = (rem << 1) | ((a >> i) & 1u); if (rem >= d) { rem -= d; q |= 1u << i; } }
    return num < 0 ? -(int)q : (int)q;
}
static int dy_c(int deci) { return deci >= 0 ? (deci + 5) / 10 : -((-deci + 5) / 10); }      /* deci-degC -> degC */
static int nm_round(int dnm) { return dy_c(dnm); }                                         /* deci-Nm -> Nm */
static void dy_fx1(char *t, unsigned n, int v, int scale100) {   /* value x100 (scale100) or x10 shown with one decimal */
    if (scale100) v = v >= 0 ? (v + 5) / 10 : -((-v + 5) / 10);
    fx(t, n, v, 10);
}
typedef struct { int x, y, w, h, rlo, rhi, vlo, vhi; } dy_chart;
static int dy_x(const dy_chart *c, int rpm) { return c->x + sdiv(c->w * (clampi(rpm, c->rlo, c->rhi) - c->rlo), c->rhi - c->rlo); }
static int dy_y(const dy_chart *c, int v) { return c->y + c->h - sdiv(c->h * (clampi(v, c->vlo, c->vhi) - c->vlo), c->vhi - c->vlo); }
static int dy_bin_rpm(int i) { return (FS_DB0 + i) * 100 + 50; }
/* dashed or solid line; *ph carries the dash phase along a polyline (7 on, 5 off) */
static void dy_line(fs_buf *b, int x0, int y0, int x1, int y1, int thick, unsigned col, int *ph) {
    int dx = x1 - x0, dy = y1 - y0, adx = dx < 0 ? -dx : dx, ady = dy < 0 ? -dy : dy, n = adx > ady ? adx : ady, i, h = thick / 2;
    if (!ph) { fs_line(b, x0, y0, x1, y1, thick, col); return; }
    for (i = 0; i <= n; ++i) {
        if (*ph < 7) fs_fill(b, x0 + (n ? sdiv(dx * i, n) : 0) - h, y0 + (n ? sdiv(dy * i, n) : 0) - h, thick, thick, col);
        if (++*ph >= 12) *ph = 0;
    }
}
static void dy_axes(fs_buf *b, const dy_chart *c, int step, unsigned lcol, int right_labels, int xlabels, int div) {
    char t[16]; int r, v;
    fs_fill(b, c->x, c->y, c->w, c->h, PANEL);
    for (r = c->rlo; r <= c->rhi; r += 1000) {
        const int px = dy_x(c, r);
        fs_fill(b, px, c->y, 1, c->h, LINE);
        if (xlabels) { snprintf(t, sizeof t, "%d", r); fs_text(b, px, c->y + c->h + 24, t, 17, DIM, FS_CENTER); }
    }
    for (v = c->vlo; v <= c->vhi; v += step) {
        const int py = dy_y(c, v);
        fs_fill(b, c->x, py, c->w, 1, LINE);
        if (div == 100) snprintf(t, sizeof t, "%d", sdiv(v, 100));
        else if (div == 10) snprintf(t, sizeof t, "%d", sdiv(v, 10));
        else snprintf(t, sizeof t, "%d", v);
        fs_text(b, c->x - 10, py + 6, t, 17, lcol, FS_RIGHT);
        if (right_labels) fs_text(b, c->x + c->w + 10, py + 6, t, 17, INK, FS_LEFT);
    }
}
static void dy_dot(fs_buf *b, int x, int y, unsigned col) { fs_disc(b, x, y, 4, col, 255); fs_disc(b, x, y, 2, BG, 255); }
/* one channel of one run: dots per bin, lines between bins at most one empty bin apart (larger holes stay open);
 * bins marked lifted are drawn in the dim colour */
static void dy_series(fs_buf *b, const dy_chart *c, const short *v, const unsigned char *bf, unsigned need,
                      unsigned col, unsigned dimcol, int dashed, int dots, int thick) {
    int i, px = 0, py = 0, pi = -100, ph = 0;
    for (i = 0; i < FS_DB; ++i) {
        int x, y;
        if ((bf[i] & need) != need) continue;
        x = dy_x(c, dy_bin_rpm(i)); y = dy_y(c, v[i]);
        if (i - pi <= 2) dy_line(b, px, py, x, y, thick, ((bf[i] | bf[pi]) & FS_B_LIFTED) ? dimcol : col, dashed ? &ph : 0);
        px = x; py = y; pi = i;
    }
    if (dots) for (i = 0; i < FS_DB; ++i) if ((bf[i] & need) == need) dy_dot(b, dy_x(c, dy_bin_rpm(i)), dy_y(c, v[i]), (bf[i] & FS_B_LIFTED) ? dimcol : col);
}
/* peak marker of a channel at bin centre rpm; label above (below when `below`) */
static void dy_peak(fs_buf *b, const dy_chart *c, int rpm, int v, const char *label, unsigned col, int below) {
    const int x = dy_x(c, rpm), y = dy_y(c, v);
    fs_ring(b, x, y, 7, 2, 0, 360, col);
    fs_text(b, clampi(x, c->x + 50, c->x + c->w - 50), below ? y + 32 : y - 14, label, 19, col, FS_CENTER);
}
static int dy_bin_of(int rpm) { return rpm / 100 - FS_DB0; }
/* engine-speed axis: 2000..7000 rpm, extended to 8000 / 9000 at the top and to 1000 at the bottom when a run goes there */
static void dy_rpm_range(const fs_state *st, int both, int *lo, int *hi) {
    int i, w, mn = 99, mx = -1;
    for (w = 0; w < (both ? 2 : 1); ++w) for (i = 0; i < FS_DB; ++i) if (st->dy.bf[w][i] & FS_B_DATA) { if (i < mn) mn = i; if (i > mx) mx = i; }
    *lo = mx >= 0 && dy_bin_rpm(mn) < 2000 ? 1000 : 2000;
    *hi = mx < 0 || dy_bin_rpm(mx) <= 7000 ? 7000 : dy_bin_rpm(mx) <= 8000 ? 8000 : 9000;
}
/* torque / power scale: 0 .. top (whole Nm / hp), 100 steps */
static int dy_tq_top(const fs_state *st, int both) {
    int i, w, mx = 0, top = 400;
    for (w = 0; w < (both ? 2 : 1); ++w) for (i = 0; i < FS_DB; ++i) if (st->dy.bf[w][i] & FS_B_TQ) {
        if (st->dy.tq[w][i] > mx) mx = st->dy.tq[w][i];
        if (st->dy.hp[w][i] > mx) mx = st->dy.hp[w][i];
    }
    while (top < mx + 40 && top < 1500) top += 100;
    return top;
}
static void dy_fig(fs_buf *b, int x, int y, const char *label, const char *value, const char *unit, unsigned col) {
    fs_text(b, x, y, label, 17, DIM, FS_LEFT);
    fs_text(b, x, y + 40, value, 34, col, FS_LEFT);
    fs_text(b, x + 404, y + 40, unit, 17, DIM, FS_RIGHT);
}
static void dy_frame(fs_buf *b, const fs_state *st, const char *page) {
    const int *n = st->n; char u[48]; int x;
    frame(b, st, "Dyno Owl", page);
    if (st->page == FSD_P_READY || st->page == FSD_P_RUNS || st->page == FSD_P_COMPARE || !n[FSD_A]) return;   /* marks of the shown run */
    /* marks after the page name: same arithmetic as frame() */
    x = 28 + fs_img_logo.w + 18 + 17 + fs_text_w("DYNO OWL", 22) + 24;
    upper(u, page, sizeof u); x += fs_text_w(u, 19) + 24;
    if (!n[FSD_A_NUM]) { x += fs_text(b, x, 30, "NOT SAVED", 15, RED, FS_LEFT) + 16; }
    if (n[FSD_A_FLAGS] & 1) { x += fs_text(b, x, 30, "LIFTED", 15, AMBER, FS_LEFT) + 16; }      /* DY_F_LIFTED */
    if (n[FSD_A_KEEP])      { x += fs_text(b, x, 30, "KEPT", 15, BLUE, FS_LEFT) + 16; }
    if (n[FSD_A_FLAGS] & 2) { x += fs_text(b, x, 30, "MANUAL", 15, DIM, FS_LEFT) + 16; }       /* DY_F_MANUAL */
}
static void dy_keys(fs_buf *b, const fs_state *st) {
    const char *k[5]; int i, c = 0;
    for (i = 0; i < 5; ++i) { k[i] = st->s[1 + i]; if (k[i][0]) c = i + 1; }
    keys(b, st, k, c);
}
static void dy_runpage(char *pg, unsigned n, const fs_state *st, const char *what) {
    if (st->n[FSD_A_NUM]) snprintf(pg, n, "Run %d %s %s", st->n[FSD_A_NUM], OWL_DOT, what); else snprintf(pg, n, "%s", what);
}

static void draw_dyno_ready(fs_buf *b, const fs_state *st) {
    const int *n = st->n, state = n[FSD_STATE], live = (st->flags & FS_FLAG_LIVE) != 0, ok = live ? n[FSD_LIVE_OK] : 0;
    char t[64], h[64]; int w, top, i;
    dy_frame(b, st, "Ready");
    if (state == 2) {
        w = fs_text(b, 80, 150, "RECORDING", 64, RED, FS_LEFT);
        snprintf(t, sizeof t, OWL_N(n[FSD_POINTS], "%d.%d s %s %d points", "%d.%d s %s %d points", "%d.%d s %s %d points"), n[FSD_TENTHS] / 10, n[FSD_TENTHS] % 10, OWL_DOT, n[FSD_POINTS]);
        fs_text(b, 80 + w + 24, 150, t, 34, INK, FS_LEFT);
    } else fs_text(b, 80, 150, state == 1 ? "ARMED" : "READY", 84, state == 1 ? AMBER : INK, FS_LEFT);
    if (!live) strcpy(t, "No link to the engine unit yet.");
    else if (n[FSD_MANUAL]) strcpy(t, state == 2 ? "Press STOP at the end of the pull." : "No pedal value on this car: use START and STOP.");
    else if (state == 2) strcpy(t, "Stops when you lift, change gear or stop gaining speed.");
    else if (state == 1) strcpy(t, "Recording starts at full throttle and stops when you lift.");
    else strcpy(t, "Press ARM, then one full-throttle pull in one gear.");
    fs_text(b, 84, 196, t, 22, live ? INK : AMBER, FS_LEFT);
    if (st->s[6][0]) fs_text(b, 84, 228, st->s[6], 19, AMBER, FS_LEFT);
    else fs_text(b, 84, 228, "A gear change ends the recording.", 19, DIM, FS_LEFT);
    /* engine speed */
    top = (ok & 1) && n[FSD_RPM] > 8000 ? 9000 : (ok & 1) && n[FSD_RPM] > 7000 ? 8000 : 7000;
    fs_text(b, 84, 268, "ENGINE SPEED", 17, DIM, FS_LEFT);
    if (ok & 1) snprintf(t, sizeof t, "%d", n[FSD_RPM]); else strcpy(t, "--");
    fs_text(b, 84, 318, t, 42, INK, FS_LEFT);
    fs_fill(b, 250, 288, 560, 26, PANEL);
    if (ok & 1) fs_fill(b, 250, 288, sdiv(560 * clampi(n[FSD_RPM], 0, top), top), 26, AMBER);
    for (i = 0; i <= top / 1000; ++i) { snprintf(h, sizeof h, "%d", i); fs_text(b, 250 + sdiv(560 * i * 1000, top), 340, h, 17, DIM, FS_CENTER); }
    /* accelerator pedal with the start mark */
    fs_text(b, 84, 392, "PEDAL", 17, DIM, FS_LEFT);
    if (ok & 2) snprintf(t, sizeof t, "%d %%", (n[FSD_PEDAL] + 5) / 10); else strcpy(t, "--");
    fs_text(b, 84, 442, t, 42, INK, FS_LEFT);
    fs_fill(b, 250, 412, 560, 26, PANEL);
    if (ok & 2) fs_fill(b, 250, 412, 560 * clampi(n[FSD_PEDAL], 0, 1000) / 1000, 26, n[FSD_PEDAL] >= n[FSD_FULL] ? AMBER : DIM);
    if (!n[FSD_MANUAL]) {
        const int mx = 250 + 560 * clampi(n[FSD_FULL], 0, 1000) / 1000;
        fs_fill(b, mx - 1, 404, 2, 42, AMBER);
        fs_text(b, mx, 468, "start", 17, AMBER, FS_CENTER);
    } else fs_text(b, 250, 468, "no pedal value: recording runs from START to STOP", 17, DIM, FS_LEFT);
    if (st->s[0][0]) fs_text(b, 84, 476, st->s[0], 15, RED, FS_LEFT);
    /* comparable run */
    fs_fill(b, 900, 84, 480, 376, PANEL);
    fs_text(b, 928, 124, "FOR A COMPARABLE RUN", 17, DIM, FS_LEFT);
    for (i = 0; i < 3; ++i) {
        const int y = 168 + i * 96; unsigned c = FAINT; const char *name = i == 0 ? "Oil temperature" : i == 1 ? "Gear" : "Intake temperature";
        strcpy(t, "--"); strcpy(h, "no value yet");
        if (i == 0 && (ok & 8)) {
            snprintf(t, sizeof t, "%d %sC", dy_c(n[FSD_OIL]), OWL_DEG);
            if (n[FSD_OIL] >= 800) { c = OKC; strcpy(h, "warm"); } else { c = AMBER; strcpy(h, "not warm yet: under 80 \260C"); }
        } else if (i == 1 && (ok & 4)) {
            snprintf(t, sizeof t, "%d", n[FSD_GEAR]);
            if (n[FSD_REF_RUN] && n[FSD_REF_GEAR] > 0 && n[FSD_REF_GEAR] != n[FSD_GEAR]) {
                c = AMBER; snprintf(h, sizeof h, "run %d was in gear %d", n[FSD_REF_RUN], n[FSD_REF_GEAR]); }
            else { c = OKC; strcpy(h, "hold it for the whole pull"); }
        } else if (i == 2 && (ok & 16)) {
            const int now = dy_c(n[FSD_IAT]);
            snprintf(t, sizeof t, "%d %sC", now, OWL_DEG);
            if (n[FSD_REF_RUN] && n[FSD_REF_IAT] != FSD_NONE) {
                const int ref = dy_c(n[FSD_REF_IAT]), d = now - ref;
                if (d <= 3 && d >= -3) { c = OKC; snprintf(h, sizeof h, "close to run %d (%d %sC)", n[FSD_REF_RUN], ref, OWL_DEG); }
                else { c = AMBER; snprintf(h, sizeof h, d > 0 ? "higher than run %d (%d %sC)" : "lower than run %d (%d %sC)", n[FSD_REF_RUN], ref, OWL_DEG); }
            } else { c = OKC; strcpy(h, "no earlier run to compare"); }
        }
        fs_disc(b, 938, y + 2, 7, c, 255);
        fs_text(b, 960, y + 9, name, 22, INK, FS_LEFT);
        fs_text(b, 1352, y + 9, t, 22, INK, FS_RIGHT);
        fs_text(b, 960, y + 38, h, 17, DIM, FS_LEFT);
    }
    dy_keys(b, st);
}

static void draw_dyno_result(fs_buf *b, const fs_state *st) {
    const int *n = st->n; char pg[48], t[40], u[48]; dy_chart c; int top, pk_tq_x, pk_hp_x, i;
    dy_runpage(pg, sizeof pg, st, "Result");
    dy_frame(b, st, pg);
    if (!n[FSD_A]) { fs_text(b, 96, 120, "No run to show.", 26, DIM, FS_LEFT); dy_keys(b, st); return; }
    c.x = 96; c.y = 86; c.w = 840; c.h = 330; dy_rpm_range(st, 0, &c.rlo, &c.rhi);
    top = dy_tq_top(st, 0); c.vlo = 0; c.vhi = top;
    dy_axes(b, &c, top > 800 ? 200 : 100, AMBER, 1, 1, 1);
    fs_text(b, c.x, c.y - 10, "TORQUE Nm", 17, AMBER, FS_LEFT);
    fs_text(b, c.x + c.w, c.y - 10, "POWER hp", 17, INK, FS_RIGHT);
    fs_text(b, c.x + c.w / 2, c.y + c.h + 50, "engine speed, rpm", 17, DIM, FS_CENTER);
    for (i = 0; i < FS_DB; ++i) if (st->dy.bf[0][i] & FS_B_KNOCK) {    /* knock marks on the bottom edge */
        const int bw = sdiv(c.w * 100, c.rhi - c.rlo) > 4 ? sdiv(c.w * 100, c.rhi - c.rlo) : 4, x = dy_x(&c, dy_bin_rpm(i));
        fs_fill(b, x - bw / 2, c.y + c.h - 14, bw, 14, RED);
    }
    dy_series(b, &c, st->dy.tq[0], st->dy.bf[0], FS_B_TQ, AMBER, AMBER_DIM, 0, 1, 3);
    dy_series(b, &c, st->dy.hp[0], st->dy.bf[0], FS_B_TQ, INK, INK_DIM, 0, 1, 3);
    if (n[FSD_A_TQ_RPM] > 0 && dy_bin_of(n[FSD_A_TQ_RPM]) >= 0 && dy_bin_of(n[FSD_A_TQ_RPM]) < FS_DB &&
        n[FSD_A_PWR_RPM] > 0 && dy_bin_of(n[FSD_A_PWR_RPM]) >= 0 && dy_bin_of(n[FSD_A_PWR_RPM]) < FS_DB) {
        const int tq = st->dy.tq[0][dy_bin_of(n[FSD_A_TQ_RPM])], hp = st->dy.hp[0][dy_bin_of(n[FSD_A_PWR_RPM])];
        const int ty = dy_y(&c, tq), hy = dy_y(&c, hp);
        pk_tq_x = dy_x(&c, n[FSD_A_TQ_RPM]); pk_hp_x = dy_x(&c, n[FSD_A_PWR_RPM]);
        snprintf(t, sizeof t, "%d Nm", tq); dy_peak(b, &c, n[FSD_A_TQ_RPM], tq, t, AMBER, 0);
        snprintf(t, sizeof t, "%d hp", hp);
        dy_peak(b, &c, n[FSD_A_PWR_RPM], hp, t, INK, (pk_hp_x - pk_tq_x < 130 && pk_tq_x - pk_hp_x < 130 && hy - ty < 40 && ty - hy < 40) || hy < c.y + 30);
    }
    /* right column */
    if (n[FSD_A_PWR_RPM] > 0) { snprintf(t, sizeof t, "%d", n[FSD_A_PWR]); snprintf(u, sizeof u, "hp at %d rpm", n[FSD_A_PWR_RPM]); }
    else { strcpy(t, "--"); u[0] = 0; }
    dy_fig(b, 1000, 86, "PEAK POWER", t, u, INK);
    if (n[FSD_A_TQ_RPM] > 0) { snprintf(t, sizeof t, "%d", nm_round(n[FSD_A_TQ])); snprintf(u, sizeof u, "Nm at %d rpm", n[FSD_A_TQ_RPM]); }
    else { strcpy(t, "--"); u[0] = 0; }
    dy_fig(b, 1000, 162, "PEAK TORQUE", t, u, AMBER);
    if (n[FSD_A_BOOST_RPM] > 0) {
        dy_fx1(t, sizeof t, n[FSD_A_BOOST], 1);
        if (n[FSD_A_BOOST_TGT] != FSD_NONE) { char g[16]; dy_fx1(g, sizeof g, n[FSD_A_BOOST_TGT], 1); snprintf(u, sizeof u, "psi, target %s", g); }
        else strcpy(u, "psi, no target value");
    } else { strcpy(t, "--"); strcpy(u, "no boost value"); }
    dy_fig(b, 1000, 238, "PEAK BOOST", t, u, INK);
    if (n[FSD_A_KNOCK] < 0) { fx(t, sizeof t, n[FSD_A_KNOCK], 10); strcat(t, "\260"); snprintf(u, sizeof u, "at %d to %d rpm", n[FSD_A_KNOCK_LO], n[FSD_A_KNOCK_HI]); }
    else { strcpy(t, "0.0\260"); strcpy(u, "none recorded"); }
    dy_fig(b, 1000, 314, "KNOCK RETARD", t, u, n[FSD_A_KNOCK] < 0 ? RED : INK);
    { char g[12], ms[12];
      if (n[FSD_A_GEAR] > 0) snprintf(g, sizeof g, "%d", n[FSD_A_GEAR]); else strcpy(g, "--");
      snprintf(ms, sizeof ms, "%d.%d", n[FSD_A_MS] / 1000, (n[FSD_A_MS] % 1000) / 100);
      snprintf(u, sizeof u, OWL_N(n[FSD_A_N], "Gear %s %s %s s %s %d points", "Gear %s %s %s s %s %d points", "Gear %s %s %s s %s %d points"), g, OWL_DOT, ms, OWL_DOT, n[FSD_A_N]);
      fs_text(b, 1000, 404, u, 17, DIM, FS_LEFT);
      if (n[FSD_A_OIL] != FSD_NONE) snprintf(g, sizeof g, "%d %sC", dy_c(n[FSD_A_OIL]), OWL_DEG); else strcpy(g, "--");
      if (n[FSD_A_IAT] != FSD_NONE) snprintf(ms, sizeof ms, "%d %sC", dy_c(n[FSD_A_IAT]), OWL_DEG); else strcpy(ms, "--");
      snprintf(u, sizeof u, "oil %s %s intake %s", g, OWL_DOT, ms);
      fs_text(b, 1000, 428, u, 17, DIM, FS_LEFT); }
    fs_text(b, 1000, 456, "estimated from the engine unit", 15, DIM, FS_LEFT);
    if (st->s[0][0]) fs_text(b, 1000, 476, st->s[0], 15, RED, FS_LEFT);
    dy_keys(b, st);
}

static void draw_dyno_boost(fs_buf *b, const fs_state *st) {
    const int *n = st->n; char pg[48], t[40], u[48]; dy_chart c, d; int i, mn = 1 << 30, mx = -(1 << 30), have = 0, tmn = 0, tmx = 0;
    dy_runpage(pg, sizeof pg, st, "Boost + timing");
    dy_frame(b, st, pg);
    if (!n[FSD_A]) { fs_text(b, 96, 120, "No run to show.", 26, DIM, FS_LEFT); dy_keys(b, st); return; }
    for (i = 0; i < FS_DB; ++i) {
        const unsigned f = st->dy.bf[0][i];
        if (f & FS_B_BOOST) { have = 1; if (st->dy.boost[i] < mn) mn = st->dy.boost[i]; if (st->dy.boost[i] > mx) mx = st->dy.boost[i]; }
        if (f & FS_B_BTGT)  { have = 1; if (st->dy.btgt[i] < mn) mn = st->dy.btgt[i]; if (st->dy.btgt[i] > mx) mx = st->dy.btgt[i]; }
        if (f & FS_B_TIMING) { if (st->dy.timing[i] < tmn) tmn = st->dy.timing[i]; if (st->dy.timing[i] > tmx) tmx = st->dy.timing[i]; }
    }
    /* boost chart: 5 psi steps around the data, at least 10 psi tall */
    c.x = 96; c.y = 84; c.w = 840; c.h = 160; dy_rpm_range(st, 0, &c.rlo, &c.rhi);
    c.vlo = -1500; if (have) while (c.vlo + 500 <= mn && c.vlo < 4500) c.vlo += 500;
    c.vhi = c.vlo + 1000; if (have) while (c.vhi < mx && c.vhi < 6000) c.vhi += 500;
    if (!have) { c.vlo = 0; c.vhi = 2500; }
    dy_axes(b, &c, 500, DIM, 0, 0, 100);
    fs_text(b, c.x, c.y - 10, "BOOST psi", 17, DIM, FS_LEFT);
    { int ph = 0; dy_line(b, 640, 68, 680, 68, 2, DIM, &ph); }
    fs_text(b, 688, 74, "target", 17, DIM, FS_LEFT);
    fs_fill(b, 770, 67, 40, 3, AMBER); fs_text(b, 818, 74, "actual", 17, AMBER, FS_LEFT);
    if (!have) fs_text(b, c.x + c.w / 2, c.y + 90, "no boost value recorded", 19, DIM, FS_CENTER);
    dy_series(b, &c, st->dy.btgt, st->dy.bf[0], FS_B_BTGT, DIM, FAINT, 1, 0, 2);
    dy_series(b, &c, st->dy.boost, st->dy.bf[0], FS_B_BOOST, AMBER, AMBER_DIM, 0, 1, 3);
    /* timing chart: 5 deg steps, at least 0..15; knock retard as red bars from the top, three times larger */
    d = c; d.y = 282; d.h = 150; d.vlo = 0; while (d.vlo > tmn) d.vlo -= 50; d.vhi = 150; while (d.vhi < tmx && d.vhi < 600) d.vhi += 50;
    dy_axes(b, &d, 50, DIM, 0, 1, 10);
    fs_text(b, d.x, d.y - 10, "IGNITION TIMING \260", 17, DIM, FS_LEFT);
    fs_fill(b, 640, 262, 12, 12, RED); fs_text(b, 660, 274, "knock retard, drawn three times larger", 17, DIM, FS_LEFT);
    for (i = 0; i < FS_DB; ++i) if (st->dy.bf[0][i] & FS_B_KNOCK) {
        const int x = dy_x(&d, dy_bin_rpm(i)), hh = clampi(sdiv(d.h * 3 * -st->dy.knock[i], d.vhi - d.vlo), 2, d.h);
        fs_fill(b, x - 5, d.y, 10, hh, RED);
    }
    dy_series(b, &d, st->dy.timing, st->dy.bf[0], FS_B_TIMING, INK, INK_DIM, 0, 1, 3);
    { int any = 0; for (i = 0; i < FS_DB; ++i) if (st->dy.bf[0][i] & FS_B_TIMING) any = 1;
      if (!any) fs_text(b, d.x + d.w / 2, d.y + 84, "no timing value recorded", 19, DIM, FS_CENTER); }
    /* right column */
    if (n[FSD_A_REACH_RPM] > 0) { snprintf(t, sizeof t, "%d", n[FSD_A_REACH_RPM]); strcpy(u, "rpm"); } else { strcpy(t, "--"); strcpy(u, have ? "not reached" : ""); }
    dy_fig(b, 1000, 86, "BOOST REACHED TARGET", t, u, INK);
    if (n[FSD_A_SHORT_RPM] > 0 && n[FSD_A_SHORT] > 0) {
        dy_fx1(t, sizeof t, -n[FSD_A_SHORT], 1);
        if (n[FSD_A_REACH_RPM] > 0) snprintf(u, sizeof u, "psi above %d rpm", n[FSD_A_REACH_RPM]); else snprintf(u, sizeof u, "psi at %d rpm", n[FSD_A_SHORT_RPM]);
    } else if (n[FSD_A_SHORT_RPM] > 0) { strcpy(t, "0.0"); strcpy(u, "psi, never under target"); }
    else { strcpy(t, "--"); strcpy(u, "no target value"); }
    dy_fig(b, 1000, 162, "LARGEST SHORTFALL", t, u, n[FSD_A_SHORT] > 0 ? AMBER : INK);
    if (n[FSD_A_TOP_RPM] > 0) { fx(t, sizeof t, n[FSD_A_TOP_TIM], 10); strcat(t, "\260"); snprintf(u, sizeof u, "at %d rpm", n[FSD_A_TOP_RPM]); }
    else { strcpy(t, "--"); strcpy(u, "no timing value"); }
    dy_fig(b, 1000, 238, "TIMING AT THE TOP", t, u, INK);
    if (n[FSD_A_AFR_LO] > 0) { char a1[12], a2[12]; dy_fx1(a1, sizeof a1, n[FSD_A_AFR_LO], 1); dy_fx1(a2, sizeof a2, n[FSD_A_AFR_HI], 1);
                               if (n[FSD_A_AFR_LO] == n[FSD_A_AFR_HI]) strcpy(t, a1); else snprintf(t, sizeof t, "%s to %s", a1, a2); }
    else strcpy(t, "--");
    dy_fig(b, 1000, 314, "AFR", t, "", INK);
    if (st->s[0][0]) fs_text(b, 1000, 476, st->s[0], 15, RED, FS_LEFT);
    dy_keys(b, st);
}

static void dy_row_text(char *t, unsigned n, const int *row) {
    const int g = row[1] & 0xFF;
    char a[16], c2[16];
    if (g > 0) snprintf(a, sizeof a, "gear %d", g); else strcpy(a, "gear --");
    if (row[4] != FSD_NONE) snprintf(c2, sizeof c2, "%d %sC", dy_c(row[4]), OWL_DEG); else strcpy(c2, "-- \260C");
    snprintf(t, n, "%s %s %s", a, OWL_DOT, c2);
}
static void draw_dyno_compare(fs_buf *b, const fs_state *st) {
    const int *n = st->n; char t[48]; dy_chart c; int i, top, cnt = clampi(n[FSD_L_COUNT], 0, FSD_L_MAX), sel[FSD_L_MAX], ns = 0, y;
    dy_frame(b, st, "Compare");
    if (!n[FSD_A]) { fs_text(b, 96, 120, "No run to show.", 26, DIM, FS_LEFT); dy_keys(b, st); return; }
    c.x = 96; c.y = 86; c.w = 800; c.h = 340; dy_rpm_range(st, n[FSD_B], &c.rlo, &c.rhi);
    top = dy_tq_top(st, n[FSD_B]); c.vlo = 0; c.vhi = top;
    dy_axes(b, &c, top > 800 ? 200 : 100, DIM, 0, 1, 1);
    fs_text(b, c.x, c.y - 10, "TORQUE Nm AND POWER hp", 17, DIM, FS_LEFT);
    fs_fill(b, 520, 67, 40, 3, INK); fs_text(b, 568, 74, "torque", 17, DIM, FS_LEFT);
    { int ph = 0; dy_line(b, 660, 68, 700, 68, 2, INK, &ph); } fs_text(b, 708, 74, "power", 17, DIM, FS_LEFT);
    fs_text(b, c.x + c.w / 2, c.y + c.h + 50, "engine speed, rpm", 17, DIM, FS_CENTER);
    if (n[FSD_B]) {
        dy_series(b, &c, st->dy.tq[1], st->dy.bf[1], FS_B_TQ, BLUE, BLUE_DIM, 0, 0, 3);
        dy_series(b, &c, st->dy.hp[1], st->dy.bf[1], FS_B_TQ, BLUE, BLUE_DIM, 1, 0, 3);
    }
    dy_series(b, &c, st->dy.tq[0], st->dy.bf[0], FS_B_TQ, AMBER, AMBER_DIM, 0, 0, 3);
    dy_series(b, &c, st->dy.hp[0], st->dy.bf[0], FS_B_TQ, AMBER, AMBER_DIM, 1, 0, 3);
    /* difference box */
    fs_fill(b, 960, 84, 440, 150, PANEL);
    if (n[FSD_B]) {
        const int dp = n[FSD_A_PWR] - n[FSD_B_PWR], dt = nm_round(n[FSD_A_TQ]) - nm_round(n[FSD_B_TQ]);
        snprintf(t, sizeof t, "RUN %d AGAINST RUN %d", n[FSD_A_NUM], n[FSD_B_NUM]); fs_text(b, 984, 116, t, 17, DIM, FS_LEFT);
        fs_text(b, 984, 160, "Peak power", 19, INK, FS_LEFT);
        snprintf(t, sizeof t, "%s%d hp", dp > 0 ? "+" : "", dp); fs_text(b, 1376, 162, t, 26, dp >= 0 ? OKC : RED, FS_RIGHT);
        fs_text(b, 984, 200, "Peak torque", 19, INK, FS_LEFT);
        snprintf(t, sizeof t, "%s%d Nm", dt > 0 ? "+" : "", dt); fs_text(b, 1376, 202, t, 26, dt >= 0 ? OKC : RED, FS_RIGHT);
    } else {
        fs_text(b, 984, 130, "Nothing to compare with:", 22, INK, FS_LEFT);
        fs_text(b, 984, 166, n[FSD_OTHERS] ? "the other runs could not be read." : "no other run is stored.", 19, DIM, FS_LEFT);
        fs_text(b, 984, 200, "Record another pull first.", 19, DIM, FS_LEFT);
    }
    /* run list: both shown runs, then the newest others, at most six rows, newest first */
    for (i = 0; i < cnt; ++i) sel[i] = 0;
    for (i = 0; i < cnt; ++i) { const int num = n[FSD_L0 + 5 * i]; if (num == n[FSD_A_NUM] || (n[FSD_B] && num == n[FSD_B_NUM])) { sel[i] = 1; ++ns; } }
    for (i = 0; i < cnt && ns < 6; ++i) if (!sel[i]) { sel[i] = 1; ++ns; }
    y = 248;
    for (i = 0; i < cnt; ++i) {
        const int *row = &n[FSD_L0 + 5 * i], num = row[0];
        const int isa = num == n[FSD_A_NUM], isb = n[FSD_B] && num == n[FSD_B_NUM];
        if (!sel[i]) continue;
        fs_fill(b, 960, y, 440, 34, PANEL);
        if (isa || isb) fs_fill(b, 960, y, 6, 34, isa ? AMBER : BLUE);
        snprintf(t, sizeof t, "RUN %d", num); fs_text(b, 984, y + 25, t, 19, isa || isb ? INK : DIM, FS_LEFT);
        dy_row_text(t, sizeof t, row); fs_text(b, 1070, y + 25, t, 17, DIM, FS_LEFT);
        snprintf(t, sizeof t, "%d hp", row[2]); fs_text(b, 1376, y + 25, t, 19, INK, FS_RIGHT);
        if (row[1] & (1 << 16)) fs_text(b, 1296, y + 25, "KEPT", 15, BLUE, FS_RIGHT);
        y += 38;
    }
    if (st->s[0][0]) fs_text(b, 960, 476, st->s[0], 15, RED, FS_LEFT);
    dy_keys(b, st);
}

static void draw_dyno_runs(fs_buf *b, const fs_state *st) {
    const int *n = st->n, cnt = clampi(n[FSD_L_COUNT], 0, FSD_L_MAX), cur = clampi(n[FSD_L_CURSOR], 0, FSD_L_MAX - 1); char t[48]; int i;
    dy_frame(b, st, "Runs");
    if (!cnt) {
        fs_text(b, 96, 140, "No runs are stored yet.", 30, INK, FS_LEFT);
        fs_text(b, 96, 184, "Press ARM on the Ready page and do one full-throttle pull in one gear.", 19, DIM, FS_LEFT);
        fs_text(b, 96, 214, "The last ten runs are kept; a run marked KEPT is never pushed out.", 19, DIM, FS_LEFT);
        if (st->s[0][0]) fs_text(b, 96, 476, st->s[0], 15, RED, FS_LEFT);
        dy_keys(b, st); return;
    }
    fs_text(b, 60, 72, "RUN", 15, DIM, FS_LEFT); fs_text(b, 250, 72, "GEAR", 15, DIM, FS_LEFT);
    fs_text(b, 560, 72, "PEAK POWER", 15, DIM, FS_RIGHT); fs_text(b, 800, 72, "PEAK TORQUE", 15, DIM, FS_RIGHT);
    fs_text(b, 990, 72, "INTAKE", 15, DIM, FS_RIGHT);
    for (i = 0; i < cnt; ++i) {
        const int *row = &n[FSD_L0 + 5 * i], y = 80 + i * 39, fl = (row[1] >> 8) & 0xFF; int x = 1040;
        fs_fill(b, 40, y, 1360, 1, LINE);
        if (i == cur) { fs_fill(b, 40, y + 3, 1360, 34, PANEL); fs_frame(b, 40, y + 3, 1360, 34, 2, AMBER); }
        if (n[FSD_A] && row[0] == n[FSD_A_NUM]) fs_fill(b, 44, y + 7, 5, 26, AMBER);
        snprintf(t, sizeof t, "RUN %d", row[0]); fs_text(b, 60, y + 29, t, 22, i == cur ? INK : DIM, FS_LEFT);
        if ((row[1] & 0xFF) > 0) snprintf(t, sizeof t, "%d", row[1] & 0xFF); else strcpy(t, "--");
        fs_text(b, 250, y + 29, t, 22, INK, FS_LEFT);
        snprintf(t, sizeof t, "%d hp", row[2]); fs_text(b, 560, y + 29, t, 22, INK, FS_RIGHT);
        snprintf(t, sizeof t, "%d Nm", nm_round(row[3])); fs_text(b, 800, y + 29, t, 22, AMBER, FS_RIGHT);
        if (row[4] != FSD_NONE) snprintf(t, sizeof t, "%d %sC", dy_c(row[4]), OWL_DEG); else strcpy(t, "--");
        fs_text(b, 990, y + 29, t, 22, INK, FS_RIGHT);
        if (fl & 1) x += fs_text(b, x, y + 27, "LIFTED", 15, AMBER, FS_LEFT) + 18;
        if (row[1] & (1 << 16)) x += fs_text(b, x, y + 27, "KEPT", 15, BLUE, FS_LEFT) + 18;
        if (fl & 2) x += fs_text(b, x, y + 27, "MANUAL", 15, DIM, FS_LEFT) + 18;
    }
    if (st->s[0][0]) fs_text(b, 60, 476, st->s[0], 15, RED, FS_LEFT);
    dy_keys(b, st);
}

static void draw_dyno(fs_buf *b, const fs_state *st) {
    switch (st->page) {
    case FSD_P_RESULT:  draw_dyno_result(b, st); break;
    case FSD_P_BOOST:   draw_dyno_boost(b, st); break;
    case FSD_P_COMPARE: draw_dyno_compare(b, st); break;
    case FSD_P_RUNS:    draw_dyno_runs(b, st); break;
    default:            draw_dyno_ready(b, st); break;
    }
}

int fs_screen_keys(int app) {
    switch (app) { case FS_APP_TUNING: return 5; case FS_APP_HEALTH: return 2; case FS_APP_XDRIVE: return 2;
                   case FS_APP_SPORT: return 1; case FS_APP_TRACK: return 3; case FS_APP_ENGINE: return 3; case FS_APP_DYNO: return 5; case FS_APP_LIGHT: return FSL_KEYS; default: return 0; }
}
void fs_screen_draw(fs_buf *b, const fs_state *st) {
    switch (st->app) {
    case FS_APP_TUNING: draw_tuning(b, st); break;   case FS_APP_HEALTH: draw_health(b, st); break;
    case FS_APP_XDRIVE: draw_xdrive(b, st); break;   case FS_APP_SPORT:  draw_sport(b, st); break;
    case FS_APP_TRACK:  draw_track(b, st); break;    case FS_APP_ENGINE: draw_engine(b, st); break;
    case FS_APP_DYNO:   draw_dyno(b, st); break;     case FS_APP_LIGHT:  fs_light_draw(b, st); break;
    default: fs_fill(b, 0, 0, b->w, b->h, BG); break;
    }
}
