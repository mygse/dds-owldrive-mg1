#!/usr/bin/env python3
"""Makes the localised copy of the C / C++ sources: build/lang_out/<lang>/src and /fs (stage 2a of the language builds, 2026-12-28).

  python build/lang_build.py tr | ru | all [--table FILE] [--out DIR] [--quiet]

Every string literal listed in build/lang/<lang>.json (made by build/lang/make_tables.py) is replaced; nothing else changes, and the
English sources are only read. Bytes above 127 are written as C escapes, so the copy stays readable by every compiler.
The step REFUSES (exit 1, nothing is written) when
  COUNT        a listed literal stands in the source more or less often than expected
  UNLISTED     a literal with letters is in the source but not in the table
  PLACEHOLDER  the printf placeholders differ in number or kind (another order only with numbered arguments)
  GLYPH        a letter has no glyph in the font of this language
  BUFFER       a text is longer than the buffer that takes it (47 bytes in a message to the drawing program)
  WIDTH        a full-screen text is wider than its place, measured with the font data the drawing program uses
  KEEP         a text that stays English would change (capitals of a name are allowed)
  FORMAT       a printf format would get a byte above 127, or numbered arguments, where our own formatter (owl_lang.h) is not used"""
import argparse, json, os, re, shutil, sys
sys.stdout.reconfigure(encoding="utf-8")
B = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, B + "/lang")
import owl_lex as L, extra as X
SPEC = re.compile(r"%(\d+\$)?([-+0]*)(\d*)(\.\d+)?(l*)([a-zA-Z])")
FMT = {"snprintf": 2, "sprintf": 1, "PUT": 1, "hsfz_emit": 3, "add": 1, "fprintf": 1}          # position of the format
SKIPDIR = re.compile(r"\.pre_|\.tapes_|\.tiles_|\.bak")


class Font:
    """glyph map and advances out of the data file that is compiled into the drawing program"""
    def __init__(self, lang):
        s = open(B + "/fs/fs_font_data_%s.c" % lang, encoding="ascii").read()
        self.map = [int(v) for v in re.search(r"fs_font_map_\w+\[256\] = \{(.*?)\};", s, re.S).group(1).replace("\n", "").strip(",").split(",")]
        self.adv = {int(z): [int(g.split(",")[-1]) for g in re.findall(r"\{([^}]*)\}", d)] for z, d in re.findall(r"fs_g(\d+)\[\] = \{\n(.*?)\n\};", s, re.S)}
        self.missing = self.map[0]
    def has(self, byte): return byte == 63 or self.map[byte] != self.missing
    def width(self, raw, size):
        z = min(self.adv, key=lambda v: abs(v - size)); return sum(self.adv[z][self.map[c]] for c in raw)


def specs(t):
    """[(number, kind)] of the placeholders; number = 1.. as printf would take them"""
    out, nxt = [], 0
    for m in SPEC.finditer(t.replace("%%", "\1\1")):
        if m.group(1): out.append((int(m.group(1)[:-1]), m.group(5) + m.group(6)))
        else: nxt += 1; out.append((nxt, m.group(5) + m.group(6)))
    return out


def escape(raw):
    o = []
    for c in raw:
        ch = chr(c)
        o.append({'"': '\\"', "\\": "\\\\", "\n": "\\n", "\t": "\\t"}.get(ch) or (ch if 32 <= c < 127 else "\\%03o" % c))
    return "".join(o)


def split_args(src, open_):
    """texts and offsets of the arguments of the call whose bracket opens at open_"""
    s = L.blank(src); d, a, out, i = 0, open_ + 1, [], open_
    while i < len(s):
        c = s[i]
        if c in "([{": d += 1
        elif c in ")]}":
            d -= 1
            if not d: out.append((a, i)); return out
        elif c == "," and d == 1: out.append((a, i)); a = i + 1
        i += 1
    return out


class File:
    def __init__(self, name, src, new):
        self.name, self.src, self.new = name, src, new          # new = {literal start: (english bytes, localised bytes)}
        self.lits = L.literals(src)
        self.s = L.blank(src)
    def within(self, a, b): return [(p, e) for p, e, _, _ in self.lits if a <= p < b]
    def line(self, p): return self.src.count("\n", 0, p) + 1


class Lens:
    """longest possible text of an expression, English and localised"""
    HEAD = r"(?:static\s+)?(?:inline\s+)?const\s+char\s*\*\s*%s\s*\("
    def __init__(self, files): self.files = files
    def group(self, f, name):
        """literals of a table (name[..] = {..}) or of a function that returns a text"""
        for g in [f] + [self.files[n] for n in ("src/health_units.h", "src/tuning_rows.h", "src/trackdial_tables.c", "src/dyno_rec.c", "src/dyno_app.c") if n in self.files]:
            m = re.search(r"\b%s\s*((\[[^\]]*\])+\s*=\s*)\{" % name, g.s) or re.search(self.HEAD % name + r"[^;{]*\)\s*\{", g.s)
            if m:
                a = m.end() - 1; d = 0
                for i in range(a, len(g.s)):
                    d += (g.s[i] == "{") - (g.s[i] == "}")
                    if not d: return g, g.within(a, i)
        return None
    def fmt(self, raw, args=None, digits=None):
        """length of a format with its arguments; args = [(english, localised)] lengths of the strings, or None"""
        t = raw.decode("latin-1").replace("%%", "\1"); k = [0, 0]; nxt = 0; n = [len(SPEC.sub("", t))] * 2
        for m in SPEC.finditer(t):
            num = int(m.group(1)[:-1]) if m.group(1) else nxt + 1; nxt += 0 if m.group(1) else 1
            c = m.group(6); w = int(m.group(3) or 0)
            if c == "s": v = args[num - 1] if args and num - 1 < len(args) and args[num - 1] else (8, 8)
            elif c in "xX": v = (max(w, 2),) * 2
            elif c == "c": v = (1, 1)
            elif digits and nxt - 1 < len(digits) and digits[nxt - 1]: v = (digits[nxt - 1],) * 2
            else: v = (max(w, 5 if "l" in m.group(5) else 4 if not m.group(2) else w),) * 2
            for i in (0, 1): n[i] += max(w, v[i])
        return tuple(n)
    def expr(self, f, a, b, deep=0):
        """(english, localised) bytes of the longest text the expression can give, or None"""
        e = f.s[a:b].strip(); best = [0, 0]; found = False
        for p, _ in f.within(a, b):
            en, tr = f.new.get(p) or (L.unescape(f.src[p + 1:f.src.index('"', p + 1)]).encode("latin-1"),) * 2 if p in f.new else (self.raw(f, p),) * 2
            best = [max(best[0], self.fmt(en)[0]), max(best[1], self.fmt(tr)[1])]; found = True
        if re.search(r"\bOWL_(DOT|DEG)\b", e): best = [max(1, v + (1 if found else 0)) for v in best]; found = True
        if deep < 3:
            for m in re.finditer(r"\b([A-Za-z_]\w*)\s*[\[(]", e):
                if m.group(1) in ("OWL_N", "sizeof", "strcmp"): continue
                g = self.group(f, m.group(1))
                if g:
                    for p, _ in g[1]:
                        en, tr = g[0].new.get(p) or (self.raw(g[0], p),) * 2
                        best = [max(best[0], self.fmt(en)[0]), max(best[1], self.fmt(tr)[1])]; found = True
        return tuple(best) if found else None
    @staticmethod
    def raw(f, p):
        m = L.TOK.match(f.src, p); return L.unescape(m.group(0)[1:-1]).encode("latin-1")


def capacity(f, open_, name, args):
    """bytes the destination of the call holds with the closing zero; None = no fixed buffer here, a string = unknown buffer"""
    if name in ("PUT", "word"): return 48
    if name == "hint": return 48
    if name == "cpy": return 48
    if name not in ("snprintf", "sprintf", "strcpy", "strncpy", "strcat"): return None
    if name in ("snprintf", "strncpy"):
        a, b = args[1 if name == "snprintf" else 2]; e = f.s[a:b].strip()
        if re.match(r"\d+$", e): return int(e)
        if "FS_SLEN" in e: return 48
        m = re.match(r"sizeof\s*\(?\s*([\w.>\-\[\]]+)", e)
        if not m:
            return None if e in ("n", "cap") or "cap" in e else e
        var = re.split(r"\.|->", m.group(1))[-1]
        if "sizeof b - q" in e or "- p" in e or "strlen" in e or "- len" in e: pass
    else:
        a, b = args[0]; var = re.split(r"\.|->", re.sub(r"\[.*?\]", "", f.s[a:b].strip()))[-1]
        k = (f.name, var, "in")
        if "FS_SLEN" in f.s[a:b] or re.search(r"st->s\[|st\.s\[", f.s[a:b]): return 48
    var = re.sub(r"\[.*", "", var)
    head = f.s[:open_]; hits = list(re.finditer(r"\bchar\b[^;(){}]*?\b%s((?:\[[^\]]*\])+)" % re.escape(var), head)) or list(re.finditer(r"\bchar\b[^;(){}]*?\b%s((?:\[[^\]]*\])+)" % re.escape(var), f.s))
    par = list(re.finditer(r"(\w+)\s*\(([^(){};]*\bchar\s*\*\s*%s\b[^(){};]*)\)\s*\{" % re.escape(var), head))
    if par and (not hits or hits[-1].start() > open_ or par[-1].start() > hits[-1].start()):
        return X.HELPER_BUFFERS.get((f.name, par[-1].group(1)), "buffer of %s()" % par[-1].group(1))
    if not hits: return X.HELPER_BUFFERS.get((f.name, var), "buffer %s" % var)
    dim = re.findall(r"\[([^\]]*)\]", hits[-1].group(1))[-1].strip()
    return int(dim) if dim.isdigit() else 48 if dim == "FS_SLEN" else X.HELPER_BUFFERS.get((f.name, dim), "size %s" % dim)


SAMPLE = {"SIDE": {"tr": "Sağ", "ru": "Правая"}, "OWL_DOT": "·", "OWL_DEG": "°"}
def sample(t, exprs, lang):
    t = t.replace("%%", "\1"); k = [0]
    def one(m):
        num = int(m.group(1)[:-1]) if m.group(1) else k[0] + 1; k[0] += 0 if m.group(1) else 1
        c = m.group(6); e = exprs[num - 1] if exprs and num - 1 < len(exprs) else ""
        if c == "s":
            for key, v in SAMPLE.items():
                if key in e: return v[lang] if isinstance(v, dict) else v
            return "DSC"
        if c in "xX": return "22"
        if c == "c": return "P"
        return "+1" if "+" in m.group(2) else "12"
    return SPEC.sub(one, t).replace("\1", "%")


def build(lang, table, out, quiet):
    T = json.load(open(table, encoding="utf-8")); bad = []; font = Font(lang); cp = T["codepage"]
    texts = {r["id"]: r for r in json.load(open(B + "/../work/app_i18n/texts.json", encoding="utf-8"))["texts"]} if os.path.exists(B + "/../work/app_i18n/texts.json") else {}
    files, made, warn = {}, {}, []
    no = lambda what, i, f, line, msg: bad.append("%s %s %s:%s: %s" % (what, "/".join(sorted(set(i))) if isinstance(i, list) else i, f, line, msg))
    n_rep = 0
    for f, F in T["files"].items():
        src = L.read(B + "/" + f); places = {}
        for a, b, line, body in L.literals(src): places.setdefault(body, []).append((a, b, line))
        known = {e["en"]: e for e in F["texts"] + F["not_on_screen"]}; new = {}; edits = []
        for body, at in places.items():
            if body not in known and re.search("[A-Za-z]", SPEC.sub("", L.unescape(body).replace("%%", ""))):
                no("UNLISTED", "-", f, at[0][2], "text %r is not in the table" % body)
        for e in F["texts"] + F["not_on_screen"]:
            at = places.get(e["en"], [])
            if len(at) != e["expect"]:
                no("COUNT", e.get("id", "-"), f, "/".join(map(str, e["lines"])), "%r stands %d times in the source, expected %d" % (e["en"], len(at), e["expect"])); continue
            if "id" not in e: continue
            tl = e.get("texts") or [e.get("text")] * len(at); en = L.unescape(e["en"]); ids = e["id"] if isinstance(e["id"], list) else [e["id"]] * len(at)
            if e.get("keep"):
                if lang == "tr" and "i" in en:
                    for a, _, line in at:
                        if any(c[0] in ("frame", "fs_page_frame", "dy_frame", "dy_runpage") for c in L.calls(src, a)):
                            no("KEEP", e["id"], f, line, "%r passes upper(), which makes a dotted capital I of it: list it under CAPS in lang/extra.py" % en)
                if any(t is not None and t != en for t in tl): no("KEEP", e["id"], f, at[0][2], "%r stays English, the table changes it" % en)
                continue
            for i, t in enumerate(tl):
                a, b, line = at[i]; tid = ids[i]; r = texts.get(tid)
                if t is None: no("KEEP", tid, f, line, "no translation in the table"); continue
                if r and r["keep_english"] and t.strip(" ") not in (r["en"].replace("\\n", "\n"), r["en"].replace("\\n", "\n").upper()) and norm_en(r) == en.strip(" "):
                    no("KEEP", tid, f, line, "%r stays English, the table has %r" % (en, t))
                if sorted(specs(en)) != sorted(specs(t)) or (not re.search(r"%\d+\$", t) and [k for _, k in specs(en)] != [k for _, k in specs(t)]):
                    no("PLACEHOLDER", tid, f, line, "%r has %s, %r has %s" % (en, [k for _, k in specs(en)], t, [k for _, k in specs(t)]))
                try: one = t.encode(cp)
                except UnicodeEncodeError as x: no("GLYPH", tid, f, line, "%r: %r is not in %s" % (t, t[x.start], cp)); continue
                miss = sorted({one[k:k + 1].decode(cp) for k in range(len(one)) if one[k] not in (10,) and not font.has(one[k])})
                if miss: no("GLYPH", tid, f, line, "%r: no glyph for %s" % (t, " ".join(map(repr, miss))))
                raw = one if F["encoding"] == cp else t.encode("utf-8")
                calls = [c for c in L.calls(src, a) if c[0] and c[0] not in ("OWL_N",)]
                fm = next(((n, k, p) for n, k, p in calls if n in FMT), None)
                isfmt = fm and fm[1] == FMT[fm[0]]
                if not isfmt and specs(en) and any(k in "duscxX" for _, k in specs(en)): isfmt = True; fm = fm or ("?", 0, a)
                if isfmt:
                    if re.sub(SPEC, "", t.replace("%%", "")).count("%"): no("PLACEHOLDER", tid, f, line, "single %% in the format %r" % t)
                    if t.count("%%") != en.count("%%"): no("PLACEHOLDER", tid, f, line, "%%%% differs in %r" % t)
                    if (any(c > 127 for c in raw) or re.search(r"%\d+\$", t)) and not own_formatter(f, src, a, fm[0]):
                        no("FORMAT", tid, f, line, "%r is a printf format with letters above 127, but %s does not go through owl_lang.h" % (t, fm[0]))
                if e.get("space") and i in e.get("space_at", range(len(at))) and F["encoding"] == cp:
                    room, size, nl = e["space"]
                    exprs = [src[x:y] for x, y in split_args(src, fm[2])[FMT.get(fm[0], 0) + 1:]] if isfmt and fm[0] in FMT else []
                    w = max(font.width(p.encode(cp), size) for p in sample(t, exprs, lang).split("\n"))
                    if w > room * nl and (f, en.strip()) not in X.WIDTH_OK: no("WIDTH", tid, f, line, "%r is %d px wide at size %d, its place has %d px" % (t, w, size, room * nl))
                new[a] = (en.encode("latin-1"), raw); edits.append((a, b, '"' + escape(raw) + '"')); n_rep += 1
        files[f] = File(f, src, new); made[f] = (src, edits)
    # buffers, over whole calls: format + arguments
    lens = Lens(files)
    for f, F in files.items():
        seen = set()
        for m in re.finditer(r"\b(snprintf|sprintf|strcpy|strncpy|strcat|PUT|word|hint|cpy)\s*\(", F.s):
            name, o = m.group(1), m.end() - 1; args = split_args(F.src, o)
            if len(args) < 2 or re.search(r"(#define|static|void|int)[^\n;]*$", F.s[F.s.rfind("\n", 0, m.start()) + 1:m.start()]) and name in ("PUT", "word", "hint", "cpy") and F.s[F.s.rfind("\n", 0, m.start()) + 1:m.start()].count("{") == 0: continue
            fi = FMT.get(name, 1); ln = None
            if name in FMT:
                strs = [lens.expr(F, a, b) for a, b in args[fi + 1:]]; ln = [0, 0]
                for p, _ in F.within(*args[fi]):
                    en, tr = F.new.get(p) or (lens.raw(F, p),) * 2; dg = X.DIGITS.get(en.decode("latin-1").strip(" ")); ln = [max(ln[0], lens.fmt(en, strs, dg)[0]), max(ln[1], lens.fmt(tr, strs, dg)[1])]
            else: ln = lens.expr(F, *args[1])
            if not ln: continue
            cap = capacity(F, o, name, args)
            if os.environ.get("LANG_BUILD_TRACE"): print("CALL %s:%d cap=%s en=%d loc=%d %s" % (f, F.line(o), cap, ln[0], ln[1], " ".join(F.src[m.start():args[-1][1] + 1].split())[:110]))
            if ln[1] <= ln[0]: continue
            if cap is None: continue
            key = (f, " ".join(F.src[m.start():args[-1][1] + 1].split())[:80])
            if isinstance(cap, str): no("BUFFER", "-", f, F.line(o), "size unknown (%s): add it to HELPER_BUFFERS in lang/extra.py" % cap)
            elif ln[1] + 1 > cap and ln[0] + 1 <= cap or ln[1] + 1 > cap and name in ("sprintf", "strcpy"):
                who = sorted({i for e in T["files"][f]["texts"] if not e.get("keep") for i in (e["id"] if isinstance(e["id"], list) else [e["id"]]) if any(o < p < args[-1][1] and L.TOK.match(F.src, p).group(0)[1:-1] == e["en"] for p in F.new)})
                no("BUFFER", who or "-", f, F.line(o), "%s gets up to %d bytes, holds %d (English: %d)" % (key[1], ln[1], cap - 1, ln[0]))
            elif ln[1] + 1 > cap: warn.append("%s:%d: %s: English is cut as well (%d / %d of %d)" % (f, F.line(o), key[1], ln[0], ln[1], cap - 1))
    for f, (cap, k) in X.RESULTS.items():
        F = files[f]; m = max((lens.fmt(F.new.get(p) and F.new[p][1] or lens.raw(F, p), [(20, 20)] * 4)[1], p) for p, _, _, _ in F.lits)
        if k * m[0] + 1 > cap: no("BUFFER", "-", f, F.line(m[1]), "%d texts of %d bytes, the plugin's buffer holds %d" % (k, m[0], cap - 1))
    for w in warn if not quiet else []: print("NOTE", w)
    if bad:
        for b in bad: print("REFUSED", b)
        print("lang_build %s: REFUSED, %d problems, nothing written" % (lang, len(bad))); return False
    for d in ("src", "fs"): shutil.rmtree(out + "/" + d, ignore_errors=True)
    n = n_wide = 0
    for d in ("src", "src/most", "fs"):
        os.makedirs(out + "/" + d, exist_ok=True)
        for x in sorted(os.listdir(B + "/" + d)):
            p = d + "/" + x
            if os.path.isdir(B + "/" + p) or SKIPDIR.search(x) or not x.endswith((".c", ".cpp", ".h", ".sh")): continue
            if p in made:
                src, edits = made[p]
                for a, b, t in sorted(edits, reverse=True): src = src[:a] + t + src[b:]
                src, k = wide(p, src); n_wide += k
                with open(out + "/" + p, "w", encoding="latin-1", newline="") as g: g.write(src)
            else: shutil.copyfile(B + "/" + p, out + "/" + p)
            n += 1
    print("lang_build %s: OK, %d places replaced in %d files, %d menu calls with 16-bit letters, %d files in %s" % (lang, n_rep, sum(1 for s, e in made.values() if e), n_wide, n, os.path.relpath(out, B)))
    return True


def wide(f, src):
    """menu texts go to BMW as 16-bit letters: updateModel(m, bmw::BasicString<char>(t)) -> owl_update(app, m, t), see src/owl_menu.h"""
    pat = re.compile(r"(?:(\w+)->)?\bupdateModel\s*\(")
    out, i = [], 0
    for m in pat.finditer(src):
        o = m.end() - 1; args = split_args(src, o)
        if len(args) != 2: continue
        t = src[args[1][0]:args[1][1]].strip(); k = re.match(r"bmw::BasicString<char>\s*\(", t)
        if not k: continue
        end = src.index(")", args[1][1]); assert t.endswith(")"), (f, t)
        out.append(src[i:m.start()] + "owl_update(%s, %s, %s)" % (m.group(1) or "this", src[args[0][0]:args[0][1]].strip(), t[k.end():-1])); i = end + 1
    if not out: return src, 0
    s = "".join(out) + src[i:]
    s, n = re.subn(r'(#include "plugin_factory\.h"[^\n]*\n)', r'\1#include "owl_menu.h"\n', s, count=1)
    if n != 1 or re.search(r"updateModel[^;\n]*BasicString<char>", s): raise SystemExit("REFUSED WIDE %s: a menu text still goes to BMW byte by byte" % f)
    return s, len(out)


def norm_en(r): return r["en"].replace("\\n", "\n").strip(" ")
def own_formatter(f, src, pos, name):
    """the call that formats this text uses owl_fmt when OWL_LANG is not 0"""
    if name == "hsfz_emit": f = "src/hsfz_core.c"; src = L.read(B + "/" + f); pos = src.index("vsnprintf")
    inc = [m.group(1) for m in re.finditer(r'^\s*#\s*include\s+(["<][^">]+)', src[:pos], re.M)]
    at = [i for i, h in enumerate(inc) if h.endswith("owl_lang.h")]
    return bool(at) and not any(h[0] == "<" for h in inc[at[0] + 1:])            # a system header behind it could bring the library's back


if __name__ == "__main__":
    ap = argparse.ArgumentParser(); ap.add_argument("lang", choices=("tr", "ru", "all")); ap.add_argument("--table"); ap.add_argument("--out"); ap.add_argument("--quiet", action="store_true")
    a = ap.parse_args(); ok = True
    for k in ("tr", "ru") if a.lang == "all" else (a.lang,):
        ok &= build(k, a.table or B + "/lang/%s.json" % k, a.out or B + "/lang_out/" + k, a.quiet)
    sys.exit(0 if ok else 1)
