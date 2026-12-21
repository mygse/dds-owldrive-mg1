#!/usr/bin/env python3
"""TuningOwl art (redesign 2026-11-30, the project notes 13): the user wants coloured/bold headers, coloured
sensor names and column separators as IMAGES placed precisely (no text styling).

Writes build/TuningOwl/TuningOwl_ALL_Images.zip:
  58000 / 58001   group header (title + column captions + underline), left / right
  58010           thin vertical column separator (one group, 6 rows high)
  58011           group divider (between the two groups)
  58100 + idx     sensor-name image for catalogue value idx (tuning_rows.h TR_* order; TR_EMPTY = transparent)
Geometry constants are imported from tuning_layout_gen.py so art and XML cannot drift apart.
Usage:  python build/tuning_art_gen.py [name_dy]
"""
import io
import os
import sys
import zipfile
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

sys.path.insert(0, str(Path(__file__).resolve().parent))
import tuning_layout_gen as L  # noqa: E402

ROOT = Path(__file__).resolve().parent.parent
OUT = ROOT / "build" / "TuningOwl" / "TuningOwl_ALL_Images.zip"

HEAD_COL = (79, 195, 247, 255)     # light blue: group titles
CAP_COL = (150, 160, 172, 255)     # grey: column captions
NAME_COL = (255, 179, 0, 255)      # amber: sensor names
SEP_COL = (92, 102, 114, 255)
DIV_COL = (130, 142, 156, 255)

NAMES = ["Boost", "IAT C", "AFR", "Rail", "Timing", "Retard", "Torque", "RPM", "HP est", "Coolant",
         "Oil bar", "Oil C", "Batt V", "Knock", "", "Trans C",
         # package 29 (2026-12-20): the rest of the shared value list, TR_SPEED .. TR_PEAK_BOOST
         "Speed", "Gear", "Air kg/h", "Throttle", "Load %", "Baro hPa", "Lambda", "Trim ST", "Trim LT",
         "G fwd", "G side", "Cam in", "Cam ex", "Peak bst",
         "Pedal %"]                                                   # 30 = TR_PEDAL (2026-12-21); index = TR_* in tuning_rows.h


def font(size, bold=True):
    for p in (r"C:\Windows\Fonts\arialbd.ttf" if bold else r"C:\Windows\Fonts\arial.ttf",
              "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf" if bold
              else "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf"):
        if os.path.exists(p):
            return ImageFont.truetype(p, size)
    raise SystemExit("no font found")


def png(im):
    b = io.BytesIO()
    im.save(b, "PNG", optimize=True)
    return b.getvalue()


def header(title):
    im = Image.new("RGBA", (L.GROUP_W, L.FRAME_H), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    top = L.ROW0_Y - L.HEADER_Y
    for col in L.COLS:                                      # column separators (part of this image: 60-component limit)
        d.rectangle([col[0] - 6, top, col[0] - 5, L.FRAME_H - 1], fill=SEP_COL)
    d.text((0, 0), title.upper(), font=font(26), fill=HEAD_COL)
    f = font(20, bold=False)
    for (x, w), cap in zip(L.COLS, L.CAPTIONS):
        d.text((x, 38), cap, font=f, fill=CAP_COL)
    d.rectangle([0, L.HEADER_H - 3, L.GROUP_W - 1, L.HEADER_H - 2], fill=SEP_COL)
    return im


def name(text, dy):
    im = Image.new("RGBA", (L.C_NAME[1], L.NAME_H), (0, 0, 0, 0))
    if text:
        d = ImageDraw.Draw(im)
        f = font(27)
        while d.textlength(text, font=f) > L.C_NAME[1] - 2:
            f = font(f.size - 1)
        d.text((0, dy), text, font=f, fill=NAME_COL)
    return im


def bar(w, h, col):
    return Image.new("RGBA", (w, h), col)


def main():
    dy = int(sys.argv[1]) if len(sys.argv) > 1 else 6
    items = {
        58000: header("Air / fuel / spark"),
        58001: header("Power / vitals"),
        58011: bar(2, L.FRAME_H, DIV_COL),
    }
    for i, t in enumerate(NAMES):
        items[58100 + i] = name(t, dy)
    total = 0
    # pictures this script does not make (e.g. 59991, the owl of build/brand_pilot.py) are kept as they are
    keep = {}
    if OUT.exists():
        with zipfile.ZipFile(OUT) as z:
            keep = {i.filename: z.read(i.filename) for i in z.infolist()
                    if not (i.filename.endswith(".png") and i.filename[:-4].isdigit() and int(i.filename[:-4]) in items)}
    with zipfile.ZipFile(OUT, "w", zipfile.ZIP_DEFLATED) as z:
        for iid, im in sorted(items.items()):
            z.writestr("%d.png" % iid, png(im))
            total += im.size[0] * im.size[1] * 4
        for fn, data in sorted(keep.items()):
            z.writestr(fn, data)
    prev = ROOT / "work" / "emu" / "_tuning_art_preview.png"
    sheet = Image.new("RGBA", (L.GROUP_W, max(L.FRAME_H, L.HEADER_H + len(NAMES) * (L.NAME_H + 2))), (20, 22, 26, 255))
    sheet.alpha_composite(items[58000], (0, 0))
    for i in range(len(NAMES)):
        sheet.alpha_composite(items[58100 + i], (0, L.HEADER_H + i * (L.NAME_H + 2)))
    sheet.save(prev)
    print("wrote %s: %d images, %.2f MB decoded; preview %s" % (OUT, len(items), total / 1e6, prev))


if __name__ == "__main__":
    main()
