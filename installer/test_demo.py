"""End-to-end test of the Deck Installer server against its simulated head unit.
Usage:  python installer/test_demo.py http://127.0.0.1:8791/?t=TOKEN     (server started FRESH with --demo)

The simulated head unit starts with: TuningOwl 0.3.0 (older build of ours), EngineDeck (retired app of ours),
BoostDeck (another installer, has a sub-folder), XDriveOwl (another installer's build under our name),
ShiftDeck (another installer, sits on menu slot 127 = our SportOwl, has an executable helper program).
"""
import json
import os
import re
import sys
import time
import urllib.error
import urllib.request

url = sys.argv[1]
base, token = url.split("/?t=")
fails = 0


def call(path, body=None, tok=token):
    req = urllib.request.Request(base + path, data=json.dumps(body).encode() if body is not None else None,
                                 headers={"X-Token": tok, "Content-Type": "application/json"})
    try:
        with urllib.request.urlopen(req, timeout=10) as r:
            return r.status, json.loads(r.read())
    except urllib.error.HTTPError as e:
        return e.code, json.loads(e.read() or b"{}")


def job(body):
    code, j = call("/api/run", body)
    assert code == 200, (code, j)
    while True:
        _, j = call("/api/job?since=0")
        if not j["running"]:
            return j["ok"], "".join(j["lines"])
        time.sleep(0.1)


def check(name, cond, extra=""):
    global fails
    print("%s  %s %s" % ("PASS" if cond else "FAIL", name, extra))
    fails += 0 if cond else 1


def on_car(text):
    inv = {}
    for ln in text.splitlines():
        if ln.strip().startswith("on car: ") and "|" in ln:
            n, v, i = [p.strip() for p in ln.strip()[8:].split("|")]
            inv[n] = (v.split("=")[1], i.split("=")[1])
    return inv


def copies():
    return call("/api/backups")[1]["copies"]


code, info = call("/api/info")
apps = {a["id"]: a for a in info["apps"]}
before = {(c["session"], c["name"]) for c in copies()}
check("info lists 13 apps with menu slots", code == 200 and len(apps) == 13 and apps["SportOwl"]["slot"] == "127" and apps["TuningOwl"]["slot"] == "114")
check("demo flagged", info["demo"])
check("wrong key is refused", call("/api/info", tok="nope")[0] == 403)
check("unknown action refused", call("/api/run", {"action": "format"})[0] == 400)
check("apply with nothing to do refused", call("/api/run", {"action": "apply", "apps": [], "remove": []})[0] == 400)
check("unsafe folder names are dropped", call("/api/run", {"action": "apply", "apps": [], "remove": ["../etc", "a b", ".."]})[0] == 400)
check("restore of something that is not a saved copy refused", call("/api/run", {"action": "restore", "items": [{"session": "..", "name": "apps"}]})[0] == 400)

ok, text = job({"action": "check", "apps": []})
FIRST = text
inv = on_car(text)
check("check passes the framework gate and writes nothing", ok and "framework gate: OK" in text and "(no changes made)" in text)
check("check identifies firmware, framework and screen", "firmware: K17052I" in text and "screen: 1440x540" in text and "the version these apps were built and tested on" in text)
ok2, t2 = job({"action": "check", "apps": [], "demoCase": "other"})
check("another known firmware is refused unless allowed", not ok2 and "different framework version (N18032I, N18092I)" in t2 and "framework gate: OK" not in t2)
ok2, t2 = job({"action": "check", "apps": [], "demoCase": "other", "allowOther": True})
check("...and accepted as early beta when allowed", ok2 and "framework gate: OK (early beta on N18032I, N18092I" in t2)
ok2, t2 = job({"action": "apply", "apps": ["HealthOwl"], "demoCase": "narrow"})
check("a narrow 800x480 screen is refused before anything is written", not ok2 and "800x480 screen" in t2 and "installed" not in t2.split("STOP:")[0])
check("check lists all six folders with version and slot",
      inv == {"TuningOwl": ("0.3.0", "114"), "EngineDeck": ("0.2.0", "105"), "BoostDeck": ("-", "100"), "XDriveOwl": ("-", "112"), "ShiftDeck": ("-", "127"),
              "TrackDial": ("1.01", "128")}, str(inv))
check("check does not remove the retired app by itself", "would remove" not in text)

ok, text = job({"action": "backup", "names": ["BoostDeck", "Nope"]})
inv2 = on_car(job({"action": "check", "apps": []})[1])
check("save a copy: copy made, head unit unchanged", ok and "saved a copy     BoostDeck  (3 files" in text and "not on the car   Nope" in text and inv2 == inv and "Nothing on the head unit was changed" in text)
before |= {(c["session"], c["name"]) for c in copies()}

ok, text = job({"action": "apply", "apps": ["SportOwl"], "remove": []})
check("menu slot clash stops the install", not ok and "CONFLICT: SportOwl and ShiftDeck" in text and "installed SportOwl" not in text)

# ---- adjustable menu slot: keep the foreign ShiftDeck on 127 AND install our SportOwl on another slot
check("slot outside the allowed range is refused", not job({"action": "apply", "apps": ["SportOwl"], "slots": {"SportOwl": 7}})[0])
ok, text = job({"action": "apply", "apps": ["SportOwl", "TrackOwl"], "slots": {"SportOwl": 150, "TrackOwl": 150}})
check("two of ours on one slot is refused", not ok and "TrackOwl" in text and "(both being installed) both use menu slot 150" in text and "verified)" not in text)
ok, text = job({"action": "apply", "apps": ["SportOwl"], "slots": {"SportOwl": 150}})
OLDER = text
inv3 = on_car(job({"action": "check", "apps": []})[1])
check("our app installs on the chosen slot beside the other app", ok and "menu slot: SportOwl uses 150 instead of its default 127" in text
      and inv3.get("SportOwl") == (apps["SportOwl"]["version"], "150") and inv3.get("ShiftDeck") == ("-", "127"), str(inv3.get("SportOwl")))
ok, text = job({"action": "apply", "apps": [], "remove": ["SportOwl"]})
check("and can be removed again", ok and "removed          SportOwl" in text)

ok, text = job({"action": "apply", "apps": ["HealthOwl", "TuningOwl", "XDriveOwl", "SportOwl"], "remove": ["ShiftDeck", "EngineDeck"]})
MIXED = text
check("mixed apply succeeds", ok and "Done. 4 app(s)" in text and text.count("verified)") == 4)
check("foreign app removed only after a copy was saved", text.index("saved a copy     ShiftDeck") < text.index("removed          ShiftDeck"))
check("retired app of ours removed without a copy", "removed          EngineDeck" in text and "saved a copy     EngineDeck" not in text)
check("foreign build under our name copied before it is replaced", "saved a copy     XDriveOwl" in text and "NOTE: XDriveOwl" in text)

new = [c for c in copies() if (c["session"], c["name"]) not in before]
names = sorted(c["name"] for c in new)
shift = [c for c in new if c["name"] == "ShiftDeck"]
check("saved copies are listed with slot and file count", names == ["ShiftDeck", "XDriveOwl"] and shift[0]["slot"] == "127" and shift[0]["files"] == 3, str(new))
folder = os.path.join(call("/api/backups")[1]["folder"], shift[0]["session"], "ShiftDeck")
meta = json.load(open(os.path.join(folder, ".deck-backup.json"), encoding="utf-8"))
check("the copy is on this computer and notes the executable helper", os.path.isfile(os.path.join(folder, "libShiftDeck.so")) and meta["exec"] == ["shift-worker-qnx"], str(meta))

ok, text = job({"action": "check", "apps": []})
inv = on_car(text)
check("afterwards: BoostDeck untouched, ours stamped, removed ones gone",
      inv.get("BoostDeck") == ("-", "100") and inv.get("XDriveOwl") == (apps["XDriveOwl"]["version"], "112") and inv.get("TuningOwl") == (apps["TuningOwl"]["version"], "114")
      and "ShiftDeck" not in inv and "EngineDeck" not in inv and "SportOwl" in inv, str(sorted(inv)))

# ---- an app of ours under its old name: the renamed app takes its saved settings over, then the old folder goes
ok, text = job({"action": "apply", "apps": ["TrackOwl"], "remove": ["TrackDial"]})
check("renamed app keeps the old app's settings, old folder removed afterwards",
      ok and "kept settings    TrackDial/gauges.prefs -> TrackOwl" in text and "removed old name TrackDial" in text
      and text.index("installed TrackOwl") < text.index("removed old name TrackDial") and "saved a copy     TrackDial" not in text, text[-400:])
inv4 = on_car(job({"action": "check", "apps": []})[1])
check("only the new name is left", "TrackDial" not in inv4 and inv4.get("TrackOwl") == (apps["TrackOwl"]["version"], "128"), str(inv4.get("TrackOwl")))
ok, text = job({"action": "backup", "names": ["TrackOwl"]})
kept = [ln.split("->")[1].strip() for ln in text.splitlines() if "saved a copy     TrackOwl" in ln]
check("the settings file arrived unchanged", bool(kept) and open(os.path.join(kept[0], "gauges.prefs"), "rb").read() == bytes(range(8)))
before |= {(c["session"], c["name"]) for c in copies()}
job({"action": "apply", "apps": [], "remove": ["TrackOwl"]})

# ---- restore ----
item = {"session": shift[0]["session"], "name": "ShiftDeck"}
ok, text = job({"action": "restore", "items": [item]})
check("restore refused while its menu slot is taken", not ok and "menu slot conflict: ShiftDeck (saved copy) and SportOwl" in text and "restored" not in text)
xd = [c for c in new if c["name"] == "XDriveOwl"][0]
ok, text = job({"action": "restore", "items": [{"session": xd["session"], "name": "XDriveOwl"}]})
check("restore refused while the folder name is on the head unit", not ok and "already on the head unit" in text)

ok, text = job({"action": "apply", "apps": [], "remove": ["SportOwl"]})
check("our own app removed without a copy", ok and "removed          SportOwl" in text and "saved a copy" not in text)
ok, text = job({"action": "restore", "items": [item]})
check("restore succeeds and verifies every file", ok and "restored         ShiftDeck  (3 files, verified)" in text and "WARNING" not in text)
ok, text = job({"action": "check", "apps": []})
inv = on_car(text)
check("restored app is back with its menu slot and no stamp of ours", inv.get("ShiftDeck") == ("-", "127"), str(inv.get("ShiftDeck")))

# round trip: remove it again -> the new copy must equal the first copy byte for byte
ok, text = job({"action": "apply", "apps": [], "remove": ["ShiftDeck", "BoostDeck", "NotThere"]})
again = [c for c in copies() if c["name"] == "ShiftDeck" and c["session"] != shift[0]["session"] and (c["session"], c["name"]) not in before]
same = False
if again:
    f2 = os.path.join(call("/api/backups")[1]["folder"], again[0]["session"], "ShiftDeck")
    same = all(open(os.path.join(folder, n), "rb").read() == open(os.path.join(f2, n), "rb").read() for n in ("ShiftDeck.manifest", "libShiftDeck.so", "shift-worker-qnx"))
check("round trip: what came back off the head unit equals the first copy", ok and same)
boost = [c for c in copies() if c["name"] == "BoostDeck" and (c["session"], c["name"]) not in before]
check("copy of an app with a sub-folder is complete, absent app reported", "not on the car   NotThere" in text and bool(boost)
      and os.path.isfile(os.path.join(call("/api/backups")[1]["folder"], boost[0]["session"], "BoostDeck", "layouts", "1280x480.xml")))

ok, text = job({"action": "compat"})
check("compatibility check: a verdict for every app, nothing sent", ok and all("] " + t in text for t in ("Sport Owl", "Track Owl", "Tuning Owl", "Dyno Owl", "Launch Owl", "Health Owl", "xDrive Owl, live page", "xDrive Owl, switch", "Exhaust Owl")) and "Only read requests" in text, text[-600:])
ok, text = job({"action": "xdrive-test"})
check("xDrive switch test: switches, switches back, says so", ok and "to rear-wheel drive: accepted" in text and "back to all-wheel drive: accepted" in text and "THE SWITCH WORKS" in text, text[-600:])
ok, text = job({"action": "probe"})
check("link test without a car program says NOT TESTED, never a failed link", ok and "NOT TESTED" in text and "did not come up" not in text)
ok, text = job({"action": "fs-log"})
check("log tool runs", ok and "no fsrender.log yet" in text)

# ---- pause after repeated restarts, BMW's crash counter, mixed packages (package 34) ----
for d in (os.path.join("..", "build", "deploy"), "."):
    sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), d))
import car_install as ci
check("first check: the demo head unit is paused (counted 3), BMW's counter shown as inferred", "self-pause: paused | counted=3 | limit=3 | file=ok" in FIRST and "BMW crash counter: 15 | limit=30" in FIRST and "inferred" in FIRST)
check("installing and removing sets our counter to 0", "restart counter of our apps set to 0" in MIXED and "self-pause: running | counted=0" in job({"action": "check", "apps": []})[1])
ok, text = job({"action": "pause-reset"})
check("End the pause writes a zero record", ok and "restart counter of our apps set to 0 (asked for by you)" in text)
check("a head unit with an older app of ours that is not ticked: warning", "WARNING: from an older package and not being updated: TuningOwl" in OLDER, OLDER[-500:])
r3 = ci.pause_record(3)
check("counter record: only exact records count", ci.pause_decode(r3) == (3, 0) and ci.pause_decode(r3[:-1]) is None and ci.pause_decode(r3.replace(b" 3 ", b" 2 ")) is None and ci.pause_decode(b"") is None and all(ci.pause_decode(ci.pause_record(c, n)) == (c, n) for c in range(6) for n in (0, 1)))
real = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "work", "ext", "idrive6-full", "nbtevo-system-dump", "sda1", *ci.CRASH_FILE.split("/"))
if os.path.isfile(real):
    d = open(real, "rb").read(); e = bytearray(d); e[0x9E + 7] = 25; big = bytearray(d); big[0x9E + 8] = 9
    check("BMW's file: the one real copy gives 0, a value is read, every cut and every odd value is unknown", ci.crash_decode(d) == 0 and ci.crash_decode(bytes(e)) == 25 and ci.crash_decode(bytes(big)) is None and all(ci.crash_decode(d[:i]) is None for i in range(len(d))) and ci.crash_decode(b"\0" * 191) is None)

# ---- the apps in three languages: one set per language, same names, slots and versions ----
import shutil
import subprocess


def langs(text):
    return dict(re.findall(r"^\s*language on car: (\S+)=([a-z]{2})\s*$", text, flags=re.M))


def same_as_set(app, lang):
    """Read the app back from the head unit: are its files those of this language's set? Returns (yes / no, VERSION file)."""
    _, t = job({"action": "backup", "names": [app]})
    got = [ln.split("->")[1].strip() for ln in t.splitlines() if "saved a copy     " + app in ln][0]
    src, rd = os.path.join(info["source"] + ("" if lang == "en" else "-" + lang), app), lambda *p: open(os.path.join(*p), "rb").read()
    return all(rd(got, f) == rd(src, f) for f in os.listdir(src) if f != "gateway-ip.txt"), rd(got, "VERSION")


check("English so far: no language line was ever printed, and no other run showed one", not any("anguage" in t for t in (FIRST, OLDER, MIXED)))
three = info["languages"] == ["en", "tr", "ru"]
check("this installer holds all three app sets (missing: python build/stage_owl.py --lang all)", three, str(info["languages"]))
if three:
    ver = {a: apps[a]["version"] for a in apps}
    for l in ("en", "tr", "ru"):
        ok, text = job({"action": "check", "apps": [], "demoSet": l, "lang": l})
        check("a head unit with the %s apps: found as ours, same version, language read" % l, ok and langs(text) == ({} if l == "en" else {a: l for a in apps})
              and {a: v[0] for a, v in on_car(text).items() if a in ver} == ver and "another language" not in text and "different build" not in text, str(langs(text)))
    ok, text = job({"action": "check", "apps": ["SportOwl"], "lang": "tr"})
    check("the language option reaches the installer core", ok and "Language of the apps: Turkish" in text and info["source"] + "-tr" in text and "SportOwl (ru) on the head unit is in another language and will be replaced by the Turkish build" in text)
    check("the apps that would stay in another language are named", "NOTE: these apps stay in another language than Turkish: " in text and "LaunchOwl (ru)" in text and "SportOwl (ru)," not in text.split("NOTE:")[1])
    for l in ("tr", "en", "ru", "tr"):
        ok, text = job({"action": "apply", "apps": ["SportOwl", "SportOwlFS"], "lang": l})
        now = langs(job({"action": "check", "apps": [], "lang": l})[1])
        check("change to %s: installed over the other language without a copy or a warning about a foreign build" % l, ok and "Done. 2 app(s)" in text and "saved a copy" not in text and "different build" not in text)
        for a in ("SportOwl", "SportOwlFS"):
            same, stamp = same_as_set(a, l)
            check("   %s: the files are those of the %s set, the language is recorded" % (a, l), same and now.get(a, "en") == l and stamp == (ver[a] + "\n" + ("" if l == "en" else "lang=%s\n" % l)).encode(), str(stamp))
    ok, text = job({"action": "backup", "names": ["SportOwl"], "lang": "en"})
    before_restore = {(c["session"], c["name"]) for c in copies()}
    job({"action": "apply", "apps": [], "remove": ["SportOwl"], "lang": "tr"})
    ok, text = job({"action": "restore", "items": [{"session": max(s for s, n in before_restore if n == "SportOwl"), "name": "SportOwl"}]})
    check("a restored copy keeps its language", ok and langs(job({"action": "check", "apps": []})[1]).get("SportOwl") == "tr")
    ok, text = job({"action": "check", "apps": [], "demoSet": "mixed", "lang": "en"})
    check("mixed languages on the car are reported", set(langs(text).values()) == {"tr", "ru"} and 0 < len(langs(text)) < len(apps))
    ok, text = job({"action": "apply", "apps": sorted(apps), "lang": "ru"})
    check("all apps in Russian over a mixed car: one language afterwards", ok and langs(job({"action": "check", "apps": []})[1]) == {a: "ru" for a in apps})
    ok, text = job({"action": "check", "apps": ["SportOwl"], "lang": "xx"})
    check("an unknown language falls back to English", ok and "Language of the apps" not in text)
import tempfile
core = os.path.join(os.path.dirname(os.path.abspath(ci.__file__)), "car_install.py")
tmp = tempfile.mkdtemp(prefix="owlsets-")
os.makedirs(os.path.join(tmp, "a", "SportOwl")); os.makedirs(os.path.join(tmp, "a-tr", "SportOwl"))
open(os.path.join(tmp, "a-tr", ci.LANG_FILE), "w").write("ru\n")
stop = lambda *a: subprocess.run([sys.executable, core, "--apps", "SportOwl", "--head", "127.0.0.1"] + list(a), capture_output=True, text=True, timeout=60)
r1, r2, r3 = stop("--source", os.path.join(tmp, "a"), "--lang", "ru"), stop("--source", os.path.join(tmp, "a"), "--lang", "tr"), stop("--source", os.path.join(tmp, "a-tr"))
check("a missing or wrongly marked app set stops before the head unit is contacted, English is never used instead",
      all(r.returncode and "Connecting" not in r.stdout for r in (r1, r2, r3)) and "the Russian apps are not in this installer" in r1.stderr and "marked as language 'ru', not 'tr'" in r2.stderr and "marked as language 'ru', not 'en'" in r3.stderr, r1.stderr + r2.stderr + r3.stderr)
shutil.rmtree(tmp)

# ---- page texts in English, Turkish and Russian ----
import compat_check as cc
import lang_embed as le
HERE = os.path.dirname(os.path.abspath(__file__))
texts = le.load()
bad = le.problems(texts)
check("language files: same keys, same placeholders and markup, no empty text (%d keys each)" % len(texts["en"]), not bad and len({frozenset(t) for t in texts.values()}) == 1, "\n".join(bad))
r = subprocess.run([sys.executable, os.path.join(HERE, "lang_embed.py"), "--check"], capture_output=True, text=True)
check("index.html carries exactly these texts", r.returncode == 0, r.stdout.strip())
page = open(os.path.join(HERE, "index.html"), encoding="utf-8").read()
page = page[:page.index(le.BEGIN)] + page[page.index(le.END):]
used = set(re.findall(r'data-i18n(?:-html)?="([^"]+)"', page)) | set(re.findall(r'"((?:page|log|common|col|conn|compat|have|pause|apps|plan|copies|tools|core)\.[A-Za-z0-9_.]*[A-Za-z0-9_])"', page))
check("every key the page asks for exists", not [k for k in used if k not in texts["en"] and k + ".YES" not in texts["en"]], str(sorted(k for k in used if k not in texts["en"])))
names = {v[0] for v in cc.VALUES.values()} | set(cc.UNIT.values())
check("every value, control unit and refusal the compatibility check can name has a text", names <= set(texts["en"].values()) and all(texts["en"].get("nrc.%02X" % c) == n for c, n in cc.NRC.items()), str(names - set(texts["en"].values())))
check("every app has its description in Turkish and Russian, and a note where English has one", all(a.get("desc_tr") and a.get("desc_ru") and bool(a.get("note")) == bool(a.get("note_tr")) == bool(a.get("note_ru")) for a in apps.values()))
node = shutil.which("node")
r = subprocess.run([node, os.path.join(HERE, "test_page.mjs"), url], capture_output=True, text=True, encoding="utf-8", errors="replace") if node and os.path.isfile(os.path.join(HERE, "test_page.mjs")) else None
if r is None or r.returncode == 2:
    print("SKIP  page in a real browser: needs Node 22 or newer and Chrome or Edge (test_page.mjs); NOT tested here")
else:
    print(r.stdout.strip())
    check("page in a real browser (headless): languages, state, core verdicts", r.returncode == 0, r.stderr[-600:])

print("\n%s" % ("ALL PASSED" if not fails else "%d FAILED" % fails))
sys.exit(1 if fails else 0)
