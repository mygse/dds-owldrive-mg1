#ifndef HEADUNIT_PRINTF_H
#define HEADUNIT_PRINTF_H
/* headunit_printf.h - for host tests only (gcc -include): snprintf / sprintf / vsnprintf that stop behind the first byte above 127 of
 * the FORMAT, which is what the user's photo of 2026-12-28 suggests the head unit's library does (inferred, not proven). */
#include <stdarg.h>
#include <stdio.h>
static inline int hu_vsnprintf(char *out, size_t cap, const char *fmt, va_list ap) {
    char f[512]; size_t i = 0;
    while (fmt[i] && i + 1 < sizeof f) { f[i] = fmt[i]; ++i; if ((unsigned char)f[i - 1] > 127) break; }
    f[i] = 0; return vsnprintf(out, cap, f, ap);
}
static inline int hu_snprintf(char *out, size_t cap, const char *fmt, ...) { va_list ap; int k; va_start(ap, fmt); k = hu_vsnprintf(out, cap, fmt, ap); va_end(ap); return k; }
static inline int hu_sprintf(char *out, const char *fmt, ...) { va_list ap; int k; va_start(ap, fmt); k = hu_vsnprintf(out, 4096, fmt, ap); va_end(ap); return k; }
#define snprintf  hu_snprintf
#define vsnprintf hu_vsnprintf
#define sprintf   hu_sprintf
#endif
