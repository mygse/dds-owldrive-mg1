#!/usr/bin/env python3
"""Track Owl (menu page), design K (user-approved 2026-12-20; drawing = work/trackowl_redesign/k_full/index.html,
functions menu() / menuCfg(), 1240 x 450). Writes, from ONE table of numbers:
  build/TrackOwl/TrackOwl.xml              the page file (pages 100 main, 104 colour, 105 configure)
  build/TrackOwl/TrackOwl_ALL_Images.zip   every picture the plugin can choose
  build/src/trackowl_k_layout.h            picture-id bases, step counts, model / component / action ids and the
                                           positions the plugin moves things to (generator and plugin cannot drift)
The preview (k_preview.png, k_preview_states.png) is made by build/trackowl_k_preview.py from the C code's own
picture choice (build/test_trackowl_k_host.sh runs it).
The previous page ("instrument tapes") is kept: trackowl_tape_gen.py, TrackOwl.xml.tapes_v1, *.zip.tapes_v1.
  python build/trackowl_k_gen.py

Picture set, revision 2 (coordinator 2026-12-20: the largest set proven on the car is 297 KB / 145 pictures):
steps are no longer multiplied by colours. Each gauge = a LIT BASE picture per colour + colour-independent DIM COVER
pictures drawn ON TOP of it (later component in the page file = drawn over the earlier one; the tapes page relied on
the same order: its opaque value frames were drawn over the tick pictures, emulator-verified 2026-12-13).
  rev arc   base per colour (6) + whole red + whole dark red; cover = dim track from the step to the end, 200 rpm
            steps 0..35; the 35 segment cuts (one per 200 rpm) sit at the same angles in base and covers
  speed     three digit slots: digits 0..9, dash, blank
  boost     base per colour (bar fully lit, scale, zero mark, BOOST); left cover (dim from the bar start to
            min(zero, value)) and right cover (dim from max(zero, value) to the end), 0.5 psi steps; both covers
            carry the zero mark so it stays visible
  row bar   base per colour row (6 frame colours, cold, hot) + 51 dim covers + a limit-marks picture on top
Every picture keeps one RGB value across its transparent area (alpha carries the anti-aliasing) and masks are
downsampled with a box filter: that is what keeps the PNGs small. RGBA PNG only (palette PNG is unproven on the car).
Head-unit rules respected: <= 60 components per page, labels >= 49 px high, pictures drawn 1:1, one fixed font."""
import io, os, math, zipfile, re
import numpy as np
from PIL import Image, ImageDraw, ImageFont

A = os.path.dirname(os.path.abspath(__file__)).replace("\\", "/") + "/"
OUT_XML, OUT_ZIP = A + "TrackOwl/TrackOwl.xml", A + "TrackOwl/TrackOwl_ALL_Images.zip"
OUT_H = A + "src/trackowl_k_layout.h"
OLD_ZIP_FOR_LOGO = A + "TrackOwl/TrackOwl_ALL_Images.zip.tapes_v1"

# ---------------- colours (drawing: PM, HOT, COLD; frame colours = today's six, same numbering) ----------------
HOT, COLD = (255, 59, 48), (74, 163, 255)
PANEL, DIM, INK, TXT, MUTE = (21, 25, 32), (35, 40, 49), (223, 231, 238), (169, 188, 198), (127, 138, 153)
DARKRED = (122, 28, 22)
THEMES = [("Amber", (251, 191, 36)), ("Green", (61, 220, 132)), ("Cyan", (34, 211, 238)),
          ("Magenta", (232, 60, 200)), ("Purple", (150, 100, 250)), ("White", (223, 231, 238))]   # saved index 0..5 as today
FILL_ROWS = [c for _, c in THEMES] + [COLD, HOT]           # 8 row-bar bases: 0..5 frame, 6 cold, 7 hot

# ---------------- the value list (copy of build/src/owl_values.c OV_LIST; checked against the C file) ------------
N = None
OV = [("RPM", "rpm", 1, 0, 0, 7000, N, 6500), ("SPEED", "km/h", 1, 0, 0, 300, N, N), ("GEAR", "", 1, 0, 0, 8, N, N),
      ("BOOST", "psi", 100, 1, -1500, 3000, N, N), ("PEAK BST", "psi", 100, 1, -1500, 3000, N, N),
      ("INTAKE", "C", 10, 0, -200, 800, N, N), ("AIR MASS", "kg/h", 10, 0, 0, 10000, N, N),
      ("THROTTLE", "%", 10, 0, 0, 1000, N, N), ("LOAD", "%", 10, 0, 0, 1000, N, N), ("AMBIENT", "hPa", 1, 0, 800, 1100, N, N),
      ("AFR", "", 100, 2, 1000, 2000, N, N), ("LAMBDA", "", 1000, 2, 700, 1300, N, N), ("RAIL", "bar", 10, 0, 0, 3500, N, N),
      ("FUEL ST", "%", 10, 1, -250, 250, N, N), ("FUEL LT", "%", 10, 1, -250, 250, N, N), ("TIMING", "deg", 10, 1, -100, 400, N, N),
      ("KNOCK RET", "deg", 10, 1, -80, 20, N, N), ("TORQUE", "Nm", 10, 0, 0, 8000, N, N), ("POWER", "hp", 1, 0, 0, 600, N, N),
      ("COOLANT", "C", 10, 0, 0, 1300, 700, 1150), ("OIL TEMP", "C", 10, 0, 0, 1500, 700, 1250),
      ("OIL PRESS", "bar", 100, 1, 0, 700, N, N), ("TRANS", "C", 10, 0, 0, 1500, 600, 1100), ("BATTERY", "V", 100, 1, 1000, 1600, N, N),
      ("LONG G", "g", 1000, 2, -1000, 1000, N, N), ("LAT G", "g", 1000, 2, -1000, 1000, N, N),
      ("CAM IN", "deg", 100, 1, -6000, 6000, N, N), ("CAM EX", "deg", 100, 1, -6000, 6000, N, N),
      ("PEDAL", "%", 10, 0, 0, 1000, N, N)]                 # 28: accelerator pedal (2026-12-21, Dyno Owl step)
OV_COUNT = 29
MARKED = [i for i in range(OV_COUNT) if OV[i][6] is not None or OV[i][7] is not None]   # values with limit marks

def check_ov_against_c():
    src = open(A + "src/owl_values.c", encoding="utf-8").read()
    rows = re.findall(r'X\((OV_\w+),\s*"([^"]*)",\s*"([^"]*)",\s*"([^"]*)",\s*(\d+),\s*(\d+),\s*(-?\d+),\s*(-?\d+),\s*(N|-?\d+),\s*(N|-?\d+),\s*(\d)\)', src)
    assert len(rows) == OV_COUNT, len(rows)
    for i, r in enumerate(rows):
        c = (r[2], r[3], int(r[4]), int(r[5]), int(r[6]), int(r[7]), None if r[8] == "N" else int(r[8]), None if r[9] == "N" else int(r[9]))
        assert c == OV[i], ("owl_values.c differs", i, c, OV[i])

# ---------------- page geometry (drawing menu(): arc cx 620 cy 338 r 258 sw 40; boostbar(430,380,372,24); rows x 40/950) ---
CX, CY, R, SW = 620, 338, 258, 40
ARC_X, ARC_Y, ARC_W, ARC_H = 294, 24, 652, 330            # arc base picture box (numbers at r+44 reach x 308..932, y 34..347)
COV_X, COV_Y, COV_W, COV_H = 340, 58, 560, 281            # arc cover box: the dim track only (radius up to R+SW/2+1)
ARC_DIV, SHIFT_RPM = 35, 6500                              # 0..7000 rpm in 200 rpm steps; cuts every 200 rpm
CUT_HALF_BASE, CUT_HALF_COVER, COVER_GROW = 1.25, 0.75, 1.0   # covers: cuts a bit narrower, track 1 px wider each side
RPM_LBL = (556, 112, 96, 49)                               # digits only, left-aligned; "rpm" is in the arc base
RPM_WORD_X = 556 + 4 * 21 + 10                             # after four digits at 21 px each
SPD_Y, SPD_H, SPD_BASE = 162, 124, 274                     # digit slots: baseline 274, centred on CX
SPD_MAX = 999
BX, BW, BY, BH = 430, 380, 372, 24                         # boost bar (drawing)
BST_X, BST_Y, BST_W, BST_H = 322, 358, 512, 74             # boost base box (word BOOST .. scale number 30)
BST_STEPS, BST_ZERO = 81, 20                               # -10.0 .. 30.0 psi in 0.5 psi steps; step 20 = 0 psi
ZX = BX + BST_ZERO * BW // (BST_STEPS - 1)                 # 525: zero position; the mark covers ZX-1 .. ZX
BL_X, BL_W = BX, ZX + 1 - BX                               # left cover box  430 .. 525
BR_X, BR_W = ZX - 1, BX + BW - (ZX - 1)                    # right cover box 524 .. 809
BC_Y, BC_H = BY - 6, BH + 12                               # covers are as tall as the zero mark
PEAK_Y, PEAK_W, PEAK_H = BY - 4, 3, BH + 8
BST_LBL = (842, 360, 126, 49)                              # boost number "-10.0" = 5 characters
ROW_X = (28, 952)                                          # left / right column
ROW_Y = (110, 194, 278)                                    # pitch 84 as drawn
ROW_W, NAME_W, NAME_H = 262, 126, 50
VAL_DX, VAL_W = 130, 132                                   # value label: x + 130, 132 wide = 6 characters ("-100.0")
TRK_DY, TRK_H, FILL_STEPS = 54, 16, 51
LOGO = (1208, 409, 28, 32)
LBL_H, CH_W = 49, 21

def bpx(step): return BX + (step * BW + (BST_STEPS - 1) // 2) // (BST_STEPS - 1)   # bar x of a boost step (rounded)
def fpx(step): return (ROW_W * step + (FILL_STEPS - 1) // 2) // (FILL_STEPS - 1)  # row-bar x of a fill step

# ---------------- picture ids ----------------
ID_ARC = 70000            # + colour (0..5)
ID_ARC_RED, ID_ARC_DARK = 70010, 70011
ID_ARC_COVER = 70100      # + step 0..35 (35 = nothing covered)
ID_DIGIT = 71000          # + digit 0..9
ID_DASH, ID_BLANK = 71010, 71011
ID_BOOST = 72000          # + colour
ID_BLEFT = 72100          # + min(step, 20)
ID_BRIGHT = 72200         # + max(step, 20) - 20
ID_PEAK = 72300
ID_NAME = 73000           # + value id
ID_FBASE = 73100          # + colour row 0..7
ID_FCOVER = 73200         # + step 0..50
ID_MARKS = 73300          # + value id (only values with limits)
ID_MARKS_NONE = 73399
ID_LOGO = 59991

# ---------------- model / component ids (actions never equal a model id) ----------------
M = dict(ARC_BASE=190, ARC_COVER=191, RPM=192, DIG0=193, BOOST_BASE=196, BOOST_LEFT=197, BOOST_RIGHT=198, PEAK=199,
         BOOST_TXT=200, ROW0=210, ROW_STEP=10, LOGO=996)
ROW_PART = dict(NAME=0, VALUE=1, FBASE=2, FCOVER=3, MARKS=4)
C = dict(ARC_BASE=300, ARC_COVER=301, RPM=302, DIG0=303, BOOST_BASE=306, BOOST_LEFT=307, BOOST_RIGHT=308, PEAK=309,
         BOOST_TXT=310, ROW0=320, LOGO=9960)
M_COLOR_LBL, M_CFG0 = 110, 120
A_MAIN, A_COLOR_PAGE, A_CFG_PAGE, A_COLOUR0, A_RESET_DEF, A_RESET_PEAKS, A_CHANGE0 = 10, 31, 32, 40, 48, 49, 90
DEFAULT_ROWS = [20, 19, 22, 21, 10, 5]                     # OIL TEMP, COOLANT, TRANS | OIL PRESS, AFR, INTAKE

def font(size, w="regular"):
    f = {"light": "segoeuil.ttf", "regular": "segoeui.ttf", "semibold": "seguisb.ttf"}[w]
    for p in ("C:/Windows/Fonts/" + f, "C:/Windows/Fonts/arial.ttf"):
        if os.path.isfile(p):
            return ImageFont.truetype(p, size)
    raise SystemExit("no font")

# ======================= layer composition: constant RGB under transparency =======================
def compose(w, h, layers):
    """layers = [(rgb, alpha HxW float 0..1)] bottom to top, straight alpha 'over'. Pixels nobody paints keep the
    RGB of the first layer at alpha 0, so the RGB plane is flat wherever a single colour meets transparency."""
    rgb = np.zeros((h, w, 3), np.float32); rgb[...] = np.array(layers[0][0], np.float32)
    a = np.zeros((h, w), np.float32)
    for col, m in layers:
        m = np.clip(m, 0, 1).astype(np.float32)
        na = m + a * (1 - m)
        c = np.array(col, np.float32)
        num = c[None, None, :] * m[..., None] + rgb * (a * (1 - m))[..., None]
        nz = na > 0
        rgb[nz] = num[nz] / na[nz][:, None]
        a = na
    out = np.dstack([np.clip(rgb + 0.5, 0, 255), np.clip(a * 255 + 0.5, 0, 255)]).astype(np.uint8)
    out[out[..., 3] == 0, :3] = np.array(layers[0][0], np.uint8)
    return Image.fromarray(out, "RGBA")

def text_mask(w, h, items):
    """items = [(x, y, text, font, anchor)] -> one L mask (font anti-aliasing only), as float 0..1."""
    m = Image.new("L", (w, h), 0); d = ImageDraw.Draw(m)
    for x, y, s, f, anc in items: d.text((x, y), s, font=f, fill=255, anchor=anc)
    return np.asarray(m, np.float32) / 255.0

def rect_mask(w, h, x0, y0, x1, y1):
    m = np.zeros((h, w), np.float32)
    if x1 > x0 and y1 > y0: m[max(0, y0):min(h, y1), max(0, x0):min(w, x1)] = 1.0
    return m

# ======================= rev arc =======================
SS = 4   # supersampling for the arc masks; downsampled with a box filter (block mean)

def grid(x0, y0, w, h):
    ys, xs = np.mgrid[0:h * SS, 0:w * SS].astype(np.float32)
    x = (xs + 0.5) / SS + x0 - CX; y = (ys + 0.5) / SS + y0 - CY
    return x, y, np.hypot(x, y), np.degrees(np.arctan2(y, x)) % 360.0     # angle 180 = left, 270 = top, 0 = right

def box(m, w, h): return m.reshape(h, SS, w, SS).mean(axis=(1, 3))

def cuts(x, y, half):
    c = np.zeros(x.shape, bool)
    for i in range(ARC_DIV + 1):
        th = math.radians(180 + 180 * i / ARC_DIV); ux, uy = math.cos(th), math.sin(th)
        c |= (np.abs(x * uy - y * ux) <= half) & (x * ux + y * uy > 0)
    return c

def top_half(a): return (a >= 180.0) | (a < 1e-4)

def arc_base_mask():
    x, y, r, a = grid(ARC_X, ARC_Y, ARC_W, ARC_H)
    ann = (r >= R - SW / 2) & (r <= R + SW / 2) & top_half(a) & ~cuts(x, y, CUT_HALF_BASE)
    ro = R + SW / 2 + 4; red0 = 180 + 180 * SHIFT_RPM / 7000.0
    out = (np.abs(r - ro) <= 1.5) & ((a >= red0) | (a < 1e-4))
    return box(ann.astype(np.float32), ARC_W, ARC_H), box(out.astype(np.float32), ARC_W, ARC_H)

def arc_texts():
    f26 = font(26, "light"); nums, seven = [], []
    for i in range(8):
        th = math.radians(180 + 180 * i / 7)
        it = (CX + (R + 44) * math.cos(th) - ARC_X, CY + (R + 44) * math.sin(th) + 9 - ARC_Y, str(i), f26, "ms")
        (seven if i == 7 else nums).append(it)
    return (text_mask(ARC_W, ARC_H, nums), text_mask(ARC_W, ARC_H, seven),
            text_mask(ARC_W, ARC_H, [(CX - ARC_X, 312 - ARC_Y, "km/h", f26, "ms")]),
            text_mask(ARC_W, ARC_H, [(RPM_WORD_X - ARC_X, RPM_LBL[1] + 34 - ARC_Y, "rpm", f26, "ls")]))

def arc_cover(step):
    x, y, r, a = grid(COV_X, COV_Y, COV_W, COV_H)
    lim = 180.0 + 180.0 * step / ARC_DIV
    ann = (r >= R - SW / 2 - COVER_GROW) & (r <= R + SW / 2 + COVER_GROW) & (((a >= lim) & (a >= 180.0)) | (a < 1e-4))
    ann &= ~cuts(x, y, CUT_HALF_COVER)
    if step >= ARC_DIV: ann[:] = False
    return compose(COV_W, COV_H, [(PANEL, box(ann.astype(np.float32), COV_W, COV_H))])

# ======================= speed digits, boost, rows =======================
def digit_w():
    f = font(150, "semibold")
    return int(math.ceil(max(f.getlength(str(d)) for d in range(10)))) - 3

def digit_picture(ch, dw):
    f = font(150, "semibold")
    if ch is None: return compose(dw, SPD_H, [(INK, np.zeros((SPD_H, dw), np.float32))])
    return compose(dw, SPD_H, [(INK, text_mask(dw, SPD_H, [(dw / 2, SPD_BASE - SPD_Y, ch, f, "ms")]))])

def boost_base(rgb):
    w, h, ox, oy = BST_W, BST_H, BST_X, BST_Y
    bar = rect_mask(w, h, BX - ox, BY - oy, BX + BW - ox, BY + BH - oy)
    zero = rect_mask(w, h, ZX - 1 - ox, BY - 6 - oy, ZX + 1 - ox, BY + BH + 6 - oy)
    f24, f26 = font(24, "light"), font(26, "light")
    scale = text_mask(w, h, [(BX + BW * (n + 10) / 40 - ox, BY + BH + 28 - oy, str(n), f24, "ms") for n in (-10, 0, 10, 20, 30)])
    word = text_mask(w, h, [(BX - 14 - ox, BY + BH - 2 - oy, "BOOST", f26, "rs")])
    return compose(w, h, [(rgb, bar), (INK, zero), (MUTE, scale), (TXT, word)])

def boost_cover(x0, x1, box_x, box_w):
    """dim from bar x0 to x1 (absolute, end exclusive) + the zero mark, in a cover box starting at box_x."""
    dim = rect_mask(box_w, BC_H, x0 - box_x, BY - BC_Y, x1 - box_x, BY + BH - BC_Y)
    zero = rect_mask(box_w, BC_H, ZX - 1 - box_x, 0, ZX + 1 - box_x, BC_H)
    return compose(box_w, BC_H, [(PANEL, dim), (INK, zero)])

def unit_text(u): return {"C": "\u00b0C", "deg": "\u00b0"}.get(u, u)

def name_picture(i):
    nm, un = OV[i][0], unit_text(OV[i][1])
    d = ImageDraw.Draw(Image.new("L", (1, 1)))
    f = font(21, "regular"); items, x = [], 0
    for c in nm: items.append((x, 22, c, f, "ls")); x += d.textlength(c, font=f) + 1
    assert x - 1 <= NAME_W - 2, (nm, x)
    layers = [(TXT, text_mask(NAME_W, NAME_H, items))]
    if un: layers.append((MUTE, text_mask(NAME_W, NAME_H, [(0, 45, un, font(17, "light"), "ls")])))
    return compose(NAME_W, NAME_H, layers)

def fill_base(rgb): return compose(ROW_W, TRK_H, [(rgb, rect_mask(ROW_W, TRK_H, 0, 4, ROW_W, 12))])
def fill_cover(step): return compose(ROW_W, TRK_H, [(DIM, rect_mask(ROW_W, TRK_H, fpx(step), 4, ROW_W, 12))])

def marks_picture(i):
    lo, hi, cold, hot = OV[i][4], OV[i][5], OV[i][6], OV[i][7]
    layers = []
    for lim, c in ((cold, COLD), (hot, HOT)):
        m = np.zeros((TRK_H, ROW_W), np.float32)
        if lim is not None:
            x = round(ROW_W * (lim - lo) / (hi - lo)); m = rect_mask(ROW_W, TRK_H, x, 0, x + 2, TRK_H)
        layers.append((c, m))
    return compose(ROW_W, TRK_H, layers)

def png(im):
    b = io.BytesIO(); im.save(b, "PNG", optimize=True); return b.getvalue()

# ======================= build =======================
def build_pictures():
    with zipfile.ZipFile(OLD_ZIP_FOR_LOGO) as z: logo = z.read("%d.png" % ID_LOGO)
    pics = {}
    ann, outline = arc_base_mask(); nums, seven, kmh, rpmw = arc_texts()
    def base(rgb): return compose(ARC_W, ARC_H, [(rgb, ann), (HOT, outline), (TXT, nums), (HOT, seven), (MUTE, kmh), (TXT, rpmw)])
    for c, (_, rgb) in enumerate(THEMES): pics[ID_ARC + c] = base(rgb)
    pics[ID_ARC_RED] = base(HOT); pics[ID_ARC_DARK] = base(DARKRED)
    for s in range(ARC_DIV + 1): pics[ID_ARC_COVER + s] = arc_cover(s)
    dw = digit_w()
    for dg in range(10): pics[ID_DIGIT + dg] = digit_picture(str(dg), dw)
    pics[ID_DASH] = digit_picture("-", dw); pics[ID_BLANK] = digit_picture(None, dw)
    for c, (_, rgb) in enumerate(THEMES): pics[ID_BOOST + c] = boost_base(rgb)
    for s in range(BST_ZERO + 1): pics[ID_BLEFT + s] = boost_cover(BX, bpx(s), BL_X, BL_W)
    for s in range(BST_ZERO, BST_STEPS): pics[ID_BRIGHT + s - BST_ZERO] = boost_cover(bpx(s), BX + BW, BR_X, BR_W)
    pics[ID_PEAK] = compose(PEAK_W, PEAK_H, [(INK, np.ones((PEAK_H, PEAK_W), np.float32))])
    for i in range(OV_COUNT): pics[ID_NAME + i] = name_picture(i)
    for c, rgb in enumerate(FILL_ROWS): pics[ID_FBASE + c] = fill_base(rgb)
    for s in range(FILL_STEPS): pics[ID_FCOVER + s] = fill_cover(s)
    for i in MARKED: pics[ID_MARKS + i] = marks_picture(i)
    pics[ID_MARKS_NONE] = compose(ROW_W, TRK_H, [(HOT, np.zeros((TRK_H, ROW_W), np.float32))])
    raw = {i: png(im) for i, im in pics.items()}
    raw[ID_LOGO] = logo
    with zipfile.ZipFile(OUT_ZIP, "w", zipfile.ZIP_DEFLATED) as z:
        for i in sorted(raw): z.writestr("%d.png" % i, raw[i])
    return pics, raw, dw

def props(x, y, w, h, vis=False):
    return ('<properties><property id="20" value="%d" /><property id="21" value="%d" /><property id="9" value="%d" /><property id="10" value="%d" />%s</properties>'
            % (x, y, w, h, '<property id="3" value="true" />' if vis else ""))

def row_geom(k):
    col, r = (0, k) if k < 3 else (1, k - 3)
    return ROW_X[col], ROW_Y[r]

def speed_slots_x(n, dw):
    x0 = CX - n * dw // 2
    return [x0 + i * dw for i in range(3)]

def build_xml(dw):
    models, comps = [], []
    def img(cid, mid, first, x, y, w, h):
        models.append('      <imageIdModel id="%d" imageId="%d" />' % (mid, first))
        comps.append('        <image id="%d" model="%d">%s</image>' % (cid, mid, props(x, y, w, h, True)))
    def lbl(cid, mid, x, y, w, h=LBL_H):
        assert h >= LBL_H
        models.append('      <raDataModel id="%d" modelType="Richtext" />' % mid)
        comps.append('        <label id="%d" model="%d">%s</label>' % (cid, mid, props(x, y, w, h)))
    # page order = drawing order: bases first, covers over them, marks / peak over the covers, labels last
    img(C["ARC_BASE"], M["ARC_BASE"], ID_ARC, ARC_X, ARC_Y, ARC_W, ARC_H)
    img(C["ARC_COVER"], M["ARC_COVER"], ID_ARC_COVER, COV_X, COV_Y, COV_W, COV_H)
    xs = speed_slots_x(2, dw)                                   # starts as "--" (two dashes centred) + blank
    for i in range(3): img(C["DIG0"] + i, M["DIG0"] + i, ID_DASH if i < 2 else ID_BLANK, xs[i], SPD_Y, dw, SPD_H)
    img(C["BOOST_BASE"], M["BOOST_BASE"], ID_BOOST, BST_X, BST_Y, BST_W, BST_H)
    img(C["BOOST_LEFT"], M["BOOST_LEFT"], ID_BLEFT + BST_ZERO, BL_X, BC_Y, BL_W, BC_H)
    img(C["BOOST_RIGHT"], M["BOOST_RIGHT"], ID_BRIGHT, BR_X, BC_Y, BR_W, BC_H)
    img(C["PEAK"], M["PEAK"], ID_PEAK, ZX - 1, PEAK_Y, PEAK_W, PEAK_H)
    for k in range(6):
        x, y = row_geom(k); m, c = M["ROW0"] + M["ROW_STEP"] * k, C["ROW0"] + 10 * k
        vid = DEFAULT_ROWS[k]
        img(c + ROW_PART["NAME"], m + ROW_PART["NAME"], ID_NAME + vid, x, y, NAME_W, NAME_H)
        img(c + ROW_PART["FBASE"], m + ROW_PART["FBASE"], ID_FBASE, x, y + TRK_DY, ROW_W, TRK_H)
        img(c + ROW_PART["FCOVER"], m + ROW_PART["FCOVER"], ID_FCOVER, x, y + TRK_DY, ROW_W, TRK_H)
        img(c + ROW_PART["MARKS"], m + ROW_PART["MARKS"], ID_MARKS + vid if vid in MARKED else ID_MARKS_NONE, x, y + TRK_DY, ROW_W, TRK_H)
    img(C["LOGO"], M["LOGO"], ID_LOGO, *LOGO)
    lbl(C["RPM"], M["RPM"], *RPM_LBL)
    lbl(C["BOOST_TXT"], M["BOOST_TXT"], *BST_LBL)
    for k in range(6):
        x, y = row_geom(k)
        lbl(C["ROW0"] + 10 * k + ROW_PART["VALUE"], M["ROW0"] + M["ROW_STEP"] * k + ROW_PART["VALUE"], x + VAL_DX, y, VAL_W)
    models.append('      <raDataModel id="%d" modelType="Richtext" />' % M_COLOR_LBL)
    cfg = ""
    for k in range(6):
        models.append('      <raDataModel id="%d" modelType="Richtext" />' % (M_CFG0 + k))
        cfg += '          <label id="%d" model="%d" />\n          <button id="%d" action="%d" text="Change" />\n' % (520 + k, M_CFG0 + k, 500 + k, A_CHANGE0 + k)
    cfg += '          <button id="599" action="%d" text="Reset to defaults" />\n' % A_RESET_DEF
    acts = ['      <hmiAction id="%d" target="100" />' % A_MAIN, '      <hmiAction id="%d" target="104" />' % A_COLOR_PAGE,
            '      <hmiAction id="%d" target="105" />' % A_CFG_PAGE, '      <raAction id="%d" />' % A_RESET_DEF, '      <raAction id="%d" />' % A_RESET_PEAKS]
    acts += ['      <raAction id="%d" />' % (A_COLOUR0 + c) for c in range(6)] + ['      <raAction id="%d" />' % (A_CHANGE0 + k) for k in range(6)]
    colours = "".join('          <button id="%d" action="%d" text="%s" />\n' % (390 + c, A_COLOUR0 + c, n) for c, (n, _) in enumerate(THEMES))
    n_main = len(comps)
    assert n_main <= 60, n_main
    xml = ("<?xml version='1.0' encoding='utf-8'?>\n"
           "<!-- Track Owl (menu page): design K. Generated by build/trackowl_k_gen.py - do not edit by hand.\n"
           "     %d components on the main page (the head unit shows at most 60). Page order = drawing order:\n"
           "     lit bases first, the dim covers drawn over them, then marks, peak mark, logo and the text labels. -->\n"
           "<pluginApps>\n  <pluginApp applicationType=\"VehicleInformation\" applicationWeight=\"204\" text=\"Track Owl\">\n"
           "    <entryButton id=\"1\" action=\"%d\"><properties><property id=\"23\" value=\"2\" /></properties></entryButton>\n"
           "    <actions>\n%s\n    </actions>\n    <models>\n%s\n    </models>\n    <hmiStates>\n"
           "      <hmiState id=\"100\" text=\"Track Owl\">\n        <optionComponents>\n"
           "          <button id=\"35\" action=\"%d\" text=\"Reset peaks\" />\n"
           "          <button id=\"34\" action=\"%d\" text=\"Configure gauges\" />\n"
           "          <button id=\"33\" action=\"%d\" text=\"Gauge color\" />\n"
           "        </optionComponents>\n        <components>\n%s\n        </components>\n      </hmiState>\n"
           "      <hmiState id=\"104\" parentId=\"100\" text=\"Gauge color\">\n        <components>\n          <label id=\"389\" model=\"%d\" />\n%s        </components>\n      </hmiState>\n"
           "      <hmiState id=\"105\" parentId=\"100\" text=\"Configure gauges\">\n        <components>\n%s        </components>\n      </hmiState>\n"
           "    </hmiStates>\n  </pluginApp>\n</pluginApps>\n") % (n_main, A_MAIN, "\n".join(acts), "\n".join(models), A_RESET_PEAKS, A_CFG_PAGE,
                                                               A_COLOR_PAGE, "\n".join(comps), M_COLOR_LBL, colours, cfg)
    io.open(OUT_XML, "w", encoding="utf-8", newline="\n").write(xml)
    return n_main

def build_header(dw):
    mask = sum(1 << i for i in MARKED)
    d = [("TK_COLOURS", 6), ("TK_ROWS", 6), ("TK_OV_COUNT", OV_COUNT),
         ("TK_ARC_BASE", ID_ARC), ("TK_ARC_RED", ID_ARC_RED), ("TK_ARC_DARK", ID_ARC_DARK), ("TK_ARC_COVER", ID_ARC_COVER),
         ("TK_ARC_DIV", ARC_DIV), ("TK_SHIFT_RPM", SHIFT_RPM),
         ("TK_DIGIT_BASE", ID_DIGIT), ("TK_DIGIT_DASH", ID_DASH), ("TK_DIGIT_BLANK", ID_BLANK), ("TK_DIGIT_W", dw),
         ("TK_SPEED_CX", CX), ("TK_SPEED_MAX", SPD_MAX),
         ("TK_BOOST_BASE", ID_BOOST), ("TK_BOOST_LEFT", ID_BLEFT), ("TK_BOOST_RIGHT", ID_BRIGHT), ("TK_BOOST_STEPS", BST_STEPS),
         ("TK_BOOST_ZERO", BST_ZERO), ("TK_PEAK_IMG", ID_PEAK), ("TK_BOOST_X0", BX), ("TK_BOOST_W", BW), ("TK_PEAK_W", PEAK_W),
         ("TK_NAME_BASE", ID_NAME), ("TK_FILL_BASE", ID_FBASE), ("TK_FILL_COVER", ID_FCOVER), ("TK_FILL_STEPS", FILL_STEPS),
         ("TK_FILL_ROWS", len(FILL_ROWS)), ("TK_FILL_COLD", 6), ("TK_FILL_HOT", 7),
         ("TK_MARKS_BASE", ID_MARKS), ("TK_MARKS_NONE", ID_MARKS_NONE), ("TK_MARKS_MASK", mask), ("TK_LOGO_IMG", ID_LOGO)]
    d += [("TK_M_" + k, v) for k, v in M.items()] + [("TK_M_ROW_" + k, v) for k, v in ROW_PART.items()]
    d += [("TK_C_" + k, v) for k, v in C.items()]
    d += [("TK_M_COLOR_LBL", M_COLOR_LBL), ("TK_M_CFG0", M_CFG0), ("TK_A_COLOUR0", A_COLOUR0), ("TK_A_RESET_DEFAULTS", A_RESET_DEF),
          ("TK_A_RESET_PEAKS", A_RESET_PEAKS), ("TK_A_CHANGE0", A_CHANGE0)]
    s = ("/* trackowl_k_layout.h - GENERATED by build/trackowl_k_gen.py; do not edit by hand.\n"
         " * Track Owl menu page (design K), picture set revision 2: lit base + dim cover per gauge.\n"
         " *   arc     base TK_ARC_BASE + colour, or TK_ARC_RED / TK_ARC_DARK; cover TK_ARC_COVER + step\n"
         " *           (step = rpm / 200, 0..TK_ARC_DIV; TK_ARC_DIV = nothing covered)\n"
         " *   speed   three slots TK_DIGIT_W wide, each TK_DIGIT_BASE + digit, TK_DIGIT_DASH or TK_DIGIT_BLANK; a number of\n"
         " *           n digits starts at x = TK_SPEED_CX - n * TK_DIGIT_W / 2\n"
         " *   boost   base TK_BOOST_BASE + colour; left cover TK_BOOST_LEFT + min(step, ZERO); right cover\n"
         " *           TK_BOOST_RIGHT + max(step, ZERO) - ZERO (step 0..80 = -10.0..30.0 psi)\n"
         " *   rows    name TK_NAME_BASE + id; bar base TK_FILL_BASE + colour row (0..5 frame, COLD, HOT); bar cover\n"
         " *           TK_FILL_COVER + step (0..50); marks TK_MARKS_BASE + id if bit id of TK_MARKS_MASK, else TK_MARKS_NONE\n"
         " * Row k model: TK_M_ROW0 + k * TK_M_ROW_STEP + TK_M_ROW_<part>; speed slot i: TK_M_DIG0 + i, TK_C_DIG0 + i. */\n"
         "#ifndef TRACKOWL_K_LAYOUT_H\n#define TRACKOWL_K_LAYOUT_H\n")
    s += "".join("#define %-22s %du\n" % (n, v) if n == "TK_MARKS_MASK" else "#define %-22s %d\n" % (n, v) for n, v in d)
    s += "static const unsigned char TK_DEFAULT_ROWS[6] = {%s};   /* OIL TEMP, COOLANT, TRANS | OIL PRESS, AFR, INTAKE */\n" % ", ".join(map(str, DEFAULT_ROWS))
    s += "#endif\n"
    io.open(OUT_H, "w", encoding="utf-8", newline="\n").write(s)

if __name__ == "__main__":
    check_ov_against_c()
    pics, raw, dw = build_pictures()
    n_main = build_xml(dw); build_header(dw)
    fam = [("arc base", [ID_ARC + c for c in range(6)] + [ID_ARC_RED, ID_ARC_DARK]), ("arc cover", range(ID_ARC_COVER, ID_ARC_COVER + ARC_DIV + 1)),
           ("digits", range(ID_DIGIT, ID_BLANK + 1)), ("boost base", range(ID_BOOST, ID_BOOST + 6)),
           ("boost left", range(ID_BLEFT, ID_BLEFT + BST_ZERO + 1)), ("boost right", range(ID_BRIGHT, ID_BRIGHT + BST_STEPS - BST_ZERO)),
           ("peak", [ID_PEAK]), ("names", range(ID_NAME, ID_NAME + OV_COUNT)), ("bar base", range(ID_FBASE, ID_FBASE + 8)),
           ("bar cover", range(ID_FCOVER, ID_FCOVER + FILL_STEPS)), ("marks", [ID_MARKS + i for i in MARKED] + [ID_MARKS_NONE]), ("logo", [ID_LOGO])]
    for n, ids in fam:
        ids = list(ids)
        print("  %-12s %4d pictures %8d bytes" % (n, len(ids), sum(len(raw[i]) for i in ids)))
    big = max((im.size[0] * im.size[1] * 4, i) for i, im in pics.items())
    print("pictures: %d   zip: %d bytes   largest decoded: %d bytes (id %d)   digit slot width %d" % (len(raw), os.path.getsize(OUT_ZIP), big[0], big[1], dw))
    print("main-page components: %d" % n_main)
