#ifndef FS_DRAW_H
#define FS_DRAW_H
/* fs_draw - software drawing for the V2 full-screen apps (the project notes 7). Draws at the panel's NATIVE resolution
 * into a 32-bit buffer (0x00RRGGBB). Integer-only (no floating point), pure C: the same code is compiled on the PC
 * (host harness -> PNG, compared with the approved designs) and with qcc for the head unit. */
#ifdef __cplusplus
extern "C" {
#endif

/* Language of the drawn text, fixed at compile time: 0 English (default), 1 Turkish, 2 Russian. Text is ONE BYTE per letter:
 * ASCII + \260 \267 / Windows-1254 / Windows-1251 (degree sign and middle dot are the same bytes in all three). */
#ifndef OWL_LANG
#define OWL_LANG 0
#endif
#if OWL_LANG == 1
#define FS_FONT_MAP fs_font_map_tr        /* byte -> glyph number, in fs_font_data_tr.c */
#elif OWL_LANG == 2
#define FS_FONT_MAP fs_font_map_ru        /* in fs_font_data_ru.c */
#elif OWL_LANG != 0
#error "OWL_LANG must be 0 (English), 1 (Turkish) or 2 (Russian)"
#endif
#if OWL_LANG
extern const unsigned char FS_FONT_MAP[256];
#endif

typedef struct { unsigned *px; int w, h; } fs_buf;

typedef struct { int off; short w, h, xo, yo, adv; } fs_glyph;
typedef struct { int size, ascent, height; const fs_glyph *g; const unsigned char *a; } fs_font;
extern const fs_font fs_fonts[];
extern const int fs_font_count;

typedef struct { int w, h; const unsigned char *rgba; } fs_img;

enum { FS_LEFT = 0, FS_CENTER = 1, FS_RIGHT = 2 };

void fs_fill(fs_buf *b, int x, int y, int w, int h, unsigned rgb);
void fs_frame(fs_buf *b, int x, int y, int w, int h, int t, unsigned rgb);          /* outline, t px thick */
void fs_dash_frame(fs_buf *b, int x, int y, int w, int h, unsigned rgb);            /* 1 px dashed outline */
void fs_slant(fs_buf *b, int x, int y, int w, int h, int skew, unsigned rgb);       /* parallelogram leaning right */
void fs_disc(fs_buf *b, int cx, int cy, int r, unsigned rgb, int alpha);            /* filled circle, alpha 0..255 */
/* Ring segment: centre, mid radius, thickness, from a0 to a1 in degrees clockwise from 12 o'clock (a1 > a0,
 * span <= 360). Anti-aliased by 2x2 sampling. */
void fs_ring(fs_buf *b, int cx, int cy, int r, int thick, int a0, int a1, unsigned rgb);
void fs_line(fs_buf *b, int x0, int y0, int x1, int y1, int thick, unsigned rgb);   /* any direction */
void fs_image(fs_buf *b, int x, int y, const fs_img *im);                           /* alpha blit, 1:1 */
/* Text in the one-byte code of OWL_LANG (degree sign = \260, middle dot = \267). y = baseline. Returns the drawn width. */
int fs_text(fs_buf *b, int x, int y, const char *s, int size, unsigned rgb, int align);
int fs_text_w(const char *s, int size);
/* point on a circle: angle in degrees clockwise from 12 o'clock; integer result */
void fs_polar(int cx, int cy, int r, int deg, int *x, int *y);

#ifdef __cplusplus
}
#endif
#endif
