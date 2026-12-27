#!/usr/bin/env python3
"""Pause notice (package 34): writes the notice's label, button, action and models into the main page (hmiState 100) of every
app and the matching component lists into src/owl_pause_pages.h, so page and plugin cannot disagree. Repeatable: an older block
is replaced. Run it AFTER any generator that rewrites a page file (light_owl_gen.py, health_owl_gen.py, trackowl_k_gen.py, ...).
    python build/pause_page_gen.py            write
    python build/pause_page_gen.py --check    only compare (stage_owl.py); exit 1 when something is out of date
Rules kept: at most 60 components per page (BMW drops the rest), labels at least 49 px per line, no component with the number of a
page (that crashes BMW's HMI, exit 139, emulator 2026-12-27)."""
import io, os, re, shutil, sys
import xml.etree.ElementTree as ET

HERE = os.path.dirname(os.path.abspath(__file__))
MENU = ["HealthOwl", "TuningOwl", "XDriveOwl", "ExhaustOwl", "LaunchOwl", "TrackOwl", "SportOwl", "HeadlightAim"]
FS = ["TuningOwlFS", "HealthOwlFS", "XDriveOwlFS", "SportOwlFS", "TrackOwlFS", "DynoOwlFS", "LightOwlFS"]
NO_LOGO = {"LightOwlFS"}                    # 58 components of its own + 2 = BMW's limit of 60: no room for the picture
C_TEXT, C_KEY, A_KEY, M_TEXT, M_KEY, C_LOGO = 9981, 9982, 9972, 970, 971, 9950
BEG, END = "<!-- pause notice: build/pause_page_gen.py -->", "<!-- /pause notice -->"
CHECK = "--check" in sys.argv
stale = []


def rd(p): return io.open(p, encoding="utf-8", newline="").read()


def put(p, t):
    if (rd(p) if os.path.isfile(p) else None) == t: return
    stale.append(os.path.relpath(p, HERE))
    if not CHECK: io.open(p, "w", encoding="utf-8", newline="").write(t)


def prop(**k): return "".join('<property id="%s" value="%s" />' % (i[1:], v) for i, v in k.items())


def page(app):
    p = os.path.join(HERE, app, app + ".xml")
    s = re.sub(r"[ \t]*%s.*?%s\r?\n" % (re.escape(BEG), re.escape(END)), "", rd(p), flags=re.S)
    nl = "\r\n" if "\r\n" in s else "\n"
    logo = app.endswith("FS") and app not in NO_LOGO
    act = '<raAction id="%d" />' % A_KEY
    mod = '<raDataModel id="%d" modelType="Richtext" /><raDataModel id="%d" modelType="Richtext" />' % (M_TEXT, M_KEY)
    comp = ['<label id="%d" model="%d"><properties>%s</properties></label>' % (C_TEXT, M_TEXT, prop(_20=40, _21=78, _9=1200, _10=220, _3="false")),
            '<button id="%d" text="" model="%d" action="%d"><properties>%s</properties></button>' % (C_KEY, M_KEY, A_KEY, prop(_20=40, _21=300, _9=300, _10=56, _3="false"))]
    if logo:
        mod += '<imageIdModel id="995" imageId="59990" />'
        comp.append('<image id="%d" model="995"><properties>%s</properties></image>' % (C_LOGO, prop(_20=40, _21=22, _9=133, _10=36, _3="false")))
    block = lambda t: BEG + nl + t + nl + END + nl
    s = re.sub(r"([ \t]*</actions>)", lambda m: block(act) + m.group(1), s, count=1)
    s = re.sub(r"([ \t]*</models>)", lambda m: block(mod) + m.group(1), s, count=1)
    a = re.search(r'<hmiState\s[^>]*id="100"', s).start()
    b = s.index("</components>", a)
    line = s.rfind("\n", 0, b) + 1
    b = line if not s[line:b].strip() else b
    s = s[:b] + block(nl.join(comp)) + s[b:]
    put(p, s)
    r = ET.fromstring(s.encode("utf-8"))
    ids = [int(x.get("id")) for sec in ("actions", "models") for x in next(r.iter(sec))]
    assert len(ids) == len(set(ids)), (app, "action / model numbers collide")
    comps = list([h for h in r.iter("hmiState") if h.get("id") == "100"][0].find("components"))
    assert len(comps) <= 60, (app, len(comps))
    allc = [c.get("id") for h in r.iter("hmiState") for c in (h.find("components") if h.find("components") is not None else [])]
    assert len(allc) == len(set(allc)), (app, "component numbers collide")
    st = {h.get("id") for h in r.iter("hmiState")}      # a component with the number of a page crashes BMW's HMI (exit 139, emulator 2026-12-27)
    assert not st & set(allc), (app, "component number = page number", st & set(allc))
    hide, at = [], (0, 0, 0)
    for c in comps:
        i = int(c.get("id")); q = {x.get("id"): x.get("value") for x in c.iter("property")}
        if i in (C_TEXT, C_KEY): continue
        if c.get("model") in ("995", "996"): at = (i, int(q["20"]), int(q["21"])); continue
        if q.get("3") == "false": continue
        hide.append(i)
    if logo:                                # BMW needs the picture set declared in the manifest
        m = os.path.join(HERE, app, app + ".manifest"); t = rd(m)
        tag = "<ImageDBFile>{pluginDir}/%s_ALL_Images.zip</ImageDBFile>" % app
        if tag not in t:
            assert "ImageDBFile" not in t
            t = t.replace("</DescFile>", "</DescFile>\n      " + tag, 1)
            assert tag in t
        put(m, t)
        z, src = os.path.join(HERE, app, app + "_ALL_Images.zip"), os.path.join(HERE, "HealthOwl", "HealthOwl_ALL_Images.zip")
        if not os.path.isfile(z):
            stale.append(z)
            if not CHECK: shutil.copyfile(src, z)          # holds exactly picture 59990, the wordmark
    return app, hide, at, logo, len(comps)


def main():
    out = ["/* owl_pause_pages.h - GENERATED by build/pause_page_gen.py from the page files. Do not edit. */", "#ifndef OWL_PAUSE_PAGES_H", "#define OWL_PAUSE_PAGES_H",
           "enum { OWP_C_TEXT = %d, OWP_C_KEY = %d, OWP_A_KEY = %d, OWP_M_TEXT = %d, OWP_M_KEY = %d };" % (C_TEXT, C_KEY, A_KEY, M_TEXT, M_KEY),
           "/* hide = the main page's own components; logo = its brand picture (0 none), moved to the notice's place and back; logoOnly = it exists for the notice only */",
           "typedef struct { const unsigned short *hide; unsigned nhide; unsigned logo; int logoX, logoY; bool logoOnly; } OwlPausePage;"]
    for app in MENU + FS:
        n, hide, at, own, cnt = page(app)
        up = app.upper()
        out += ["#ifdef OWP_APP_%s" % up, "static const unsigned short OWP_HIDE[] = {%s};" % ", ".join(map(str, hide)),
                "static const OwlPausePage OWP_PAGE = { OWP_HIDE, %du, %du, %d, %d, %s };   /* %d components */" % (len(hide), at[0], at[1], at[2], "true" if own else "false", cnt), "#endif"]
        print("%-13s %2d components, %2d hidden during a pause, logo %s" % (app, cnt, len(hide), at[0] or "none"))
    put(os.path.join(HERE, "src", "owl_pause_pages.h"), "\n".join(out + ["#endif", ""]))
    if CHECK and stale: sys.exit("pause notice out of date: %s (run build/pause_page_gen.py)" % ", ".join(stale))
    print("pause notice:", ("changed " + ", ".join(stale)) if stale else "up to date")


if __name__ == "__main__":
    main()
