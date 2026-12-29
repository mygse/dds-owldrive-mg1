/* owl_menu.h - hands a text to BMW's menu page in the Turkish and Russian builds (2026-12-28, stage 2b). C++ only.
 * Why: updateModel(unsigned, BasicString<char>) shows every BYTE as one Latin-1 letter (seen in BMW's HMI in the emulator: UTF-8 Cyrillic came
 * out as two wrong letters each), so only English and West European letters are possible that way. The framework also has
 * updateModel(unsigned, BasicString<unsigned short>) with 16 bits per letter (libAppFramework 0x5300, libCoreFramework 0xe544 in the user's own
 * libraries). lang_build.py writes owl_update(app, model, text) in the localised copy in the place of
 *     app->updateModel(model, bmw::BasicString<char>(text));
 * The English sources and the English build do not use this file. text = UTF-8; a byte that is not UTF-8 is taken as Latin-1. */
#ifndef OWL_MENU_H
#define OWL_MENU_H
#include <stdlib.h>
#include <string.h>
extern "C" void _ZN3bmw9PluginApp11updateModelEjRKNS_11BasicStringItEE(void *self, unsigned model, const void *text);

static inline void owl_utf16(unsigned short *o, const char *in) {      /* o holds strlen(in) + 1 letters */
    const unsigned char *p = (const unsigned char *)in;
    while (*p) {
        unsigned c = *p++;
        if (c >= 0xC2 && c < 0xE0 && (p[0] & 0xC0) == 0x80) { c = (c & 31) << 6 | (p[0] & 63); p += 1; }
        else if (c >= 0xE0 && c < 0xF0 && (p[0] & 0xC0) == 0x80 && (p[1] & 0xC0) == 0x80) { c = (c & 15) << 12 | (unsigned)(p[0] & 63) << 6 | (p[1] & 63); p += 2; }
        else if (c >= 0xC2 && c < 0xF0 && !*p) break;                      /* a letter cut in two by a full buffer: leave it out */
        *o++ = (unsigned short)c;
    }
    *o = 0;
}
static void owl_update(bmw::PluginApp *app, unsigned model, const char *text) {
    unsigned short *w = (unsigned short *)malloc((strlen(text) + 1) * sizeof(unsigned short));
    if (!w) return;
    owl_utf16(w, text);
    { bmw::BasicString<unsigned short> s(w); _ZN3bmw9PluginApp11updateModelEjRKNS_11BasicStringItEE(static_cast<void *>(app), model, &s); }
    free(w);
}
#endif
