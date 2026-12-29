/* PC program for the font of one language (OWL_LANG), used by test_fs_font_host.sh and render_font_host.sh.
 *   fs_font dump  <texts file>              glyph of every byte, upper() of every byte, width of every line of the file (stdout)
 *   fs_font sheet <captions file> <outdir>  one sample sheet per font size, drawn by fs_draw.c
 * Text files hold one text per line in the one-byte code of the language. fs_screens.c is included for its static upper(). */
#include "fs_screens.c"
#include <stdlib.h>
#if OWL_LANG
static int gi_of(int c) { return FS_FONT_MAP[c]; }
#else                                   /* same rule as gi() in fs_draw.c, checked through the drawn pixels */
static int gi_of(int c) { return c >= 32 && c < 127 ? c - 32 : c == 0xB0 ? 95 : c == 0xB7 ? 96 : 31; }
#endif

#define MAXL 4000
static char line[MAXL][256]; static int lines;
static void load(const char *p) {
    FILE *f = fopen(p, "rb"); if (!f) { perror(p); exit(1); }
    while (lines < MAXL && fgets(line[lines], sizeof line[0], f)) { line[lines][strcspn(line[lines], "\r\n")] = 0; ++lines; }
    fclose(f);
}
static unsigned px[1440 * 2000];

static int dump(void) {
    int i, c; fs_buf b; b.px = px; b.w = 1440; b.h = 300;
    for (i = 0; i < fs_font_count; ++i) for (c = 1; c < 256; ++c) {
        const fs_font *f = &fs_fonts[i]; const int k = gi_of(c); const fs_glyph *g = &f->g[k]; const char s[2] = {(char)c, 0};
        memset(px, 0, 1440 * 300 * 4);
        if (fs_text(&b, 300, 150, s, f->size, 0xFFFFFF, FS_LEFT) != fs_text_w(s, f->size)) return 1;   /* draws it: the sanitizer sees every read */
        printf("G %d %d %d %d %d %d %d %d %d %d %d ", f->size, c, k, g->off, g->w, g->h, g->xo, g->yo, g->adv, f->ascent, f->height);
        if (!g->w) printf("-");
        { int x, y; for (y = 0; y < g->h; ++y) for (x = 0; x < g->w; ++x) printf("%02x", px[(150 - f->ascent + g->yo + y) * 1440 + 300 + g->xo + x] & 255); }
        printf("\n");
    }
    for (c = 1; c < 256; ++c) { char s[2] = {(char)c, 0}, d[2]; upper(d, s, sizeof d); printf("U %d %d\n", c, (unsigned char)d[0]); }
    for (i = 0; i < lines; ++i) { printf("W %d", i); for (c = 0; c < fs_font_count; ++c) printf(" %d", fs_text_w(line[i], fs_fonts[c].size)); printf("\n"); }
    return 0;
}

/* wrap at spaces when there are any, else at the letter; returns the next baseline */
static int para(fs_buf *b, int y, const char *s, int size, int step, unsigned rgb) {
    char t[300]; int n = 0; *t = 0;
    for (; *s; ++s) {
        t[n++] = *s; t[n] = 0;
        if (fs_text_w(t, size) > 1384) { t[--n] = 0; --s; fs_text(b, 28, y, t, size, rgb, FS_LEFT); y += step; n = 0; *t = 0; }
    }
    if (n) { fs_text(b, 28, y, t, size, rgb, FS_LEFT); y += step; }
    return y;
}
static int sheet(const char *dir) {
    int i, k;
    for (i = 0; i < fs_font_count; ++i) {
        const fs_font *f = &fs_fonts[i]; const int step = f->height + 6; int y = 34 + step; char p[512], t[64]; FILE *o;
        fs_buf b; b.px = px; b.w = 1440; b.h = 2000; fs_fill(&b, 0, 0, b.w, b.h, BG);
        snprintf(t, sizeof t, "font size %d px", f->size); fs_text(&b, 28, 24, t, 17, DIM, FS_LEFT); fs_fill(&b, 28, 34, 1384, 1, DIM);
        for (k = 0; k < lines; ++k) y = para(&b, y, line[k], f->size, step, k < 3 ? INK : (k & 1) ? 0xFFB224 : INK);
        b.h = y - step + f->height - f->ascent + 16; if (b.h > 2000) b.h = 2000;
        snprintf(p, sizeof p, "%s/size_%02d.ppm", dir, f->size); o = fopen(p, "wb"); if (!o) { perror(p); return 1; }
        fprintf(o, "P6\n%d %d\n255\n", b.w, b.h);
        for (k = 0; k < b.w * b.h; ++k) { fputc((px[k] >> 16) & 255, o); fputc((px[k] >> 8) & 255, o); fputc(px[k] & 255, o); }
        fclose(o);
    }
    return 0;
}
int main(int argc, char **argv) {
    if (argc < 3) return 2;
    load(argv[2]);
    return !strcmp(argv[1], "dump") ? dump() : argc > 3 ? sheet(argv[3]) : 2;
}
