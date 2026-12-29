/* fs_light.c - Light Owl's pages (2026-12-25). Spec = work/light_owl_design/gen_light_owl.py + png/01..16 (approved by the
 * user 2026-12-25); coordinates, colours and sizes are taken from there. Stateless: one full frame from an fs_state,
 * n[] indexes FSL_* in fs_state.h, filled by src/light_app.c. */
#include "fs_state.h"
#include <stdio.h>
#include <string.h>
#include "../owl_lang.h"   /* counts and special signs in texts; last */

enum { BG = 0x06080a, PANEL = 0x0e1317, LINE = 0x232c34, INK = 0xe9edf0, DIM = 0x7d8a94, FAINT = 0x3a454e,
       AMBER = 0xffb224, BLUE = 0x63b3f4, RED = 0xff5a36, OKC = 0x58c283, TRACK = 0x161d23, METER = 0x26313a, BROWN = 0x4a3a1c };
enum { L = FS_LEFT, C = FS_CENTER, R = FS_RIGHT };
#define N(k) (st->n[k])
static unsigned state_colour(int c) { return c == 1 ? AMBER : c == 2 ? BLUE : c == 3 ? RED : INK; }
static const char NOT_REDUCED[] = "no", YES[] = "yes", NO[] = "no";    /* the first = the lamp does not reduce this output; the last = the answer no */
static int iabs(int v) { return v < 0 ? -v : v; }

static const char *deg(char *t, int v) {                       /* 0.01 degree -> "+0.23°" */
    if (v == FSL_NONE) return strcpy(t, "--");
    if (!v) return strcpy(t, "0.00\260");
    sprintf(t, "%s%d.%02d%s", v < 0 ? "-" : "+", iabs(v) / 100, iabs(v) % 100, OWL_DEG); return t;
}
static const char *num(char *t, int v, const char *unit) { if (v < 0) return strcpy(t, "--"); sprintf(t, "%d%s", v, unit); return t; }
static const char *volts(char *t, int v) { if (v < 0) return strcpy(t, "--"); sprintf(t, "%d.%d V", v / 10, v % 10); return t; }
static const char *ago(char *t, int s) { if (s < 0) return strcpy(t, "not read yet"); if (s > 999) s = 999; sprintf(t, "%d s ago", s); return t; }
static const char *onoff(int v) { return v > 0 ? "ON" : v == 0 ? "OFF" : "--"; }
static const char *reduced(char *t, int lev) {
    if (lev < 0 || lev > 5) return strcpy(t, "--");
    if (lev <= 1) return strcpy(t, NOT_REDUCED);
    if (lev == 5) return strcpy(t, "sensor"); 
    sprintf(t, "level %d", lev); return t;
}
static const char *dist_name(char *t, int n) {                 /* numbers of TAB_FAHRLICHTSITUATION_2 */
    const char *w;
    if (n < 0 || n > 30) return strcpy(t, "--");
    w = n == 0 ? "not reported" : n <= 2 ? "Bad weather" : n == 3 ? "Town" : n == 4 ? "Tourist" : n == 5 ? "Country road" : n <= 13 ? "Motorway" : n == 17 ? "Flasher" :
        n == 29 ? "Low beam" : "High beam";
    sprintf(t, "%d %s", n, w); return t;
}
static void draw_keys(fs_buf *b, const fs_state *st) {
    const char *l[FSL_KEYS]; int i, n = 0;
    for (i = 0; i < FSL_KEYS; ++i) { l[i] = st->s[i]; if (l[i][0]) n = i + 1; }
    { fs_state k = *st; if (k.focus >= n || (k.focus >= 0 && !l[k.focus][0])) k.focus = -1; fs_page_keys(b, &k, l, n); }
}
static void head(fs_buf *b, const fs_state *st, const char *page) {
    fs_page_frame(b, st, "Light Owl", page);
    if (N(FSL_RUN)) fs_text(b, 1240, 29, "TEST RUNNING", 15, AMBER, R);
}

/* ------------------------------------------------ LIVE ------------------------------------------------ */
/* whole line = the lamp does what the car asks; broken red line with a text = it does not; nothing when a value is missing */
static void link(fs_buf *b, int x0, int x1, int y, int known, const char *off) {
    const int m = (x0 + x1) / 2, w = off[0] ? fs_text_w(off, 19) / 2 + 12 : 0;
    if (!known) return;
    if (!w) { fs_fill(b, x0, y - 1, x1 - x0, 2, FAINT); return; }
    fs_fill(b, x0, y - 1, m - w - x0, 2, RED); fs_fill(b, m + w, y - 1, x1 - m - w, 2, RED);
    fs_text(b, m, y + 7, off, 19, RED, C);
}
static void err_text(char *t, int state, int err) {
    static const char *const S[7] = {"OFF", "DISABLED", "INIT", "STANDBY", "ACTIVE", "DIAG", "ERROR"};
    if (state < 0 || state > 6) { strcpy(t, "--"); return; }
    if (!err) sprintf(t, "%s %s no error bits", S[state], OWL_DOT); else sprintf(t, "%s %s error bits %02X", S[state], OWL_DOT, err & 255);
}
static void draw_live(fs_buf *b, const fs_state *st) {
    char t[64], u[64]; int i, o;
    head(b, st, "Live");
    fs_text(b, 28, 68, "LEFT LAMP", 17, AMBER, L); fs_text(b, 600, 68, "CAR ASKS", 17, BLUE, R);
    fs_text(b, 840, 68, "CAR ASKS", 17, BLUE, L); fs_text(b, 1412, 68, "RIGHT LAMP", 17, AMBER, R);
    fs_fill(b, 28, 80, 1384, 1, LINE);
    fs_text(b, 28, 134, deg(t, N(FSL_POS0)), 52, INK, L); fs_text(b, 600, 134, deg(t, N(FSL_ASK0)), 52, BLUE, R);
    fs_text(b, 840, 134, deg(t, N(FSL_ASK1)), 52, BLUE, L); fs_text(b, 1412, 134, deg(t, N(FSL_POS1)), 52, INK, R);
    fs_text(b, 720, 122, "BEAM ANGLE", 19, DIM, C);
    for (i = 0; i < 2; ++i) {
        const int p = N(FSL_POS0 + i), a = N(FSL_ASK0 + i), d = iabs(p - a), known = p != FSL_NONE && a != FSL_NONE;
        if (known && d >= 10) sprintf(t, "%d.%02d%s OFF", d / 100, d % 100, OWL_DEG); else t[0] = 0;
        link(b, i ? 990 : 210, i ? 1230 : 450, 116, known, t);
    }
    fs_fill(b, 28, 154, 1384, 1, LINE);
    fs_text(b, 28, 188, dist_name(t, N(FSL_DIST0)), 26, INK, L); fs_text(b, 600, 188, dist_name(t, N(FSL_HEARD0)), 26, BLUE, R);
    fs_text(b, 840, 188, dist_name(t, N(FSL_HEARD1)), 26, BLUE, L); fs_text(b, 1412, 188, dist_name(t, N(FSL_DIST1)), 26, INK, R);
    fs_text(b, 720, 180, "DISTRIBUTION", 19, DIM, C); fs_text(b, 720, 200, "blue: as the car hears it", 15, DIM, C);
    for (i = 0; i < 2; ++i) link(b, i ? 990 : 210, i ? 1230 : 450, 179, N(FSL_DIST0 + i) > 0 && N(FSL_HEARD0 + i) > 0, N(FSL_DIST0 + i) == N(FSL_HEARD0 + i) ? "" : "DIFFERENT");
    fs_fill(b, 28, 208, 1384, 1, LINE);
    fs_fill(b, 500, 220, 1, 256, LINE); fs_fill(b, 940, 220, 1, 256, LINE);
    for (i = 0; i < 2; ++i) {
        const int x = i ? 964 : 28;
        fs_text(b, x, 238, i ? "RIGHT LAMP \267 OUTPUTS" : "LEFT LAMP \267 OUTPUTS", 15, DIM, L);
        fs_text(b, x + 448, 238, ago(t, N(i ? FSL_AGE_R : FSL_AGE_L)), 15, DIM, R);
        fs_text(b, x + 170, 264, "PWM", 15, DIM, R); fs_text(b, x + 252, 264, "mA", 15, DIM, R); fs_text(b, x + 312, 264, "CLASS", 15, DIM, R);
        fs_text(b, x + 374, 264, "TEMP", 15, DIM, R); fs_text(b, x + 448, 264, "REDUCED", 15, DIM, R);
        for (o = 0; o < 2; ++o) {
            const int k = 2 * i + o, y = o ? 330 : 296, tp = N(FSL_TEMP0 + k), lev = N(FSL_LEV0 + k);
            fs_text(b, x, y, o ? "Output 10" : "Output 6", 22, INK, L);
            fs_text(b, x + 170, y, num(t, N(FSL_PWM0 + k), " %"), 30, INK, R); fs_text(b, x + 252, y, num(t, N(FSL_MA0 + k), ""), 22, INK, R);
            fs_text(b, x + 312, y, num(t, N(FSL_CLS0 + k), ""), 22, INK, R);
            if (tp == FSL_NONE) strcpy(t, "--"); else sprintf(t, "%d%s", tp, OWL_DEG);
            fs_text(b, x + 374, y, t, 22, INK, R);
            fs_text(b, x + 448, y, reduced(t, lev), 22, lev > 1 ? AMBER : INK, R);
        }
        {   /* outputs 7 and 9 = the high-beam segments; dark although the high beam is on = red */
            const int p7 = N(FSL_SPWM0 + 2 * i), p9 = N(FSL_SPWM1 + 2 * i), m7 = N(FSL_SMA0 + 2 * i), m9 = N(FSL_SMA1 + 2 * i), known = p7 >= 0 && p9 >= 0;
            const int dark = known && N(FSL_HIGH0 + i) > 0 && !m7 && !m9; const unsigned c = dark ? RED : INK;
            fs_text(b, x, 360, dark ? "Segments dark" : "Segments", 19, dark ? RED : DIM, L);
            if (known) sprintf(t, "%d / %d %%", p7, p9); else strcpy(t, "--");
            fs_text(b, x + 252, 360, t, 19, c, R);
            if (known) sprintf(t, "%d / %d mA", m7, m9); else strcpy(t, "--");
            fs_text(b, x + 374, 360, t, 19, c, R); fs_text(b, x + 448, 360, "out 7 / 9", 15, DIM, R);
        }
        fs_fill(b, x, 370, 448, 1, LINE);
        fs_text(b, x, 396, "Low beam", 19, DIM, L); fs_text(b, x + 210, 396, onoff(N(FSL_LOW0 + i)), 22, INK, R);
        fs_text(b, x + 246, 396, "High beam", 19, DIM, L); fs_text(b, x + 448, 396, onoff(N(FSL_HIGH0 + i)), 22, N(FSL_HIGH0 + i) == 2 ? AMBER : INK, R);
        if (N(FSL_HIGH0 + i) == 2) fs_text(b, x + 448, 410, "not confirmed by the lamp", 15, AMBER, R);
        fs_text(b, x, 437, "Motor", 19, DIM, L);
        fs_text(b, x + 210, 437, N(FSL_REF0 + i) > 0 ? "referenced" : N(FSL_REF0 + i) == 0 ? "not referenced" : "--", 22, N(FSL_REF0 + i) == 0 ? AMBER : INK, R);
        fs_text(b, x + 246, 437, "Supply", 19, DIM, L); fs_text(b, x + 448, 437, volts(t, N(FSL_VOLT0 + i)), 22, INK, R);
        fs_text(b, x, 466, "Class 1 = highest current, 5 = lowest", 15, DIM, L);
    }
    fs_text(b, 524, 238, "BODY CONTROLLER", 15, DIM, L); fs_text(b, 916, 238, ago(t, N(FSL_AGE_B)), 15, DIM, R);
    for (i = 0; i < 6; ++i) {
        static const char *const NM[6] = {"Height front", "Height rear", "Height signal", "Pitch", "Leveling", "Swivel"};
        unsigned c = INK; const int y = 272 + i * 34, q = N(FSL_QUAL);
        strcpy(u, "--");
        if (i < 2) { const int h = N(i ? FSL_HR : FSL_HF); if (h != FSL_NONE) sprintf(u, "%d mm", h); }
        else if (i == 2) {
            static const char *const Q[4] = {"?", "off", "ok", "error"};
            const int r = q / 10, f = q % 10;
            if (q > 0 && r <= 3 && f <= 3) { sprintf(u, "front %s, rear %s", Q[f], Q[r]); if (q != 22) c = AMBER; }
            if (q > 0 && N(FSL_CALIB) == 1) { strcpy(u, "ok, NOT CALIBRATED"); if (q != 22) strcpy(u, "NOT CALIBRATED"); c = AMBER; }
        } else if (i == 3) deg(u, N(FSL_PITCH));
        else if (i == 4) { err_text(u, N(FSL_STLEV), N(FSL_ERRLEV)); c = N(FSL_STLEV) == 4 ? OKC : N(FSL_STLEV) == 6 ? RED : INK; }
        else { err_text(u, N(FSL_STSWI), N(FSL_ERRSWI)); c = N(FSL_STSWI) == 6 ? AMBER : INK; }
        fs_text(b, 524, y, NM[i], 19, DIM, L); fs_text(b, 916, y, u, 22, c, R);
    }
    fs_text(b, 524, 466, "Swivel error is expected: these lamps have no swivel motor", 15, DIM, L);
    draw_keys(b, st);
}

/* ------------------------------------------------ SAFETY ------------------------------------------------ */
static void draw_safety(fs_buf *b, const fs_state *st) {
    static const char *const A[4][2] = {{"Park in front of a wall.", "About 10 m, level ground, nobody in the beam."},
        {"Stay in Park, low beam on.", "Every test stops when the car moves."},
        {"Leave the light switch alone.", "Turning lights on or off during a test can leave a light dark."},
        {"Everything is temporary.", "Each command ends by itself within seconds. Nothing is stored."}};
    static const char *const K[5] = {"Car stands", "Gear", "Low beam", "Lamp supply", "Both lamps answer"};
    char v[5][16]; int i;
    head(b, st, "Safety check");
    fs_text(b, 80, 118, "BEFORE A TEST", 52, INK, L);
    for (i = 0; i < 4; ++i) { const int y = 176 + i * 76; fs_fill(b, 80, y - 24, 3, 52, FAINT); fs_text(b, 100, y, A[i][0], 26, INK, L); fs_text(b, 100, y + 26, A[i][1], 19, DIM, L); }
    fs_fill(b, 900, 84, 480, 376, PANEL); fs_text(b, 928, 120, "CHECKED BY THE APP", 17, DIM, L);
    num(v[0], N(FSL_SPEED), " km/h");
    if (N(FSL_GEAR)) sprintf(v[1], "%c", N(FSL_GEAR)); else strcpy(v[1], "--");
    strcpy(v[2], onoff(N(FSL_LOW0) < N(FSL_LOW1) ? N(FSL_LOW0) : N(FSL_LOW1)));
    { const int a = N(FSL_VOLT0), c = N(FSL_VOLT1); volts(v[3], a < c ? a : c); }
    strcpy(v[4], N(FSL_C4) ? YES : NO);
    for (i = 0; i < 5; ++i) {
        const int y = 168 + i * 50, ok = N(FSL_C0 + i);
        fs_disc(b, 938, y - 7, 7, ok ? OKC : AMBER, 255); fs_text(b, 960, y, K[i], 22, INK, L); fs_text(b, 1352, y, v[i], 22, ok ? INK : AMBER, R);
    }
    fs_text(b, 928, 438, st->s[7], 19, N(FSL_STATEC) ? AMBER : OKC, L);
    draw_keys(b, st);
}

/* ------------------------------------------------ AIM ------------------------------------------------ */
static int aim_y(int cd) { return 82 + ((250 - cd) * 62 + (cd > 250 ? -50 : 50)) / 100; }         /* 0.01 degree -> panel y */
static void draw_aim(fs_buf *b, const fs_state *st) {
    static const char *const SELN[3] = {"BOTH", "LEFT", "RIGHT"}; static const int SELX[3] = {720, 590, 850};
    char t[32]; int side, i; const int sel = N(FSL_SEL), ang = N(FSL_ANG);
    head(b, st, "Aim");
    for (side = 0; side < 2; ++side) {
        const int on = (sel == 0 || sel == side + 1) && ang != FSL_NONE, x = side ? 1140 : 28, m = side ? -1 : 1, ax = side ? 1025 : 415;
        const int selected = sel == 0 || sel == side + 1, pos = N(FSL_POS0 + side), ask = N(FSL_ASK0 + side), code = N(FSL_CODE0 + side), clamp = (N(FSL_CLAMP) >> side) & 1;
        const int al = side ? L : R;
        fs_text(b, x, 74, side ? "RIGHT LAMP" : "LEFT LAMP", 19, selected ? INK : DIM, L);
        if (st->s[9 + side][0]) { const int w = N(FSL_NOTE0 + side); fs_text(b, x + 272, 74, st->s[9 + side], 17, w == FSL_W_REFUSED ? RED : w == FSL_W_REFERENCING ? BLUE : w == FSL_W_RELEASED ? DIM : AMBER, R); }
        fs_text(b, x, 158, on ? deg(t, ang) : "--", 64, on ? INK : FAINT, L);
        fs_text(b, x, 184, !selected ? "not moved by you" : N(FSL_SENT) == 1 ? "your angle" : N(FSL_SENT) == 2 ? "last angle, released" : "start angle, not sent", 17, DIM, L);
        for (i = 0; i < 4; ++i) {
            static const char *const NM[4] = {"Lamp is at", "Car asks", "High-beam code", "At 10 m"};
            const int y = 200 + i * 66; unsigned c = INK;
            fs_fill(b, x, y, 272, 1, LINE); fs_text(b, x, y + 42, NM[i], 19, DIM, L);
            if (i == 0) { deg(t, pos); c = AMBER; }
            else if (i == 1) { deg(t, ask); c = BLUE; }
            else if (i == 2) { if (on && code >= 0) sprintf(t, "%02X", code & 255); else strcpy(t, "--"); if (clamp) c = AMBER; }
            else if (!on) strcpy(t, "--");
            else { const int cm = (iabs(ang) * 1745 + 5000) / 10000; sprintf(t, "%d cm %s", cm, ang < 0 ? "down" : "up"); }
            fs_text(b, x + 272, y + 45, t, i < 3 ? 34 : 26, c, R);
            if (i == 2 && selected && code < 0 && N(FSL_WHY)) fs_text(b, x + 272, y + 62, N(FSL_WHY) == 1 ? "only with high beam on" : "waiting for the lamp", 15, DIM, R);
            if (i == 2 && on && code >= 0 && clamp) fs_text(b, x + 272, y + 62, "end of the code's range", 15, AMBER, R);
            else if (i == 2 && on && code >= 0 && N(FSL_HIGH0 + side) == 2) fs_text(b, x + 272, y + 62, "high beam not confirmed", 15, AMBER, R);
        }
        /* vertical scale: the car (blue), the lamp (amber) on the track, yours (white) on the inner side */
#define BAR(a, e, y, h, c) do { const int p_ = ax + m * (a), q_ = ax + m * (e); fs_fill(b, p_ < q_ ? p_ : q_, y, p_ < q_ ? q_ - p_ : p_ - q_, h, c); } while (0)
        fs_fill(b, ax - 7, aim_y(250), 14, aim_y(-350) - aim_y(250), TRACK);
        for (i = -7; i < 6; ++i) {
            const int whole = !(i & 1), y = aim_y(i * 50);
            BAR(-7, -(whole ? 13 : 10), y, 1, FAINT);
            if (whole && i) { sprintf(t, "%+d", i / 2); fs_text(b, ax - m * 42, y + 5, t, 15, DIM, al); }
        }
        BAR(-34, 40, aim_y(0) - 1, 2, DIM); fs_text(b, ax - m * 42, aim_y(0) + 7, "0", 22, INK, al);
        BAR(14, 16, aim_y(124), aim_y(-125) - aim_y(124), FAINT);                       /* reach of one coding byte */
        if (ask != FSL_NONE) BAR(-32, -10, aim_y(ask) - 1, 3, BLUE);
        if (pos != FSL_NONE) BAR(-7, 7, aim_y(pos) - 2, 4, AMBER);
        if (on) BAR(20, 52, aim_y(ang) - 2, 4, INK);
#undef BAR
    }
    for (i = 0; i < 3; ++i) { fs_text(b, SELX[i], 74, SELN[i], 19, i == sel ? INK : DIM, C); if (i == sel) fs_fill(b, SELX[i] - 30, 82, 60, 3, INK); }
    fs_text(b, 720, 158, st->s[6], 52, state_colour(N(FSL_STATEC)), C);
    fs_text(b, 720, 194, st->s[7], 19, INK, C); fs_text(b, 720, 220, st->s[8], 19, DIM, C);
    if (N(FSL_HOLD) >= 0 && N(FSL_HOLDMAX) > 0) {
        const int mx = N(FSL_HOLDMAX) * 10, h = N(FSL_HOLD) > mx ? mx : N(FSL_HOLD), xm = 560 + 320 * N(FSL_LEAD) / N(FSL_HOLDMAX);
        fs_text(b, 560, 278, "COMMAND LEFT", 15, DIM, L); sprintf(t, "%d s", (h + 5) / 10); fs_text(b, 880, 278, t, 22, INK, R);
        fs_fill(b, 560, 288, 320, 10, TRACK); fs_fill(b, 560, 288, 320 * h / mx, 10, AMBER);
        fs_fill(b, xm, 284, 2, 18, DIM); fs_text(b, xm + 1, 320, "sent again here", 15, DIM, C);
        fs_text(b, 560, 364, "Released if no key is pressed for", 19, DIM, L); fs_text(b, 880, 364, num(t, N(FSL_IDLE), " s"), 22, INK, R);
    }
    fs_text(b, 720, 414, "Judge the height on the wall.", 19, INK, C);
    fs_text(b, 720, 440, "The lamp counts motor steps, it does not measure.", 17, DIM, C);
    fs_text(b, 720, 466, "Grey bracket on the scale: reach of the high-beam code", 15, DIM, C);
    draw_keys(b, st);
}

/* ------------------------------------------------ DISTRIBUTION ------------------------------------------------ */
static void draw_dist(fs_buf *b, const fs_state *st) {
    static const struct { const char *n; int a, b; } D[5] = {{"BAD WEATHER", 91, 61}, {"TOWN", 91, 61}, {"COUNTRY ROAD", 91, 71}, {"MOTORWAY", 100, 100}, {"HIGH BEAM", 81, 91}};
    const int run = N(FSL_DRUN), top = 128, bot = 418; char t[48], u[48]; int i, o;
    head(b, st, "Distribution");
    if (run < 0) {
        fs_text(b, 28, 130, st->s[6], 64, state_colour(N(FSL_STATEC)), L); fs_text(b, 28, 172, st->s[7], 22, INK, L); fs_text(b, 28, 200, st->s[8], 22, INK, L);
    } else {
        const int left = N(FSL_HOLD) > 100 ? 100 : N(FSL_HOLD) < 0 ? 0 : N(FSL_HOLD); int w;
        fs_text(b, 28, 92, D[run].n, 30, AMBER, L);
        sprintf(t, "%d", (left + 5) / 10); w = fs_text(b, 28, 178, t, 84, INK, L); fs_text(b, 28 + w + 12, 178, "s left", 26, DIM, L);
        fs_fill(b, 28, 200, 340, 10, TRACK); fs_fill(b, 28, 200, 340 * left / 100, 10, AMBER);
    }
    fs_fill(b, 28, 252, 3, 54, AMBER);
    fs_text(b, 44, 274, "Do not touch the light switch", 22, AMBER, L); fs_text(b, 44, 300, "during the test.", 22, AMBER, L);
    fs_fill(b, 28, 344, 340, 1, LINE);
    fs_text(b, 28, 376, "Car hears", 19, DIM, L); fs_text(b, 368, 376, dist_name(t, N(FSL_HEARD0)), 22, BLUE, R);
    fs_text(b, 28, 410, "Lamps show", 19, DIM, L);
    dist_name(t, N(FSL_DIST0)); if (N(FSL_DIST0) != N(FSL_DIST1) && N(FSL_DIST0) >= 0 && N(FSL_DIST1) >= 0) { sprintf(u, "%d left, %d right", N(FSL_DIST0), N(FSL_DIST1)); strcpy(t, u); }
    fs_text(b, 368, 410, t, 22, run < 0 ? INK : AMBER, R);
    fs_text(b, 28, 466, "Leaving the page stops the test.", 17, DIM, L);
    fs_text(b, 440, top + 5, "100", 15, DIM, R); fs_text(b, 440, (top + bot) / 2 + 5, "50", 15, DIM, R); fs_text(b, 440, bot + 5, "0 %", 15, DIM, R);
    fs_fill(b, 450, top, 658, 1, LINE); fs_fill(b, 450, (top + bot) / 2, 658, 1, LINE); fs_fill(b, 450, bot, 658, 1, LINE);
    for (i = 0; i < 5; ++i) {
        const int x = 316 + (i + 1) * 134, on = i == run;
        fs_text(b, x + 61, 74, D[i].n, 19, on ? AMBER : INK, C);
        if (i == N(FSL_DNOW)) fs_text(b, x + 61, 94, "CAR NOW", 15, BLUE, C);
        for (o = 0; o < 2; ++o) {
            const int bx = x + (o ? 66 : 10), v = o ? D[i].b : D[i].a, h = (bot - top) * v / 100;
            fs_fill(b, bx, bot - h, 46, h, on ? BROWN : TRACK); fs_fill(b, bx, bot - h, 46, 3, on ? AMBER : DIM);
            sprintf(t, "%d", v); fs_text(b, bx + 23, bot - h + 32, t, 26, INK, C); fs_text(b, bx + 23, bot + 20, o ? "10" : "6", 17, DIM, C);
        }
        if (i == 4) fs_text(b, x + 61, 466, "+ high beam", 17, DIM, C);
    }
    fs_text(b, 450, 466, "PWM of outputs 6 and 10, from the lamp's table", 15, DIM, L);
    fs_text(b, 1150, 74, "MEASURED NOW", 17, DIM, L); fs_text(b, 1310, 112, "LEFT", 15, DIM, R); fs_text(b, 1412, 112, "RIGHT", 15, DIM, R);
    for (i = 0; i < 4; ++i) {
        static const char *const NM[4] = {"Output 6", "Output 10", "Supply", "Reduced"};
        const int y = 156 + i * 60; int s;
        fs_fill(b, 1150, y - 34, 262, 1, LINE); fs_text(b, 1150, y, NM[i], 19, DIM, L);
        for (s = 0; s < 2; ++s) {
            const int l0 = N(FSL_LEV0 + 2 * s), l1 = N(FSL_LEV1 + 2 * s), lv = l0 > l1 ? l0 : l1;
            if (i < 2) num(t, N(FSL_PWM0 + 2 * s + i), " %"); else if (i == 2) volts(t, N(FSL_VOLT0 + s)); else reduced(t, lv);
            fs_text(b, s ? 1412 : 1310, y, t, i < 2 ? 34 : 22, i == 3 && lv > 1 ? RED : INK, R);
        }
    }
    fs_fill(b, 1150, 362, 262, 1, LINE);
    if (N(FSL_DSAME)) { fs_disc(b, 1158, 389, 6, N(FSL_DSAME) == 1 ? OKC : AMBER, 255); fs_text(b, 1174, 396, N(FSL_DSAME) == 1 ? "Same as the table" : "Differs from the table", 19, INK, L); }
    fs_text(b, 1150, 466, ago(t, N(FSL_AGE_L) > N(FSL_AGE_R) ? N(FSL_AGE_L) : N(FSL_AGE_R)), 15, DIM, L);
    draw_keys(b, st);
}

/* ------------------------------------------------ BRIGHTNESS ------------------------------------------------ */
static int bri_x(int p) { return 230 + ((p < 40 ? 40 : p > 100 ? 100 : p) - 40) * 11; }
static void draw_bri(fs_buf *b, const fs_state *st) {
    static const struct { const char *t; int p, al; } MK[2][3] = {{{"TOWN + COUNTRY 91", 91, FS_RIGHT}, {"MOTORWAY 100", 100, FS_CENTER}, {0, 0, 0}},
        {{"TOWN 61", 61, FS_CENTER}, {"COUNTRY 71", 71, FS_CENTER}, {"MOTORWAY 100", 100, FS_CENTER}}};
    const int sel = N(FSL_SEL), run = N(FSL_SENT) == 1; char t[48], u[48]; int i, j, p, s, w;
    head(b, st, "Brightness");
    fs_text(b, 1264, 68, "LEFT", 15, DIM, R); fs_text(b, 1412, 68, "RIGHT", 15, DIM, R);
    { const int a = N(FSL_AGE_L) > N(FSL_AGE_R) ? N(FSL_AGE_L) : N(FSL_AGE_R); sprintf(t, "MEASURED %s %s", OWL_DOT, ago(u, a)); fs_text(b, 1040, 68, t, 15, DIM, L); }
    for (i = 0; i < 2; ++i) {
        const int y = 78 + i * 172, on = sel == 0 || sel == i + 1, ty = y + 74, set = N(FSL_SET0 + i);
        const int ml = N(FSL_PWM0 + i), mr = N(FSL_PWM2 + i), meas = ml < 0 ? mr : mr < 0 ? ml : ml < mr ? ml : mr;
        fs_fill(b, 28, y, 1384, 1, LINE);
        fs_text(b, 44, y + 34, i ? "OUTPUT 10" : "OUTPUT 6", 19, on ? INK : DIM, L);
        num(t, set, ""); w = fs_text(b, 44, y + 100, t, 64, on ? INK : DIM, L); fs_text(b, 44 + w + 8, y + 100, "%", 26, DIM, L);
        fs_text(b, 44, y + 130, on && run ? "your setting" : "from the car", 17, DIM, L);
        fs_fill(b, bri_x(40), ty, bri_x(100) - bri_x(40), 26, PANEL);
        if (meas >= 0) { fs_fill(b, bri_x(40), ty, bri_x(meas) - bri_x(40), 26, METER); fs_fill(b, bri_x(meas) - 5, ty - 4, 5, 34, AMBER); }
        if (on && run) fs_fill(b, bri_x(set) - 5, ty + 32, 5, 14, INK);
        for (j = 0; j < 3 && MK[i][j].t; ++j) { fs_fill(b, bri_x(MK[i][j].p) - 1, ty - 20, 2, 16, BLUE); fs_text(b, bri_x(MK[i][j].p) + (MK[i][j].al == FS_RIGHT ? 2 : 0), ty - 27, MK[i][j].t, 17, BLUE, MK[i][j].al); }
        fs_fill(b, bri_x(100) + 2, ty - 6, 8, 38, INK);                                  /* hard end of the scale */
        for (p = 40; p <= 100; p += 10) { sprintf(t, "%d", p); fs_text(b, bri_x(p), ty + 62, t, 17, p < 100 ? DIM : INK, C); }
        fs_text(b, bri_x(100) + 18, ty + 62, "MAX", 17, INK, L);
        for (j = 0; j < 4; ++j) {
            static const char *const NM[4] = {"PWM", "Current", "Temperature", "Reduced"};
            const int yy = y + 36 + j * 36;
            fs_text(b, 1040, yy, NM[j], 19, DIM, L);
            for (s = 0; s < 2; ++s) {
                const int k = 2 * s + i, lev = N(FSL_LEV0 + k), tp = N(FSL_TEMP0 + k);
                if (j == 0) num(t, N(FSL_PWM0 + k), " %"); else if (j == 1) num(t, N(FSL_MA0 + k), " mA");
                else if (j == 2) { if (tp == FSL_NONE) strcpy(t, lev >= 0 ? "no value" : "--"); else sprintf(t, "%d %sC", tp, OWL_DEG); } else reduced(t, lev);
                fs_text(b, s ? 1412 : 1264, yy, t, j ? 22 : 26, j == 3 && lev > 1 ? RED : INK, R);
            }
        }
    }
    if (sel == 0) fs_fill(b, 28, 90, 4, 320, INK); else fs_fill(b, 28, sel == 1 ? 90 : 262, 4, 148, INK);
    fs_fill(b, 28, 422, 1384, 1, LINE);
    w = fs_text(b, 28, 462, st->s[6], 30, state_colour(N(FSL_STATEC)), L);
    { const unsigned c = N(FSL_STATEC) == 3 ? AMBER : INK; const int x = 28 + w + 24; w = fs_text(b, x, 461, st->s[7], 19, c, L); w += fs_text(b, x + w, 461, st->s[8], 19, c, L); fs_text(b, x + w, 461, st->s[11], 19, c, L); }
    if (N(FSL_HOLD) >= 0 && N(FSL_HOLDMAX) > 0) {
        const int mx = N(FSL_HOLDMAX) * 10, h = N(FSL_HOLD) > mx ? mx : N(FSL_HOLD);
        fs_text(b, 640, 450, "COMMAND LEFT", 15, DIM, L); sprintf(t, "%d s", (h + 5) / 10); fs_text(b, 900, 450, t, 22, INK, R);
        fs_fill(b, 640, 460, 260, 10, TRACK); fs_fill(b, 640, 460, 260 * h / mx, 10, AMBER);
        fs_text(b, 1040, 461, "Released if no key is pressed for", 19, DIM, L); fs_text(b, 1412, 461, num(t, N(FSL_IDLE), " s"), 22, INK, R);
    }
    draw_keys(b, st);
}

/* ------------------------------------------------ CAR IS MOVING / NO ANSWER ------------------------------------------------ */
static const char *page_name(int p) { return p == FSL_P_SAFETY ? "Safety check" : p == FSL_P_DIST ? "Distribution" : p == FSL_P_BRI ? "Brightness" : "Aim"; }
static void row(fs_buf *b, int i, const char *n, const char *v, unsigned dot, unsigned vc, const char *sub) {
    const int y = 168 + i * 76;
    fs_disc(b, 938, y - 7, 7, dot, 255); fs_text(b, 960, y, n, 22, INK, L); fs_text(b, 1352, y, v, 22, vc, R); fs_text(b, 960, y + 27, sub, 17, DIM, L);
}
static void draw_stop(fs_buf *b, const fs_state *st) {
    static const char *const LV[4] = {"follows the car", "released", "not confirmed", "released"};
    static const char *const LS[4] = {"no test was running", "stop confirmed", "stop sent, not confirmed", "ended by its own timer"};
    const int lost = st->page == FSL_P_LOST, gear = N(FSL_GEAR); char t[64]; int i;
    head(b, st, page_name(N(FSL_FROM)));
    fs_text(b, 80, 150, lost ? "NO ANSWER" : N(FSL_SPEED) > 0 ? "CAR IS MOVING" : "NOT IN PARK", 84, lost ? AMBER : RED, L);
    if (lost && N(FSL_ENDS) > 0) sprintf(t, "A running test ends by itself in %d s at the latest.", N(FSL_ENDS) > 99 ? 99 : N(FSL_ENDS)); else strcpy(t, st->s[7]);
    fs_text(b, 84, 204, t, 22, INK, L); fs_text(b, 84, 238, st->s[8], 22, DIM, L); fs_text(b, 84, 272, st->s[11], 22, DIM, L);
    fs_fill(b, 900, 84, 480, 376, PANEL); fs_text(b, 928, 120, lost ? "LAST ANSWER" : "WHY AND WHAT NOW", 17, DIM, L);
    if (lost) {
        row(b, 0, "Speed and gear", ago(t, N(FSL_AGE_B)), FAINT, INK, "asked every two seconds");
        for (i = 0; i < 2; ++i) { const int ls = N(FSL_LS0 + i); row(b, 1 + i, i ? "Right lamp" : "Left lamp", ago(t, N(i ? FSL_AGE_R : FSL_AGE_L)), ls == 1 || ls == 3 ? OKC : FAINT, INK, LS[ls & 3]); }
        fs_text(b, 84, 440, "If a light stays dark after that, switch it off and on.", 19, DIM, L);
    } else {
        const int sb = N(FSL_SPEED) != 0, gb = gear != 'P';
        row(b, 0, "Speed", num(t, N(FSL_SPEED), " km/h"), sb ? RED : OKC, sb ? RED : INK, "must be 0");
        if (gear) sprintf(t, "%c", gear); else strcpy(t, "--");
        row(b, 1, "Gear", t, gb ? RED : OKC, gb ? RED : INK, "must be P");
        for (i = 0; i < 2; ++i) { const int ls = N(FSL_LS0 + i) & 3; row(b, 2 + i, i ? "Right lamp" : "Left lamp", LV[ls], ls == 2 ? AMBER : OKC, ls == 2 ? AMBER : INK, LS[ls]); }
        fs_text(b, 84, 440, "Live keeps working while you drive.", 19, DIM, L);
    }
    draw_keys(b, st);
}

void fs_light_draw(fs_buf *b, const fs_state *st) {
    switch (st->page) {
    case FSL_P_SAFETY: draw_safety(b, st); break;
    case FSL_P_AIM:    draw_aim(b, st); break;
    case FSL_P_DIST:   draw_dist(b, st); break;
    case FSL_P_BRI:    draw_bri(b, st); break;
    case FSL_P_MOVING: case FSL_P_LOST: draw_stop(b, st); break;
    default:           draw_live(b, st); break;
    }
}
