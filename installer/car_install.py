#!/usr/bin/env python3
"""car_install.py - light one-login installer for the NBT-Evo HMI apps.

Opens ONE SSH connection (paramiko) and runs everything over it - so you type the
password once, not once per file. App-selectable, framework safety-gate, upload +
readback verify, per-app VERSION stamping. All our apps are read-only / reversible
by `rm`, so there's no flashing and nothing to brick here.

RUN FROM WINDOWS. The car's link-local (169.254.x.x) lives on the Windows ENET
adapter; WSL's NAT usually can't reach it. Needs paramiko:  py -m pip install paramiko

Examples (from the repo root, the project folder):
  # dry run - connect, gate-check, list what WOULD install, write nothing:
  py build\\deploy\\car_install.py --apps HealthOwl,TuningOwl --dry-run

  # install the pilot and remove every other app (zero 42861 contention):
  py build\\deploy\\car_install.py --apps HealthOwl,TuningOwl --park-others

  # install everything staged in a deploy folder:
  py build\\deploy\\car_install.py --apps all --source DEPLOY_2026-11-28

  # the Turkish (tr) or Russian (ru) build of the apps; without --lang the English one:
  py build\\deploy\\car_install.py --apps all --lang tr

After it finishes: restart iDrive (hold the volume knob until the screen goes dark).
"""
import argparse
import json
import os
import re
import socket
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, "..", ".."))

DEF = dict(
    head="169.254.199.99",
    gateway="auto",              # the apps find the gateway themselves; type an address only to pin it
    password="ts&SK412",
    plugins="/net/hu-omap/fs/sda1/opt/hmi/data/ID5/Plugins",
    fw_dir="/net/hu-omap/fs/sda0/opt/hmi/ID5/lib",
    source=os.path.join(ROOT, "DEPLOY_2026-11-29_cablefree"),
)


def die(msg):
    sys.stderr.write("\nSTOP: " + msg + "\n")
    sys.exit(1)


def local_link_addrs():
    """This computer's link-local (169.254.x.x) addresses = the candidates for the car-side network adapter.
    Windows answers through the host name; macOS and Linux usually do not, so their interface list is read too."""
    found = []
    try:
        found += [ip for ip in socket.gethostbyname_ex(socket.gethostname())[2] if ip.startswith("169.254.")]
    except Exception:
        pass
    if os.name != "nt":
        import subprocess
        for cmd in (["ifconfig", "-a"], ["/sbin/ifconfig", "-a"], ["ip", "-4", "-o", "addr"]):
            try:
                out = subprocess.run(cmd, capture_output=True, timeout=5).stdout.decode(errors="replace")
            except Exception:
                continue
            found += re.findall(r"inet (?:addr:)?(169\.254\.\d+\.\d+)", out)
            if out:
                break
    return sorted(set(found))


def open_sock(head, bind, timeout=4):
    """Open a TCP socket to head:22, binding the SOURCE to the right link-local
    interface. A Windows PC with several 169.254.x.x adapters (ENET + WSL/Hyper-V/
    Bluetooth vSwitches) routes an UNBOUND socket non-deterministically and it
    times out; binding to the Ethernet source fixes it. bind='auto' tries unbound
    first, then every local 169.254.* source until one gets through."""
    cands = []
    if bind and bind.lower() != "auto":
        cands = [bind]
    else:
        cands = [None]  # unbound first (works when there's only one link-local)
        cands += local_link_addrs()
    last = "no candidate source addresses"
    for src in cands:
        s = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
        s.settimeout(timeout)
        try:
            if src:
                s.bind((src, 0))
            s.connect((head, 22))
            if src:
                print("  (bound source %s)" % src)
            s.settimeout(None)
            return s
        except Exception as e:
            last = "%s via %s" % (e, src or "unbound")
            try:
                s.close()
            except Exception:
                pass
    raise OSError(last)


def load_versions(key="apps"):
    try:
        return json.load(open(os.path.join(HERE, "versions.json"))).get(key, {})
    except Exception:
        return {}


class Car:
    """One SSH connection; every command below reuses it (one login total)."""

    def __init__(self, head, password, bind="auto"):
        try:
            import paramiko
        except ImportError:
            die("paramiko is not installed. Run:  py -m pip install paramiko")
        try:
            sock = open_sock(head, bind)
        except Exception as e:
            die("could not reach %s:22 (%s).\n  - Is SSH enabled (Bavarian client, re-locks each reboot)?\n"
                "  - ENET cable in?  - Right head-unit IP?\n"
                "  (If your PC has several 169.254.x.x adapters, pass --bind <your-ENET-169.254-ip>.)" % (head, e))
        self.cli = paramiko.SSHClient()
        self.cli.set_missing_host_key_policy(paramiko.AutoAddPolicy())
        try:
            self.cli.connect(head, port=22, username="root", password=password,
                             timeout=8, look_for_keys=False, allow_agent=False,
                             banner_timeout=12, sock=sock)
        except Exception as e:
            die("could not open SSH to %s (%s).\n  - Is SSH enabled (Bavarian client, re-locks each reboot)?\n"
                "  - ENET cable in?  - Right head-unit IP?\n"
                "  If it's an algorithm/handshake error, tell me the message and I'll pin the legacy algos." % (head, e))

    def run(self, cmd, data=None, timeout=25):
        sin, sout, serr = self.cli.exec_command(cmd, timeout=timeout)
        if data is not None:
            sin.write(data)
            sin.flush()
            sin.channel.shutdown_write()
        out = sout.read()
        err = serr.read()
        rc = sout.channel.recv_exit_status()
        return rc, out, err

    def close(self):
        try:
            self.cli.close()
        except Exception:
            pass


FW_NAMES = ("libAppFramework.A.so", "libCoreFramework.A.so")
# The framework pair these apps were built against and tested on (the development car, firmware K17052I; byte-identical
# to upstream's approved Y21432J / T21424I pair).
FW_OURS = ("75aff211cfe29e904cdc8545bf8f4e9174c132dc0469e0a7ef84296391ada69f",
           "235d275fbf7eeebaa955641202f971c260be2e49d9addda1227f5eb0316a2156")
FW_OURS_LABEL = "Y21432J / T21424I"
PANELS_OK = ((1280, 480), (1440, 540), (1920, 720))      # 8:3 panels: one layout fits all three
SPLIT_PLUGINS, SPLIT_FW = DEF["plugins"], DEF["fw_dir"]
LOCAL_PLUGINS, LOCAL_FW = "/var/opt/hmi/data/ID5/Plugins", "/opt/hmi/ID5/lib"
PANEL_CMD = "LD_LIBRARY_PATH=/opt/sys/lib:/lib:/usr/lib /opt/sys/bin/LayerManagerControl get screen 0"


def load_profiles():
    """Upstream's list of NBT Evo firmware and their framework hashes: {label: (app_sha, core_sha)}."""
    try:
        raw = json.load(open(os.path.join(HERE, "framework_profiles.json")))
        return {k.replace("NBTevo_", ""): (v["app"], v["core"]) for k, v in raw.items() if not v.get("capture_only")}
    except Exception:
        return {}


def connect(args):
    """One SSH login. On a head unit that is not split into two nodes the default (Qnet) paths do not exist, so
    the local ones are used there."""
    car = Car(args.head, args.password, args.bind)
    rc, out, _ = car.run("uname -a")
    if rc == 0 and b"QNX" in out and b"hu-jacinto" not in out:
        if args.plugins == SPLIT_PLUGINS:
            args.plugins = LOCAL_PLUGINS
        if args.fw_dir == SPLIT_FW:
            args.fw_dir = LOCAL_FW
        print("  (single-node head unit: using %s)" % args.plugins)
    return car


def gate_check(car, fw_dir, skip, allow_other=False):
    """Identify the head unit and decide whether these apps may be installed. Returns {"screen": (w, h) or None}."""
    import hashlib
    rc, out, _ = car.run("uname -a")
    u = out.decode(errors="replace").strip()
    print("  uname: " + u)
    if not (rc == 0 and "QNX" in u and "6.5.0" in u and u.endswith("armle")):
        die("head unit did not report 'QNX ... 6.5.0 ... armle'. This is not an NBT Evo head unit (an EntryNav2 or\n"
            "  iDrive 7 unit needs a different build of the apps, which does not exist yet).")
    firmware = ""
    for cmd in ("cat /etc/nbt_version.txt", "cat /opt/sys/etc/nbt_version.txt", "cat /net/hu-omap/opt/sys/etc/nbt_version.txt"):
        rc, out, _ = car.run(cmd + " 2>/dev/null")
        m = re.search(r"NBTevo_([A-Z]\d{5}[A-Z])", out.decode(errors="replace"))
        if m:
            firmware = m.group(1)
            break
    print("  firmware: %s" % (firmware or "unknown"))

    pair = []
    for name in FW_NAMES:
        data = b""
        for d in (fw_dir, fw_dir.replace("/opt/hmi/ID5/lib", "/repository/istep/opt/hmi/ID5/lib")):
            rc, data, _ = car.run("cat %s/%s" % (d, name), timeout=60)
            if rc == 0 and data:
                break
        if not data:
            die("could not read %s from the head unit (%s). Without it the apps cannot be matched to this car." % (name, fw_dir))
        pair.append(hashlib.sha256(data).hexdigest())
        print("  framework %-22s %6d bytes  sha256 %s..." % (name, len(data), pair[-1][:12]))
    pair = tuple(pair)
    known = sorted(k for k, v in load_profiles().items() if v == pair)

    screen = None
    for cmd in ("on -f hu-omap sh -c '%s'" % PANEL_CMD, PANEL_CMD):
        rc, out, err = car.run(cmd + " 2>/dev/null")
        m = re.search(r"resolution:\s*x\s*=\s*(\d{2,4}),\s*y\s*=\s*(\d{2,4})", (out + err).decode(errors="replace"))
        if m:
            screen = (int(m.group(1)), int(m.group(2)))
            break
    print("  screen: %s" % ("%dx%d" % screen if screen else "unknown"))

    if pair == FW_OURS:
        print("  framework: the version these apps were built and tested on (%s)" % FW_OURS_LABEL)
        print("  framework gate: OK")
    elif known:
        print("  framework: another known NBT Evo version (%s)" % ", ".join(known))
        if not (allow_other or skip):
            die("this head unit has a different framework version (%s) than the one these apps were built and tested\n"
                "  on (%s). They are expected to load, but that is unproven. To try it as an early beta, allow it\n"
                "  explicitly (page: Connection settings; command line: --allow-other-framework)." % (", ".join(known), FW_OURS_LABEL))
        print("  framework gate: OK (early beta on %s; allowed by you)" % ", ".join(known))
    else:
        print("  framework: UNKNOWN version, not in the list of NBT Evo firmware")
        if not skip:
            die("this head unit's framework is not a known NBT Evo version. Do NOT install.\n"
                "  (Send the log; override only if you are certain: --skip-gate.)")
        print("  framework gate: OVERRIDDEN with --skip-gate")
    if screen and screen not in PANELS_OK:
        if not skip:
            die("this head unit has a %dx%d screen. The apps are laid out for the wide screens (1280x480, 1440x540,\n"
                "  1920x720); a layout for this narrower screen does not exist yet." % screen)
        print("  screen %dx%d is not supported; continuing because of --skip-gate" % screen)
    return {"screen": screen, "firmware": firmware}


def list_installed(car, plugins):
    rc, out, _ = car.run("ls %s 2>/dev/null" % plugins)
    # This QNX `ls` lists . and .. ; NEVER let them reach an rm -rf (Plugins/.. =
    # the parent HMI data dir, and old QNX rm may not refuse it). Keep real names only.
    return [x for x in out.decode(errors="replace").split()
            if x and x not in (".", "..") and "/" not in x]


def app_files(src_app):
    """Local files to send for one app (everything in the folder except gateway-ip.txt,
    which the installer regenerates from --gateway)."""
    return [f for f in sorted(os.listdir(src_app))
            if os.path.isfile(os.path.join(src_app, f)) and f != "gateway-ip.txt"]


# Our own apps that were archived on 2026-11-30 (user decision, the project notes). Every install removes them from
# the car if they are still there, so the menu only shows the current set. Fixed names, no wildcards.
# 2026-12-04: the apps were renamed (user: no "deck" in the names). RENAMED = old id -> new id. The old folders count
# as retired; a renamed app takes over the saved settings (*.prefs) of its old folder when it is installed.
RENAMED = {"TuningDeck": "TuningOwl", "HealthDeck": "HealthOwl", "LaunchDeck": "LaunchOwl", "SportDial": "SportOwl",
           "TrackDial": "TrackOwl", "EngineDial": "EngineOwl", "XDriveControl": "XDriveOwl", "ExhaustFlap": "ExhaustOwl",
           "TuningDeckFS": "TuningOwlFS", "HealthDeckFS": "HealthOwlFS", "SportDialFS": "SportOwlFS",
           "TrackDialFS": "TrackOwlFS", "EngineDialFS": "EngineOwlFS", "XDriveFS": "XDriveOwlFS"}
ARCHIVED = ("EngineDeck", "EcoDeck", "TyreDeck", "TrackDeck", "SignalScout", "MHDMapSwitch",
            "EngineOwl",           # retired 2026-12-04 (after the car visit)
            "EngineOwlFS"          # retired 2026-12-21 (user): replaced by Dyno Owl (DynoOwlFS) on the same menu slot
            ) + tuple(sorted(RENAMED))


# ---- language of the apps (2026-12-28): one build per language, same folder names, menu slots and versions -------------------------
LANGS = {"en": "English", "tr": "Turkish", "ru": "Russian"}
LANG_FILE = "language.txt"           # in the top folder of a Turkish / Russian app set, written by build/stage_owl.py


def lang_source(source, lang):
    """The folder with the apps of one language: the English set is <source>, the others lie beside it as <source>-tr, <source>-ru."""
    return source if lang == "en" else source.rstrip("/\\") + "-" + lang


def source_lang(source):
    """The language a set says it is; a set without the note is English."""
    try:
        return io_read(os.path.join(source, LANG_FILE)).strip()
    except Exception:
        return "en"


def version_stamp(ver, lang):
    """The VERSION file on the head unit. Line 1 = version, as always; a second line only for another language than English."""
    return ("%s\n" % ver + ("" if lang == "en" else "lang=%s\n" % lang)).encode()


def car_langs(car, plugins, inv):
    """{app: language} of the apps with a VERSION stamp of this installer. No second line = English (also every build before 2026-12-28)."""
    out = {}
    for a in inv:
        if inv[a][0]:
            rc, data, _ = car.run("cat %s/%s/VERSION 2>/dev/null" % (plugins, a))
            m = re.search(r"^lang=([a-z]{2})\s*$", data.decode(errors="replace"), flags=re.M) if rc == 0 else None
            out[a] = m.group(1) if m else "en"
    return out


def print_langs(langs):
    """One line per app that is not English; the page reads them. An all-English head unit prints nothing."""
    for a in sorted(langs):
        if langs[a] != "en":
            print("  language on car: %s=%s" % (a, langs[a]))


def carry_settings(car, plugins, new, inv):
    """Copy the *.prefs files of the app's old-named folder into its new folder (gauge choices, colours, rows)."""
    for old, n in RENAMED.items():
        if n != new or old not in inv or not inv[old][0]:      # only from OUR stamped build of the old name
            continue
        rc, out, _ = car.run("ls %s/%s 2>/dev/null" % (plugins, old))
        for f in [x for x in out.decode(errors="replace").split() if x.endswith(".prefs") and SAFE_NAME.match(x)]:
            rc, data, _ = car.run("cat %s/%s/%s" % (plugins, old, f))
            if rc == 0 and data:
                car.run("cat > %s/%s/%s" % (plugins, new, f), data=data)
                print("  kept settings    %s/%s -> %s" % (old, f, new))

BRIDGE = "diagbridge"
BRIDGE_ENV = "LD_LIBRARY_PATH=/lib:/usr/lib:/boot/lib:/opt/sys/lib:/opt/car/lib"


def omap_path(plugins):
    """The Plugins dir as the HMI node (hu-omap) sees it, from the Qnet path used over SSH."""
    pre = "/net/hu-omap/fs/sda1/"
    return "/var/" + plugins[len(pre):] if plugins.startswith(pre) else plugins


def find_bridge(car, plugins):
    rc, out, _ = car.run("ls %s/*/%s 2>/dev/null" % (plugins, BRIDGE))
    found = [x for x in out.decode(errors="replace").split() if x.endswith("/" + BRIDGE)]
    return found[0] if found else None


def read_bridge_log(car):
    """The cable-free link's own log on the head unit, or '' when there is none yet."""
    for cmd in ("on -f hu-omap cat /tmp/diagbridge.log", "cat /net/hu-omap/tmp/diagbridge.log", "cat /tmp/diagbridge.log"):
        rc, out, _ = car.run(cmd)
        if rc == 0 and out.strip():
            return cmd, out.decode(errors="replace")
    return "", ""


def run_probe(car, plugins):
    """Read-only test of the cable-free link (the route used with nothing in OBD).
    1. If an app has already started the link on this head unit, its own log says whether it came up: that is the
       answer, and no second program is started beside the running one.
    2. Otherwise the link program is started once with --probe. Files copied over SSH arrive without the right to be
       run and this head unit has no chmod, so the test runs a temporary copy made on top of a copy of /bin/sh (which
       keeps that file's rights) and removes it afterwards.
    Until 2026-12-12 step 2 ran the file directly, always got "Permission denied" and reported that the link did not
    come up, also on cars where every app read fine (GitHub issues 1 and 2)."""
    path = find_bridge(car, plugins)
    if not path:
        die("no %s found under %s - install the apps first" % (BRIDGE, plugins))
    cmd, log = read_bridge_log(car)
    opens = [l for l in log.splitlines() if "tunnel open:" in l]
    if opens:
        print("\n--- the link's own log on the head unit ---\n$ %s\n%s" % (cmd, log[-3000:].rstrip()))
        last = opens[-1].split("tunnel open:", 1)[1].strip()
        if last.startswith("up"):
            print("\n==> CABLE-FREE LINK IS UP on this car (an app opened it; this is the link's own record).")
        else:
            print("\n==> the link was started by an app and reported: %s - send me this output." % last)
        return
    local = omap_path(plugins) + path[len(plugins):]
    tmp = "/tmp/owlprobe.%08x" % int.from_bytes(os.urandom(4), "big")   # own name per run; removed first, so a file or link left under that name is never written through
    attempts = [
        ("on the HMI node (hu-omap)", "on -f hu-omap sh -c 'rm -f %s; cp /bin/sh %s && cat %s > %s && %s %s --probe; rc=$?; rm -f %s; exit $rc'"
                                      % (tmp, tmp, local, tmp, BRIDGE_ENV, tmp, tmp)),
        ("on the SSH node", "rm -f %s; cp /bin/sh %s && cat %s > %s && %s %s --probe; rc=$?; rm -f %s; exit $rc" % (tmp, tmp, path, tmp, BRIDGE_ENV, tmp, tmp)),
    ]
    started = False
    for label, cmd in attempts:
        print("\n--- probe %s ---\n$ %s" % (label, cmd))
        rc, out, err = car.run(cmd, timeout=90)
        text = (out + err).decode(errors="replace").strip()
        print(text if text else "(no output)")
        print("exit code %d" % rc)
        if "tunnel: UP" in text:
            print("\n==> CABLE-FREE LINK IS UP on this car. 'OK' lines = units readable with nothing in OBD.")
            return
        if "tunnel:" in text:
            started = True
    if started:
        print("\n==> the test program ran, but the link did not come up - send me this output.")
    else:
        print("\n==> NOT TESTED: the test program could not be started on the head unit. This says nothing about the link.\n"
              "    Open one of the apps on the car for a few seconds, then run this test again: it then reads the link's own log.")


def show_fs_log(car):
    """Read-only: the full-screen renderer's own log (V2 apps). It appends one block per start."""
    for cmd in ("on -f hu-omap cat /dev/shmem/fsrender.log", "cat /net/hu-omap/dev/shmem/fsrender.log", "cat /dev/shmem/fsrender.log"):
        rc, out, _ = car.run(cmd)
        if rc == 0 and out.strip():
            print("$ %s\n%s" % (cmd, out.decode(errors="replace")[-6000:]))
            return
    print("no fsrender.log yet (the renderer only starts when a full-screen app page is opened)")


def show_bridge_log(car):
    for cmd in ("on -f hu-omap cat /tmp/diagbridge.log", "cat /net/hu-omap/tmp/diagbridge.log", "cat /tmp/diagbridge.log"):
        rc, out, _ = car.run(cmd)
        if rc == 0 and out.strip():
            print("$ %s\n%s" % (cmd, out.decode(errors="replace")[-6000:]))
            break
    else:
        print("no diagbridge.log yet (the bridge only starts when an app cannot reach the gateway over HSFZ)")
    for cmd in ("on -f hu-omap cat /tmp/lightworker.log", "cat /net/hu-omap/tmp/lightworker.log", "cat /tmp/lightworker.log"):      # Light Owl's own log
        rc, out, _ = car.run(cmd)
        if rc == 0 and out.strip():
            print("$ %s\n%s" % (cmd, out.decode(errors="replace")[-6000:]))
            return


SAFE_NAME = re.compile(r"^[A-Za-z0-9_.+-]+$")
SAFE_FILE = re.compile(r"^[A-Za-z0-9_.+ -]+$")
BACKUP_META = ".deck-backup.json"
SLOT_MIN, SLOT_MAX = 100, 999        # menu connector ids the installer will write (ours and upstream's are 100..242)
SLOT_TAG = re.compile(rb"(<type>\s*Etch\s*</type>\s*<id>\s*)(\d+)(\s*</id>)")


def set_manifest_slot(data, slot):
    """The manifest bytes with the menu connector id replaced. Exactly one such tag must exist."""
    out, n = SLOT_TAG.subn(lambda m: m.group(1) + str(slot).encode() + m.group(3), data)
    if n != 1:
        die("cannot change the menu slot: expected one connector id in the manifest, found %d" % n)
    return out


def manifest_id(text):
    """The menu connector (Etch) id from a plugin manifest; '' if none."""
    m = re.search(r"<type>\s*Etch\s*</type>\s*<id>\s*(\d+)\s*</id>", text) or re.search(r"<id>\s*(\d+)\s*</id>", text)
    return m.group(1) if m else ""


def local_id(src, app):
    try:
        return manifest_id(io_read(os.path.join(src, app, app + ".manifest")))
    except Exception:
        return ""


def io_read(path):
    with open(path, "r", encoding="utf-8", errors="replace") as f:
        return f.read()


# ---- self-pause of our apps after repeated quick iDrive restarts (package 34, build/src/owl_pause.h) -------------------------
PAUSE_LIMIT, PAUSE_MAX = 3, 5
CRASH_FILE = "opt/sys/persistence/early/pers_CSI_NBTRecoveryManager"      # BMW's own crash counter: only ever read
CRASH_LIMIT = 30


def pause_file(plugins):
    """Our counter file: beside the Plugins folder, so it survives a reinstall of the apps."""
    return plugins.rstrip("/").rsplit("/", 1)[0] + "/owlpause.state"


def pause_record(count, note=0):
    """The 24-byte record of owl_pause.h owp_encode(): "OWLPAUSE01 c n ssssssss\\n", s = FNV-1a over the first 15 bytes."""
    head = b"OWLPAUSE01 %d %d " % (count, 1 if note else 0)
    s = 2166136261
    for c in head:
        s = ((s ^ c) * 16777619) & 0xFFFFFFFF
    return head + b"%08X\n" % s


def pause_decode(data):
    """(count, note), or None for anything that is not exactly one of our records (the apps then count from 0)."""
    for c in range(PAUSE_MAX + 1):
        for n in (0, 1):
            if data == pause_record(c, n):
                return c, n
    return None


def crash_decode(data):
    """BMW's crash counter from its storage file, or None on any doubt. Layout read from the one copy we have (firmware N18092I, value 0):
    [checksum:4] [length of the rest:4] ... at 0x9A [length of the fields:4], then fields [id:1][value]: 0, 1, 2 one byte each, 3 = 16 bit,
    4 = firmware text with a 4-byte length, 5 = 32 bit. That field 3 is the counter is INFERRED from the order of the fields, not proven."""
    u32 = lambda o: int.from_bytes(data[o:o + 4], "little")
    if not 170 <= len(data) <= 400 or u32(4) != len(data) - 8 or u32(0x9A) != len(data) - 0x9E:
        return None
    f = data[0x9E:]
    if not (f[0] == 0 and f[2] == 1 and f[4] == 2 and f[6] == 3 and f[9] == 4):
        return None
    n = int.from_bytes(f[10:14], "little")
    if n > 40 or not f[14:14 + n].startswith(b"NBTevo_") or len(f) != 14 + n + 5 or f[14 + n] != 5:
        return None
    v = int.from_bytes(f[7:9], "little")
    return v if v <= 200 else None


def show_pause(car, plugins):
    """Read-only: do our apps run or are they paused, and what does BMW's own counter say. One line each; the page reads them."""
    rc, data, _ = car.run("cat %s 2>/dev/null" % pause_file(plugins))
    rec = pause_decode(data) if rc == 0 else None
    count, live = rec[0] if rec else 0, None
    for cmd in ("on -f hu-omap cat /tmp/owl_pause 2>/dev/null", "cat /net/hu-omap/tmp/owl_pause 2>/dev/null", "cat /tmp/owl_pause 2>/dev/null"):
        rc, out, _ = car.run(cmd)
        m = re.match(rb"OWLP1 \d{10} ([01]) ([0-5]) [01]\n$", out) if rc == 0 else None
        if m:
            live = (m.group(1) == b"1", int(m.group(2)))         # this start's decision and the counter it began with
            break
    paused = live[0] if live else count >= PAUSE_LIMIT
    shown = live[1] if paused and live else count
    print("  self-pause: %s | counted=%d | limit=%d | file=%s" % ("paused" if paused else "running", shown, PAUSE_LIMIT, "ok" if rec else "none" if not data else "unreadable (counts as 0)"))
    v = None
    for p in ("/net/hu-omap/fs/sda1/" + CRASH_FILE, "/var/" + CRASH_FILE):
        rc, data, _ = car.run("cat %s 2>/dev/null" % p)
        if rc == 0 and data:
            v = crash_decode(data)
            break
    print("  BMW crash counter: %s | limit=%d | read only; its place in BMW's file is inferred, not yet confirmed on a car" % ("unknown" if v is None else v, CRASH_LIMIT))
    return paused


def reset_pause(car, plugins, why):
    """Our own counter back to 0. BMW's files are never written."""
    p, rec = pause_file(plugins), pause_record(0)
    rc, _, err = car.run("cat > %s" % p, data=rec)
    rc2, back, _ = car.run("cat %s" % p)
    if rc != 0 or back != rec:
        print("  WARNING: could not reset the restart counter (%s): %s" % (p, err.decode(errors="replace").strip() or "read back differently"))
        return False
    print("  restart counter of our apps set to 0 (%s)" % why)
    return True


def older_left(inv, going, want, versions):
    """Apps of ours that stay on the head unit in a build of another package: they do not know the new pause and bring their own link program."""
    return sorted(a for a in inv if a in versions and a not in going and a not in want and inv[a][0] and inv[a][0] != versions[a])


def inventory(car, plugins):
    """Everything in the Plugins folder now: {name: (version, id)}. version '' = no VERSION stamp of this installer
    (an app from another installer, or a very old build)."""
    inv = {}
    for a in list_installed(car, plugins):
        if not SAFE_NAME.match(a):
            continue
        rc, out, _ = car.run("cat %s/%s/VERSION 2>/dev/null" % (plugins, a))
        ver = out.decode(errors="replace").strip().split("\n")[0].strip() if rc == 0 else ""
        rc, out, _ = car.run("cat %s/%s/*.manifest 2>/dev/null" % (plugins, a))
        inv[a] = (ver, manifest_id(out.decode(errors="replace")))
    return inv


def print_inventory(inv):
    for a in sorted(inv):
        print("  on car: %s | version=%s | id=%s" % (a, inv[a][0] or "-", inv[a][1] or "-"))
    if not inv:
        print("  on car: (no app folders)")


def backup_app(car, plugins, name, dest):
    """Download one app folder from the head unit and compare sizes. Returns (files, bytes). Stops the run on any
    doubt, so nothing is deleted without a complete copy."""
    count = [0, 0]
    execs = []
    top = "%s/%s" % (plugins, name)

    def walk(rdir, ldir):
        rc, out, _ = car.run("ls -l %s" % rdir)
        if rc != 0:
            die("backup of %s: cannot list %s" % (name, rdir))
        os.makedirs(ldir, exist_ok=True)
        for line in out.decode(errors="replace").splitlines():
            parts = line.split()
            if len(parts) < 9 or line[0] not in "-d":
                continue
            fname = " ".join(parts[8:])
            if fname in (".", "..") or "/" in fname:
                continue
            if line[0] == "d":
                walk(rdir + "/" + fname, os.path.join(ldir, fname))
                continue
            rc, data, _ = car.run("cat '%s/%s'" % (rdir, fname.replace("'", "")))
            try:
                size = int(parts[4])
            except ValueError:
                size = -1
            if rc != 0 or (size >= 0 and len(data) != size):
                die("backup of %s: %s came back as %d bytes, the head unit says %d. Nothing was removed." % (name, fname, len(data), size))
            with open(os.path.join(ldir, fname), "wb") as f:
                f.write(data)
            if "x" in parts[0][1:4]:
                execs.append((rdir + "/" + fname)[len(top) + 1:])
            count[0] += 1
            count[1] += len(data)

    walk(top, os.path.join(dest, name))
    if not count[0]:
        die("backup of %s found no files. Nothing was removed." % name)
    with open(os.path.join(dest, name, BACKUP_META), "w", encoding="utf-8") as f:
        json.dump({"app": name, "saved": time.strftime("%Y-%m-%d %H:%M:%S"), "files": count[0], "bytes": count[1], "exec": execs}, f, indent=1)
    return count[0], count[1]


def backup_files(path):
    """Relative paths of the files in a saved copy (without our note file), sorted; stops on odd names."""
    out = []
    for dp, _, fs in os.walk(path):
        for f in fs:
            rel = os.path.relpath(os.path.join(dp, f), path).replace(os.sep, "/")
            if rel == BACKUP_META:
                continue
            if not all(SAFE_FILE.match(p) for p in rel.split("/")):
                die("saved copy has a file name this installer will not send: %s" % rel)
            out.append(rel)
    return sorted(out)


def restore_app(car, plugins, path, inv, dry):
    """Put one saved app folder back on the head unit, byte for byte."""
    path = os.path.abspath(path)
    name = os.path.basename(path)
    if not SAFE_NAME.match(name) or not name.strip(".") or not os.path.isdir(path):
        die("not a saved app folder: %s" % path)
    files = backup_files(path)
    manifests = [f for f in files if "/" not in f and f.endswith(".manifest")]
    if not manifests:
        die("%s has no .manifest file, so it is not an app folder" % path)
    if name in inv:
        die("%s is already on the head unit. Remove it first (a copy is saved), then restore this one." % name)
    slot = manifest_id(io_read(os.path.join(path, manifests[0])))
    for other in sorted(inv):
        if slot and inv[other][1] == slot:
            die("menu slot conflict: %s (saved copy) and %s (on the head unit) both use menu slot %s. Remove %s first." % (name, other, slot, other))
    try:
        execs = set(json.load(open(os.path.join(path, BACKUP_META), encoding="utf-8")).get("exec", []))
    except Exception:
        execs = set()
    if dry:
        print("  would restore    %s  (%d files, menu slot %s)" % (name, len(files), slot or "-"))
        return
    root = "%s/%s" % (plugins, name)
    for d in sorted({"/".join(f.split("/")[:-1]) for f in files}):
        rc, _, err = car.run("mkdir -p '%s%s'" % (root, "/" + d if d else ""))
        if rc != 0:
            die("mkdir for %s failed: %s" % (name, err.decode(errors="replace")))
    for f in files:
        data = open(os.path.join(path, f.replace("/", os.sep)), "rb").read()
        remote = "%s/%s" % (root, f)
        rc, _, err = car.run("cat > '%s'" % remote, data=data)
        if rc != 0:
            die("upload %s/%s failed: %s" % (name, f, err.decode(errors="replace")))
        rc, back, _ = car.run("cat '%s'" % remote)
        if back != data:
            die("verify FAILED for %s/%s (got %d bytes, sent %d)" % (name, f, len(back), len(data)))
        if f in execs:
            rc, _, _ = car.run("chmod 755 '%s'" % remote)
            if rc != 0:
                print("  WARNING: could not mark %s/%s as executable; the app may need it" % (name, f))
    inv[name] = ("", slot)
    print("  restored         %s  (%d files, verified)" % (name, len(files)))


def remove_app(car, plugins, name, inv, ours, backup_dir, dry, why="removed"):
    """Remove one app folder. A copy is saved first unless it is one of our own stamped builds (those can simply be
    installed again)."""
    if not SAFE_NAME.match(name) or name in (".", ".."):
        die("refusing to remove a folder with this name: %r" % name)
    if name not in inv:
        print("  not on the car   %s" % name)
        return
    reinstallable = name in ours and inv[name][0]
    if dry:
        print("  would remove     %s%s" % (name, "" if reinstallable or not backup_dir else "  (a copy is saved on this computer first)"))
        return
    if backup_dir and not reinstallable:
        n, b = backup_app(car, plugins, name, backup_dir)
        print("  saved a copy     %s  (%d files, %d bytes) -> %s" % (name, n, b, os.path.join(backup_dir, name)))
    car.run("rm -rf %s/%s" % (plugins, name))
    print("  %-16s %s" % (why, name))


def main():
    ap = argparse.ArgumentParser(description="Light one-login installer for the NBT-Evo apps.")
    ap.add_argument("--apps", help="comma list (HealthOwl,TuningOwl,...) or 'all'")
    ap.add_argument("--probe", action="store_true", help="read-only: run the cable-free tunnel self test on the car (no install)")
    ap.add_argument("--compat", action="store_true", help="read-only: ask the car's control units over the ENET cable which apps can work (no head unit, no install)")
    ap.add_argument("--xdrive-test", action="store_true", help="send the xDrive switch command over the ENET cable (Park, 0 km/h only), read the result, switch back")
    ap.add_argument("--pause-reset", action="store_true", help="end the pause of our apps after repeated iDrive restarts: sets our own restart counter to 0 (works from the next iDrive start)")
    ap.add_argument("--fs-log", action="store_true", help="read-only: show the full-screen renderer log from the car (no install)")
    ap.add_argument("--bridge-log", action="store_true", help="read-only: show the diagbridge log from the car (no install)")
    ap.add_argument("--source", default=DEF["source"], help="deploy folder holding the app subfolders")
    ap.add_argument("--lang", choices=sorted(LANGS), default="en", help="language of the apps to install: en (default), tr or ru; taken from the folder <source>-tr / <source>-ru")
    ap.add_argument("--head", default=DEF["head"], help="head-unit SSH IP")
    ap.add_argument("--gateway", default=DEF["gateway"], help="diagnostic-gateway IP written to gateway-ip.txt")
    ap.add_argument("--password", default=DEF["password"], help="head-unit root password")
    ap.add_argument("--plugins", default=DEF["plugins"], help="remote Plugins dir")
    ap.add_argument("--fw-dir", default=DEF["fw_dir"], help="remote framework lib dir (for the safety gate)")
    ap.add_argument("--bind", default="auto", help="local source IP to bind (fixes multi-169.254-adapter routing); 'auto' tries unbound then each link-local")
    ap.add_argument("--park-others", action="store_true", help="remove every app NOT in --apps (pilot isolation)")
    ap.add_argument("--remove", help="comma list of app folders to remove from the head unit (any app that is on it; may be combined with --apps)")
    ap.add_argument("--backup-dir", default=os.path.join(ROOT, "work", "hu_backups"), help="where copies of removed foreign apps are saved (a dated subfolder is made)")
    ap.add_argument("--no-backup", action="store_true", help="do not save a copy of removed apps")
    ap.add_argument("--slot", help="menu slot to use instead of an app's default, e.g. SportOwl=140,TrackOwl=141 (only for apps in --apps)")
    ap.add_argument("--backup", help="read-only on the head unit: comma list of app folders to copy to this computer (nothing is removed)")
    ap.add_argument("--restore", help="comma list of saved app folders (from the backup folder) to put back on the head unit")
    ap.add_argument("--allow-conflict", action="store_true", help="install even if another app on the head unit uses the same menu connector id")
    ap.add_argument("--keep-archived", action="store_true", help="do NOT remove our archived apps (%s) from the car" % ", ".join(ARCHIVED))
    ap.add_argument("--allow-other-framework", action="store_true", help="early beta: install on a head unit whose framework is another KNOWN NBT Evo version than the one the apps were tested on")
    ap.add_argument("--skip-gate", action="store_true", help="install even on an unknown framework or an unsupported screen (be sure!)")
    ap.add_argument("--dry-run", action="store_true", help="connect + gate-check + list; write nothing")
    args = ap.parse_args()

    if args.compat or args.xdrive_test:          # straight to the car's gateway: no SSH login needed
        import compat_check
        srcs = local_link_addrs() if args.bind.lower() == "auto" else [args.bind]
        if compat_check.run(args.gateway, srcs, args.xdrive_test) is None:
            sys.exit(1)
        return
    if args.probe or args.bridge_log or args.fs_log or args.pause_reset:
        print("Connecting (one login)...")
        car = connect(args)
        try:
            if args.pause_reset:
                show_pause(car, args.plugins)
                if not reset_pause(car, args.plugins, "asked for by you"):
                    die("the restart counter could not be written")
                print("\nDone. The apps start normally at the next iDrive start.")
            if args.probe:
                run_probe(car, args.plugins)
            if args.fs_log:
                show_fs_log(car)
            if args.bridge_log:
                show_bridge_log(car)
        finally:
            car.close()
        return
    if args.restore:                             # put saved copies back; nothing else in the same run
        paths = [p.strip() for p in args.restore.split(",") if p.strip()]
        print("Connecting (one login)...")
        car = connect(args)
        try:
            print("Safety gate:")
            gate_check(car, args.fw_dir, args.skip_gate, args.allow_other_framework)
            inv = inventory(car, args.plugins)
            print_inventory(inv)
            print_langs(car_langs(car, args.plugins, inv))
            for p in paths:
                restore_app(car, args.plugins, p, inv, args.dry_run)
            print("")
            print("(no changes made)" if args.dry_run else "Done. Restart iDrive: hold the volume knob until the screen goes dark.")
        finally:
            car.close()
        return
    if args.backup:                              # copy app folders to this computer; the head unit is only read
        names = [a.strip() for a in args.backup.split(",") if a.strip()]
        if [a for a in names if not SAFE_NAME.match(a) or not a.strip(".")]:
            die("not an app folder name in: %s" % args.backup)
        dest = os.path.join(os.path.abspath(args.backup_dir), time.strftime("%Y%m%d-%H%M%S"))
        print("Connecting (one login)...")
        car = connect(args)
        try:
            inv = inventory(car, args.plugins)
            print_inventory(inv)
            print_langs(car_langs(car, args.plugins, inv))
            for a in names:
                if a not in inv:
                    print("  not on the car   %s" % a)
                    continue
                n, b = backup_app(car, args.plugins, a, dest)
                print("  saved a copy     %s  (%d files, %d bytes) -> %s" % (a, n, b, os.path.join(dest, a)))
            print("")
            print("Done. Nothing on the head unit was changed.")
        finally:
            car.close()
        return
    if not args.apps and not args.remove:
        die("--apps is required (or use --remove / --backup / --restore / --probe / --bridge-log)")

    src = lang_source(os.path.abspath(args.source), args.lang)
    if args.lang != "en" and args.apps and not os.path.isdir(src):
        die("the %s apps are not in this installer (folder not found: %s). Nothing was changed." % (LANGS[args.lang], src))
    if not args.apps:
        src = os.path.abspath(args.source)       # removing only: the names are the same in every language
    elif source_lang(src) != args.lang:
        die("the apps in %s are marked as language '%s', not '%s'. Nothing was changed." % (src, source_lang(src), args.lang))
    if not os.path.isdir(src):
        die("source folder not found: " + src)
    available = sorted(d for d in os.listdir(src) if os.path.isdir(os.path.join(src, d)))
    ours = set(available) | set(ARCHIVED)
    remove = [a.strip() for a in (args.remove or "").split(",") if a.strip()]
    bad = [a for a in remove if not SAFE_NAME.match(a) or not a.strip(".")]      # never ".", ".." or a path
    if bad:
        die("not an app folder name: %s" % ", ".join(bad))
    backup_dir = None if args.no_backup else os.path.join(os.path.abspath(args.backup_dir), time.strftime("%Y%m%d-%H%M%S"))

    if not args.apps:                            # uninstall only
        print("Connecting (one login)...")
        car = connect(args)
        try:
            inv = inventory(car, args.plugins)
            print_inventory(inv)
            print_langs(car_langs(car, args.plugins, inv))
            for a in remove:
                remove_app(car, args.plugins, a, inv, ours, backup_dir, args.dry_run)
            if not args.dry_run:
                reset_pause(car, args.plugins, "removing apps needs restarts")
            print("")
            print("(no changes made)" if args.dry_run else "Done. Restart iDrive: hold the volume knob until the screen goes dark.")
        finally:
            car.close()
        return

    if args.apps.strip().lower() == "all":
        want = available
    else:
        want = [a.strip() for a in args.apps.split(",") if a.strip()]
    missing = [a for a in want if a not in available]
    if missing:
        die("not in %s: %s\n  available: %s" % (src, ", ".join(missing), ", ".join(available)))
    both = [a for a in want if a in remove]
    if both:
        die("asked to both install and remove: %s" % ", ".join(both))

    slots = {a: local_id(src, a) for a in want}              # the menu slot each app will be installed with
    for pair in [p.strip() for p in (args.slot or "").split(",") if p.strip()]:
        a, _, v = pair.partition("=")
        if a not in want:
            die("--slot names %s, which is not being installed" % a)
        if not v.isdigit() or not SLOT_MIN <= int(v) <= SLOT_MAX:
            die("menu slot for %s must be a number from %d to %d, got %r" % (a, SLOT_MIN, SLOT_MAX, v))
        slots[a] = str(int(v))

    versions = load_versions()
    print("Source : %s" % src)
    if args.lang != "en":
        print("Language of the apps: %s" % LANGS[args.lang])
    print("Apps   : %s" % ", ".join("%s v%s" % (a, versions.get(a, "0.0.0")) for a in want))
    if any(a.endswith("FS") for a in want):
        print("Drawing program of the full-screen apps: build %s" % load_versions("renderer"))
    print("Cable-free link program: build %s" % load_versions("linkprogram"))
    print("Head   : %s   Gateway: %s   Plugins: %s" % (args.head, args.gateway, args.plugins))
    print("Connecting (one login)...")
    car = connect(args)
    try:
        print("Safety gate:")
        gate = gate_check(car, args.fw_dir, args.skip_gate, args.allow_other_framework)

        inv = inventory(car, args.plugins)       # what is on the head unit now
        print_inventory(inv)
        langs = car_langs(car, args.plugins, inv)
        print_langs(langs)
        show_pause(car, args.plugins)
        retired = [] if args.keep_archived else [a for a in inv if a in ARCHIVED and a not in want and a not in remove]
        going = list(remove) + retired
        if args.park_others:
            going += [a for a in inv if a not in want and a not in going]
        print("Retired apps of ours on the car: %s" % ((", ".join(retired) + " -> will be removed") if retired else "(none)"))

        old = older_left(inv, going, want, versions)
        if old and not args.dry_run:
            print("  WARNING: from an older package and not being updated: %s. Install ALL apps of this package together: older ones do not\n"
                  "  know the pause after repeated restarts and bring an older link program (Health Owl then cannot clear faults)." % ", ".join(old))

        switch = sorted(a for a in want if a in versions and langs.get(a, args.lang) != args.lang)
        if switch:
            print("  language: %s on the head unit is in another language and will be replaced by the %s build" % (", ".join("%s (%s)" % (a, langs[a]) for a in switch), LANGS[args.lang]))
        mixed = sorted(a for a in langs if a in versions and a not in going and a not in want and langs[a] != args.lang)
        if mixed:
            print("  NOTE: these apps stay in another language than %s: %s" % (LANGS[args.lang], ", ".join("%s (%s)" % (a, langs[a]) for a in mixed)))

        # menu slot check: two apps with the same connector id cannot both load
        staying = {a: inv[a][1] for a in inv if a not in going and a not in want and inv[a][1]}
        clashes = []
        for a in want:
            i = slots[a]
            if i != local_id(src, a):
                print("  menu slot: %s uses %s instead of its default %s" % (a, i, local_id(src, a) or "-"))
            clashes += ["%s and %s (on the head unit) both use menu slot %s" % (a, b, i) for b, j in sorted(staying.items()) if i and i == j]
            clashes += ["%s and %s (both being installed) both use menu slot %s" % (b, a, i) for b in want if b < a and i and slots[b] == i]
        for c in clashes:
            print("  CONFLICT: %s" % c)
        replaced = [a for a in want if a in inv and not inv[a][0]]      # same folder name, but not a build of ours
        for a in replaced:
            print("  NOTE: %s on the head unit is a different build; a copy is saved before it is replaced" % a)

        if args.dry_run:
            for a in going:
                remove_app(car, args.plugins, a, inv, ours, backup_dir, True)
            print("\nDRY RUN - would install:")
            for a in want:
                print("  %-16s v%-8s %d files -> %s/%s" %
                      (a, versions.get(a, "0.0.0"), len(app_files(os.path.join(src, a))), args.plugins, a))
            print("\n(no changes made)")
            return
        if clashes and not args.allow_conflict:
            die("menu slot conflict. Remove the other app or leave ours out:\n  " + "\n  ".join(clashes))

        early = [a for a in going if a not in RENAMED]          # old-named folders go AFTER the install (settings are copied from them)
        for a in early:
            remove_app(car, args.plugins, a, inv, ours, backup_dir, False, "removed retired" if a in retired else "removed")

        for a in want:
            sdir = os.path.join(src, a)
            ver = versions.get(a, "0.0.0")
            if a in replaced and backup_dir:
                n, b = backup_app(car, args.plugins, a, backup_dir)
                print("  saved a copy     %s  (%d files, %d bytes) -> %s" % (a, n, b, os.path.join(backup_dir, a)))
            car.run("rm -rf %s/%s" % (args.plugins, a))
            rc, _, err = car.run("mkdir -p %s/%s" % (args.plugins, a))
            if rc != 0:
                die("mkdir %s failed: %s" % (a, err.decode(errors='replace')))
            payload = {}
            for f in app_files(sdir):
                payload[f] = open(os.path.join(sdir, f), "rb").read()
            if slots[a] != local_id(src, a):                  # the slot lives only in the manifest
                payload[a + ".manifest"] = set_manifest_slot(payload[a + ".manifest"], slots[a])
            if os.path.exists(os.path.join(sdir, "gateway-ip.txt")):
                payload["gateway-ip.txt"] = (args.gateway + "\n").encode()
            payload["VERSION"] = version_stamp(ver, args.lang)
            if "fsrender" in payload and gate and gate.get("screen") in PANELS_OK:      # the full-screen renderer draws for this panel
                payload["screen.txt"] = ("%d %d\n" % gate["screen"]).encode()
            for f, data in payload.items():
                remote = "%s/%s/%s" % (args.plugins, a, f)
                rc, _, err = car.run("cat > %s" % remote, data=data)
                if rc != 0:
                    die("upload %s/%s failed: %s" % (a, f, err.decode(errors='replace')))
                rc, back, _ = car.run("cat %s" % remote)
                if back != data:
                    die("verify FAILED for %s/%s (got %d bytes, sent %d)" % (a, f, len(back), len(data)))
                if f in (BRIDGE, "fsrender", "lightworker"):                  # helper programs must be executable
                    car.run("chmod 755 %s" % remote)   # the plugin also does this before launching it
            carry_settings(car, args.plugins, a, inv)
            print("  installed %-16s v%-8s (%d files, verified)%s%s" % (a, ver, len(payload), "" if args.lang == "en" else "  " + LANGS[args.lang], "" if slots[a] == local_id(src, a) else "  menu slot %s" % slots[a]))

        for a in [a for a in going if a in RENAMED]:
            remove_app(car, args.plugins, a, inv, ours, backup_dir, False, "removed old name")

        reset_pause(car, args.plugins, "installing needs restarts")
        print("\nDone. %d app(s) installed + byte-verified." % len(want))
        print("Now restart iDrive: hold the volume knob until the screen goes dark, let it boot.")
        print("Cable-free check (read-only, any time SSH is up):  car_install.py --probe")
    finally:
        car.close()


if __name__ == "__main__":
    main()
