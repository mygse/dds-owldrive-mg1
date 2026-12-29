/* fs_draw.c - see fs_draw.h. Integer-only software drawing; clipping = clamping to the buffer. */
#include "fs_draw.h"

static unsigned mix(unsigned d, unsigned s, int a) {          /* a 0..255 */
    unsigned rb = ((s & 0xFF00FFu) * (unsigned)a + (d & 0xFF00FFu) * (unsigned)(255 - a) + 0x800080u) >> 8;
    unsigned g = ((s & 0x00FF00u) * (unsigned)a + (d & 0x00FF00u) * (unsigned)(255 - a) + 0x008000u) >> 8;
    return (rb & 0xFF00FFu) | (g & 0x00FF00u);
}
static void put(fs_buf *b, int x, int y, unsigned rgb, int a) {
    if (x < 0 || y < 0 || x >= b->w || y >= b->h || a <= 0) return;
    if (a >= 255) b->px[y * b->w + x] = rgb; else b->px[y * b->w + x] = mix(b->px[y * b->w + x], rgb, a);
}

void fs_fill(fs_buf *b, int x, int y, int w, int h, unsigned rgb) {
    int i, j;
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > b->w) w = b->w - x;
    if (y + h > b->h) h = b->h - y;
    for (j = 0; j < h; ++j) { unsigned *p = b->px + (y + j) * b->w + x; for (i = 0; i < w; ++i) p[i] = rgb; }
}
void fs_frame(fs_buf *b, int x, int y, int w, int h, int t, unsigned rgb) {
    fs_fill(b, x, y, w, t, rgb); fs_fill(b, x, y + h - t, w, t, rgb);
    fs_fill(b, x, y + t, t, h - 2 * t, rgb); fs_fill(b, x + w - t, y + t, t, h - 2 * t, rgb);
}
void fs_dash_frame(fs_buf *b, int x, int y, int w, int h, unsigned rgb) {
    int i;
    for (i = 0; i < w; ++i) if ((i % 10) < 5) { put(b, x + i, y, rgb, 255); put(b, x + i, y + h - 1, rgb, 255); }
    for (i = 0; i < h; ++i) if ((i % 10) < 5) { put(b, x, y + i, rgb, 255); put(b, x + w - 1, y + i, rgb, 255); }
}
void fs_slant(fs_buf *b, int x, int y, int w, int h, int skew, unsigned rgb) {
    int j;
    if (w <= 0) return;
    for (j = 0; j < h; ++j) fs_fill(b, x + skew * (h - 1 - j) / (h > 1 ? h - 1 : 1), y + j, w, 1, rgb);
}

void fs_disc(fs_buf *b, int cx, int cy, int r, unsigned rgb, int alpha) {
    int x, y, r2 = (2 * r) * (2 * r);                           /* work in half pixels for 2x2 sampling */
    for (y = -r; y <= r; ++y) for (x = -r; x <= r; ++x) {
        int n = 0, sx, sy;
        for (sy = 0; sy < 2; ++sy) for (sx = 0; sx < 2; ++sx) {
            int px = 2 * x + sx * 1 - 0, py = 2 * y + sy * 1 - 0;   /* sample offsets -0 / +1 half pixel */
            if (px * px + py * py <= r2) ++n;
        }
        if (n) put(b, cx + x, cy + y, rgb, alpha * n / 4);
    }
}

/* sin(deg) * 16384 for 0..90 */
static const short SIN[91] = {
    0,286,572,857,1143,1428,1713,1997,2280,2563,2845,3126,3406,3686,3964,4240,4516,4790,5063,5334,5604,5872,6138,
    6402,6664,6924,7182,7438,7692,7943,8192,8438,8682,8923,9162,9397,9630,9860,10087,10311,10531,10749,10963,11174,
    11381,11585,11786,11982,12176,12365,12551,12733,12911,13085,13255,13421,13583,13741,13894,14044,14189,14330,
    14466,14598,14726,14849,14968,15082,15191,15296,15396,15491,15582,15668,15749,15826,15897,15964,16026,16083,
    16135,16182,16225,16262,16294,16322,16344,16362,16374,16382,16384 };
static int isin(int d) { d %= 360; if (d < 0) d += 360;
    if (d <= 90) return SIN[d]; if (d <= 180) return SIN[180 - d]; if (d <= 270) return -SIN[d - 180]; return -SIN[360 - d]; }
static int icos(int d) { return isin(d + 90); }

void fs_polar(int cx, int cy, int r, int deg, int *x, int *y) {
    *x = cx + (r * isin(deg) + (isin(deg) >= 0 ? 8192 : -8192)) / 16384;      /* clockwise from 12 o'clock */
    *y = cy - (r * icos(deg) + (icos(deg) >= 0 ? 8192 : -8192)) / 16384;
}

void fs_ring(fs_buf *b, int cx, int cy, int r, int thick, int a0, int a1, unsigned rgb) {
    int ro = 2 * r + thick, ri = 2 * r - thick, x, y, lim = r + thick / 2 + 1;   /* half-pixel radii */
    int span = a1 - a0, full = span >= 360, wide = span > 180;
    /* boundary directions (dx, dy) with y down: angle a -> (sin a, -cos a) */
    int d0x = isin(a0), d0y = -icos(a0), d1x = isin(a1), d1y = -icos(a1);
    int ro2 = ro * ro, ri2 = ri * ri;
    for (y = -lim; y <= lim; ++y) for (x = -lim; x <= lim; ++x) {
        int n = 0, sx, sy;
        for (sy = 0; sy < 2; ++sy) for (sx = 0; sx < 2; ++sx) {
            int px = 2 * x + sx, py = 2 * y + sy, d2 = px * px + py * py, in;
            if (d2 > ro2 || d2 < ri2) continue;
            if (full) { ++n; continue; }
            { int c0 = d0x * py - d0y * px;                     /* > 0: clockwise of the start direction */
              int c1 = px * d1y - py * d1x;                     /* > 0: counter-clockwise of the end direction */
              in = wide ? (c0 >= 0 || c1 >= 0) : (c0 >= 0 && c1 >= 0); }
            if (in) ++n;
        }
        if (n) put(b, cx + x, cy + y, rgb, 255 * n / 4);
    }
}

void fs_line(fs_buf *b, int x0, int y0, int x1, int y1, int thick, unsigned rgb) {
    int dx = x1 - x0, dy = y1 - y0, adx = dx < 0 ? -dx : dx, ady = dy < 0 ? -dy : dy, n = adx > ady ? adx : ady, i, h = thick / 2;
    if (!n) { fs_fill(b, x0 - h, y0 - h, thick, thick, rgb); return; }
    for (i = 0; i <= n; ++i) fs_fill(b, x0 + dx * i / n - h, y0 + dy * i / n - h, thick, thick, rgb);
}

void fs_image(fs_buf *b, int x, int y, const fs_img *im) {
    int i, j;
    for (j = 0; j < im->h; ++j) for (i = 0; i < im->w; ++i) {
        const unsigned char *p = im->rgba + 4 * (j * im->w + i);
        put(b, x + i, y + j, ((unsigned)p[0] << 16) | ((unsigned)p[1] << 8) | p[2], p[3]);
    }
}

static const fs_font *pick(int size) {
    int i, best = 0, bd = 1 << 30;
    for (i = 0; i < fs_font_count; ++i) { int d = fs_fonts[i].size - size; if (d < 0) d = -d; if (d < bd) { bd = d; best = i; } }
    return &fs_fonts[best];
}
#if OWL_LANG
static int gi(unsigned char c) { return FS_FONT_MAP[c]; }      /* glyph number; bytes without a letter give '?' */
#else
static int gi(unsigned char c) {                               /* glyph index: ASCII 32..126, then degree, middle dot */
    if (c >= 32 && c < 127) return c - 32;
    if (c == 0xB0) return 95;
    if (c == 0xB7) return 96;
    return '?' - 32;
}
#endif
int fs_text_w(const char *s, int size) {
    const fs_font *f = pick(size); int w = 0;
    for (; *s; ++s) w += f->g[gi((unsigned char)*s)].adv;
    return w;
}
int fs_text(fs_buf *b, int x, int y, const char *s, int size, unsigned rgb, int align) {
    const fs_font *f = pick(size); int w = fs_text_w(s, size), i, j, x0;
    if (align == FS_CENTER) x -= w / 2; else if (align == FS_RIGHT) x -= w;
    x0 = x;
    for (; *s; ++s) {
        const fs_glyph *g = &f->g[gi((unsigned char)*s)];
        const unsigned char *a = f->a + g->off;
        for (j = 0; j < g->h; ++j) for (i = 0; i < g->w; ++i)
            put(b, x + g->xo + i, y - f->ascent + g->yo + j, rgb, a[j * g->w + i]);
        x += g->adv;
    }
    return x - x0;
}
