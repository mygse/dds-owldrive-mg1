#ifndef REPORT_PAGER_H
#define REPORT_PAGER_H
/* Paging for multi-line text reports shown in ONE Richtext label.
 *
 * Measured in BMW's real HMI (IDEmu render of HmiMain3D, 2026-11-30, the project notes 9d-9f): a Richtext label
 * draws ~49 px per line, WRAPS at its width (~21 px per character -> ~56 characters in a 1200 px label) and
 * clips at its height; it does not scroll. A 386 px label therefore shows 7 lines: one page header + 6 lines.
 * So: hard-wrap the finished report to RP_COLS (every stored line = one screen line), then show RP_LINES
 * lines per page with Prev/Next. Literal divisors only (no __aeabi_idiv). Header-only, no allocation. */
#include <stdio.h>
#include <string.h>
#include "owl_lang.h"   /* the page line goes through its formatter in the other languages; last */

enum { RP_LINES = 6, RP_COLS = 56 };

/* In-place hard wrap via the caller's scratch buffer (same capacity). Truncates if full. */
static inline void rp_wrap(char *buf, size_t *used, char *scratch, size_t cap) {
    size_t i, o = 0; int col = 0;
    for (i = 0; i < *used && o < cap - 2; ++i) {
        char ch = buf[i];
        if (ch == '\n') { scratch[o++] = ch; col = 0; continue; }
        if (col >= RP_COLS) { scratch[o++] = '\n'; col = 0; if (o >= cap - 2) break; }
        scratch[o++] = ch; ++col;
    }
    memcpy(buf, scratch, o); *used = o; buf[o] = 0;
}

/* Renders page *page (clamped to the valid range, written back) of buf into out. */
static inline void rp_page(const char *buf, size_t used, int *page, char *out, size_t cap) {
    int total = 1, pages, line = 0, shown = 0, pl; size_t i, p = 0;
    for (i = 0; i < used; ++i) if (buf[i] == '\n') ++total;
    pages = (total + (RP_LINES - 1)) / RP_LINES;
    if (pages < 1) pages = 1;
    if (*page >= pages) *page = pages - 1;
    if (*page < 0) *page = 0;
    while (p < used && line < *page * RP_LINES) { if (buf[p] == '\n') ++line; ++p; }
    pl = snprintf(out, cap, "-- page %d of %d --\n", *page + 1, pages);
    if (pl < 0) pl = 0;
    while (p < used && shown < RP_LINES && pl < (int)cap - 1) {
        char ch = buf[p++];
        out[pl++] = ch;
        if (ch == '\n') ++shown;
    }
    out[pl] = 0;
}

#endif
