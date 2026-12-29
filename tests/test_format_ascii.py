#!/usr/bin/env python3
"""No byte above 127 in a printf format of a head-unit program (2026-12-28): the head unit's printf stops there, so a line such as
"Gear 3 <dot> 5.2 s" is cut behind the dot on the car while every PC test shows it whole.

Usage: test_format_ascii.py [--self-test] file...
What it follows: every call of the printf family; every macro and function in the given files that hands a format on (PUT, add, hsfz_emit ...,
found by themselves); all literals of the format argument (also ?: and joined ones); macros and variables / arrays / functions with
literals that are named in it. What it cannot see: a format that arrives through a parameter of another kind of function, a struct field or a file.
"""
import re, sys

FAMILY = {"printf": 0, "fprintf": 1, "sprintf": 1, "snprintf": 2, "vprintf": 0, "vfprintf": 1, "vsprintf": 1, "vsnprintf": 2, "asprintf": 1, "syslog": 1}
OWN = {"owl_fmt", "owl_vfmt", "owl_sfmt"}      # our own formatter takes any byte
KEY = {"const", "char", "static", "int", "sizeof", "if", "return", "unsigned", "long", "short", "void", "struct", "else", "for", "while"}


def blank(src):
    """comments -> spaces (line numbers stay); returns text and the literals [(start, end, bytes)]"""
    out, lits, i, n = list(src), [], 0, len(src)
    while i < n:
        if src.startswith("//", i):
            while i < n and src[i] != "\n": out[i] = " "; i += 1
        elif src.startswith("/*", i):
            j = src.find("*/", i + 2); j = n if j < 0 else j + 2
            for k in range(i, j):
                if src[k] != "\n": out[k] = " "
            i = j
        elif src[i] in "\"'":
            q, j = src[i], i + 1
            while j < n and src[j] != q and src[j] != "\n": j += 2 if src[j] == "\\" else 1
            if q == '"': lits.append((i, j + 1, src[i + 1:j]))
            for k in range(i + 1, min(j, n)): out[k] = "_" if src[k] != "\n" else "\n"
            i = j + 1
        else: i += 1
    return "".join(out), lits


def high(lit):
    if any(ord(c) > 127 for c in lit): return True
    for m in re.finditer(r"\\(x[0-9A-Fa-f]+|[0-7]{1,3}|u[0-9A-Fa-f]{4}|U[0-9A-Fa-f]{8}|.)", lit, re.S):
        e = m.group(1)
        if e[0] in "uU" and len(e) > 1: return True
        if e[0] == "x" and len(e) > 1 and int(e[1:], 16) > 127: return True
        if e[0] in "01234567" and int(e, 8) > 127: return True
    return False


def args(txt, p):
    """p = position behind the opening bracket -> [(start, end)] of the arguments"""
    res, d, s = [], 0, p
    for i in range(p, len(txt)):
        c = txt[i]
        if c in "([{": d += 1
        elif c in ")]}":
            if d == 0: res.append((s, i)); return res
            d -= 1
        elif c == "," and d == 0: res.append((s, i)); s = i + 1
    return res


def scan(files):
    F = {}
    for f, src in files.items():
        src = src.replace("\\\r\n", "  \n").replace("\\\n", " \n")       # joined macro lines
        F[f] = blank(src)
    joined = dict(FAMILY)
    # functions and macros that hand a format on
    for f, (t, _) in F.items():
        for m in re.finditer(r"\b(\w+)\s*\(([^()]*?)const\s+char\s*\*\s*(?:const\s+)?\w+\s*,\s*\.\.\.\s*\)", t):
            if m.group(1) not in OWN: joined[m.group(1)] = m.group(2).count(",")
        for m in re.finditer(r"\b(\w+)\s*\(([^()]*?)const\s+char\s*\*\s*\w+\s*,\s*va_list\b", t):
            if m.group(1) not in OWN: joined[m.group(1)] = m.group(2).count(",")
    for _ in range(3):
        for f, (t, _) in F.items():
            for m in re.finditer(r"^[ \t]*#[ \t]*define[ \t]+(\w+)\(([^)]*)\)([^\n]*)", t, re.M):
                par = [x.strip() for x in m.group(2).split(",")]
                for c in re.finditer(r"\b(\w+)\s*\(", m.group(3)):
                    if c.group(1) not in joined: continue
                    a = [m.group(3)[s:e].strip() for s, e in args(m.group(3), c.end())]; k = joined[c.group(1)]
                    if len(a) <= k: continue
                    if a[k] == "__VA_ARGS__" and par[-1] == "...": joined[m.group(1)] = len(par) - 1
                    elif a[k] in par: joined[m.group(1)] = par.index(a[k])
    # names that stand for literals: object macros (all files), variables / arrays / functions (same file)
    macros = {}
    def names_of(t, lits):
        d = {}
        for m in re.finditer(r"\bchar\b[^;(){}=]*?\b(\w+)\s*(?:\[[^\]]*\]\s*)*=\s*", t):
            e = t.find(";", m.end()); d.setdefault(m.group(1), []).append((m.end(), e))
        for m in re.finditer(r"[;{}\s](\w+)\s*=\s*(?==?[^=])", t):          # later assignments
            if m.group(1) in d: d[m.group(1)].append((m.end(), t.find(";", m.end())))
        for m in re.finditer(r"\bchar\s*\*\s*(\w+)\s*\([^;{}]*\)\s*\{", t):         # functions that give back a literal
            k, i = 1, m.end()
            while i < len(t) and k: k += {"{": 1, "}": -1}.get(t[i], 0); i += 1
            d.setdefault(m.group(1), []).append((m.end(), i))
        return d
    for f, (t, lits) in F.items():
        for m in re.finditer(r"^[ \t]*#[ \t]*define[ \t]+(\w+)(?:\([^)]*\))?[ \t]+([^\n]*)", t, re.M):
            macros.setdefault(m.group(1), []).append((f, m.start(2), m.end(2)))
    bad, seen, calls, followed = [], set(), 0, 0
    for f, (t, lits) in F.items():
        names = names_of(t, lits)
        def check(g, s, e, depth, line, call):
            nonlocal followed
            gt, gl = F[g]
            for a, b, x in gl:
                if a >= s and b <= e and high(x) and (f, line, x) not in seen: seen.add((f, line, x)); bad.append("%s:%d: %s format has a byte above 127: \"%s\"" % (f, line, call, x[:70]))
            if depth > 3: return
            for m in re.finditer(r"[A-Za-z_]\w*", gt[s:e]):
                w = m.group(0)
                if w in KEY or w in joined: continue
                for (h, u, v) in macros.get(w, []): followed += 1; check(h, u, v, depth + 1, line, call)
                if g == f:
                    for (u, v) in names.get(w, []): followed += 1; check(g, u, v, depth + 1, line, call)
        for m in re.finditer(r"\b(\w+)\s*\(", t):
            if m.group(1) not in joined: continue
            a = args(t, m.end()); k = joined[m.group(1)]
            if len(a) <= k: continue
            calls += 1
            # an index such as W[i] or a comparison can name other strings: they are followed too, which errs on the strict side
            check(f, a[k][0], a[k][1], 0, t.count("\n", 0, m.start()) + 1, m.group(1))
    return bad, calls, followed, sorted(set(joined) - set(FAMILY))


def self_test():
    H = "\\260"
    cases = [('void f(){ snprintf(t, 9, "%d ' + H + 'C", 1); }', 1), ('void f(){ snprintf(t, 9, "%d %sC", 1, "' + H + '"); }', 0),
             ('void f(){ sprintf(t, a ? "x" : "y\\xB7 %d", 1); }', 1), ('#define D "' + H + '"\nvoid f(){ sprintf(t, "%d" D, 1); }', 1),
             ('#define PUT(i, ...) snprintf(s[i], 48, __VA_ARGS__)\nvoid f(){ PUT(2, a ? "0.1' + H + '" : "0.2"); }', 1),
             ('#define PUT(i, ...) snprintf(s[i], 48, __VA_ARGS__)\nvoid f(){ PUT(2, "%s", "0.1' + H + '"); }', 0),
             ('void f(){ const char *m = "a' + H + '%d"; printf(m, 1); }', 1), ('static const char *const W[] = {"a", "b' + H + '"};\nvoid f(){ printf(W[i], 1); }', 1),
             ('static const char *w(int i) { return i ? "a" : "b' + H + '"; }\nvoid f(){ printf(w(1)); }', 1),
             ('void emit(char *o, const char *fmt, ...) { }\nvoid f(){ emit(o, "a' + H + '"); }', 1), ('/* printf("' + H + '") */ void f(){ strcpy(t, "' + H + '"); }', 0),
             ('void f(){ snprintf(t, 9, "a \xc2\xb7"); }', 1), ('void f(){ snprintf(t, 9, "a" "' + H + '"); }', 1), ('void f(){ owl_fmt(t, 9, "a' + H + '"); }', 0),
             ('void f(){ snprintf(t, 9, "a \\u00b7"); }', 1), ('void f(){ snprintf(t, 9, "\\033 \\\\267"); }', 0)]
    wrong = 0
    for i, (s, want) in enumerate(cases):
        got = len(scan({"case.c": s})[0])
        if (got > 0) != (want > 0): print("  FAIL self-test %d: %d found, want %d: %s" % (i, got, want, s)); wrong += 1
    print("  self-test: %d cases, %d wrong" % (len(cases), wrong))
    return wrong


if __name__ == "__main__":
    a = sys.argv[1:]; wrong = 0
    if "--self-test" in a: a.remove("--self-test"); wrong = self_test()
    bad, calls, followed, own = scan({f: open(f, encoding="latin-1", newline="").read() for f in a})
    for b in bad: print("  FAIL " + b)
    print("  %d files, %d calls with a format, %d names followed, formats handed on by: %s" % (len(a), calls, followed, ", ".join(own)))
    if len(a) and calls < 200: print("  FAIL only %d calls found: the scan does not see the sources" % calls); wrong += 1
    print("%d of %d calls have a byte above 127 in the format" % (len(bad), calls))
    print("test rc=%d" % (1 if bad or wrong else 0)); sys.exit(1 if bad or wrong else 0)
