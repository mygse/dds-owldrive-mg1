#ifndef OWL_LANG_H
#define OWL_LANG_H
/* owl_lang.h - what the texts of the English, Turkish and Russian builds need from the code (2026-12-28, plan =
 * work/app_i18n/BUILD-PLAN.md). Header-only C99 / C++98, integer-only, no new library import. INCLUDE IT LAST.
 *
 * OWL_LANG   0 English (default), 1 Turkish, 2 Russian. One build = one language; nothing is chosen at run time.
 * OWL_N      picks one of three WHOLE literals by a count:  OWL_N(n, one, few, many)
 *              English: one (1), many (everything else); few is never used and repeats many
 *              Turkish: always many
 *              Russian: one (1, 21, 31 ..), few (2-4, 22-24 ..), many (0, 5-20, 25-30 ..): keep the number in all three
 *            Two counts in one sentence = OWL_N inside OWL_N. n is evaluated twice: no side effects.
 * OWL_DOT, OWL_DEG  middle dot and degree sign (the same byte in Latin-1, Windows-1254 and Windows-1251). They are
 *            arguments ("%s"), NEVER part of a printf format: the head unit's printf stops at a byte above 127 in a format
 *            (seen on the car 2026-12-28; build/test_format_ascii_host.sh guards it).
 * owl_fmt    formatter for the other languages, whose formats do contain such bytes. With OWL_LANG != 0 this header puts it in
 *            the place of snprintf / vsnprintf / sprintf in the including file; the English build keeps the library's.
 *            Knows %d %i %u %x %X %c %s %%, l, the flags - + 0, width, precision for %s, and numbered arguments (%2$d %1$s)
 *            for another word order: number all or none, and use every argument up to the highest number.
 * OWL_MENU   C++ only: wraps a text at the place where a plugin hands it to BMW's menu page (updateModel). Texts are made in one
 *            byte per letter (Windows-1254 / 1251, as the drawing program needs them); BMW wants UTF-8. English: the text itself. */
#include <stdarg.h>
#include <stddef.h>
#include <stdio.h>

#ifndef OWL_LANG
#define OWL_LANG 0
#endif
#define OWL_DOT "\267"
#define OWL_DEG "\260"

static inline int owl_class(int n) {                /* 0 one, 1 few, 2 many */
#if OWL_LANG == 1
    (void)n; return 2;
#elif OWL_LANG == 2
    const int a = n < 0 ? -n : n, d = a % 10, h = a % 100;
    if (h >= 11 && h <= 14) return 2;
    return d == 1 ? 0 : d >= 2 && d <= 4 ? 1 : 2;
#else
    return n == 1 ? 0 : 2;
#endif
}
#define OWL_N(n, one, few, many) (owl_class(n) == 0 ? (one) : owl_class(n) == 1 ? (few) : (many))

enum { OWL_FMT_ARGS = 16 };
typedef struct { int arg, width, prec, left, plus, zero, lng; char conv; } owl_spec;
/* reads one conversion; p = behind the %; returns what follows it. Without a number it takes argument *next. */
static inline const char *owl_spec_read(const char *p, owl_spec *s, int *next) {
    const char *q = p; int v = 0;
    s->arg = -1; s->width = 0; s->prec = -1; s->left = s->plus = s->zero = s->lng = 0;
    while (*q >= '0' && *q <= '9' && v < 100) v = v * 10 + (*q++ - '0');
    if (*q == '$' && v > 0) { s->arg = v - 1; p = q + 1; }
    for (;; ++p) { if (*p == '-') s->left = 1; else if (*p == '+') s->plus = 1; else if (*p == '0') s->zero = 1; else break; }
    while (*p >= '0' && *p <= '9' && s->width < 1000) s->width = s->width * 10 + (*p++ - '0');
    if (*p == '.') { s->prec = 0; ++p; while (*p >= '0' && *p <= '9' && s->prec < 1000) s->prec = s->prec * 10 + (*p++ - '0'); }
    while (*p == 'l') { s->lng = 1; ++p; }
    s->conv = *p;
    if (*p && *p != '%' && s->arg < 0) s->arg = (*next)++;
    return *p ? p + 1 : p;
}
static inline void owl_out(char *out, size_t cap, size_t *o, char c) { if (*o + 1 < cap) out[*o] = c; ++*o; }
static inline int owl_vfmt(char *out, size_t cap, const char *fmt, va_list ap) {
    struct { unsigned long u; long d; const char *s; int kind; } a[OWL_FMT_ARGS];      /* kind: 0 int, 1 long, 2 unsigned, 3 unsigned long, 4 string */
    owl_spec s; const char *p; size_t o = 0; int i, n = 0, next = 0;
    for (i = 0; i < OWL_FMT_ARGS; ++i) { a[i].u = 0; a[i].d = 0; a[i].s = 0; a[i].kind = 0; }
    for (p = fmt; *p;) {                             /* first the kinds, so that the arguments can be fetched in their own order */
        if (*p++ != '%') continue;
        p = owl_spec_read(p, &s, &next);
        if (s.arg < 0 || s.arg >= OWL_FMT_ARGS) continue;
        a[s.arg].kind = s.conv == 's' ? 4 : (s.conv == 'u' || s.conv == 'x' || s.conv == 'X' ? 2 : 0) + s.lng;
        if (s.arg >= n) n = s.arg + 1;
    }
    for (i = 0; i < n; ++i) switch (a[i].kind) {
        case 0:  a[i].d = va_arg(ap, int); break;
        case 1:  a[i].d = va_arg(ap, long); break;
        case 2:  a[i].u = va_arg(ap, unsigned); break;
        case 3:  a[i].u = va_arg(ap, unsigned long); break;
        default: a[i].s = va_arg(ap, const char *);
    }
    next = 0;
    for (p = fmt; *p;) {
        char d[24], sign = 0; const char *t; int len = 0, pad;
        if (*p != '%') { owl_out(out, cap, &o, *p++); continue; }
        p = owl_spec_read(p + 1, &s, &next);
        if (s.conv == '%') { owl_out(out, cap, &o, '%'); continue; }
        if (s.arg < 0 || s.arg >= OWL_FMT_ARGS) continue;
        if (s.conv == 's') {
            t = a[s.arg].s ? a[s.arg].s : "";
            while (t[len] && (s.prec < 0 || len < s.prec)) ++len;
        } else if (s.conv == 'c') { d[0] = (char)a[s.arg].d; t = d; len = 1; }
        else {
            unsigned long u = a[s.arg].u; int k = (int)sizeof d;
            if (s.conv == 'd' || s.conv == 'i') { const long v = a[s.arg].d; u = v < 0 ? 0ul - (unsigned long)v : (unsigned long)v; sign = v < 0 ? '-' : s.plus ? '+' : 0; }
            if (s.conv == 'x' || s.conv == 'X') do { d[--k] = (s.conv == 'x' ? "0123456789abcdef" : "0123456789ABCDEF")[u & 15u]; u >>= 4; } while (u);
            else do { d[--k] = (char)('0' + (int)(u % 10u)); u /= 10u; } while (u);
            t = d + k; len = (int)sizeof d - k;
        }
        pad = s.width - len - (sign ? 1 : 0);
        if (!s.left && !(s.zero && s.conv != 's' && s.conv != 'c')) for (; pad > 0; --pad) owl_out(out, cap, &o, ' ');
        if (sign) owl_out(out, cap, &o, sign);
        if (!s.left) for (; pad > 0; --pad) owl_out(out, cap, &o, '0');
        for (i = 0; i < len; ++i) owl_out(out, cap, &o, t[i]);
        for (; pad > 0; --pad) owl_out(out, cap, &o, ' ');
    }
    if (cap) out[o < cap ? o : cap - 1] = 0;
    return (int)o;
}
static inline int owl_fmt(char *out, size_t cap, const char *fmt, ...) __attribute__((format(printf, 3, 4)));
static inline int owl_fmt(char *out, size_t cap, const char *fmt, ...) {
    va_list ap; int k; va_start(ap, fmt); k = owl_vfmt(out, cap, fmt, ap); va_end(ap); return k;
}
static inline int owl_sfmt(char *out, const char *fmt, ...) __attribute__((format(printf, 2, 3)));
static inline int owl_sfmt(char *out, const char *fmt, ...) {
    va_list ap; int k; va_start(ap, fmt); k = owl_vfmt(out, 4096, fmt, ap); va_end(ap); return k;     /* as sprintf: the caller's buffer must be large enough */
}
#if OWL_LANG != 0
#undef snprintf
#undef vsnprintf
#undef sprintf
#define snprintf  owl_fmt
#define vsnprintf owl_vfmt
#define sprintf   owl_sfmt

/* one byte per letter -> UTF-8; returns the bytes written without the closing zero. cap must be > 0; a letter is never split. */
static inline size_t owl_utf8(char *out, size_t cap, const char *in) {
    size_t o = 0;
    for (; *in; ++in) {
        unsigned c = (unsigned char)*in, n;
#if OWL_LANG == 1                                                     /* Windows-1254 = Latin-1 except six letters */
        switch (c) { case 0xD0: c = 0x11E; break; case 0xDD: c = 0x130; break; case 0xDE: c = 0x15E; break;
                     case 0xF0: c = 0x11F; break; case 0xFD: c = 0x131; break; case 0xFE: c = 0x15F; break; default: break; }
#else                                                                 /* Windows-1251 */
        if (c >= 0xC0) c += 0x410 - 0xC0;
        else if (c == 0xA8) c = 0x401; else if (c == 0xB8) c = 0x451; else if (c == 0xB9) c = 0x2116;
#endif
        n = c < 0x80 ? 1 : c < 0x800 ? 2 : 3;
        if (o + n >= cap) break;
        if (n == 1) out[o++] = (char)c;
        else if (n == 2) { out[o++] = (char)(0xC0 | (c >> 6)); out[o++] = (char)(0x80 | (c & 63)); }
        else { out[o++] = (char)(0xE0 | (c >> 12)); out[o++] = (char)(0x80 | ((c >> 6) & 63)); out[o++] = (char)(0x80 | (c & 63)); }
    }
    out[o] = 0; return o;
}
#ifdef __cplusplus
#include <stdlib.h>
#include <string.h>
class owl_menu_text {                                                 /* lives until the end of the statement it is used in */
    char *p_; const char *in_;
    owl_menu_text(const owl_menu_text &); owl_menu_text &operator=(const owl_menu_text &);
public:
    explicit owl_menu_text(const char *in) : p_(0), in_(in) { const size_t n = 3 * strlen(in) + 1; p_ = (char *)malloc(n); if (p_) owl_utf8(p_, n, in); }
    ~owl_menu_text() { free(p_); }
    const char *s() const { return p_ ? p_ : in_; }
};
#endif
#define OWL_MENU(text) (owl_menu_text(text).s())
#else
#define OWL_MENU(text) (text)
#endif

#endif
