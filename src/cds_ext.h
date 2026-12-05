/* cds_ext.h — Car Data Service (CDS) bindings for our NBT-Evo plugins.
 *
 * CDS pushes selected vehicle signals to a plugin IN-PROCESS, with NO diagnostic gateway / ENET cable
 * (the user does not plug ENET while driving) and surviving a plugged OBD dongle. We use it as a
 * CABLE-FREE FALLBACK for coolant/oil temperature on EngineDeck/TuningOwl when the HSFZ gateway is down.
 *
 * Mechanism (proven by the reference apps in refs/nbt-evo-apps = LetturaDati / MiniSport, which ship this on
 * real cars, and by nm of the user's own work/hu_libs/libAppFramework.A.so):
 *   - Subscribe ONCE per property with cdsAddPropertyChangedEventHandler(name, 0, delegate). This is the
 *     WATCHDOG-SAFE path. The dangerous pattern (issue #130) is a *synchronous* 266-call cdsIsPropertyAvailable
 *     walk on the HMI thread, which trips WatchdogHandler_omap and WIPES the plugin folders — we NEVER do that.
 *   - The value arrives asynchronously in the delegate as bmw::BasicString<unsigned short> (UTF-16 JSON text),
 *     e.g. "engine.temperature" -> {"temperature":{"engine":105,"oil":111}} (degC; may carry up to 3 decimals).
 *   - Parse integer-only (no soft-FP, literal divisors), filter the -48 invalid-signal sentinel.
 *
 * ABI: the two cds* calls are bmw::PluginApp members; we bind them as free functions with an __asm__ symbol
 * label (the technique refs/nbt-evo-apps/framework/bmw_plugin.h uses) so no shadow of the whole SDK is needed.
 * `this` is passed as the first argument (ARM EABI thiscall = first-arg-is-this), ABI-identical to the member.
 * Both symbols are confirmed exported (T) in work/hu_libs/libAppFramework.A.so. Overriding a virtual or calling
 * these adds NO soft-FP. CDS cannot be enumerated offline -> whether "engine.temperature" is served on the
 * development car 540i, and its exact units/cadence, is CAR-VERIFY (per feedback-define-done-by-goal).
 */
#ifndef CDS_EXT_H
#define CDS_EXT_H
#include "bmw_list.h"   /* bmw::PluginApp, bmw::BasicString, bmw::Delegate */

namespace cdsext {

typedef bmw::Delegate<bool, const bmw::BasicString<unsigned short> &> CdsDelegate;

/* bmw::BasicString<T> layout = { T* m_data; } at offset 0 (bmw_list.h). The ID6 SDK keeps m_data private with
 * no accessor, so read the UTF-16 buffer pointer by reinterpreting the 4-byte COW handle. ABI-correct, no import. */
inline const unsigned short *u16data(const bmw::BasicString<unsigned short> &s) {
    return *reinterpret_cast<const unsigned short *const *>(&s);
}

/* Copy a NUL-terminated UTF-16 string down to an ASCII buffer (JSON code units are all < 0x80), bounded. */
inline void u16_to_ascii(const unsigned short *p, char *out, unsigned cap) {
    unsigned n = 0;
    while (p && p[n] && n + 1u < cap) {
        unsigned short c = p[n];
        out[n] = (c >= 0x20 && c < 0x7f) ? (char)c : '?';
        ++n;
    }
    out[n] = 0;
}

/* Integer value after "<key>" in a JSON text, returned in THOUSANDTHS (12.345 -> 12345); false if absent.
 * Self-contained (no strlen/strncmp -> no new libc imports); 32-bit, literal divisors only (no soft-FP). */
inline bool numeroDa(const char *s, const char *key, int *out) {
    const char *p = 0;
    for (const char *q = s; *q; ++q) {
        if (*q != '"') continue;
        const char *a = q + 1; const char *k = key;
        while (*k && *a == *k) { ++a; ++k; }
        if (*k == 0 && *a == '"') { p = a + 1; break; }     /* matched "key" */
    }
    if (!p) return false;
    while (*p && *p != '-' && (*p < '0' || *p > '9')) { if (*p == ',' || *p == '}' || *p == '{') return false; ++p; }
    bool neg = false;
    if (*p == '-') { neg = true; ++p; }
    if (*p < '0' || *p > '9') return false;
    int v = 0;
    while (*p >= '0' && *p <= '9') { if (v < 2000000) v = v * 10 + (*p - '0'); ++p; }
    v *= 1000;
    if (*p == '.') {
        ++p;
        static const int w[3] = {100, 10, 1};
        for (int k = 0; *p >= '0' && *p <= '9'; ++k, ++p) if (k < 3) v += (*p - '0') * w[k];
    }
    *out = neg ? -v : v;
    return true;
}

/* Parse the engine.temperature JSON (ASCII) into whole-degC coolant/oil; returns bits: 1=coolant 2=oil set.
 * Filters the -48 / sub-(-40) invalid-signal sentinel (issue #130). */
inline unsigned parse_engine_temperature(const char *json, int *coolC, int *oilC) {
    unsigned got = 0; int v;
    if (numeroDa(json, "engine", &v)) { int c = v / 1000; if (c > -40) { *coolC = c; got |= 1u; } }
    if (numeroDa(json, "oil",    &v)) { int c = v / 1000; if (c > -40) { *oilC  = c; got |= 2u; } }
    return got;
}

/* bmw::PluginApp CDS members, bound by exact mangled symbol (confirmed exported in work/hu_libs). */
void cdsAddPropertyChangedEventHandler(bmw::PluginApp *self, bmw::BasicString<char> &property,
                                       unsigned int id, const CdsDelegate &handler)
    __asm__("_ZN3bmw9PluginApp33cdsAddPropertyChangedEventHandlerERNS_11BasicStringIcEEjRKNS_8DelegateIbRKNS1_ItEEvvvEE");
void cdsRemovePropertyChangedEventHandler(bmw::PluginApp *self, bmw::BasicString<char> &property)
    __asm__("_ZN3bmw9PluginApp36cdsRemovePropertyChangedEventHandlerERNS_11BasicStringIcEE");

}  // namespace cdsext
#endif
