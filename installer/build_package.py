#!/usr/bin/env python3
"""Build the shareable OwlDrive Installer packages. Run it on the system you are building for.

    python installer/build_package.py              -> installer/dist/
        OwlDriveInstaller/             (Windows)  OwlDriveInstaller.exe  + apps/ + README.txt
        OwlDriveInstaller-macos/       (macOS)    OwlDriveInstaller      + apps/ + README.txt     [must be built ON a Mac]
        OwlDriveInstaller-linux/       (Linux)    OwlDriveInstaller      + apps/ + README.txt
        OwlDriveInstaller-source/      (any)      the Python source, launchers for macOS / Linux / Windows, apps/
    python installer/build_package.py --source-only    only the last one (needs nothing but Python)

The one-file program holds the page, the installer core and Python itself, so the user installs nothing. PyInstaller
cannot build for another system, so the macOS program comes from a Mac (or from the GitHub workflow in
installer/github-workflow-installer.yml, which builds and tests all three). The source package runs everywhere.
On this PC use installer/.venv (pinned to the library versions that worked on the car):
    installer/.venv/Scripts/python.exe installer/build_package.py
"""
import os
import shutil
import stat
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, ".."))
CORE = os.path.join(ROOT, "build", "deploy")
if not os.path.isfile(os.path.join(CORE, "car_install.py")):
    CORE = HERE                      # the published layout: everything lies beside this file
sys.path.insert(0, CORE)
import car_install as ci   # noqa: E402

DIST = os.path.join(HERE, "dist")
PINS = '"paramiko==2.8.1" "cryptography==41.0.2" six'
SYSTEM = "windows" if os.name == "nt" else "macos" if sys.platform == "darwin" else "linux"

README = """OwlDrive Installer - DDS Performance (ddsperf.com)
==================================================
Installs the OwlDrive apps on a BMW NBT Evo (iDrive 5 / 6) head unit over the ENET cable.
What works where
  - Proven on: BMW G30 with NBT Evo (iDrive 6), Bosch MG1CS201 engine unit (B58 six-cylinder), ZF 8HP, xDrive.
  - Launch Owl, Health Owl and the installer do not depend on the engine. Health Owl finds out which control units
    your car has on its first scan (that scan takes a few minutes).
  - Tuning / Sport / Track / Engine Owl read the engine unit with requests taken from that one engine software.
    On another engine unit the full-screen apps show "ENGINE UNIT NOT VERIFIED": values may be missing or wrong.
    Tuning Owl's "DID probe" page shows what your engine unit answers - please send us a photo of it.
  - xDrive Owl needs all-wheel drive and the 8-speed automatic. Exhaust Owl needs the factory exhaust flap.
  - Fault descriptions in Health Owl are not included (they are BMW's texts); without them it shows the codes.

Before you start
  1. Park the car and wake iDrive. Plug the ENET cable into the OBD port and into this computer.
  2. Enable SSH on the head unit with the Bavarian SSH Client (https://ssh.bavarian-aa.uk/).
     SSH locks again every time the head unit restarts.

Start
%(start)s

Use
  1. A page opens in your browser. Keep the small text window open; closing it stops the installer.
  2. On the page: Check the car. Step 2 then lists every app that is on the head unit, from this installer or
     any other, and you choose Keep or Remove for each. In step 3 tick the OwlDrive apps you want. Step 4 shows
     exactly what will be installed, replaced, removed and kept; nothing changes until you confirm it.
  3. Restart iDrive (hold the volume knob until the screen goes dark). The apps are under My Vehicle.

Good to know
  - The check only reads. It compares the head unit's framework with the one these apps were built for and
    refuses to install on a head unit that does not match.
  - Every file is read back and compared after it is sent.
  - Apps from other installers are never touched unless you choose Remove for them. Before such an app is
    removed, or replaced by an OwlDrive app of the same name, a copy is downloaded into the "backups" folder next to
    this program and checked. Step 5 on the page lists these copies; Restore puts one back exactly as it was
    saved (its folder name and its menu slot must be free on the head unit).
  - Two apps that use the same menu slot cannot both load. The page shows every app's slot, tells you which two
    clash, and will not install until that is solved. To keep both, give the OwlDrive app another slot in step 3
    (or press "Use the next free slot for our app"); the installer writes that number into the app as it sends it.
  - To look at the page without a car, start it with --demo (see Start).
  - The page talks only to this computer and to the head unit. Nothing is sent to the internet.
%(notes)s
If the apps show "Our apps are paused": iDrive restarted three times within a minute each. Press Resume, or let iDrive run for
more than a minute, or press End the pause in step 2 of the page. Install all OwlDrive apps of this package together.

Apps that can send a command to the car (only when you press their button): Health Owl (clearing faults, only standing in Park),
xDrive Owl and Exhaust Owl.
Everything else only reads.
"""
START = {
    "windows": "  Double-click OwlDriveInstaller.exe.   Demo without a car: open a command prompt here and run  OwlDriveInstaller.exe --demo",
    "macos": "  The first time: right-click OwlDriveInstaller, choose Open, then Open again (the program is not signed with an\n"
             "  Apple developer certificate, so a plain double-click is refused once).\n"
             "  Demo without a car: in Terminal, in this folder, run  ./OwlDriveInstaller --demo",
    "linux": "  In a terminal, in this folder, run  ./OwlDriveInstaller      Demo without a car:  ./OwlDriveInstaller --demo",
    "source": "  You need Python 3.9 or newer (https://www.python.org/downloads/).\n"
              "  macOS:    double-click  OwlDrive Installer.command   (first time: right-click, Open)\n"
              "  Linux:    in a terminal run  sh owldrive-installer.sh\n"
              "  Windows:  in a command prompt run  py -m pip install " + PINS.replace('"', '') + "  once, then  py deck_installer.py\n"
              "  The macOS and Linux launchers set up their own small Python environment in this folder the first time\n"
              "  (that step needs the internet once). Demo without a car: add  --demo  to the command.",
}
NOTES = {
    "windows": "  - Some virus scanners are suspicious of self-contained programs like this one, and Windows may show\n"
               "    \"Windows protected your PC\" the first time (More info -> Run anyway). The source package avoids both.\n",
    "macos": "  - macOS asks once for permission to find devices on your local network. Allow it, or the head unit\n"
             "    cannot be reached.\n",
    "linux": "",
    "source": "  - macOS asks once for permission to find devices on your local network. Allow it.\n",
}
LAUNCHER = """#!/bin/sh
# OwlDrive Installer - DDS Performance. Starts the installer from its Python source (macOS / Linux).
cd "$(dirname "$0")" || exit 1
PY=python3
command -v "$PY" >/dev/null 2>&1 || { echo "Python 3 is needed: https://www.python.org/downloads/"; printf "Press Enter to close. "; read _; exit 1; }
if [ ! -x .venv/bin/python ]; then
  echo "First start: setting up (needs the internet once)..."
  "$PY" -m venv .venv && .venv/bin/python -m pip install -q %s || { echo "Setup failed."; printf "Press Enter to close. "; read _; exit 1; }
fi
exec .venv/bin/python deck_installer.py "$@"
""" % PINS


def copy_apps(dst, private=False):
    """private=False (shareable packages): the fault-description files (dtc_*.txt = BMW's texts taken from the
    user's own ISTA) are left out; Health Owl then shows codes without descriptions. build/gen_dtc_text.py makes them."""
    src, n = (os.path.join(HERE, "apps") if CORE == HERE else ci.DEF["source"]), 0
    skip = None if private else (lambda d, names: [x for x in names if x.startswith("dtc_") and x.endswith(".txt")])
    for a in sorted(os.listdir(src)):
        if os.path.isdir(os.path.join(src, a)):
            shutil.copytree(os.path.join(src, a), os.path.join(dst, a), ignore=skip)
            n += 1
    return n


def write(path, text, executable=False):
    with open(path, "w", encoding="utf-8", newline="\n") as f:
        f.write(text)
    if executable:
        os.chmod(path, os.stat(path).st_mode | stat.S_IXUSR | stat.S_IXGRP | stat.S_IXOTH)


def fresh(path):
    if os.path.isdir(path):
        shutil.rmtree(path)
    os.makedirs(path)
    return path


def size_mb(path):
    return sum(os.path.getsize(os.path.join(dp, f)) for dp, _, fs in os.walk(path) for f in fs) / 1e6


def build_source():
    out = fresh(os.path.join(DIST, "OwlDriveInstaller-source"))
    for f in ("deck_installer.py", "index.html", "apps.json"):
        shutil.copy2(os.path.join(HERE, f), out)
    for f in ("car_install.py", "compat_check.py", "versions.json", "framework_profiles.json"):
        shutil.copy2(os.path.join(CORE, f), out)
    n = copy_apps(os.path.join(out, "apps"))
    write(os.path.join(out, "OwlDrive Installer.command"), LAUNCHER, True)
    write(os.path.join(out, "owldrive-installer.sh"), LAUNCHER, True)
    write(os.path.join(out, "README.txt"), README % {"start": START["source"], "notes": NOTES["source"]})
    print("source package: %s  (%d apps, %.1f MB)" % (out, n, size_mb(out)))


def build_program():
    name = {"windows": "OwlDriveInstaller", "macos": "OwlDriveInstaller-macos", "linux": "OwlDriveInstaller-linux"}[SYSTEM]
    out, work = fresh(os.path.join(DIST, name)), os.path.join(DIST, "_work")
    sep = os.pathsep
    cmd = [sys.executable, "-m", "PyInstaller", "--noconfirm", "--clean", "--onefile", "--console", "--name", "OwlDriveInstaller",
           "--distpath", out, "--workpath", work, "--specpath", work, "--paths", CORE,
           "--add-data", os.path.join(HERE, "index.html") + sep + ".",
           "--add-data", os.path.join(HERE, "apps.json") + sep + ".",
           "--add-data", os.path.join(CORE, "versions.json") + sep + ".",
           "--add-data", os.path.join(CORE, "framework_profiles.json") + sep + ".",
           "--hidden-import", "car_install", "--hidden-import", "compat_check"]
    if SYSTEM == "windows" and os.path.isfile(os.path.join(HERE, "dds.ico")):
        cmd += ["--icon", os.path.join(HERE, "dds.ico")]
    subprocess.run(cmd + [os.path.join(HERE, "deck_installer.py")], check=True)
    n = copy_apps(os.path.join(out, "apps"))
    write(os.path.join(out, "README.txt"), README % {"start": START[SYSTEM], "notes": NOTES[SYSTEM]})
    shutil.rmtree(work, ignore_errors=True)
    exe = os.path.join(out, "OwlDriveInstaller.exe" if SYSTEM == "windows" else "OwlDriveInstaller")
    print("%s package: %s  (%d apps, %.1f MB, program %.1f MB)" % (SYSTEM, out, n, size_mb(out), os.path.getsize(exe) / 1e6))


if __name__ == "__main__":
    os.makedirs(DIST, exist_ok=True)
    build_source()
    if "--source-only" not in sys.argv:
        build_program()
