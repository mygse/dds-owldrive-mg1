#!/usr/bin/env python3
"""Put the DDS Performance wordmark on the pilot apps' BMW menu pages (user 2026-12-04: "logo on the pilot apps as
well"). Run AFTER the layout generators (they rewrite the XML and would drop it):
    python build/fs/gen_logo.py && python build/brand_pilot.py
The place on each page was chosen by hand from the page layout and the emulator screenshots, so nothing that is on
the page is covered (table PLACE below). Two sizes exist: 133x36 and, for tight pages, 104x28. Where a page had no
room, one label is made narrower (noted in PLACE). Sub-pages (confirm, configure, knock ...) are not branded.
Adds per app: the two pictures in the app's picture file (created with its manifest entry if the app had none),
one imageIdModel and one <image>. The plugin binaries do not change. Idempotent (removes its earlier additions and
always starts from the page geometry it finds, so "move" entries are absolute).
"""
import io
import re
import zipfile
from pathlib import Path

from PIL import Image

ROOT = Path(__file__).resolve().parent.parent
REN = ROOT / "branding" / "render"
# User rule 2026-12-04: the full logo (owl + writing) where it can be read; where space is tight, the OWL ALONE,
# never a shrunken wordmark.
BIG, SMALL = (59990, 995, "wordmark_36.png"), (59991, 996, "owl_32.png")      # (picture id, model id, file)
# app -> page -> (size, x, y, {component id: (x, y, w, h)} to make room)
PLACE = {
    "HealthOwl":    {"100": (BIG, 40, 22, {200: (185, 8, 335, 50)})},        # intro label starts after the logo (its text is shortened, see TEXT)
    "TuningOwl":    {"100": (SMALL, 1200, 397, {})},                         # end of the button row (was squeezed under the group title; car 2026-12-04)
    "XDriveOwl": {"100": (BIG, 1101, 408, {}), "103": (BIG, 1101, 408, {})},
    "SportOwl":     {"100": (BIG, 30, 409, {355: (180, 402, 290, 50), 354: (485, 402, 400, 50)})},     # status label starts after the logo; g line widened (was cut off on the car)
    # dials: gauge_dial_gen.py leaves a strip (FOOT) under the tiles for it since 2026-12-04
    "TrackOwl":     {"100": (SMALL, 1182, 409, {})},
    "EngineOwl":    {"100": (SMALL, 1182, 409, {})},
    "ExhaustOwl":   {"100": (BIG, 1101, 10, {})},
    "LaunchOwl":    {"100": (SMALL, 1204, 8, {})},
    "HeadlightAim":  {"100": (BIG, 1101, 408, {})},
}
# Measured in the emulated HMI 2026-12-04: a picture at canvas y appears about 65 px lower on the 540 px screen.
TEXT = {"HealthOwl": [('text="Fault scan (read-only)"', 'text="Fault scan"')]}   # shorter so it fits beside the logo
# Page titles as people read them. The layout generators write the app id as the title, so it is put right here.
TITLES = {"HealthOwl": "Health Owl", "TuningOwl": "Tuning Owl", "SportOwl": "Sport Owl", "TrackOwl": "Track Owl",
          "EngineOwl": "Engine Owl", "LaunchOwl": "Launch Owl", "XDriveOwl": "xDrive Owl", "ExhaustOwl": "Exhaust Owl"}
# Calibration is left out on purpose: it is a screen ruler and must show nothing but its marks.


def set_geometry(block, cid, geo):
    m = re.search(r'(<(?:label|button|image) id="%d"[^>]*>\s*<properties>)(.*?)(</properties>)' % cid, block, flags=re.S)
    assert m, cid
    p = m.group(2)
    for pid, v in zip((20, 21, 9, 10), geo):
        p, n = re.subn(r'(<property id="%d" value=")-?\d+(")' % pid, r'\g<1>%d\g<2>' % v, p)
        assert n == 1, (cid, pid)
    return block[:m.start(2)] + p + block[m.end(2):]


def brand_app(app):
    d = ROOT / "build" / app
    xml_path = d / (app + ".xml")
    s = io.open(xml_path, encoding="utf-8").read()
    s = re.sub(r'\n[ \t]*<imageIdModel id="99[56]"[^>]*/>[^\n]*', "", s)                    # undo an earlier run
    s = re.sub(r'\n[ \t]*<image id="99[56]\d?" model="99[56]">.*?</image>', "", s, flags=re.S)
    if app in TITLES:
        s = s.replace('text="%s"' % app, 'text="%s"' % TITLES[app])
    for a, b in TEXT.get(app, []):
        if b not in s:
            assert s.count(a) == 1, (app, a)
            s = s.replace(a, b)
    used, report = set(), []
    for sid, (size, x, y, moves) in sorted(PLACE[app].items()):
        m = re.search(r'<hmiState id="%s"[^>]*>.*?</hmiState>' % sid, s, flags=re.S)
        assert m, (app, sid)
        block = m.group(0)
        n = len(re.findall(r'<(?:label|button|image|gauge|list|checkbox|separator)\b', block))
        assert n < 60, "%s page %s already has %d components" % (app, sid, n)
        for cid, geo in moves.items():
            block = set_geometry(block, cid, geo)
        w, h = Image.open(REN / size[2]).size
        comp = ('          <image id="%d%s" model="%d">\n            <properties><property id="20" value="%d" /><property id="21" value="%d" />'
                '<property id="9" value="%d" /><property id="10" value="%d" /><property id="3" value="true" /></properties>\n          </image>\n'
                % (size[1], sid[-1], size[1], x, y, w, h))
        i = block.rindex("        </components>")
        block = block[:i] + comp + block[i:]
        s = s[:m.start()] + block + s[m.end():]
        used.add(size)
        report.append("page %s: %dx%d at (%d,%d)%s" % (sid, w, h, x, y, ", moved %s" % sorted(moves) if moves else ""))
    assert "<models>" in s, app
    for size in sorted(used, reverse=True):
        s = s.replace("<models>", '<models>\n      <imageIdModel id="%d" imageId="%d" />     <!-- DDS Performance wordmark (build/brand_pilot.py) -->' % (size[1], size[0]), 1)
    io.open(xml_path, "w", encoding="utf-8", newline="\n").write(s)

    zpath = d / (app + "_ALL_Images.zip")
    old = {}
    if zpath.exists():
        with zipfile.ZipFile(zpath) as z:
            old = {i.filename: z.read(i.filename) for i in z.infolist() if i.filename not in ("59990.png", "59991.png")}
    with zipfile.ZipFile(zpath, "w", zipfile.ZIP_DEFLATED) as z:
        for name, data in old.items():
            z.writestr(name, data)
        for size in sorted(used):
            b = io.BytesIO()
            Image.open(REN / size[2]).convert("RGBA").save(b, "PNG", optimize=True)
            z.writestr("%d.png" % size[0], b.getvalue())
    mpath = d / (app + ".manifest")
    mt = io.open(mpath, encoding="utf-8").read()
    if "<ImageDBFile>" not in mt:
        assert mt.count("</DescFile>") == 1, app
        io.open(mpath, "w", encoding="utf-8", newline="\n").write(
            mt.replace("</DescFile>", "</DescFile><ImageDBFile>{pluginDir}/%s_ALL_Images.zip</ImageDBFile>" % app))
        report.append("picture file + manifest entry created")
    print("%-14s %s" % (app, "; ".join(report)))


if __name__ == "__main__":
    for a in sorted(PLACE):
        brand_app(a)
