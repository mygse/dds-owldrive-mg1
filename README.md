# OwlDrive - apps for BMW NBT Evo (iDrive 6) by DDS Performance

Diagnostic and driving-data apps that run **on the head unit itself**, with nothing plugged into the OBD port.
Made by [DDS Performance](https://ddsperf.com) for cars with the Bosch **MG1** engine control unit.

## What is in it

| App | What it does |
|---|---|
| Health Owl | Reads the stored faults of every control unit the car has (finds them on its first scan) |
| Tuning Owl | Target / actual / min / max of boost, fuel, ignition, torque; knock and misfire per cylinder; a probe page that shows what the engine unit answers |
| Sport Owl | Boost, oil temperature, torque, power and a g-meter |
| Track Owl | Eight gauges of your choice |
| Engine Owl FS | Rev ring with power, torque and six values |
| xDrive Owl | Torque to the front and rear axle; request rear-wheel drive until the next ignition cycle (cable needed) |
| Launch Owl | 0-100 and 100-200 km/h timer |
| Exhaust Owl | Factory exhaust flap: automatic / open / closed |
| Headlight Aim, Calibration | Workshop helpers |

Most apps exist twice: a version on BMW's own menu pages, and a full-screen version ("FS").

## What is proven, and what is not

**Proven on one car:** BMW G30, NBT Evo with iDrive 6, Bosch MG1CS201 engine unit (B58 six-cylinder, engine-unit
identification 0F26B4), ZF 8HP automatic, xDrive.

- Launch Owl, Health Owl and the installer do not depend on the engine.
- Tuning / Sport / Track / Engine Owl read the engine unit with requests taken from that one engine software. On any
  other engine unit the full-screen apps show **ENGINE UNIT NOT VERIFIED**; values may be missing or wrong.
  Open Tuning Owl -> DID probe -> Probe and send us a photo: that is how further engine units get added.
- xDrive Owl needs all-wheel drive and the 8-speed automatic. Exhaust Owl needs the factory exhaust flap.
- Screens: 1440x540 and 1280x480 NBT Evo panels. The older 800x480 / 960x480 panels are refused by the installer.

Apps that can send a command to the car, only when you press their button and confirm: xDrive Owl, Exhaust Owl,
Headlight Aim. Everything else only reads.

## Install

See `installer/`: `python deck_installer.py` opens a page in your browser. It checks the head unit first, lists
every app that is already on it (from any installer), saves a copy before it replaces or removes someone else's
app, and reads every file back after sending it. You need an ENET cable and SSH enabled on the head unit.

## Fault descriptions

Health Owl shows fault codes. The descriptions are BMW's texts and are not part of this project. If you have BMW's
workshop software, `tools/gen_dtc_text.py` builds the description files from your own installation.

## Building

The apps are built with the QNX 6.5 compiler against the head unit's own HMI framework libraries; neither can be
distributed here. `tools/build.sh` shows the exact compiler options. The built apps are in `installer/apps/`.

## Tests

`bash tests/run_all.sh` (Linux or WSL with gcc and python3) runs the data layers against simulated control units.

## Licence

MIT, see `LICENSE`. Parts adapted from other projects keep their own notices, see `THIRD-PARTY-NOTICES.md`.

## Credits

The cable-free diagnostic link, the gateway helpers and the window handling of the full-screen renderer are adapted
from the MIT-licensed ID6 Apps project by inotbarnacle. See `THIRD-PARTY-NOTICES.md`.

Not affiliated with or endorsed by BMW AG. Use at your own risk.
