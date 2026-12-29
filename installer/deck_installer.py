#!/usr/bin/env python3
"""OwlDrive Installer (DDS Performance) - browser front end for car_install.py.

Starts a small web server on THIS computer only (127.0.0.1), opens the page in your browser and runs the same
installer code as the command line tool. Nothing is sent anywhere except to the head unit over SSH.

    python installer/deck_installer.py            normal use (ENET cable in, SSH enabled on the head unit)
    python installer/deck_installer.py --demo     try the page without a car (a simulated head unit, clearly marked)

Packaged as DeckInstaller.exe by installer/build_package.py (then the apps are read from the "apps" folder next
to the program).
"""
import argparse
import json
import os
import secrets
import socket
import sys
import threading
import time
import traceback
import warnings
import webbrowser

warnings.filterwarnings("ignore")                         # library deprecation notices would only confuse in the log
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from urllib.parse import parse_qs, urlparse

FROZEN = getattr(sys, "frozen", False)
if FROZEN:
    BASE = sys._MEIPASS                                   # bundled page + installer core
    SOURCE = os.path.join(os.path.dirname(sys.executable), "apps")
    BACKUPS = os.path.join(os.path.dirname(sys.executable), "backups")
else:
    BASE = os.path.dirname(os.path.abspath(__file__))
    if os.path.isfile(os.path.join(BASE, "car_install.py")):   # portable folder: runs from source on any system
        SOURCE = os.path.join(BASE, "apps")
        BACKUPS = os.path.join(BASE, "backups")
    else:                                                 # inside the project
        sys.path.insert(0, os.path.normpath(os.path.join(BASE, "..", "build", "deploy")))
        SOURCE = None                                     # set from car_install below
        BACKUPS = os.path.normpath(os.path.join(BASE, "..", "work", "hu_backups"))
PORTABLE = FROZEN or os.path.isfile(os.path.join(BASE, "car_install.py"))
sys.path.insert(0, BASE)
import compat_check as cc                                 # noqa: E402
import car_install as ci                                  # noqa: E402  (the tested installer core)

if SOURCE is None:
    SOURCE = ci.DEF["source"]
TOKEN = secrets.token_urlsafe(18)
ACTIONS = ("check", "apply", "backup", "restore", "compat", "xdrive-test", "probe", "bridge-log", "fs-log", "pause-reset")


class Job:
    def __init__(self):
        self.lock = threading.Lock()
        self.lines, self.running, self.ok, self.action, self.n = [], False, None, "", 0

    def write(self, text):                                # file-like: receives everything the core prints
        with self.lock:
            for part in text.splitlines(True):
                if self.lines and not self.lines[-1].endswith("\n"):
                    self.lines[-1] += part
                else:
                    self.lines.append(part)
        return len(text)

    def flush(self):
        pass


JOB = Job()


def _manifest(name, etch):
    return ("<?xml version=\"1.0\"?>\n<plugin>\n  <name>%s</name>\n  <config><dependencies><pluginAppConnector>\n"
            "      <type>Etch</type><id>%d</id>\n  </pluginAppConnector></dependencies></config>\n</plugin>\n" % (name, etch)).encode()


class FakeCar:
    """Simulated head unit for --demo: enough of a file system for the installer core to run end to end. It starts
    with a mix that shows every case: an older build of ours, a retired app of ours, two apps from another
    installer, one of them under a name we also use, and one that sits on the menu slot of our SportOwl."""
    files = {}
    shown = ""           # which app set was put on the simulated head unit last: "en", "tr", "ru", "mixed" (see fill)
    case = ""            # "" = the head unit the apps were built for, "other" = another known firmware, "narrow" = 800x480

    def __init__(self, head, password, bind="auto"):
        if not FakeCar.files:
            p = ci.DEF["plugins"]
            f = FakeCar.files
            for name, etch, ver in (("TuningOwl", 114, "0.3.0"), ("EngineDeck", 105, "0.2.0"), ("BoostDeck", 100, None),
                                    ("XDriveOwl", 112, None), ("ShiftDeck", 127, None)):
                f["%s/%s/%s.manifest" % (p, name, name)] = _manifest(name, etch)
                f["%s/%s/lib%s.so" % (p, name, name)] = b"\x7fELF" + name.encode() * 40
                if ver:
                    f["%s/%s/VERSION" % (p, name)] = (ver + "\n").encode()
            f[p + "/BoostDeck/layouts/1280x480.xml"] = b"<pluginApps/>\n"
            # an app of ours under its OLD name, with saved settings (the renamed app must take them over)
            f[p + "/TrackDial/TrackDial.manifest"] = _manifest("TrackDial", 128)
            f[p + "/TrackDial/libTrackDial.so"] = b"\x7fELFold" * 20
            f[p + "/TrackDial/VERSION"] = b"1.01\n"
            f[p + "/TrackDial/gauges.prefs"] = bytes(range(8))
            f[ci.pause_file(p)] = ci.pause_record(3)            # our apps are paused after three quick restarts
            head = b"\0" * 4 + (183).to_bytes(4, "little") + b"\3\0\0\0\1\0" + b"\x12\x34\x56\x78" * 30 + b"\0" * 20       # BMW's crash counter: 15
            f["/net/hu-omap/fs/sda1/" + ci.CRASH_FILE] = head + (33).to_bytes(4, "little") + b"\0\0\1\0\2\0\3\x0f\0\4\x0e\0\0\0NBTevo_K17052I\5\0\0\0\0"
            f[p + "/ShiftDeck/shift-worker-qnx"] = b"\x7fELFworker" * 30        # a helper program (executable)

    @classmethod
    def fill(cls, which):
        """A head unit that already carries all our apps in one language, or in all three ("mixed"); page address + #demo-tr, #demo-ru ..."""
        p, versions = ci.DEF["plugins"], ci.load_versions()
        cls.files = {p + "/BoostDeck/BoostDeck.manifest": _manifest("BoostDeck", 100), p + "/BoostDeck/libBoostDeck.so": b"\x7fELF" * 9}
        for i, a in enumerate(available()):
            lang = list(ci.LANGS)[i % 3] if which == "mixed" else which
            src = os.path.join(ci.lang_source(SOURCE, lang), a)
            for x in (a + ".manifest", a + ".xml", "lib%s.so" % a):
                with open(os.path.join(src, x), "rb") as h:
                    cls.files["%s/%s/%s" % (p, a, x)] = h.read()
            cls.files["%s/%s/VERSION" % (p, a)] = ci.version_stamp(versions.get(a, "0.0.0"), lang)
        cls.shown = which

    def run(self, cmd, data=None, timeout=25):
        f, p = FakeCar.files, ci.DEF["plugins"]
        if cmd.startswith("cat ") and "nbt_version" in cmd:
            return 0, b"NBTevo_%s\n" % (b"N18032I" if FakeCar.case == "other" else b"K17052I"), b""
        if "LayerManagerControl" in cmd:
            return 0, b"screen 0\n  resolution: x=%s\n" % (b"800, y=480" if FakeCar.case == "narrow" else b"1440, y=540"), b""
        if cmd.startswith("cat %s/lib" % ci.DEF["fw_dir"]):
            return 0, b"DEMO framework " + cmd.split("/")[-1].encode() + (b" other" if FakeCar.case == "other" else b""), b""
        if cmd == "uname -a":
            return 0, b"QNX hu-jacinto 6.5.0 2017/01/01-00:00:00UTC J5_Evo armle", b""
        if cmd.startswith("ls -l "):
            path = cmd[6:].strip()
            rows, seen = [], set()
            for k in sorted(f):
                if not k.startswith(path + "/"):
                    continue
                rest = k[len(path) + 1:]
                if "/" in rest:
                    d = rest.split("/")[0]
                    if d not in seen:
                        seen.add(d)
                        rows.append("drwxr-xr-x 2 root root 4096 Jan 01 2017 %s" % d)
                else:
                    rows.append("%s 1 root root %d Jan 01 2017 %s" % ("-rwxr-xr-x" if rest.endswith("-qnx") else "-rw-r--r--", len(f[k]), rest))
            return (0 if rows else 1), "\n".join(rows).encode(), b""
        if cmd.startswith("ls %s/*/" % p):
            leaf = cmd.split()[1].split("/")[-1]
            hit = [k for k in f if k.endswith("/" + leaf)]
            return (0 if hit else 1), "\n".join(hit).encode(), b""
        if cmd.startswith("ls " + p):
            d = cmd.split()[1].rstrip("/")                      # the Plugins folder itself or one app folder
            names = sorted({k[len(d) + 1:].split("/")[0] for k in f if k.startswith(d + "/")})
            return 0, "\n".join([".", ".."] + names).encode(), b""
        if cmd.startswith("cat > "):
            time.sleep(0.02)
            f[cmd[6:].strip().strip("'")] = data or b""
            return 0, b"", b""
        if cmd.startswith("cat "):
            path = cmd[4:].replace("2>/dev/null", "").strip().strip("'")
            if path.endswith("/*.manifest"):
                hit = [k for k in sorted(f) if k.startswith(path[:-10]) and k.endswith(".manifest") and "/" not in k[len(path) - 10:]]
                return (0, f[hit[0]], b"") if hit else (1, b"", b"not found")
            return (0, f[path], b"") if path in f else (1, b"", b"not found")
        if cmd.startswith("rm -rf "):
            path = cmd[7:].strip()
            for k in [k for k in f if k == path or k.startswith(path + "/")]:
                del f[k]
            return 0, b"", b""
        if "--probe" in cmd:
            return 1, b"DEMO head unit: no car is connected, so the cable-free route cannot be tested here.", b""
        return 0, b"", b""

    def close(self):
        pass


class FakeLink:
    """The car's control units for --demo: a complete six-cylinder xDrive car standing in Park."""
    def __init__(self):
        self.mode = 1

    def ask(self, ecu, u, wait=2.5):
        key = u.hex().upper()
        fixed = {"22F150": "62F1500F2100" if ecu == 0x29 else "62F1500F26B4", "010D": "410D00", "22DA2E": "62DA2E0000", "225542": "62554204"}
        if key in fixed:
            return bytes.fromhex(fixed[key])
        if u[0] == 0x2E:
            self.mode = u[3]
            return b"\x6e" + u[1:3]
        if key == "22DBE1":
            return b"\x62\xdb\xe1" + bytes([self.mode])
        if key in ("22D9D0", "22F101"):
            return bytes([0x7F, 0x22, 0x31])
        return bytes([u[0] + 0x40]) + (u[1:3] if u[0] == 0x22 else u[1:2]) + b"\x01" * 60

    def close(self):
        pass


def link_local():
    return ci.local_link_addrs()


def available():
    return sorted(d for d in os.listdir(SOURCE) if os.path.isdir(os.path.join(SOURCE, d))) if os.path.isdir(SOURCE) else []


def languages():
    """The languages this installer has the apps in (English = SOURCE, the others beside it: apps-tr, apps-ru)."""
    return [x for x in ci.LANGS if os.path.isdir(ci.lang_source(SOURCE, x)) and ci.source_lang(ci.lang_source(SOURCE, x)) == x]


def info(demo):
    meta = json.load(open(os.path.join(BASE, "apps.json"), encoding="utf-8"))["apps"]
    have, versions = available(), ci.load_versions()
    known = {m["id"] for m in meta}
    meta += [{"id": a, "title": a, "line": "pilot", "desc": ""} for a in have if a not in known]
    apps = []
    for m in meta:
        if m["id"] not in have:
            continue
        d = os.path.join(SOURCE, m["id"])
        m = dict(m, version=versions.get(m["id"], ""), slot=ci.local_id(SOURCE, m["id"]), kb=sum(os.path.getsize(os.path.join(d, x)) for x in os.listdir(d)) // 1024)
        apps.append(m)
    return {"apps": apps, "archived": list(ci.ARCHIVED), "demo": demo, "languages": languages(),
            "adapters": link_local(), "source": SOURCE, "backups": BACKUPS, "slotRange": [ci.SLOT_MIN, ci.SLOT_MAX],
            "defaults": {"head": ci.DEF["head"], "gateway": "auto" if PORTABLE else ci.DEF["gateway"], "password": ci.DEF["password"]}}


def saved_copies():
    """Saved app copies on this computer, newest first: [{session, name, files, kb, slot, saved}]."""
    out = []
    if not os.path.isdir(BACKUPS):
        return out
    for session in sorted(os.listdir(BACKUPS), reverse=True):
        sdir = os.path.join(BACKUPS, session)
        if not os.path.isdir(sdir):
            continue
        for name in sorted(os.listdir(sdir)):
            adir = os.path.join(sdir, name)
            if not os.path.isdir(adir) or not ci.SAFE_NAME.match(name):
                continue
            files = [os.path.join(dp, f) for dp, _, fs in os.walk(adir) for f in fs if f != ci.BACKUP_META]
            mani = [f for f in os.listdir(adir) if f.endswith(".manifest")]
            try:
                meta = json.load(open(os.path.join(adir, ci.BACKUP_META), encoding="utf-8"))
            except Exception:
                meta = {}
            out.append({"session": session, "name": name, "files": len(files), "kb": sum(os.path.getsize(f) for f in files) // 1024,
                        "slot": ci.manifest_id(ci.io_read(os.path.join(adir, mani[0]))) if mani else "", "saved": meta.get("saved", session)})
    return out


def build_argv(req):
    act = req.get("action")
    if act not in ACTIONS:
        raise ValueError("unknown action")
    have = available()
    apps = [a for a in req.get("apps", []) if a in have]
    remove = [a for a in req.get("remove", []) if isinstance(a, str) and ci.SAFE_NAME.match(a) and a.strip(".") and a not in apps]
    argv = ["--head", str(req.get("head") or ci.DEF["head"]), "--password", str(req.get("password") or ci.DEF["password"]),
            "--bind", str(req.get("bind") or "auto"), "--gateway", str(req.get("gateway") or "auto"), "--source", SOURCE,
            "--backup-dir", BACKUPS]
    slots = req.get("slots") if isinstance(req.get("slots"), dict) else {}
    slot_arg = ",".join("%s=%d" % (a, int(slots[a])) for a in apps if str(slots.get(a, "")).isdigit())
    if act in ("check", "apply") and apps and slot_arg:
        argv += ["--slot", slot_arg]
    if req.get("allowOther"):
        argv += ["--allow-other-framework"]
    lang = req.get("lang") if req.get("lang") in ci.LANGS else "en"      # the language the page is shown in = the language of the apps
    if lang != "en" and (act == "apply" and apps or act == "check" and lang in languages()):      # a missing set stops the install, not the check
        argv += ["--lang", lang]
    if act == "check":                       # read-only: gate + what is on the head unit
        argv += ["--apps", ",".join(apps) or "all", "--keep-archived", "--dry-run"]
    elif act == "apply":                     # the page decides about every app itself, so no automatic removals
        if not apps and not remove:
            raise ValueError("nothing to do: no app is selected for install or removal")
        argv += (["--apps", ",".join(apps), "--keep-archived"] if apps else []) + (["--remove", ",".join(remove)] if remove else [])
    elif act == "backup":                    # read-only: copy app folders to this computer
        names = [a for a in req.get("names", []) if isinstance(a, str) and ci.SAFE_NAME.match(a) and a.strip(".")]
        if not names:
            raise ValueError("no app selected")
        argv += ["--backup", ",".join(names)]
    elif act == "restore":                   # only folders that really are saved copies of ours
        known = {(c["session"], c["name"]) for c in saved_copies()}
        items = [(str(i.get("session")), str(i.get("name"))) for i in req.get("items", []) if isinstance(i, dict)]
        items = [i for i in items if i in known]
        if not items:
            raise ValueError("no saved copy selected")
        argv += ["--restore", ",".join(os.path.join(BACKUPS, s, n) for s, n in items)]
    else:
        argv += ["--" + act]
    return argv


def run_job(action, argv, demo):
    old = sys.argv, sys.stdout, sys.stderr, ci.Car
    old_run = cc.run
    sys.argv, sys.stdout, sys.stderr = ["car_install"] + argv, JOB, JOB
    if demo:
        import hashlib
        ci.Car = FakeCar
        cc.run = lambda gw, srcs, test=False: old_run(gw, srcs, test, opener=lambda g, s: (FakeLink(), "demo"), pause=0.02)
        old_fw = ci.FW_OURS, ci.load_profiles          # the simulated head unit has its own framework "files"
        fake = lambda extra: tuple(hashlib.sha256(b"DEMO framework " + n.encode() + extra).hexdigest() for n in ci.FW_NAMES)
        ci.FW_OURS, ci.load_profiles = fake(b""), (lambda: {"N18032I": fake(b" other"), "N18092I": fake(b" other")})
        JOB.write("DEMO MODE - simulated head unit, no car is touched.\n")
    ok = False
    try:
        ci.main()
        ok = True
    except SystemExit as e:
        ok = e.code in (0, None)
    except Exception:
        JOB.write("\nSTOP: unexpected error\n" + traceback.format_exc())
    finally:
        sys.argv, sys.stdout, sys.stderr, ci.Car = old
        cc.run = old_run
        if demo:
            ci.FW_OURS, ci.load_profiles = old_fw
        with JOB.lock:
            JOB.ok, JOB.running = ok, False


class Handler(BaseHTTPRequestHandler):
    demo = False

    def log_message(self, *a):
        pass

    def send(self, code, body, ctype="application/json"):
        data = body if isinstance(body, bytes) else json.dumps(body).encode()
        self.send_response(code)
        self.send_header("Content-Type", ctype + "; charset=utf-8")
        self.send_header("Content-Length", str(len(data)))
        self.send_header("Cache-Control", "no-store")
        self.end_headers()
        self.wfile.write(data)

    def allowed(self):          # only this computer's own page may call the API
        host = (self.headers.get("Host") or "").split(":")[0]
        return host in ("127.0.0.1", "localhost") and self.headers.get("X-Token") == TOKEN

    def do_GET(self):
        u = urlparse(self.path)
        if u.path == "/":
            if parse_qs(u.query).get("t", [""])[0] != TOKEN:
                return self.send(403, b"Open the installer from its own window (the address carries a one-time key).", "text/plain")
            return self.send(200, open(os.path.join(BASE, "index.html"), "rb").read(), "text/html")
        if not self.allowed():
            return self.send(403, {"error": "forbidden"})
        if u.path == "/api/info":
            return self.send(200, info(self.demo))
        if u.path == "/api/backups":
            return self.send(200, {"copies": saved_copies(), "folder": BACKUPS})
        if u.path == "/api/job":
            since = int(parse_qs(u.query).get("since", ["0"])[0])
            with JOB.lock:
                return self.send(200, {"n": JOB.n, "action": JOB.action, "running": JOB.running, "ok": JOB.ok, "lines": JOB.lines[since:], "next": len(JOB.lines)})
        self.send(404, {"error": "not found"})

    def do_POST(self):
        if not self.allowed():
            return self.send(403, {"error": "forbidden"})
        try:
            req = json.loads(self.rfile.read(int(self.headers.get("Content-Length") or 0)) or b"{}")
        except Exception:
            return self.send(400, {"error": "bad request"})
        if self.path == "/api/quit":
            self.send(200, {"ok": True})
            threading.Thread(target=self.server.shutdown, daemon=True).start()
            return
        if self.path != "/api/run":
            return self.send(404, {"error": "not found"})
        try:
            argv = build_argv(req)
        except ValueError as e:
            return self.send(400, {"error": str(e)})
        if self.demo:
            FakeCar.case = req.get("demoCase") if req.get("demoCase") in ("other", "narrow") else ""
            if req.get("demoSet") in list(ci.LANGS) + ["mixed"] and req["demoSet"] != FakeCar.shown and not JOB.running:
                FakeCar.fill(req["demoSet"])
        with JOB.lock:
            if JOB.running:
                return self.send(409, {"error": "another step is still running"})
            JOB.lines, JOB.running, JOB.ok, JOB.action, JOB.n = [], True, None, req["action"], JOB.n + 1
        threading.Thread(target=run_job, args=(req["action"], argv, self.demo), daemon=True).start()
        self.send(200, {"n": JOB.n})


def main():
    ap = argparse.ArgumentParser(description="OwlDrive Installer (browser page for the NBT Evo app installer)")
    ap.add_argument("--demo", action="store_true", help="simulated head unit: try the page without a car")
    ap.add_argument("--port", type=int, default=0, help="local port (default: any free one)")
    ap.add_argument("--no-browser", action="store_true", help="do not open the browser automatically")
    args = ap.parse_args()
    Handler.demo = args.demo
    srv = ThreadingHTTPServer(("127.0.0.1", args.port), Handler)
    url = "http://127.0.0.1:%d/?t=%s" % (srv.server_address[1], TOKEN)
    out = sys.__stdout__ or sys.stdout
    try:
        out.write("OwlDrive Installer is running%s.\nPage: %s\nKeep this window open while you use the page. Close it to stop.\n" % (" (DEMO)" if args.demo else "", url))
        out.flush()
    except Exception:
        pass
    if not args.no_browser:
        threading.Timer(0.4, lambda: webbrowser.open(url)).start()
    try:
        srv.serve_forever()
    except KeyboardInterrupt:
        pass


if __name__ == "__main__":
    main()
