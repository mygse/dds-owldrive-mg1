#!/usr/bin/env python3
"""Helper of test_fs_font_host.sh.
  texts <lang> <file>             writes every text of tools/lang/texts.json (this language) in the one-byte code
  captions <lang> <file>          writes the lines of a sample sheet: alphabet, digits and signs, ten real captions
  check <lang> <dump> <texts>     compares the dump of fs_font_main.c with Python's code pages and with the font files"""
import hashlib, json, re, sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import fs_font_gen as G

ROOT = G.HERE.parent.parent
EN_SHA = "4282239331b27ac9124eff2440c26d0be6480f24dd4c8e865ef4b94da6fdc010"      # fs_font_data.c of v2.41 / package 35
ALPHA = {"en": ("ABCDEFGHIJKLMNOPQRSTUVWXYZ", "abcdefghijklmnopqrstuvwxyz"),
         "tr": ("ABCÇDEFGĞHIİJKLMNOÖPRSŞTUÜVYZ", "abcçdefgğhıijklmnoöprsştuüvyz"),
         "ru": ("АБВГДЕЁЖЗИЙКЛМНОПРСТУФХЦЧШЩЪЫЬЭЮЯ", "абвгдеёжзийклмнопрстуфхцчшщъыьэюя")}


def texts():
    return json.loads((ROOT / "tools/lang/texts.json").read_text(encoding="utf-8"))["texts"]


def lines(lang):
    return [l for t in texts() for l in str(t.get(lang) or "").replace("\\n", "\n").split("\n")
            if l and all(c in G.chars(lang) for c in l) and len(l) < 250]


def captions(lang):
    """the same ten texts for the three languages: short full-screen texts that together show the most letters"""
    pool = [t for t in texts() if t["kind"] == "full screen" and not t["keep_english"] and "%" not in t["en"] + t["tr"] + t["ru"]
            and 8 <= len(t["ru"]) <= 40 and "\n" not in t["en"] + t["tr"] + t["ru"] and not t["en"].startswith("#")]
    seen, pick = set(), []
    while len(pick) < 10:
        t = max(pool, key=lambda t: (len({(l, c) for l in ("tr", "ru") for c in t[l] if ord(c) > 127} - seen), -len(t["ru"]), t["id"]))
        pick.append(t); pool.remove(t)
        seen |= {(l, c) for l in ("tr", "ru") for c in t[l]}
    signs = "0123456789 .,:;!?%+-=/()[]<>#&*'\" ° · " + {"en": "", "tr": "", "ru": "« » №"}[lang]
    print("captions:", " ".join(t["id"] for t in pick))
    return [ALPHA[lang][0], ALPHA[lang][1], signs] + [t[lang] for t in pick]


def check(lang, dump, tfile):
    cp, bad, n = G.CODEPAGE[lang], [], 0
    def ok(cond, what):
        nonlocal n
        n += 1
        if not cond: bad.append(what)
    need = G.CHARS + {"en": [], "tr": list("çÇğĞıİöÖşŞüÜ"), "ru": list(ALPHA["ru"][0] + ALPHA["ru"][1] + "«»№")}[lang]
    ok(set(need) == set(G.chars(lang)), "character list")
    want = {c.encode(cp)[0]: c for c in need}
    ok(len(want) == len(need), "two characters on one byte")
    src = (G.HERE / G.FILES[lang]).read_text(encoding="ascii")
    ok(hashlib.sha256((G.HERE / G.FILES["en"]).read_bytes()).hexdigest() == EN_SHA, "English font data changed")
    alen = {int(s): d.count(",") for s, d in re.findall(r"fs_a(\d+)\[\] = \{\n(.*?)\};", src, re.S)}
    glen = {int(s): d.count("{") for s, d in re.findall(r"fs_g(\d+)\[\] = \{\n(.*?)\n\};", src, re.S)}
    ok(sorted(alen) == G.SIZES and set(glen.values()) == {len(need)}, "tables per size")
    en = {}
    if lang != "en":                                    # the 97 shared glyphs: same numbers and same pixels as English
        esrc = (G.HERE / G.FILES["en"]).read_text(encoding="ascii")
        for z in G.SIZES:
            for tag in ("a", "g"):
                pat = r"fs_%s%d\[\] = \{\n(.*?)\};" % (tag, z)
                e, l = (re.search(pat, x, re.S).group(1).replace("\n", "").rstrip(",") for x in (esrc, src))
                ok(l.startswith(e + ","), "size %d: English part of fs_%s differs" % (z, tag))
    font = {z: dict(zip(G.chars(lang), G.atlas(lang, z)[2])) for z in G.SIZES}          # metrics straight from the font files
    pix = {z: G.atlas(lang, z) for z in G.SIZES}
    # the numbers the generator wrote into the data file
    gen = {int(z): [tuple(map(int, g.split(","))) for g in re.findall(r"\{([^}]*)\}", d)]
           for z, d in re.findall(r"fs_g(\d+)\[\] = \{\n(.*?)\n\};", src, re.S)}
    order = {ch: i for i, ch in enumerate(G.chars(lang))}
    cyr = G.cyr_bytes()

    def half(z, ch, a):
        """the exact width lies on a half pixel, where Pillow versions round differently: one pixel either way is right"""
        f = G.ImageFont.truetype(G.io.BytesIO(cyr) if lang == "ru" and ch in G.CYRILLIC else str(G.TTF), z)
        return abs(f.getlength(ch) - a) < 0.6
    adv, idx, worst = {}, {}, 0
    for row in open(dump, encoding="ascii"):
        f = row.split()
        if f[0] == "G":
            z, c, k, off, w, h, xo, yo, a, asc, hgt = map(int, f[1:12])
            adv[z, c] = a; idx[c] = k
            if c not in want:
                ok(k == G.MISSING, "byte %d has a glyph but no letter" % c); continue
            ch = want[c]; name = "size %d byte %d %r" % (z, c, ch)
            ok(k != G.MISSING or ch == "?", name + ": no glyph")
            ok(a > 0 and k < glen[z] and off >= 0 and off + w * h <= alen[z], name + ": metrics")
            ok(ch == " " or (w > 0 and h > 0 and w <= 2 * z and yo + h <= hgt + 2 and yo >= -z // 3 and set(f[12]) != {"0"}), name + ": empty or misplaced")
            ok((k, off, w, h, xo, yo, a) == (k,) + gen[z][k], name + ": not the generated numbers")
            ok((w, h, xo, yo) == font[z][ch][1:5] and (a == font[z][ch][5] or half(z, ch, a)),
               name + ": metrics %s, font file %s" % ((w, h, xo, yo, a), font[z][ch][1:]))
            if ch != " " and (w, h) == font[z][ch][1:3]:  # the picture is this letter (other Pillow versions: small differences)
                o = font[z][ch][0]; ref = pix[z][3][o:o + w * h]; got = bytes.fromhex(f[12])
                d = sum(abs(p - q) for p, q in zip(ref, got)) / (w * h); worst = max(worst, d)
                ok(d < 12, name + ": other picture (mean difference %.1f)" % d)
        elif f[0] == "U":
            c, u = int(f[1]), int(f[2]); up, lo = ALPHA[lang]
            exp = c
            if c < 128 and chr(c) in ALPHA["en"][1]: exp = ord(chr(c).upper())
            if c in want and want[c] in lo: exp = up[lo.index(want[c])].encode(cp)[0]
            if c in want or c < 128: ok(u == exp, "upper(%d) = %d, expected %d" % (c, u, exp))
        elif f[0] == "W":
            if int(f[1]) == 0: tx = open(tfile, "rb").read().split(b"\n")
            t = tx[int(f[1])].decode(cp)
            ok([int(v) for v in f[2:]] == [sum(gen[z][order[ch]][5] for ch in t) for z in G.SIZES], "width of %r" % t)
    ok(len(adv) == 255 * len(G.SIZES), "dump incomplete")
    if lang == "ru":
        for z in G.SIZES:                               # capitals of both fonts equally tall, on one baseline
            a, b = font[z]["H"], font[z]["Н"]
            ok(abs(a[2] - b[2]) <= 1 and abs(a[4] + a[2] - b[4] - b[2]) <= 1, "size %d: H is %s, Cyrillic H is %s" % (z, a, b))
    for b in bad[:20]: print("  FAIL:", b)
    print("%s: %d glyphs, %d texts measured, largest mean pixel difference %.1f of 255; %d/%d checks passed" % (
        lang, len(need), len(lines(lang)), worst, n - len(bad), n))
    return not bad


if __name__ == "__main__":
    what, lang = sys.argv[1:3]
    if what == "check":
        sys.exit(0 if check(lang, *sys.argv[3:5]) else 1)
    data = lines(lang) if what == "texts" else captions(lang)
    open(sys.argv[3], "wb").write(b"\n".join(l.encode(G.CODEPAGE[lang]) for l in data) + b"\n")
