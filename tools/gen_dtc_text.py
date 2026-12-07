#!/usr/bin/env python3
"""Build the fault-description files for Health Owl from an export of the user's OWN ISTA installation.

    1. export (32-bit PowerShell, ISTA's own SQLite library; see work/dtc/q.ps1) -> work/dtc/faults_raw.tsv
       columns: diagnostic address, variant name, code (decimal), English, Turkish, German title
    2. python build/gen_dtc_text.py [en|tr|de]      -> build/dtc_text/dtc_<AA>.txt   (AA = address, hex)

One file per control-unit address; lines "CCCCCC<TAB>text", sorted by code, plain ASCII. Where several unit variants
share an address the title of the preferred variant wins (PREFER: the G11/G30 platform units and the MG1 engine unit),
then the most common title among the others. For the engine unit only MG1 variants (dme8*) are taken.

THE TEXTS ARE BMW'S. The generated files are for the car user's own use and are NOT put into the shareable packages
(build_package.py leaves dtc_*.txt out); anyone with their own ISTA can generate them with this script.
"""
import collections
import io
import os
import sys
import unicodedata

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
RAW = os.path.join(ROOT, "work", "dtc", "faults_raw.tsv")
OUT = os.path.join(ROOT, "build", "dtc_text")
LANG = {"en": 3, "tr": 4, "de": 5}[sys.argv[1] if len(sys.argv) > 1 else "en"]
PREFER = ("dme8ff_r", "gszfbce", "dsc_g30n", "lmv_g11", "nbtevo")          # exact names known for the G30
PLATFORM = ("g11", "g30", "g12", "g1x", "sp18", "bdc_g", "acsm5")          # then anything of the same platform
ONLY = {0x12: ("dme8",), 0x13: ("dme8",)}                                  # engine units: MG1 family only
RAW2 = os.path.join(ROOT, "work", "dtc", "faults_raw_2.tsv")              # the 37 addresses added with the full scan (2026-12-07)
MAXLEN = 110

REPL = {"°": " deg", "ß": "ss", "–": "-", "—": "-", "‘": "'", "’": "'", "“": '"', "”": '"',
        "µ": "u", "≤": "<=", "≥": ">=", "ı": "i", "İ": "I"}


def ascii_text(s):
    for a, b in REPL.items():
        s = s.replace(a, b)
    s = unicodedata.normalize("NFKD", s).encode("ascii", "ignore").decode()
    s = " ".join(s.split())
    return s if len(s) <= MAXLEN else s[:MAXLEN - 3].rstrip() + "..."


def rank(variant):
    v = variant.lower()
    if v in PREFER:
        return 0
    return 1 if any(k in v for k in PLATFORM) else 2


def main():
    by = collections.defaultdict(lambda: collections.defaultdict(list))
    lines_in = list(io.open(RAW, encoding="utf-8")) + (list(io.open(RAW2, encoding="utf-8")) if os.path.exists(RAW2) else [])
    for line in lines_in:
        r = line.rstrip("\n").split("\t")
        if len(r) < 6 or not r[LANG].strip():
            continue
        a, v, code = int(r[0]), r[1], int(r[2])
        if a in ONLY and not v.lower().startswith(ONLY[a]):
            continue
        if not 0 < code <= 0xFFFFFF:
            continue
        by[a][code].append((rank(v), ascii_text(r[LANG])))
    os.makedirs(OUT, exist_ok=True)
    for f in os.listdir(OUT):
        if f.startswith("dtc_") and f.endswith(".txt"):
            os.remove(os.path.join(OUT, f))
    total = size = 0
    for a in sorted(by):
        lines = []
        for code in sorted(by[a]):
            best = min(r for r, _ in by[a][code])
            titles = collections.Counter(t for r, t in by[a][code] if r == best and t)
            if titles:
                lines.append("%06X\t%s\n" % (code, titles.most_common(1)[0][0]))
        p = os.path.join(OUT, "dtc_%02X.txt" % a)
        with io.open(p, "w", encoding="ascii", newline="\n") as f:
            f.writelines(lines)
        total += len(lines); size += os.path.getsize(p)
        print("dtc_%02X.txt  %5d codes  %7d bytes" % (a, len(lines), os.path.getsize(p)))
    print("%d files, %d codes, %.2f MB" % (len(by), total, size / 1e6))


if __name__ == "__main__":
    main()
