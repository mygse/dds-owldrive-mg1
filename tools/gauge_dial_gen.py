#!/usr/bin/env python3
"""Reusable graphical gauge-cluster generator (the project notes). Pure python (zlib PNG, no PIL).
Emits for a chosen app: build/<App>/<App>_ALL_Images.zip (tiled bg + themed bar frames) + <App>.xml (RHMI,
with a Gauge-color screen AND a Configure-gauges screen) + <App>.manifest (<ImageDBFile>) + gateway-ip.txt
+ build/src/<tbl>.{h,c} (generated step/format tables with LITERAL divisors — no runtime __aeabi_idiv).
Per app: a full sensor CATALOG (gauges) + a fixed TILES layout; the user picks which catalog sensor each
tile shows on the car (saved to a prefs file by the plugin). Hand files = <app>_render.c (frame map over the
catalog) + lib<App>.cpp. Usage: python3 -I gauge_dial_gen.py [enginedial|trackdial]."""
import zlib, struct, os, sys, zipfile

# gauge = (NAME, UNIT, min_raw, max_raw, disp_div, dec) in the frame field's own fixed-point units.
# tiles = how many tiles the layout shows; defaults = which catalog sensor each tile shows initially.
APPS = {
    'enginedial': dict(name='EngineOwl', eid=110, prefix='ED', tbl='engine_dial_tables', weight=205,
        tiles=8, defaults=[0, 1, 2, 3, 4, 5, 6, 7], gauges=[
        ('RPM', '', 0, 7000, 1, 0), ('BOOST', 'kPa', 0, 250, 1, 0), ('OIL TEMP', 'C', 0, 160, 1, 0),
        ('OIL PRESS', 'bar', 0, 7000, 1000, 1), ('COOLANT', 'C', 0, 1300, 10, 0), ('INTAKE', 'C', -200, 800, 10, 0),
        ('TIMING', 'deg', -100, 400, 10, 1), ('LAMBDA', '', 700, 1300, 1000, 2), ('THROTTLE', '%', 0, 1000, 10, 0),
        ('MAF', 'kg/h', 0, 10000, 10, 0), ('TORQUE', 'Nm', 0, 600, 1, 0), ('BATTERY', 'V', 1000, 1500, 100, 2)]),
    'trackdial': dict(name='TrackOwl', eid=128,   # was 113 until 2026-11-30; 113 is used by another app
         prefix='TD', tbl='trackdial_tables', weight=204,
        tiles=8, defaults=[0, 1, 2, 3, 4, 5, 6, 7], gauges=[
        ('BOOST', 'psi', -1500, 3000, 100, 1), ('RPM', '', 0, 7000, 1, 0), ('SPEED', 'km/h', 0, 300, 1, 0),
        ('OIL PRESS', 'bar', 0, 700, 100, 1), ('COOLANT', 'C', 0, 1300, 10, 0), ('TRANS', 'C', 0, 1500, 10, 0),
        ('INTAKE', 'C', -200, 800, 10, 0), ('AFR', '', 1000, 2000, 100, 1), ('RAIL', 'bar', 0, 35000, 100, 0),
        ('LOAD', '%', 0, 1000, 10, 0), ('THROTTLE', '%', 0, 1000, 10, 0), ('TIMING', 'deg', -100, 400, 10, 1),
        # 2026-11-30 (the project notes 13): TrackDeck's extra values, selectable like the rest. Signed ones are centred.
        ('G FORCE', 'g', -1000, 1000, 1000, 2), ('FUEL ST', '%', -250, 250, 10, 1), ('FUEL LT', '%', -250, 250, 10, 1),
        ('PEAK BOOST', 'psi', -1500, 3000, 100, 1)]),
}
# --- resolution + app selection (the project notes: 1280x480 RHMI logical canvas vs 1440x540 NBT-Evo native; uniform x1.125) ---
BASE_W, BASE_H = 1280, 480                  # original RHMI logical canvas (K17052I / FA option 609)
def _parse_res():
    # precedence: --res WxH / --res=WxH  >  --native (1440x540)  >  env NBT_RES  >  default 1280x480
    argv = sys.argv[1:]
    for i, a in enumerate(argv):
        if a == '--res' and i + 1 < len(argv):
            return argv[i + 1]
        if a.startswith('--res='):
            return a.split('=', 1)[1]
        if a == '--native':
            return '1440x540'
    return os.environ.get('NBT_RES', '%dx%d' % (BASE_W, BASE_H))
def _res_wh(s):
    w, h = (int(x) for x in s.lower().split('x'))
    return w, h
def _parse_app():                           # app = first positional arg that is not a flag / not a --res value
    argv, skip = sys.argv[1:], False
    for a in argv:
        if skip:
            skip = False; continue
        if a == '--res':
            skip = True; continue
        if a.startswith('--'):
            continue
        return a
    return 'enginedial'

APP = _parse_app()
C = APPS[APP]
NAME, EID, PFX, TBL, WEIGHT, GAUGES = C['name'], C['eid'], C['prefix'], C['tbl'], C['weight'], C['gauges']
CAT = len(GAUGES)
TILES = C.get('tiles', CAT)
DEFAULTS = C.get('defaults', list(range(TILES)))

W, H = _res_wh(_parse_res())               # 1280x480 (default) or 1440x540 native (--native / --res WxH / NBT_RES)
SCALE = W / float(BASE_W)                   # uniform x1.125 for native; 8:3 preserved (H/BASE_H == W/BASE_W)
def S(v):                                   # scale an internal pixel constant to the chosen resolution
    return int(round(v * SCALE))
STEPS, BAR_FIRST, BG_ID = 32, 55000, 56300
THEMES = [('Orange', (0xFF, 0x4F, 0x1A, 0xFF)), ('Blue', (0x58, 0xCE, 0xFF, 0xFF)), ('Green', (0x6C, 0xDB, 0x93, 0xFF)),
          ('Red', (0xFF, 0x45, 0x45, 0xFF)), ('Cyan', (0x20, 0xF1, 0xE6, 0xFF)), ('Amber', (0xFF, 0xB3, 0x47, 0xFF))]
NTHEMES = len(THEMES)
SCREEN_BG, BAR_BG, TILE, TILE_BORDER, TILE_HDR = (8, 12, 18, 255), (42, 51, 64, 255), (22, 30, 42, 255), (46, 60, 78, 255), (30, 40, 54, 255)
BARW, BARH, BAR_RAD, TILE_RAD = S(240), S(22), S(9), S(12)
# project root: derive from this file's location so it runs on Windows AND under WSL (equals /path/to/the/project there);
# override with NBT_AGENT_ROOT if needed. OUTDIR is per-app (build/<App>) so enginedial/trackdial never clobber each other.
A = os.environ.get('NBT_AGENT_ROOT') or os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUTDIR = A + '/build/' + NAME
os.makedirs(OUTDIR, exist_ok=True)

M, G = S(16), S(14)
FOOT = S(36)                                # free strip under the tiles for the DDS wordmark (2026-12-04, brand_pilot.py)
COLW = (W - 2 * M - 3 * G) // 4
ROWH = (H - 2 * M - G - FOOT) // 2
def tile_xy(i):
    c, r = i % 4, i // 4
    return M + c * (COLW + G), M + r * (ROWH + G)


def png(w, h, rows):
    def ch(t, d): return struct.pack('>I', len(d)) + t + d + struct.pack('>I', zlib.crc32(t + d) & 0xFFFFFFFF)
    raw = b''.join(b'\x00' + bytes(r) for r in rows)
    return b'\x89PNG\r\n\x1a\n' + ch(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 6, 0, 0, 0)) + ch(b'IDAT', zlib.compress(raw, 9)) + ch(b'IEND', b'')


def _in_rrect(x, y, w, h, rad):
    cx = rad if x < rad else (w - 1 - rad if x > w - 1 - rad else x)
    cy = rad if y < rad else (h - 1 - rad if y > h - 1 - rad else y)
    dx, dy = x - cx, y - cy
    return dx * dx + dy * dy <= rad * rad


def bar_frame(step, fill):
    fillw = 0 if step == 0 else max(2 * BAR_RAD, round(BARW * step / STEPS))
    rows = []
    for y in range(BARH):
        row = bytearray()
        for x in range(BARW):
            if not _in_rrect(x, y, BARW, BARH, BAR_RAD):
                row += bytes((0, 0, 0, 0))
            elif step and x < fillw:
                row += bytes(fill)
            else:
                row += bytes(BAR_BG)
        rows.append(row)
    return png(BARW, BARH, rows)


def background():
    canvas = [bytearray(SCREEN_BG * W) for _ in range(H)]
    for i in range(TILES):
        ox, oy = tile_xy(i)
        for yy in range(ROWH):
            for xx in range(COLW):
                if not _in_rrect(xx, yy, COLW, ROWH, TILE_RAD):
                    continue
                inner = (S(2) <= xx < COLW - S(2) and S(2) <= yy < ROWH - S(2) and _in_rrect(xx - S(2), yy - S(2), COLW - S(4), ROWH - S(4), TILE_RAD - S(2)))
                hdr = inner and yy < S(46)
                px, py = ox + xx, oy + yy
                if 0 <= px < W and 0 <= py < H:
                    canvas[py][px * 4:px * 4 + 4] = bytes(TILE_HDR if hdr else (TILE if inner else TILE_BORDER))
    return png(W, H, canvas)


def build_imagedb():
    zp = OUTDIR + '/%s_ALL_Images.zip' % NAME
    with zipfile.ZipFile(zp, 'w', zipfile.ZIP_DEFLATED) as z:
        z.writestr('%d.png' % BG_ID, background())
        for color, (_n, fill) in enumerate(THEMES):
            for step in range(STEPS + 1):
                if color and not step:
                    continue
                z.writestr('%d.png' % (BAR_FIRST + color * STEPS + step), bar_frame(step, fill))
    return zp


def _p(pid, val): return '          <property id="%d" value="%s" />\n' % (pid, val)
def _img(cid, model, x, y, w, h):
    return '        <image id="%d" model="%d">\n          <properties>\n%s%s%s%s%s          </properties>\n        </image>\n' % (
        cid, model, _p(20, x), _p(21, y), _p(9, w), _p(10, h), _p(3, 'true'))
def _lbl(cid, model, x, y, w, h):
    return '        <label id="%d" model="%d">\n          <properties>\n%s%s%s%s          </properties>\n        </label>\n' % (
        cid, model, _p(20, x), _p(21, y), _p(9, w), _p(10, h))


def build_xml():
    # models: background 69, color label 110, per-tile (image 60+i, value 50+i, name 70+i), per-config-row label 120+i
    models = '      <imageIdModel id="69" imageId="%d" />\n      <raDataModel id="110" modelType="Richtext" />\n' % BG_ID
    comps = _img(209, 69, 0, 0, W, H)
    for i in range(TILES):
        x, y = tile_xy(i); ix, iw = x + S(14), COLW - S(28)
        models += ('      <imageIdModel id="%d" imageId="%d" />\n      <raDataModel id="%d" modelType="Richtext" />\n'
                   '      <raDataModel id="%d" modelType="Richtext" />\n      <raDataModel id="%d" modelType="Richtext" />\n'
                   % (60 + i, BAR_FIRST, 50 + i, 70 + i, 120 + i))
        comps += _lbl(170 + i, 70 + i, ix, y + S(10), iw, S(34)) + _lbl(150 + i, 50 + i, ix, y + S(52), iw, S(90)) + _img(200 + i, 60 + i, ix, y + ROWH - S(40), iw, S(22))
    # actions: colors 40.., reset 48, configure open 32, color open 31, slot-cycle 50..
    actions = ('      <hmiAction id="10" target="100" />\n      <hmiAction id="31" target="104" />\n'
               '      <hmiAction id="32" target="105" />\n      <raAction id="48" />\n')
    cbuttons = '          <label id="389" model="110" />\n'
    for c, (name, _rgba) in enumerate(THEMES):
        actions += '      <raAction id="%d" />\n' % (40 + c)
        cbuttons += '          <button id="%d" action="%d" text="%s" />\n' % (390 + c, 40 + c, name)
    # configure screen: per tile a label (what it shows) + a "Change" button that cycles; + Reset
    cfg = ''
    for k in range(TILES):
        actions += '      <raAction id="%d" />\n' % (90 + k)   # not 50+k: those are the value models
        cfg += ('          <label id="%d" model="%d" />\n'
                '          <button id="%d" action="%d" text="Change" />\n' % (520 + k, 120 + k, 500 + k, 90 + k))
    cfg += '          <button id="599" action="48" text="Reset to defaults" />\n'
    xml = ("<?xml version='1.0' encoding='utf-8'?>\n<pluginApps>\n"
           '  <pluginApp applicationType="VehicleInformation" applicationWeight="%d" text="%s">\n'
           '    <entryButton id="1" action="10"><properties><property id="23" value="2" /></properties></entryButton>\n'
           '    <actions>\n%s    </actions>\n    <models>\n%s    </models>\n'
           '    <hmiStates>\n      <hmiState id="100" text="%s">\n'
           '        <optionComponents>\n          <button id="33" action="31" text="Gauge color" />\n'
           '          <button id="34" action="32" text="Configure gauges" />\n        </optionComponents>\n'
           '        <components>\n%s        </components>\n      </hmiState>\n'
           '      <hmiState id="104" parentId="100" text="Gauge color">\n        <components>\n%s        </components>\n      </hmiState>\n'
           '      <hmiState id="105" parentId="100" text="Configure gauges">\n        <components>\n%s        </components>\n      </hmiState>\n'
           '    </hmiStates>\n  </pluginApp>\n</pluginApps>\n' % (WEIGHT, NAME, actions, models, NAME, comps, cbuttons, cfg))
    open(OUTDIR + '/%s.xml' % NAME, 'w', encoding='utf-8').write(xml)


def build_manifest():
    open(OUTDIR + '/%s.manifest' % NAME, 'w', encoding='utf-8').write(
        '<?xml version="1.0" encoding="UTF-8"?>\n<plugin>\n  <name>%s</name>\n  <type>App</type>\n'
        '  <file>{pluginDir}/%s</file>\n  <config>\n    <autoStart>yes</autoStart>\n'
        '    <dependencies><pluginAppConnector>\n      <type>Etch</type><id>%d</id><asyncCallbacks>yes</asyncCallbacks>\n'
        '    </pluginAppConnector></dependencies>\n'
        '    <parameters><DescFile>{pluginDir}/%s.xml</DescFile><ImageDBFile>{pluginDir}/%s_ALL_Images.zip</ImageDBFile></parameters>\n'
        '  </config>\n</plugin>\n' % (NAME, NAME, EID, NAME, NAME))
    open(OUTDIR + '/gateway-ip.txt', 'w').write('auto\n')   # self-discover the diagnostic gateway (hsfz_core)


def build_tables():
    step_cases, fmt_cases = '', ''
    for i, (name, unit, mn, mx, div, dec) in enumerate(GAUGES):
        den = mx - mn
        step_cases += ('    case %d: { long n = raw - (%d); if (n < 0) n = 0; if (n > %d) n = %d; return (unsigned)((n * %d + %d) / %d); }\n'
                       % (i, mn, den, den, STEPS, den // 2, den))
        utail = (' ' + unit) if unit else ''
        utail = utail.replace('%', '%%')   # unit is baked INTO the snprintf format literal -> escape % (e.g. '%' -> "50 %")
        if dec == 0:
            fmt_cases += '    case %d: { long s = raw / %d; snprintf(b, cap, "%%ld%s", s); return; }\n' % (i, div, utail)
        else:
            p10 = 10 ** dec
            fmt_cases += ('    case %d: { long s = raw * %d / %d; long a = s < 0 ? -s : s; snprintf(b, cap, "%%s%%ld.%%0%dld%s", s < 0 ? "-" : "", a / %d, a %% %d); return; }\n'
                          % (i, p10, div, dec, utail, p10, p10))
    g = '#ifndef %s_TABLES_H\n#define %s_TABLES_H\n' % (PFX, PFX)
    g += '#define %s_CAT %d\n#define %s_TILES %d\n#define %s_BAR_FIRST %d\n#define %s_STEPS %d\n#define %s_BG_IMAGE %d\n#define %s_THEMES %d\n' % (
        PFX, CAT, PFX, TILES, PFX, BAR_FIRST, PFX, STEPS, PFX, BG_ID, PFX, NTHEMES)
    g += '/* %s_CAT sensors; layout = %s_TILES tiles. image(palette p, step s) = %s_BAR_FIRST + p*%s_STEPS + s (0=base). model ids: fill 60+i, value 50+i, name 70+i, bg 69, color-label 110, config-row 120+i. */\n' % (PFX, PFX, PFX, PFX)
    g += '#ifdef __cplusplus\nextern "C" {\n#endif\n'
    g += 'extern const char *const %s_NAMES[%s_CAT];\nextern const char *const %s_THEME_NAMES[%s_THEMES];\nextern const unsigned char %s_DEFAULTS[%s_TILES];\n' % (PFX, PFX, PFX, PFX, PFX, PFX)
    g += 'unsigned %s_step(long raw, unsigned i);\nvoid %s_fmt(char *b, unsigned cap, long raw, unsigned i);\n' % (PFX.lower(), PFX.lower())
    g += '#ifdef __cplusplus\n}\n#endif\n#endif\n'
    open(A + '/build/src/%s.h' % TBL, 'w').write('/* Generated by build/gauge_dial_gen.py (%s). */\n' % NAME + g)
    names = ', '.join('"%s"' % x[0] for x in GAUGES)
    thn = ', '.join('"%s"' % t[0] for t in THEMES)
    dfl = ', '.join(str(d) for d in DEFAULTS)
    c = '/* Generated by build/gauge_dial_gen.py (%s) — literal-divisor gauge math (no runtime division). */\n' % NAME
    c += '#include "%s.h"\n#include <stdio.h>\n\n' % TBL
    c += 'const char *const %s_NAMES[%s_CAT] = {%s};\nconst char *const %s_THEME_NAMES[%s_THEMES] = {%s};\nconst unsigned char %s_DEFAULTS[%s_TILES] = {%s};\n\n' % (PFX, PFX, names, PFX, PFX, thn, PFX, PFX, dfl)
    c += 'unsigned %s_step(long raw, unsigned i) {\n    switch (i) {\n%s    default: return 0;\n    }\n}\n\n' % (PFX.lower(), step_cases)
    c += 'void %s_fmt(char *b, unsigned cap, long raw, unsigned i) {\n    switch (i) {\n%s    default: if (cap) b[0] = 0; return;\n    }\n}\n' % (PFX.lower(), fmt_cases)
    open(A + '/build/src/%s.c' % TBL, 'w').write(c)


if __name__ == '__main__':
    zp = build_imagedb(); build_xml(); build_manifest(); build_tables()
    print('%s (id %d, prefix %s): %dx%d (x%.3f); %d tiles / %d-sensor catalog; imagedb %d B; out %s; tables build/src/%s.{h,c}'
          % (NAME, EID, PFX, W, H, SCALE, TILES, CAT, os.path.getsize(zp), OUTDIR, TBL))
