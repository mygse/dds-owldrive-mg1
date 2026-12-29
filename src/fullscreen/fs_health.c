/* fs_health.c - Health Owl's pages for clearing faults (package 34) and the grid of control units. Coordinates, sizes, colours and
 * texts = the approved designs work/next_release_design/gen_next_release.py, 1440x540 panel pixels. Stateless like fs_screens.c. */
#include "fs_state.h"
#include "../health_units.h"
#include <stdio.h>
#include <string.h>
#include "../owl_lang.h"   /* counts and special signs in texts; last */

enum { BG = 0x06080a, PANEL = 0x0e1317, LINE = 0x232c34, INK = 0xe9edf0, DIM = 0x7d8a94, FAINT = 0x3a454e, AMBER = 0xffb224, RED = 0xff5a36, OKC = 0x58c283, TRACK = 0x161d23 };
static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
static int unit(int u) { return clampi(u, 0, HU_N - 1); }
static int txt(fs_buf *b, int x, int y, const char *s, int size, unsigned c) { return fs_text(b, x, y, s, size, c, FS_LEFT); }
static void rtxt(fs_buf *b, int x, int y, const char *s, int size, unsigned c) { fs_text(b, x, y, s, size, c, FS_RIGHT); }

void fs_health_tiles(fs_buf *b, const fs_state *st, int sel) {
    static const char *const WORD[] = {"", "accepted", "waiting", "clearing", "refused", "no answer", "cleared", "scanning", "not sent"};
    char t[16]; int i; const int cells = clampi(st->n[69], 0, 42);
    for (i = 0; i < cells; ++i) {                    /* 7 x 6 tiles: only the units this car has (or may have, before the first scan) */
        const int x = 28 + (i % 7) * 126, y = 100 + (i / 7) * 63, c = st->n[8 + i], u = unit(st->n[70 + i] & 0xFF), k = clampi(st->n[70 + i] >> 8, 0, 8);
        const int silent = k == FSH_T_SILENT || (k == FSH_T_COUNT && c == -1), now = k == FSH_T_CLEARING || k == FSH_T_SCANNING, hot = now || (i == sel && c > 0);
        const int dim = silent || k == FSH_T_WAITING || k == FSH_T_NOTSENT || (k == FSH_T_COUNT && c <= 0);
        if (silent) fs_dash_frame(b, x, y, 118, 57, FAINT);
        else { fs_fill(b, x, y, 118, 57, PANEL); fs_frame(b, x, y, 118, 57, hot ? 2 : 1, hot ? AMBER : LINE); }
        txt(b, x + 9, y + 24, HU_SHORT[u], 19, dim ? DIM : INK);
        if (k == FSH_T_COUNT && c > 0) { snprintf(t, sizeof t, "%d", c); rtxt(b, x + 110, y + 49, t, 30, RED); }
        else txt(b, x + 9, y + 46, k != FSH_T_COUNT ? WORD[k] : c == -1 ? "no answer" : c == 0 ? "clean" : "not scanned", 15,
                 k == FSH_T_ACCEPTED || k == FSH_T_CLEARED ? OKC : now || k == FSH_T_REFUSED ? AMBER : DIM);
    }
}

static void keyrow(fs_buf *b, const fs_state *st) {
    const char *l[5]; int i;
    for (i = 0; i < 5; ++i) l[i] = st->s[i];
    {   /* an empty slot shows nothing, also no focus frame */
        fs_state k = *st;
        if (k.focus < 0 || k.focus > 4 || !l[k.focus][0]) k.focus = -1;
        fs_page_keys(b, &k, l, 5);
    }
}
static int head(fs_buf *b, int x, int v, const char *label, unsigned c) {
    char t[12];
    snprintf(t, sizeof t, "%d", v);
    x += txt(b, x, 80, t, 34, c) + 10;
    return x + txt(b, x, 80, label, 17, DIM) + 36;
}
static void button(fs_buf *b, int x, int y, int w, int h, const char *label, int on, int solid) {
    fs_fill(b, x, y, w, h, solid && on ? AMBER : PANEL);
    if (!(solid && on)) fs_frame(b, x, y, w, h, on ? 2 : 1, on ? DIM : LINE);
    fs_text(b, x + w / 2, y + h / 2 + 12, label, 34, solid && on ? BG : on ? INK : FAINT, FS_CENTER);
}

static void choose(fs_buf *b, const fs_state *st) {
    static const char *const G[5] = {"Faults that are still present", "come back.", "Stored details are lost. If a", "workshop needs them, take", "photos of the codes first."};
    const int *n = st->n, full = n[FSH_FULL], u = unit(n[FSH_UNIT]); int k, i; char big[24], l2[32];
    fs_page_frame(b, st, "Health Owl", "Clear faults");
    txt(b, 28, 80, "WHICH FAULTS?", 34, INK);
    for (k = 0; k < 2; ++k) {
        const int x = k ? 512 : 28, on = k ? full : 1; const char *l1;
        if (!k) { snprintf(big, sizeof big, "%s", HU_SHORT[u]); l1 = HU_LONG[u]; snprintf(l2, sizeof l2, OWL_N(n[FSH_CODES], "%d code", "%d codes", "%d codes"), n[FSH_CODES]); }
        else if (full) { snprintf(big, sizeof big, OWL_N(n[FSH_UNITS], "%d UNIT", "%d UNITS", "%d UNITS"), n[FSH_UNITS]); l1 = "WITH FAULTS"; snprintf(l2, sizeof l2, OWL_N(n[FSH_TOTAL], "%d code", "%d codes", "%d codes"), n[FSH_TOTAL]); }
        else { strcpy(big, "ALL"); l1 = "FULL SCAN NEEDED"; strcpy(l2, "Press FULL SCAN first"); }
        fs_fill(b, x, 100, 460, 256, PANEL); fs_frame(b, x, 100, 460, 256, on ? 2 : 1, on ? DIM : LINE);
        txt(b, x + 28, 146, k ? "ALL UNITS" : "THIS UNIT", 26, on ? AMBER : FAINT);
        txt(b, x + 28, 240, big, 84, on ? INK : FAINT);
        txt(b, x + 28, 284, l1, 22, on ? DIM : FAINT); txt(b, x + 28, 324, l2, 30, on ? RED : AMBER);
    }
    txt(b, 28, 392, "Tap one. Nothing is cleared yet: the next page asks again.", 22, INK);
    txt(b, 28, 424, "NEXT UNIT changes the unit in the left box.", 19, DIM);
    fs_fill(b, 1000, 100, 412, 256, PANEL); txt(b, 1028, 134, "GOOD TO KNOW", 17, DIM);
    for (i = 0; i < 5; ++i) txt(b, 1028, 174 + i * 34, G[i], 22, INK);
    keyrow(b, st);
}

static void confirm(fs_buf *b, const fs_state *st) {
    static const char *const L[4][2] = {{"Faults still present come back.", "The app scans again by itself afterwards."}, {"Stored details are lost.", "A workshop can no longer read when and how a fault happened."},
        {"Emission self-tests start over.", "Do not clear shortly before an emissions test: the car must be driven first."}, {"Stay in Park.", "The app stops when the car moves or leaves Park."}};
    const int *n = st->n, link = n[FSH_LINK], known = link == 1, stands = known && n[FSH_SPEED] == 0, park = known && n[FSH_GEAR] == 'P', on = n[FSH_READY]; int i; char v[3][16]; const char *foot;
    static const char *const ROW[3] = {"Car stands", "Gear", "Link to the car"};
    static const char *const LW[5] = {"asking", "answers", "no answer", "no link", "in use"};
    fs_page_frame(b, st, "Health Owl", "Clear faults");
    txt(b, 80, 128, st->s[5], 52, INK);
    for (i = 0; i < 3; ++i) {
        const int y = 188 + i * 82, l = i == 0 ? 0 : i == 2 ? 3 : n[FSH_ENGINE] ? 2 : 1;
        fs_fill(b, 80, y - 24, 3, 54, FAINT); txt(b, 100, y, L[l][0], 26, INK);
        txt(b, 100, y + 27, i == 0 && n[FSH_ENGINE] ? "The app scans again by itself afterwards. Stored details are lost." : L[l][1], 19, DIM);
    }
    txt(b, 80, 440, n[FSH_ALL] ? "Can take up to two minutes." : "Takes a few seconds.", 19, DIM);
    fs_fill(b, 900, 84, 480, 260, PANEL); txt(b, 928, 120, "CHECKED BY THE APP", 17, DIM);
    if (known && n[FSH_SPEED] >= 0) snprintf(v[0], 16, "%d km/h", n[FSH_SPEED]); else strcpy(v[0], "--");
    if (known && n[FSH_GEAR]) snprintf(v[1], 16, "%c", n[FSH_GEAR]); else strcpy(v[1], "--");
    strcpy(v[2], LW[clampi(link, 0, 4)]);
    for (i = 0; i < 3; ++i) {
        const int y = 172 + i * 50, ok = i == 0 ? stands : i == 1 ? park : known, wait = !known && (i < 2 || link == 0);
        const unsigned c = ok ? OKC : wait ? FAINT : RED;
        fs_disc(b, 938, y - 7, 7, c, 255); txt(b, 960, y, ROW[i], 22, INK); rtxt(b, 1352, y, v[i], 22, ok ? INK : wait ? DIM : RED);
    }
    foot = on ? "Checked again before every unit." : link == 0 ? "Asking the car for speed and gear." : !known ? "Without the car's answer nothing is sent." : !stands && n[FSH_SPEED] > 0 ? "The car must stand still, in Park." : !park && n[FSH_GEAR] ? "Put the car in Park." : "Speed or gear gives no answer.";
    txt(b, 928, 324, foot, 19, on || link == 0 ? DIM : RED);
    button(b, 900, 372, 480, 88, "CLEAR NOW", on, 1);
    keyrow(b, st);
}

static void running(fs_buf *b, const fs_state *st) {
    const int *n = st->n, scan = st->page == FSH_P_RESCAN, bar = n[FSH_OF] > 0 ? clampi(n[FSH_BAR], 0, n[FSH_OF]) * 476 / n[FSH_OF] : 0; int x = 28; char t[64];
    fs_page_frame(b, st, "Health Owl", scan ? "Scanning again" : "Clearing");
    x = head(b, x, n[FSH_ACC], "ACCEPTED", OKC); x = head(b, x, n[FSH_REF], "REFUSED", n[FSH_REF] ? AMBER : INK); x = head(b, x, n[FSH_SIL], "NO ANSWER", DIM);
    if (!scan) x = head(b, x, n[FSH_TOGO], "TO GO", INK);
    if (n[FSH_NSENT]) head(b, x, n[FSH_NSENT], "NOT SENT", INK);
    fs_health_tiles(b, st, -1);
    fs_fill(b, 912, 56, 1, 420, LINE);
    txt(b, 936, 88, scan ? "SCANNING AGAIN" : "CLEARING", 22, AMBER);
    snprintf(t, sizeof t, "%d", n[FSH_AT]); x = 936 + txt(b, 936, 172, t, 84, INK);
    snprintf(t, sizeof t, OWL_N(n[FSH_OF], "OF %d UNIT", "OF %d UNITS", "OF %d UNITS"), n[FSH_OF]); txt(b, x + 14, 172, t, 26, DIM);
    fs_fill(b, 936, 194, 476, 10, TRACK); if (bar) fs_fill(b, 936, 194, bar, 10, AMBER);
    if (n[FSH_NOWUNIT] >= 0) { const int u = unit(n[FSH_NOWUNIT]); snprintf(t, sizeof t, "%s %s %s", HU_SHORT[u], OWL_DOT, HU_LONG[u]); txt(b, 936, 240, t, 22, INK); }
    button(b, 936, 268, 476, 76, "STOP", !n[FSH_STOPPING], 0);
    if (n[FSH_STOPPING]) txt(b, 936, 390, scan ? "Stopping." : "Stops after this unit.", 19, AMBER);
    else if (scan) txt(b, 936, 390, "Checks what is really gone.", 19, DIM);
    else { txt(b, 936, 390, "Stay in Park until it is done.", 19, DIM); txt(b, 936, 418, "A slow unit can take up to 5 seconds.", 19, DIM); }
    keyrow(b, st);
}

static const char *reason(int nrc) {
    switch (nrc) {
        case 0x22: return "Conditions not correct";
        case 0x33: return "Not allowed by the unit";
        case 0x31: case 0x11: case 0x12: case 0x7F: return "Not supported by the unit";
        case 0x21: return "Busy";
        default:   return "Refused by the unit";
    }
}
static void result(fs_buf *b, const fs_state *st) {
    const int *n = st->n; int x = 28, i; char t[96];
    fs_page_frame(b, st, "Health Owl", "Result");
    x = head(b, x, n[FSH_ACC], OWL_N(n[FSH_ACC], "UNIT CLEARED", "UNITS CLEARED", "UNITS CLEARED"), OKC); x = head(b, x, n[FSH_TOGO], "CAME BACK", n[FSH_TOGO] ? RED : INK);
    x = head(b, x, n[FSH_REF], "REFUSED", n[FSH_REF] ? AMBER : INK); x = head(b, x, n[FSH_SIL], "NO ANSWER", DIM);
    if (n[FSH_NSENT]) head(b, x, n[FSH_NSENT], "NOT SENT", INK);
    fs_health_tiles(b, st, -1);
    fs_fill(b, 912, 56, 1, 420, LINE);
    txt(b, 936, 88, "WHAT IS LEFT", 22, DIM);
    if (n[FSH_LTOTAL] > 3) { snprintf(t, sizeof t, "%d-%d OF %d   NEXT SHOWS MORE", n[FSH_LFIRST] + 1, n[FSH_LFIRST] + n[FSH_LN], n[FSH_LTOTAL]); rtxt(b, 1412, 88, t, 17, DIM); }
    if (!n[FSH_LTOTAL]) { fs_fill(b, 936, 112, 476, 1, LINE); txt(b, 936, 150, "Nothing", 30, OKC); txt(b, 936, 182, "No fault is stored in these units now.", 19, DIM); }
    for (i = 0; i < 3 && i < n[FSH_LN]; ++i) {
        const int *l = &n[FSH_L0 + 4 * i], y = 112 + i * 92, c = l[2]; const char *sub; unsigned col; char r[48];
        fs_fill(b, 936, y, 476, 1, LINE); txt(b, 936, y + 38, HU_SHORT[unit(l[0])], 30, INK);
        if (l[1] == FSH_K_BACK) { snprintf(r, sizeof r, OWL_N(c, "%d fault is back", "%d faults are back", "%d faults are back"), c); col = RED;
            sub = OWL_N(c, "It is still present: the cause is not repaired.", "They are still present: the cause is not repaired.", "They are still present: the cause is not repaired."); }
        else if (l[1] == FSH_K_REFUSED) {
            if (c >= 0) snprintf(r, sizeof r, OWL_N(c, "refused, %d fault remains", "refused, %d faults remain", "refused, %d faults remain"), c); else strcpy(r, "refused");
            col = AMBER; snprintf(t, sizeof t, "%s (%02X).%s", reason(l[3]), l[3] & 0xFF, l[3] == 0x22 ? " Engine off may help." : l[3] == 0x21 ? " Try again later." : ""); sub = t;
        } else if (l[1] == FSH_K_SILENT) { strcpy(r, "no answer"); col = DIM; sub = "Not known if it cleared. Scan again later."; }
        else { snprintf(r, sizeof r, OWL_N(c, "not sent, %d fault", "not sent, %d faults", "not sent, %d faults"), c); col = INK; sub = "Nothing was changed in this unit."; }
        rtxt(b, 1412, y + 37, r, 22, col); txt(b, 936, y + 70, sub, 19, DIM);
    }
    fs_fill(b, 936, 388, 476, 1, LINE);
    txt(b, 936, 422, "Some faults come back only after a drive.", 19, DIM);
    if (!n[FSH_UNKNOWN]) snprintf(t, sizeof t, OWL_N(n[FSH_BEFORE], "%d code before, %d now.", "%d codes before, %d now.", "%d codes before, %d now."), n[FSH_BEFORE], n[FSH_NOW]);
    else snprintf(t, sizeof t, OWL_N(n[FSH_UNKNOWN],
        OWL_N(n[FSH_BEFORE], "%d code before, %d now, %d unit unknown.", "%d codes before, %d now, %d unit unknown.", "%d codes before, %d now, %d unit unknown."),
        OWL_N(n[FSH_BEFORE], "%d code before, %d now, %d units unknown.", "%d codes before, %d now, %d units unknown.", "%d codes before, %d now, %d units unknown."),
        OWL_N(n[FSH_BEFORE], "%d code before, %d now, %d units unknown.", "%d codes before, %d now, %d units unknown.", "%d codes before, %d now, %d units unknown.")),
        n[FSH_BEFORE], n[FSH_NOW], n[FSH_UNKNOWN]);
    txt(b, 936, 450, t, 19, DIM);
    keyrow(b, st);
}

static const char *words(const char *s) {            /* sentences longer than FS_SLEN */
    return !strcmp(s, "#1") ? "On some cars this helps: engine off, ignition on." : !strcmp(s, "#2") ? "Nothing was cleared. Reading faults still works." : s;
}
static void stopped(fs_buf *b, const fs_state *st) {
    int i; char v[16];
    fs_page_frame(b, st, "Health Owl", "Clear faults");
    txt(b, 80, 150, st->s[5], 84, st->n[FSH_BIG] ? AMBER : RED);
    for (i = 0; i < 3; ++i) txt(b, 84, 204 + i * 34, words(st->s[6 + i]), 22, i ? DIM : INK);
    fs_fill(b, 900, 84, 480, 376, PANEL); txt(b, 928, 120, st->s[9], 17, DIM);
    for (i = 0; i < 4; ++i) {
        const int *r = &st->n[FSH_ROW0 + 3 * i], y = 168 + i * 76; const char *name, *sub; unsigned c;
        if (r[0] == FSH_R_NONE) break;
        switch (r[0]) {
            case FSH_R_SPEED: name = "Speed"; sub = "must be 0"; c = r[1] == 0 ? OKC : RED; if (r[1] < 0) strcpy(v, "--"); else snprintf(v, sizeof v, "%d km/h", r[1]); break;
            case FSH_R_GEAR:  name = "Gear"; sub = "must be P"; c = r[1] == 'P' ? OKC : RED; if (r[1]) snprintf(v, sizeof v, "%c", r[1]); else strcpy(v, "--"); break;
            case FSH_R_ACCEPTED: name = "Accepted"; sub = r[2] ? "before the car moved" : "before the stop"; c = r[1] ? OKC : FAINT; snprintf(v, sizeof v, OWL_N(r[1], "%d unit", "%d units", "%d units"), r[1]); break;
            case FSH_R_BUSY:  name = HU_SHORT[unit(r[2])]; sub = "5 tries, not cleared"; c = AMBER; strcpy(v, "busy (21)"); break;
            default:          name = "Not sent"; sub = "their faults are unchanged"; c = FAINT; snprintf(v, sizeof v, OWL_N(r[1], "%d unit", "%d units", "%d units"), r[1]); break;
        }
        fs_disc(b, 938, y - 7, 7, c, 255); txt(b, 960, y, name, 22, INK); rtxt(b, 1352, y, v, 22, c == OKC || c == FAINT ? INK : c); txt(b, 960, y + 27, sub, 17, DIM);
    }
    txt(b, 84, 440, words(st->s[10]), 19, DIM);
    keyrow(b, st);
}

void fs_health_draw(fs_buf *b, const fs_state *st) {
    switch (st->page) {
        case FSH_P_CHOOSE:  choose(b, st); break;
        case FSH_P_CONFIRM: confirm(b, st); break;
        case FSH_P_RUN: case FSH_P_RESCAN: running(b, st); break;
        case FSH_P_RESULT:  result(b, st); break;
        default:            stopped(b, st); break;
    }
}
