/* fs_layout_log.c - host tests only (stage 2a, 2026-12-28): linked with -Wl,--wrap=... it writes down what a page draws, for
 * build/lang/layout_check.py. Environment LAYOUT_LOG = file; LAYOUT_NODRAW = 1: no pixels, only the log.
 *   P app page | N picture name | T x0 x1 y size colour align hex-text | F x y w h colour (filled) | R x y w h (outline) */
#include "fs_state.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
FILE *__real_fopen(const char *, const char *);
static FILE *lf(void) { static FILE *f; if (!f) { const char *p = getenv("LAYOUT_LOG"); f = __real_fopen(p ? p : "/dev/null", "w"); if (!f) exit(3); } return f; }
static int off(void) { static int v = -1; if (v < 0) v = getenv("LAYOUT_NODRAW") != 0; return v; }
int __real_fs_text(fs_buf *, int, int, const char *, int, unsigned, int);
void __real_fs_fill(fs_buf *, int, int, int, int, unsigned);
void __real_fs_frame(fs_buf *, int, int, int, int, int, unsigned);
void __real_fs_screen_draw(fs_buf *, const fs_state *);
int __wrap_fs_text(fs_buf *b, int x, int y, const char *s, int size, unsigned c, int al) {
    const int w = fs_text_w(s, size), x0 = al == FS_RIGHT ? x - w : al == FS_CENTER ? x - w / 2 : x; const unsigned char *p;
    if (s[0]) { fprintf(lf(), "T %d %d %d %d %06x %d ", x0, x0 + w, y, size, c, al); for (p = (const unsigned char *)s; *p; ++p) fprintf(lf(), "%02x", *p); fputc('\n', lf()); }
    return off() ? w : __real_fs_text(b, x, y, s, size, c, al);
}
void __wrap_fs_fill(fs_buf *b, int x, int y, int w, int h, unsigned c) { fprintf(lf(), "F %d %d %d %d %06x\n", x, y, w, h, c); if (!off()) __real_fs_fill(b, x, y, w, h, c); }
void __wrap_fs_frame(fs_buf *b, int x, int y, int w, int h, int t, unsigned c) { fprintf(lf(), "R %d %d %d %d\n", x, y, w, h); if (!off()) __real_fs_frame(b, x, y, w, h, t, c); }
void __wrap_fs_screen_draw(fs_buf *b, const fs_state *st) { fprintf(lf(), "P %d %d\n", st->app, st->page); __real_fs_screen_draw(b, st); }
FILE *__wrap_fopen(const char *p, const char *m) { const char *e = strrchr(p, '.'); if (e && !strcmp(e, ".ppm")) { const char *n = strrchr(p, '/'); fprintf(lf(), "N %s\n", n ? n + 1 : p); } return __real_fopen(p, m); }
/* shapes: not logged, only left out when nothing is drawn */
#define SHAPE(name, decl, use) void __real_##name decl; void __wrap_##name decl { if (!off()) __real_##name use; }
SHAPE(fs_ring, (fs_buf *b, int x, int y, int r, int t, int a0, int a1, unsigned c), (b, x, y, r, t, a0, a1, c))
SHAPE(fs_disc, (fs_buf *b, int x, int y, int r, unsigned c, int a), (b, x, y, r, c, a))
SHAPE(fs_line, (fs_buf *b, int x0, int y0, int x1, int y1, int t, unsigned c), (b, x0, y0, x1, y1, t, c))
SHAPE(fs_image, (fs_buf *b, int x, int y, const fs_img *im), (b, x, y, im))
SHAPE(fs_dash_frame, (fs_buf *b, int x, int y, int w, int h, unsigned c), (b, x, y, w, h, c))
void __real_fs_light_draw(fs_buf *, const fs_state *);            /* called directly by lang_text_test_main.c */
void __wrap_fs_light_draw(fs_buf *b, const fs_state *st) { fprintf(lf(), "P %d %d\n", st->app, st->page); __real_fs_light_draw(b, st); }
