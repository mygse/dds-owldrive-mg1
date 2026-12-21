/* trackowl_k_rows.c — see trackowl_k_rows.h. Integer only; no division or modulo by a run-time variable. */
#include "trackowl_k_rows.h"
#include "trackowl_k_layout.h"
#include "gauge_prefs.h"
#include <stdio.h>

typedef char tk_assert_rows[(TK_ROWS == TK_NROWS && TK_COLOURS == TK_NCOLOURS && TK_OV_COUNT == OV_COUNT) ? 1 : -1];

/* trackdial_tables.c TD_NAMES: BOOST RPM SPEED OIL-PRESS COOLANT TRANS INTAKE AFR RAIL LOAD THROTTLE TIMING
 * G-FORCE FUEL-ST FUEL-LT PEAK-BOOST OIL-TEMP. G FORCE there was the longitudinal one (from road speed). */
static const unsigned char OLD2OV[TK_TAPES_OLD_CAT] = {
    255, OV_RPM, 255, OV_OIL_PRESS, OV_COOLANT, OV_TRANS, OV_IAT, OV_AFR, OV_RAIL, OV_LOAD, OV_THROTTLE, OV_TIMING,
    OV_ACC_LONG, OV_STFT, OV_LTFT, OV_PEAK_BOOST, OV_OIL_TEMP };

void tk_rows_defaults(unsigned char rows[TK_NROWS], unsigned *colour) {
    unsigned i;
    for (i = 0; i < TK_NROWS; ++i) rows[i] = TK_DEFAULT_ROWS[i];
    if (colour) *colour = 0u;
}

unsigned tk_old_to_ov(unsigned old) { return old < TK_TAPES_OLD_CAT ? OLD2OV[old] : 255u; }

void tk_rows_from_tapes(const unsigned char old[TK_TAPES_OLD_N], unsigned char rows[TK_NROWS], unsigned *colour) {
    unsigned i, n = 0, d;
    for (i = 0; i < TK_TAPES_OLD_N - 1u && n < TK_NROWS; ++i) {
        unsigned v = tk_old_to_ov(old[i]);
        if (v < OV_COUNT) rows[n++] = (unsigned char)v;
    }
    for (d = 0; d < TK_NROWS && n < TK_NROWS; ++d) {          /* top up with defaults not shown yet */
        unsigned j, used = 0;
        for (j = 0; j < n; ++j) if (rows[j] == TK_DEFAULT_ROWS[d]) used = 1;
        if (!used) rows[n++] = TK_DEFAULT_ROWS[d];
    }
    for (; n < TK_NROWS; ++n) rows[n] = TK_DEFAULT_ROWS[n];   /* cannot happen with six distinct defaults; kept safe */
    if (colour) *colour = old[TK_TAPES_OLD_N - 1u] < TK_NCOLOURS ? old[TK_TAPES_OLD_N - 1u] : 0u;
}

int tk_prefs_load(const char *rows_path, const char *tapes_path, unsigned char rows[TK_NROWS], unsigned *colour) {
    unsigned char def[TK_NROWS + 1], v[TK_NROWS + 1], odef[TK_TAPES_OLD_N], old[TK_TAPES_OLD_N];
    unsigned i;
    tk_rows_defaults(rows, colour);
    for (i = 0; i < TK_NROWS; ++i) def[i] = TK_DEFAULT_ROWS[i];
    def[TK_NROWS] = 0;
    if (rows_path && gauge_prefs_load(rows_path, v, def, TK_NROWS + 1u, OV_COUNT) && v[TK_NROWS] < TK_NCOLOURS) {
        for (i = 0; i < TK_NROWS; ++i) rows[i] = v[i];
        if (colour) *colour = v[TK_NROWS];
        return TK_SRC_ROWS;
    }
    for (i = 0; i < TK_TAPES_OLD_N; ++i) odef[i] = 0;
    if (tapes_path && gauge_prefs_load(tapes_path, old, odef, TK_TAPES_OLD_N, TK_TAPES_OLD_CAT)) {
        unsigned c = 0;
        tk_rows_from_tapes(old, rows, &c);
        if (colour) *colour = c;
        if (rows_path) tk_prefs_save(rows_path, rows, c);
        return TK_SRC_MIGRATED;
    }
    return TK_SRC_DEFAULTS;
}

int tk_prefs_save(const char *rows_path, const unsigned char rows[TK_NROWS], unsigned colour) {
    unsigned char v[TK_NROWS + 1]; unsigned i;
    for (i = 0; i < TK_NROWS; ++i) v[i] = rows[i];
    v[TK_NROWS] = (unsigned char)(colour < TK_NCOLOURS ? colour : 0u);
    return gauge_prefs_save(rows_path, v, TK_NROWS + 1u);
}

void tk_row_change(unsigned char rows[TK_NROWS], unsigned k) { gauge_slot_cycle(rows, k, TK_NROWS, OV_COUNT); }

int tk_state(unsigned id, long raw) {
    if (id >= (unsigned)OV_COUNT) return TK_ST_NORMAL;
    if (OV_DEF[id].cold != OV_NONE && raw < OV_DEF[id].cold) return TK_ST_COLD;
    if (OV_DEF[id].hot != OV_NONE && raw > OV_DEF[id].hot) return TK_ST_HOT;
    return TK_ST_NORMAL;
}

static unsigned col(unsigned c) { return c < TK_NCOLOURS ? c : 0u; }

void tk_arc(unsigned colour, int ok, long rpm, int flash, unsigned *base, unsigned *cover) {
    unsigned s;
    if (!ok) { *base = TK_ARC_BASE + col(colour); *cover = TK_ARC_COVER; return; }   /* missing: all dim */
    s = ov_step(OV_RPM, rpm, TK_ARC_DIV);
    if (rpm > TK_SHIFT_RPM) {
        if (flash) { *base = TK_ARC_RED;  *cover = TK_ARC_COVER + TK_ARC_DIV; }          /* whole arc red */
        else       { *base = TK_ARC_DARK; *cover = TK_ARC_COVER + s; }                   /* dark red up to the step */
        return;
    }
    *base = TK_ARC_BASE + col(colour); *cover = TK_ARC_COVER + s;
}

unsigned tk_speed(int ok, long kmh, unsigned img[3], int x[3]) {
    unsigned n, i; int x0;
    if (!ok) { n = 2; img[0] = img[1] = TK_DIGIT_DASH; img[2] = TK_DIGIT_BLANK; }
    else {
        unsigned v;
        if (kmh < 0) kmh = 0;
        if (kmh > TK_SPEED_MAX) kmh = TK_SPEED_MAX;
        v = (unsigned)kmh;
        if (v >= 100u)     { n = 3; img[0] = TK_DIGIT_BASE + v / 100u; img[1] = TK_DIGIT_BASE + (v / 10u) % 10u; img[2] = TK_DIGIT_BASE + v % 10u; }
        else if (v >= 10u) { n = 2; img[0] = TK_DIGIT_BASE + v / 10u;  img[1] = TK_DIGIT_BASE + v % 10u;          img[2] = TK_DIGIT_BLANK; }
        else               { n = 1; img[0] = TK_DIGIT_BASE + v;        img[1] = img[2] = TK_DIGIT_BLANK; }
    }
    x0 = TK_SPEED_CX - (int)(n * TK_DIGIT_W) / 2;
    for (i = 0; i < 3u; ++i) x[i] = x0 + (int)(i * TK_DIGIT_W);
    return n;
}

unsigned tk_boost_step(long cp) {
    long n = cp + 1000;                                   /* -10.00 psi = step 0 */
    if (n < 0) n = 0;
    if (n > 4000) n = 4000;
    return (unsigned)((n * (TK_BOOST_STEPS - 1) + 2000) / 4000);
}

void tk_boost(unsigned colour, int ok, long cp, unsigned *base, unsigned *left, unsigned *right) {
    const unsigned s = ok ? tk_boost_step(cp) : (unsigned)TK_BOOST_ZERO;   /* missing: nothing lit */
    *base = TK_BOOST_BASE + col(colour);
    *left = TK_BOOST_LEFT + (s < TK_BOOST_ZERO ? s : TK_BOOST_ZERO);
    *right = TK_BOOST_RIGHT + (s > TK_BOOST_ZERO ? s - TK_BOOST_ZERO : 0u);
}

int tk_peak_x(long cp) { return TK_BOOST_X0 + (int)(tk_boost_step(cp) * TK_BOOST_W) / (TK_BOOST_STEPS - 1) - 1; }

unsigned tk_name_image(unsigned id)  { return TK_NAME_BASE + (id < (unsigned)OV_COUNT ? id : 0u); }
unsigned tk_marks_image(unsigned id) {
    return (id < (unsigned)OV_COUNT && ((unsigned)TK_MARKS_MASK >> id) & 1u) ? TK_MARKS_BASE + id : TK_MARKS_NONE;
}

void tk_fill(unsigned colour, unsigned id, int ok, long raw, unsigned *base, unsigned *cover) {
    int st;
    if (!ok || id >= (unsigned)OV_COUNT) { *base = TK_FILL_BASE + col(colour); *cover = TK_FILL_COVER; return; }   /* all dim */
    st = tk_state(id, raw);
    *base = TK_FILL_BASE + (st == TK_ST_COLD ? TK_FILL_COLD : st == TK_ST_HOT ? TK_FILL_HOT : col(colour));
    *cover = TK_FILL_COVER + ov_step(id, raw, TK_FILL_STEPS - 1);
}

void tk_rpm_text(char *b, unsigned cap, int ok, long rpm) {
    if (!b || !cap) return;
    if (!ok) { snprintf(b, cap, "--"); return; }
    if (rpm < 0) rpm = 0;
    snprintf(b, cap, "%ld", (rpm + 25) / 50 * 50);
}

unsigned tk_img_model(unsigned i) {
    static const unsigned part[4] = { TK_M_ROW_NAME, TK_M_ROW_FBASE, TK_M_ROW_FCOVER, TK_M_ROW_MARKS };
    switch (i) {
    case TKI_ARC_BASE: return TK_M_ARC_BASE;   case TKI_ARC_COVER: return TK_M_ARC_COVER;
    case TKI_DIG0: return TK_M_DIG0;           case TKI_DIG1: return TK_M_DIG0 + 1;   case TKI_DIG2: return TK_M_DIG0 + 2;
    case TKI_BOOST_BASE: return TK_M_BOOST_BASE; case TKI_BOOST_LEFT: return TK_M_BOOST_LEFT; case TKI_BOOST_RIGHT: return TK_M_BOOST_RIGHT;
    default: break;
    }
    if (i >= TKI_N) return 0u;
    i -= TKI_ROW0;
    return TK_M_ROW0 + (i / 4u) * TK_M_ROW_STEP + part[i % 4u];
}

void tk_page(const owl_frame *f, const unsigned char rows[TK_NROWS], unsigned colour, int *flash, int peak_hold, tk_page_t *o) {
    const int conn = f->connected != 0;
    unsigned k;
#define OKV(id) (conn && (f->fresh & (1u << (id))))
    { const int ok = OKV(OV_RPM) ? 1 : 0; const long rpm = f->val[OV_RPM];
      if (ok && rpm > TK_SHIFT_RPM) *flash = !*flash; else *flash = 0;
      tk_arc(colour, ok, rpm, *flash, &o->img[TKI_ARC_BASE], &o->img[TKI_ARC_COVER]);
      tk_rpm_text(o->rpm, sizeof o->rpm, ok, rpm); }
    tk_speed(OKV(OV_SPEED) ? 1 : 0, f->val[OV_SPEED], &o->img[TKI_DIG0], o->dig_x);
    { const int ok = OKV(OV_BOOST) ? 1 : 0;
      tk_boost(colour, ok, f->val[OV_BOOST], &o->img[TKI_BOOST_BASE], &o->img[TKI_BOOST_LEFT], &o->img[TKI_BOOST_RIGHT]);
      if (ok) ov_format(o->boost, sizeof o->boost, OV_BOOST, f->val[OV_BOOST], 0); else snprintf(o->boost, sizeof o->boost, "--");
      o->peak_vis = (!peak_hold && OKV(OV_PEAK_BOOST) && f->val[OV_PEAK_BOOST] > 0) ? 1 : 0;
      o->peak_x = tk_peak_x(o->peak_vis ? f->val[OV_PEAK_BOOST] : 0); }
    for (k = 0; k < TK_NROWS; ++k) {
        const unsigned id = rows[k] < (unsigned)OV_COUNT ? rows[k] : 0u, b = TKI_ROW0 + 4u * k;
        const int ok = OKV(id) ? 1 : 0;
        o->img[b + TKR_NAME] = tk_name_image(id);
        o->img[b + TKR_MARKS] = tk_marks_image(id);
        tk_fill(colour, id, ok, f->val[id], &o->img[b + TKR_FBASE], &o->img[b + TKR_FCOVER]);
        if (ok) ov_format(o->row[k], sizeof o->row[k], id, f->val[id], 0); else snprintf(o->row[k], sizeof o->row[k], "--");
    }
#undef OKV
}
