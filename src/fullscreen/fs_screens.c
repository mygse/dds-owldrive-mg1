/* fs_screens.c - the six approved V2 screens (spec = work/v2_design/deck-v2-designs.html, approved 2026-12-02).
 * Coordinates are the spec's 1440x540 panel pixels. Stateless: draws one full frame from an fs_state. */
#include "fs_state.h"
#include <stdio.h>
#include <string.h>

enum { BG = 0x06080a, PANEL = 0x0e1317, LINE = 0x232c34, INK = 0xe9edf0, DIM = 0x7d8a94, FAINT = 0x3a454e,
       AMBER = 0xffb224, BLUE = 0x63b3f4, RED = 0xff5a36, OKC = 0x58c283, TRACK = 0x161d23, WHITE = 0xffffff };
#define VERSION "v2.36"   /* version of the full-screen line (renderer); bump with versions.json */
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
static void upper(char *d, const char *s, unsigned n) {
    unsigned i; for (i = 0; s[i] && i + 1 < n; ++i) d[i] = (s[i] >= 'a' && s[i] <= 'z') ? (char)(s[i] - 32) : s[i]; d[i] = 0; }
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
    fs_text(b, 1412, 30, VERSION, 19, DIM, FS_RIGHT);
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
    case FS_APP_HEALTH: return 4;
    case FS_APP_XDRIVE: return 2;
    case FS_APP_SPORT:  return 1;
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

/* ------------------------------------------------ TuningOwl ------------------------------------------------ */
/* catalogue order = tuning_rows.h TR_*; bar range in display units (x100 = 1: lo / hi in hundredths of the unit).
 * 0..15 unchanged; 16..29 (package 29) take their range from OV_DEF (owl_values.c). */
enum { TR_N = 30 };
static const struct { const char *name, *unit; int lo, hi, x100; } TR[TR_N] = {
    {"Boost", "psi", -15, 30, 0}, {"Intake temp", "\260C", 0, 80, 0}, {"AFR", "", 10, 18, 0}, {"Rail", "bar", 0, 250, 0},
    {"Timing", "\260", -10, 40, 0}, {"Knock retard", "\260", -8, 2, 0}, {"Torque", "Nm", 0, 800, 0}, {"RPM", "", 0, 7000, 0},
    {"Power", "hp", 0, 600, 0}, {"Coolant", "\260C", 40, 130, 0}, {"Oil press", "bar", 0, 7, 0}, {"Oil temp", "\260C", 40, 150, 0},
    {"Battery", "V", 10, 16, 0}, {"Knock max", "V\267ms", 0, 5, 0}, {"", "", 0, 1, 0}, {"Trans temp", "\260C", 20, 130, 0},
    {"Road speed", "km/h", 0, 300, 0}, {"Gear", "", 0, 8, 0}, {"Air mass", "kg/h", 0, 1000, 0}, {"Throttle", "%", 0, 100, 0},
    {"Engine load", "%", 0, 100, 0}, {"Ambient", "hPa", 800, 1100, 0}, {"Lambda", "", 70, 130, 1},
    {"Fuel trim short", "%", -25, 25, 0}, {"Fuel trim long", "%", -25, 25, 0}, {"Accel forward", "g", -1, 1, 0},
    {"Accel sideways", "g", -1, 1, 0}, {"Intake cam", "\260", -60, 60, 0}, {"Exhaust cam", "\260", -60, 60, 0},
    {"Peak boost", "psi", -15, 30, 0} };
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
            if (n == 8) snprintf(t, sizeof t, "BANK %d \267 CYLINDERS %d - %d", g + 1, cyl[first], cyl[first + cnt - 1]);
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
      if (st->n[117] > 0) snprintf(pg, sizeof pg, "Live \267 %d.%d/s", st->n[117] / 10, st->n[117] % 10); else strcpy(pg, "Live");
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
static const char *const K_HEALTH[] = {"PRIMARY SCAN", "FULL SCAN", "NEXT", "VEHICLE INFO"};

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
    char t[64]; int i, x, cells = clampi(st->n[69], 0, 42), sel = clampi(st->n[4], 0, 41), selu = clampi(st->n[70 + sel], 0, HU_N - 1);
    if (st->page == 1) { draw_health_info(b, st); return; }
    frame(b, st, "Health Owl", st->n[5] == 1 ? "Scanning" : "Fault scan");
    snprintf(t, sizeof t, "%d", st->n[0]); x = 28 + fs_text(b, 28, 80, t, 34, INK, FS_LEFT) + 10;
    x += fs_text(b, x, 80, "CONTROL UNITS", 17, DIM, FS_LEFT) + 36;
    snprintf(t, sizeof t, "%d", st->n[1]); x += fs_text(b, x, 80, t, 34, st->n[1] ? RED : INK, FS_LEFT) + 10;
    x += fs_text(b, x, 80, "WITH FAULTS", 17, DIM, FS_LEFT) + 36;
    snprintf(t, sizeof t, "%d", st->n[2]); x += fs_text(b, x, 80, t, 34, INK, FS_LEFT) + 10;
    x += fs_text(b, x, 80, "CLEAN", 17, DIM, FS_LEFT) + 36;
    snprintf(t, sizeof t, "%d", st->n[3]); x += fs_text(b, x, 80, t, 34, DIM, FS_LEFT) + 10;
    fs_text(b, x, 80, "NO ANSWER", 17, DIM, FS_LEFT);
    for (i = 0; i < cells; ++i) {                    /* 7 x 6 tiles: only the units this car has (or may have, before the first scan) */
        int cx = 28 + (i % 7) * 126, cy = 100 + (i / 7) * 63, c = st->n[8 + i], u = clampi(st->n[70 + i], 0, HU_N - 1);
        if (c == -1) fs_dash_frame(b, cx, cy, 118, 57, FAINT);
        else { fs_fill(b, cx, cy, 118, 57, PANEL); fs_frame(b, cx, cy, 118, 57, i == sel && c > 0 ? 2 : 1, i == sel && c > 0 ? AMBER : LINE); }
        fs_text(b, cx + 9, cy + 24, HU_SHORT[u], 19, c > 0 ? INK : DIM, FS_LEFT);
        if (c > 0) { snprintf(t, sizeof t, "%d", c); fs_text(b, cx + 110, cy + 49, t, 30, RED, FS_RIGHT); }
        else fs_text(b, cx + 9, cy + 46, c == -1 ? "no answer" : c == 0 ? "clean" : "not scanned", 15, DIM, FS_LEFT);
    }
    fs_fill(b, 912, 56, 1, 420, LINE);
    if (st->n[5] == 0) fs_text(b, 936, 88, "PRIMARY SCAN: the main units. FULL SCAN: all.", 22, DIM, FS_LEFT);
    else if (st->n[5] == 1 && !(st->n[8 + sel] > 0 && cells > 0)) fs_text(b, 936, 88, "Scanning...", 22, DIM, FS_LEFT);
    else if (st->n[8 + sel] > 0 && cells > 0) {              /* also while the scan is still running (car 2026-12-09) */
        x = 936 + fs_text(b, 936, 88, HU_SHORT[selu], 30, INK, FS_LEFT) + 16;
        snprintf(t, sizeof t, "%s \267 %d CODE%s", st->s[4], st->n[6], st->n[6] == 1 ? "" : "S"); fs_text(b, x, 88, t, 17, DIM, FS_LEFT);
        for (i = 0; i < 4 && st->n[7] + i < (st->n[124] ? st->n[124] : st->n[6]); ++i) {
            int y = 112 + i * 84, sb = st->n[120 + i];
            fs_fill(b, 936, y, 476, 1, LINE);
            if (st->s[6 + 2 * i][0]) {                       /* with description: code + flags, then the text on two lines */
                fs_text(b, 936, y + 30, st->s[i], 26, RED, FS_LEFT);
                snprintf(t, sizeof t, "%s%s%s", (sb & 0x01) ? "PRESENT NOW" : "NOT PRESENT NOW", (sb & 0x08) ? " \267 CONFIRMED" : " \267 PENDING",
                         (sb & 0x80) ? " \267 LAMP" : "");
                fs_text(b, 1046, y + 28, t, 15, DIM, FS_LEFT);
                fs_text(b, 936, y + 54, st->s[6 + 2 * i], 21, INK, FS_LEFT);
                fs_text(b, 936, y + 77, st->s[7 + 2 * i], 21, INK, FS_LEFT);
                continue;
            }
            fs_text(b, 936, y + 36, st->s[i], 30, RED, FS_LEFT);
            snprintf(t, sizeof t, "%s%s%s", (sb & 0x01) ? "PRESENT NOW" : "NOT PRESENT NOW", (sb & 0x08) ? " \267 CONFIRMED" : " \267 PENDING",
                     (sb & 0x80) ? " \267 WARNING LAMP" : "");
            fs_text(b, 1060, y + 26, t, 17, INK, FS_LEFT);
            snprintf(t, sizeof t, "STATUS %02X", sb & 0xFF); fs_text(b, 1060, y + 52, t, 15, DIM, FS_LEFT);
        }
        if (st->n[124] > 4) { int a = st->n[7] + 1, z = st->n[7] + 4 < st->n[124] ? st->n[7] + 4 : st->n[124];
                              snprintf(t, sizeof t, "%d-%d OF %d   NEXT SHOWS %s", a, z, st->n[6], z < st->n[124] ? "MORE" : "THE NEXT UNIT");
                              fs_text(b, 936, 468, t, 17, DIM, FS_LEFT); }
    } else fs_text(b, 936, 88, st->n[1] ? "Press NEXT UNIT to pick a unit with faults." : "No fault codes stored.", 22, DIM, FS_LEFT);
    keys(b, st, K_HEALTH, 4);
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

int fs_screen_keys(int app) {
    switch (app) { case FS_APP_TUNING: return 5; case FS_APP_HEALTH: return 2; case FS_APP_XDRIVE: return 2;
                   case FS_APP_SPORT: return 1; case FS_APP_TRACK: return 3; case FS_APP_ENGINE: return 3; default: return 0; }
}
void fs_screen_draw(fs_buf *b, const fs_state *st) {
    switch (st->app) {
    case FS_APP_TUNING: draw_tuning(b, st); break;   case FS_APP_HEALTH: draw_health(b, st); break;
    case FS_APP_XDRIVE: draw_xdrive(b, st); break;   case FS_APP_SPORT:  draw_sport(b, st); break;
    case FS_APP_TRACK:  draw_track(b, st); break;    case FS_APP_ENGINE: draw_engine(b, st); break;
    default: fs_fill(b, 0, 0, b->w, b->h, BG); break;
    }
}
