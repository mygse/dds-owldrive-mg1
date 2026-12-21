#ifndef TRACKOWL_K_ROWS_H
#define TRACKOWL_K_ROWS_H
/* trackowl_k_rows.h — Track Owl menu page, design K (2026-12-20): saved choice of the six rows + colour, the
 * one-time move from the tapes page's tapes.prefs, and what every component of the page shows (tk_page). Pure C,
 * integer only, every division by a literal constant (the car has no __aeabi_idiv). Host-tested by
 * trackowl_k_test_main.c (build/test_trackowl_k_host.sh). Picture ids / step counts: trackowl_k_layout.h.
 * Picture set revision 2: every gauge = a lit base picture + a dim cover picture drawn over it. */
#include "owl_values.h"
#include "owl_read.h"

#ifdef __cplusplus
extern "C" {
#endif

#define TK_NROWS 6
#define TK_NCOLOURS 6
#define TK_TAPES_OLD_N 8      /* tapes.prefs: seven tape values (trackdial_tables.c TD_NAMES numbering) + colour */
#define TK_TAPES_OLD_CAT 17   /* TD_CAT */

enum { TK_SRC_DEFAULTS = 0, TK_SRC_MIGRATED = 1, TK_SRC_ROWS = 2 };
enum { TK_ST_NORMAL = 0, TK_ST_COLD = 1, TK_ST_HOT = 2 };

/* ---- saved choice ---- */
void tk_rows_defaults(unsigned char rows[TK_NROWS], unsigned *colour);
/* Old tape value (TD_NAMES order) -> value id; 255 = not taken over (SPEED and BOOST are fixed on the new page). */
unsigned tk_old_to_ov(unsigned old);
/* Seven old tape values in order, SPEED and BOOST skipped, first six taken, topped up with defaults not already
 * shown. Colour = 8th number if < 6, else 0. */
void tk_rows_from_tapes(const unsigned char old[TK_TAPES_OLD_N], unsigned char rows[TK_NROWS], unsigned *colour);
/* rows.prefs (6 value ids + colour) if valid -> TK_SRC_ROWS; else a valid tapes.prefs is moved over AND written to
 * rows_path -> TK_SRC_MIGRATED; else defaults -> TK_SRC_DEFAULTS (nothing written). tapes_path may be NULL. */
int tk_prefs_load(const char *rows_path, const char *tapes_path, unsigned char rows[TK_NROWS], unsigned *colour);
int tk_prefs_save(const char *rows_path, const unsigned char rows[TK_NROWS], unsigned colour);
/* Change button of row k: next of the OV_COUNT values, wrapping to 0. */
void tk_row_change(unsigned char rows[TK_NROWS], unsigned k);

/* ---- picture choice per gauge ---- */
int tk_state(unsigned id, long raw);
/* arc: ok = engine speed present; flash = alternating bit (only used above the shift point) */
void tk_arc(unsigned colour, int ok, long rpm, int flash, unsigned *base, unsigned *cover);
/* speed: three slot pictures and slot x positions; returns the number of slots in use (1..3; "--" = 2) */
unsigned tk_speed(int ok, long kmh, unsigned img[3], int x[3]);
unsigned tk_boost_step(long centi_psi);                     /* 0..80, -10.0..30.0 psi in 0.5 psi steps */
void tk_boost(unsigned colour, int ok, long centi_psi, unsigned *base, unsigned *left, unsigned *right);
int tk_peak_x(long centi_psi);                              /* left edge of the peak mark picture */
unsigned tk_name_image(unsigned id);
unsigned tk_marks_image(unsigned id);
void tk_fill(unsigned colour, unsigned id, int ok, long raw, unsigned *base, unsigned *cover);
void tk_rpm_text(char *b, unsigned cap, int ok, long rpm); /* digits only, rounded to 50 rpm; "--" when missing */

/* ---- the whole page ---- */
enum { TKI_ARC_BASE, TKI_ARC_COVER, TKI_DIG0, TKI_DIG1, TKI_DIG2, TKI_BOOST_BASE, TKI_BOOST_LEFT, TKI_BOOST_RIGHT,
       TKI_ROW0,                                  /* row k: TKI_ROW0 + 4k + TKR_* */
       TKI_N = TKI_ROW0 + 4 * TK_NROWS };
enum { TKR_NAME, TKR_FBASE, TKR_FCOVER, TKR_MARKS };
typedef struct {
    unsigned img[TKI_N];        /* picture id per image model (model number: tk_img_model) */
    int dig_x[3];               /* x of the three speed slots */
    int peak_vis, peak_x;
    char rpm[12], boost[16], row[TK_NROWS][16];
} tk_page_t;
unsigned tk_img_model(unsigned i);                          /* data-model number of picture slot i */
/* Everything the page shows for one frame. *flash flips when the engine speed is above the shift point (else 0);
 * peak_hold != 0 hides the peak mark (just after Reset peaks). */
void tk_page(const owl_frame *f, const unsigned char rows[TK_NROWS], unsigned colour, int *flash, int peak_hold, tk_page_t *out);

#ifdef __cplusplus
}
#endif
#endif
