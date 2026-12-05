#!/usr/bin/env python3
"""Generate TuningOwl.xml (1280x480 logical canvas, usable ~1260x456 - measured at the car and in the emulator).

Redesign 2026-11-30 (the project notes 13, user decisions):
  * headers, column captions, separators and sensor names are IMAGES (build/tuning_art_gen.py);
  * navigation buttons are ON THE PAGE (no option menu): Knock, Reset min/max, DID probe, Customise;
  * no logging;
  * every row is customisable: the name is an image model, and a Customise page (103) lets the user choose
    the value of each row and move rows up/down. The main page keeps its look.

Model ids MUST match libTuningOwl.cpp:
  value columns: model 100 + g*4 + c (g = 0 left / 1 right group; c = 0 target, 1 actual, 2 min, 3 max), each a
  6-line text; name image model = 140 + r (row r: 0..5 left, 6..11 right).   69 knock alert, 70..75 knock, 80..85 misfire, 95 probe report,
  159 customise status line, 160..171 customise list rows.
Actions: 22 (unused, kept free) 23 reset, 24 -> knock page, 26 probe, 27 -> probe page, 28/29 probe prev/next,
  30 -> customise page, 60 next row, 61 prev row, 62 change value, 63 move up, 64 move down, 65 defaults.
Usage: python tuning_layout_gen.py [out.xml]
"""
import sys

W, H = 1280, 480
GX = (30, 650)          # left / right group origin x (right group ends at 1250)
GROUP_W = 600
# Column geometry fitted to the real HMI font (IDEmu render of BMW's HmiMain3D): a label clips at its width,
# digits are ~21 px each, so "565.5" needs ~110 px and "252.0..651.3" ~225 px.
# 2026-11-30 (user): min and max in their OWN columns (the "lo..hi" form looked crowded), value columns close
# to the names. A value like "565.5" / "14.70" needs ~108 px.
# The plugin never sends more than 5 characters per cell (cellnum), 5 digits = ~105 px.
C_NAME = (0, 128)
C_TGT = (136, 114)
C_ACT = (252, 114)
C_MIN = (368, 114)
C_MAX = (484, 114)      # ends at 598 of 600
COLS = (C_TGT, C_ACT, C_MIN, C_MAX)
CAPTIONS = ("target", "actual", "min", "max")
HEADER_Y, HEADER_H = 2, 70
# Each value COLUMN is ONE multi-line text label (6 lines): BMW's text engine uses a fixed 49 px line height
# (HMI log: "line height (49.000000)"), so the name pictures sit at the same 49 px pitch. This needs 8 text
# labels instead of 48 (the HMI allows at most 60 components per page) and 8 model updates per refresh.
ROW0_Y, ROW_DY = 78, 49
COL_H = 7 * ROW_DY + 6      # 7 lines high: with exactly 6 the HMI drops the 6th line (seen on the car 2026-12-04)
FRAME_H = (ROW0_Y - HEADER_Y) + 6 * ROW_DY   # header + column separators in ONE image per group
NAME_H = 44
BTN_Y, BTN_H = 388, 50

IMG_HEADER = (58000, 58001)
IMG_SEP, IMG_DIV, IMG_NAME0 = 58010, 58011, 58100
DEFAULT_ROWS = list(range(12))          # TR_* indices, see tuning_rows.h


class Page:
    def __init__(self):
        self.parts = []
        self.cid = 0

    def _props(self, x, y, w, h, extra=""):
        return ('            <properties>\n'
                '              <property id="20" value="%d" /><property id="21" value="%d" />\n'
                '              <property id="9" value="%d" /><property id="10" value="%d" />%s\n'
                '            </properties>\n' % (x, y, w, h, extra))

    def label(self, cid, x, y, w, h, text=None, model=None):
        attr = ('text="%s"' % esc(text)) if text is not None else ('model="%d"' % model)
        self.parts.append('          <label id="%d" %s>\n%s          </label>' % (cid, attr, self._props(x, y, w, h)))

    def button(self, cid, x, y, w, h, text, action):
        self.parts.append('          <button id="%d" text="%s" action="%d">\n%s          </button>'
                          % (cid, esc(text), action, self._props(x, y, w, h)))

    def image(self, cid, x, y, w, h, model):
        self.parts.append('          <image id="%d" model="%d">\n%s          </image>'
                          % (cid, model, self._props(x, y, w, h, '<property id="3" value="true" />')))

    def body(self):
        return "\n".join(self.parts)


def esc(s):
    return s.replace("&", "&amp;").replace("<", "&lt;").replace(">", "&gt;").replace('"', "&quot;")


def build():
    text_models, image_models = [], []      # image_models: (model id, initial image id)

    # ---------------- page 100: main ----------------
    p = Page()
    # BMW's HMI keeps at most 60 components per page and silently drops the rest (emulator log 2026-11-30: the
    # 61st, a button, vanished). So header + column separators are ONE image per group: 3 + 12 + 36 + 4 = 55.
    image_models += [(40, IMG_HEADER[0]), (41, IMG_HEADER[1]), (43, IMG_DIV)]
    p.image(400, GX[0], HEADER_Y, GROUP_W, FRAME_H, 40)
    p.image(401, GX[1], HEADER_Y, GROUP_W, FRAME_H, 41)
    p.image(402, 638, HEADER_Y, 2, FRAME_H, 43)
    for r in range(12):
        gx = GX[0] if r < 6 else GX[1]
        image_models.append((140 + r, IMG_NAME0 + DEFAULT_ROWS[r]))
        p.image(440 + r, gx + C_NAME[0], ROW0_Y + (r % 6) * ROW_DY, C_NAME[1], NAME_H, 140 + r)
    for g, gx in enumerate(GX):                      # value columns: model 100 + g*4 + c (c = target, actual, min, max)
        for c, col in enumerate(COLS):
            m = 100 + g * 4 + c
            p.label(500 + g * 4 + c, gx + col[0], ROW0_Y, col[1], COL_H, model=m)
            text_models.append(m)
    # "Reset min/max" FIRST: it is the default focus. A focused button that jumps to another page makes the HMI
    # slide a PREVIEW of that page over the right half (seen in the emulator 2026-11-30), a plain action does not.
    for i, (txt, act) in enumerate((("Reset min/max", 23), ("Knock", 24), ("DID probe", 27), ("Customise", 30))):
        p.button(700 + i, 30 + i * 305, BTN_Y, 290, BTN_H, txt, act)
    # button ids live in 700.. : a button id equal to an action id (30) made the HMI drop that button (emulator).
    p100 = p.body()

    # ---------------- page 101: knock / misfire ----------------
    p = Page()
    p.label(600, 40, 4, 880, 50, model=69); text_models.append(69)
    p.button(710, 950, 2, 290, BTN_H, "Reset min/max", 23)
    for i in range(6):
        y = 66 + i * 62
        p.label(610 + i, 40, y, 740, 50, model=70 + i); text_models.append(70 + i)
        p.label(620 + i, 810, y, 430, 50, model=80 + i); text_models.append(80 + i)
    p101 = p.body()

    # ---------------- page 102: DID probe ----------------
    p = Page()
    p.label(630, 40, 8, 420, 50, text="DID probe (read-only)")
    p.button(711, 480, 4, 240, 56, "Probe", 26)
    p.button(712, 740, 4, 240, 56, "Prev page", 28)
    p.button(713, 1000, 4, 240, 56, "Next page", 29)
    p.label(631, 40, 66, 1200, 386, model=95); text_models.append(95)
    p102 = p.body()

    # ---------------- page 103: customise ----------------
    p = Page()
    for i, (txt, act) in enumerate((("Next row", 60), ("Previous row", 61), ("Change value", 62),
                                    ("Move up", 63), ("Move down", 64), ("Defaults", 65))):
        p.button(720 + i, 30, 6 + i * 62, 300, 54, txt, act)
    p.label(640, 30, 390, 1200, 50, model=159); text_models.append(159)
    for r in range(12):
        x = 370 if r < 6 else 810
        p.label(650 + r, x, 10 + (r % 6) * 62, 420, 50, model=160 + r); text_models.append(160 + r)
    p103 = p.body()

    decl = ['      <imageIdModel id="%d" imageId="%d" />' % m for m in image_models]
    decl += ['      <raDataModel id="%d" modelType="Richtext" />' % m for m in sorted(set(text_models))]
    xml = """<?xml version='1.0' encoding='utf-8'?>
<!-- TuningOwl - 1280x480 logical canvas. Generated by build/tuning_layout_gen.py (do not edit by hand);
     art = build/tuning_art_gen.py; model ids match libTuningOwl.cpp. Buttons are on the pages (no option menu). -->
<pluginApps>
  <pluginApp applicationType="VehicleInformation" applicationWeight="213" text="TuningOwl">
    <entryButton id="1" action="10">
      <properties><property id="23" value="2" /></properties>
    </entryButton>
    <actions>
      <hmiAction id="10" target="100" />
      <hmiAction id="24" target="101" />
      <hmiAction id="27" target="102" />
      <hmiAction id="30" target="103" />
      <raAction id="23" />
      <raAction id="26" />
      <raAction id="28" />
      <raAction id="29" />
      <raAction id="60" />
      <raAction id="61" />
      <raAction id="62" />
      <raAction id="63" />
      <raAction id="64" />
      <raAction id="65" />
    </actions>
    <models>
%s
    </models>
    <hmiStates>
      <hmiState id="100" text="TuningOwl">
        <components>
%s
        </components>
      </hmiState>
      <hmiState id="101" parentId="100" text="Tuning Owl - Knock">
        <components>
%s
        </components>
      </hmiState>
      <hmiState id="102" parentId="100" text="Tuning Owl - DID probe">
        <components>
%s
        </components>
      </hmiState>
      <hmiState id="103" parentId="100" text="Tuning Owl - Customise">
        <components>
%s
        </components>
      </hmiState>
    </hmiStates>
  </pluginApp>
</pluginApps>
""" % ("\n".join(decl), p100, p101, p102, p103)
    return xml, len(text_models), len(image_models)


if __name__ == "__main__":
    dst = sys.argv[1] if len(sys.argv) > 1 else "TuningOwl.xml"
    xml, nt, ni = build()
    with open(dst, "w", encoding="utf-8", newline="\n") as f:
        f.write(xml)
    print("wrote %s : %d text models, %d image models, panel %dx%d" % (dst, nt, ni, W, H))
