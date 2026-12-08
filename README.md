<p align="center">
  <a href="https://ddsperf.com">
    <picture>
      <source media="(prefers-color-scheme: dark)" srcset="docs/img/logo-yellow.png">
      <img src="docs/img/logo-black.png" alt="DDS Performance" width="340">
    </picture>
  </a>
</p>

<h1 align="center">OwlDrive</h1>

<p align="center">
  <b>Your iDrive screen as a diagnostic and driving-data tool.</b><br>
  Apps for BMW NBT Evo (iDrive 6) and the Bosch MG1 engine control unit.<br>
  They run on the head unit itself, with nothing plugged into the OBD port.
</p>

<p align="center">
  <img src="https://img.shields.io/badge/licence-MIT-ffc20e" alt="MIT licence">
  <img src="https://img.shields.io/badge/head%20unit-NBT%20Evo%20%C2%B7%20iDrive%206-ffc20e" alt="NBT Evo, iDrive 6">
  <img src="https://img.shields.io/badge/engine%20unit-Bosch%20MG1-ffc20e" alt="Bosch MG1">
  <img src="https://img.shields.io/badge/proven%20on-one%20car%20so%20far-555555" alt="Proven on one car so far">
</p>

<p align="center">
  <img src="docs/img/car-xdrive-driving.jpg" alt="xDrive Owl on the screen of a BMW G30 at 104 km/h: torque to both axles" width="100%">
</p>

<p align="center">
  <a href="#whats-new">What's new</a> ·
  <a href="#the-apps">The apps</a> ·
  <a href="#menu-page-versions">Menu-page versions</a> ·
  <a href="#on-the-car">On the car</a> ·
  <a href="#what-is-proven-and-what-is-not">What is proven</a> ·
  <a href="#theoretical-compatibility">Which cars</a> ·
  <a href="#install">Install</a> ·
  <a href="#help-us-add-your-car">Help us add your car</a>
</p>

> **Inspired by [ID6 Apps](https://github.com/inotbarnacle/ID6_apps_prerelease) by inotbarnacle.**
> That project showed that custom apps on the NBT Evo are possible at all, and OwlDrive builds on its work.
> If you drive an F-series BMW, or a car without the MG1 engine unit, look there first: it is the working
> alternative for those cars.

---

## What's new

| Version | Date | In short | On the car |
| --- | --- | --- | --- |
| **v2.23** | 2026-12-07 | Touch in the full-screen apps: the keys can be tapped | not yet tested |
| **v2.22** | 2026-12-07 | One Tuning Owl for 3, 4, 6 and 8 cylinders; new two-column knock page | not yet tested |
| **v2.21** | 2026-12-07 | Sport, Engine and Track Owl read several values per request: faster refresh | not yet tested |
| **v2.20** | 2026-12-07 | Health Owl: Primary scan (12 main units) and Full scan (76 addresses) | not yet tested |
| **v2.19** | 2026-12-07 | An unanswered request is skipped for 30 s instead of slowing every round | not yet tested |
| **v2.18** | 2026-12-06 | Cable-free link opens once at iDrive start: shorter wait for the first values | not yet tested |
| **v2.17** | 2026-12-06 | Cable-free first in every app, no background reading, Tuning Owl SPEED key | not yet tested |
| **v2.16** | 2026-12-06 | Other MG1 engines recognised, 25 psi boost bar, screen size from the installer | not yet tested |
| **v2.10** | 2026-12-04 | Oil values, g-meter from the engine unit, apps open on page entry | tested |

The full list is in [CHANGELOG.md](CHANGELOG.md). Builds marked "not yet tested" passed the host tests and the HMI
emulator; the car test follows.

## Why OwlDrive

- **No cable, no dongle, no phone.** The apps ask the car's control units through the head unit's own internal
  diagnostic link. Start the car, open the app, read the values.
- **Made for the MG1.** Boost target against actual, rail pressure, ignition timing, knock per cylinder: the values a
  tuned B58 driver wants to watch, taken straight from the engine unit.
- **Reads only, unless you say otherwise.** Two apps can send a command to the car, and only when you press their
  button and confirm it. Everything else only reads.
- **Open.** MIT licence, sources, tests and the installer are all here.

## The apps

Each app below is shown as its full-screen version. The pictures in this section are drawn by the same code that
runs in the car, with sample values.

### Health Owl

<img src="docs/img/health.png" alt="Health Owl: fault scan" width="100%">

Reads the stored faults of every control unit in the car.

- Finds out which control units your car has on its first scan, then asks only those.
- One tile per unit with its number of faults; units that are clean or do not answer are marked.
- Each fault with its code and state: present now, confirmed, warning lamp.
- A vehicle page with the engine warning lamp, emission self-tests and brake pad state.

<details>
<summary>More pages</summary>
<br>
<img src="docs/img/health-info.png" alt="Health Owl: vehicle info" width="100%">
</details>

> Fault descriptions are BMW's texts and are not part of this project, so Health Owl shows the codes.
> See [Fault descriptions](#fault-descriptions) for adding them from your own workshop software.

### Tuning Owl

<img src="docs/img/tuning.png" alt="Tuning Owl: target, actual and session range" width="100%">

What the engine unit wants, what it gets, and how far each value has moved in this drive.

- Target and actual for boost, air-fuel ratio, rail pressure, ignition timing, torque, power, coolant and oil pressure.
- Lowest and highest value of the session for every row, with a reset key.
- Knock and misfire count per cylinder, in two columns; cylinders the engine does not have are left out.
- Rows can be reordered and swapped on the screen.
- A probe page that shows, request by request, what your engine unit answers.

<table>
  <tr>
    <td width="50%"><img src="docs/img/tuning-knock.png" alt="Tuning Owl: knock and misfire per cylinder"></td>
    <td width="50%"><img src="docs/img/tuning-probe.png" alt="Tuning Owl: probe page"></td>
  </tr>
  <tr>
    <td align="center">Knock and misfire per cylinder</td>
    <td align="center">Probe: what the engine unit answers</td>
  </tr>
</table>

<details>
<summary>More pages</summary>
<br>
<img src="docs/img/tuning-customise.png" alt="Tuning Owl: customise the rows" width="100%">
</details>

### Sport Owl

<img src="docs/img/sport.png" alt="Sport Owl: boost, oil temperature, torque, power and g-meter" width="100%">

The sport display: four bars and a g-meter.

- Boost, oil temperature, torque and power, each with a mark at its highest value.
- G-meter from the car's own acceleration signals, with the peak shown.
- The boost bar ends at 25 psi. It, and the torque and power bars, move to a larger scale when your car shows more.

### Track Owl

<img src="docs/img/track.png" alt="Track Owl: eight gauges" width="100%">

Eight gauges, and you choose what each one shows.

- Pick each gauge from a list of twelve values, on the screen.
- A peak mark on every gauge, with a reset key.
- Six colours.

<details>
<summary>More pages</summary>
<br>
<img src="docs/img/track-configure.png" alt="Track Owl: choose the gauges" width="100%">
</details>

### Engine Owl

<img src="docs/img/engine.png" alt="Engine Owl: rev ring with power and torque" width="100%">

A rev ring with power and torque in the middle and six values beside it.

- Power is calculated from torque and engine speed.
- Boost in psi and bar at the same time.
- The six values and the colour can be changed on the screen.

<details>
<summary>More pages</summary>
<br>
<img src="docs/img/engine-configure.png" alt="Engine Owl: choose the values" width="100%">
</details>

### xDrive Owl

<img src="docs/img/xdrive.png" alt="xDrive Owl: torque to the front and rear axle" width="100%">

Where the torque goes.

- Torque to the front and to the rear axle in Nm, and the split in percent.
- The paths in the drawing light up only while torque flows through them.
- Speed, gear, engine speed and the measured gear ratio.
- A key for rear-wheel drive. It asks first, works only when the car is stationary and in Park, and lasts until the
  next ignition cycle. This key needs the ENET cable for now.

<table>
  <tr>
    <td width="50%"><img src="docs/img/xdrive-confirm.png" alt="xDrive Owl: confirm rear-wheel drive"></td>
    <td width="50%"><img src="docs/img/xdrive-rwd.png" alt="xDrive Owl: rear-wheel drive"></td>
  </tr>
  <tr>
    <td align="center">It asks before it sends anything</td>
    <td align="center">Rear-wheel drive</td>
  </tr>
</table>

### Launch Owl and Exhaust Owl

| App | What it does |
|---|---|
| **Launch Owl** | Times 0-100 and 100-200 km/h and keeps your best run. |
| **Exhaust Owl** | Factory exhaust flap: automatic, open or closed. |

These two exist only as menu-page apps.

## Menu-page versions

Health, Tuning, Sport, Track and xDrive Owl also come as a second version on BMW's own menu pages, for those who
prefer the standard iDrive look. They show the same values, and both versions can be installed side by side.
This is a photo from the car.

<img src="docs/img/menu-tuning-knock.jpg" alt="Tuning Owl menu page: knock and misfire per cylinder" width="100%">

More photos of the menu-page apps will follow.

## On the car

<img src="docs/img/car-engine.jpg" alt="Engine Owl in the car" width="100%">

All photos on this page are from the development car, with nothing plugged into the OBD port.

- The photo at the top was taken while driving: 104 km/h in fourth gear, 194 Nm split evenly between the axles.
- Engine Owl is from the same visit, with oil pressure and air mass reading.
- Photos of the other apps will follow after the next test drive.

## What is proven, and what is not

**Proven on one car:** BMW G30, NBT Evo with iDrive 6, Bosch MG1CS201 engine unit (B58 six-cylinder, engine-unit
identification 0F26B4), ZF 8HP automatic, xDrive.

| What | State |
|---|---|
| Cable-free reading in every app | Proven on that car |
| Oil temperature and pressure, air mass, xDrive torque values while driving | Proven on that car |
| The installer | Proven on that car |
| The newest additions in this repository: finding the car's control units, the engine-unit check and the cylinder count taken from it, the rear-wheel drive key in the full-screen app, growing bar and rev-ring sizes, the g-meter from the engine unit, the screen size passed to the full-screen apps | Built and tested against simulated control units, not yet driven |
| Any other engine unit, a four-cylinder, a car without xDrive | Not tested on a car |

- Launch Owl, Health Owl and the installer do not depend on the engine.
- Tuning, Sport, Track and Engine Owl read the engine unit with requests taken from that one engine software. On any
  other engine unit the full-screen apps show a notice: **ENGINE UNIT CHECKED IN FILES ONLY** for the unit types in
  the compatibility list below, **ENGINE UNIT NOT VERIFIED** for anything else; values may be missing or wrong.
- xDrive Owl needs all-wheel drive and the 8-speed automatic. Exhaust Owl needs the factory exhaust flap.
- Screens: 1440x540 and 1280x480 NBT Evo panels. The older 800x480 and 960x480 panels are refused by the installer.

Apps that can send a command to the car, only when you press their button and confirm: xDrive Owl and Exhaust Owl.
Everything else only reads.

## Theoretical compatibility

**This list is theory, not test results.** Only the first car in "What is proven" has been driven with these apps.

A car is on the list when two things hold:

1. **Engine unit:** its engine control unit is a Bosch MG1 whose program knows every read request our apps send.
   We checked this in BMW's own software files: the table of readable requests inside each MG1 program, across all
   versions we have, holds all 32 requests the apps use, with the same answer length as on the proven car.
2. **Screen:** it can have the NBT Evo head unit with the wide 1440x540 screen (the 10.25 inch one). The full-screen
   apps are drawn for that size.

| Model | Code | Engines | Model names |
|---|---|---|---|
| 5 Series Sedan, Touring | G30, G31 | B48, B46, B58 | 520i, 528i, 530i, 530e, 535i, 540i |
| 5 Series long wheelbase | G38 | B48, B58 | 520Li, 525Li, 530Li, 540Li |
| 6 Series Gran Turismo | G32 | B48, B58 | 630i, 640i |
| 7 Series | G11, G12 | B48, B58 | 730i, 730Li, 740i, 740Li, 740e |
| X3 | G01 | B48, B46, B58 | X3 sDrive20i, xDrive20i, sDrive30i, xDrive30i, M40i |
| X3 long wheelbase | G08 | B48 | X3 xDrive25i, xDrive28i, xDrive30i |
| X4 | G02 | B48, B46, B58 | X4 xDrive20i, xDrive30i, M40i |
| X3 M, X4 M | F97, F98 | S58 | X3 M, X4 M |

Rear-wheel drive and xDrive versions of these models are both included.

What this list does not promise:

- **Only cars with iDrive 5 or 6.** The same models built later with iDrive 7 have a different head unit.
- **Only the wide screen.** The full-screen apps can now scale to the smaller 1280x480 screen, but nobody has seen
  them on one, so those cars are not on the list.
- **The numbers on screen.** "Knows the request" is checked; that every value is scaled the same on every engine
  is not. Until an engine unit is confirmed on a car the apps show **ENGINE UNIT CHECKED IN FILES ONLY**.
- **Three- and four-cylinder engines:** the knock and misfire rows of the missing cylinders are hidden, based on
  the engine unit's identification as read from BMW's files. Not confirmed on a car.
- **Tuned engine software** can differ from BMW's files.
- **xDrive Owl** needs xDrive and the 8-speed automatic. Exhaust Owl needs the factory exhaust flap.

Not on the list:

- **1, 2, 3 and 4 Series of the F generation** (F20 to F36): the engine unit matches in theory, the screen does not.
  [ID6 Apps](https://github.com/inotbarnacle/ID6_apps_prerelease) is the project to look at for these cars.
- **Diesel engines** (B37, B47, B57): a different engine unit family. Most of our requests do not exist there.
- **V8 engines** (S63, N63: F90 M5, M550i, 750i with iDrive 6): since v2.22 Tuning Owl recognises their engine units
  and reads the second one for cylinders 5-8. This is built from BMW's files only; no V8 car has run it. They join the
  list when an user confirms it. **V12:** not looked at.
- **Front-wheel drive models and Mini:** undecided; their screen sizes are not known to us.

The installer checks the head unit and the screen on every car before it writes anything, whatever this list says.

## Install

You need an ENET cable and SSH enabled on the head unit. The cable is for installing only.

**Windows, nothing else to install:**

1. Download `OwlDriveInstaller-windows.zip` from the [latest release](https://github.com/mygse/dds-owldrive-mg1/releases/latest).
2. Unpack it and double-click `OwlDriveInstaller.exe`.

Windows may warn about an unknown publisher, because the program is not signed. Choose "More info", then "Run anyway".

<details>
<summary>Mac, Linux, or running from the sources (needs Python; tested with 3.11)</summary>
<br>

Type these in **Terminal or PowerShell**, not inside Python:

```
cd installer
python -m pip install paramiko==2.8.1 cryptography==41.0.2 six
python deck_installer.py
```

</details>

A page opens in your browser and leads through the install in numbered steps. The pictures below are from the
installer's demo mode, which simulates a head unit so you can try the page without a car:
`OwlDriveInstaller.exe --demo` (or `python deck_installer.py --demo`)

<img src="docs/img/installer-overview.png" alt="OwlDrive Installer: check the car and see what is on the head unit" width="100%">

**1. Check the car.** The check only reads. It identifies the head unit's firmware, framework and screen, and
refuses a head unit that does not match these apps. The log on the right shows every step.

**2. See what is on the head unit.** Every app folder is listed, from this installer or any other. You choose Keep
or Remove for each one, and a copy is saved on your computer before someone else's app is removed or replaced.

<img src="docs/img/installer-apps.png" alt="OwlDrive Installer: choose the apps" width="100%">

**3. Choose the apps.** Tick what you want. Each app shows its menu slot, whether it is already on the car, and
whether it can send commands. Two apps that want the same menu slot are reported before anything is installed, and
the slot of an OwlDrive app can be changed here.

<img src="docs/img/installer-confirm.png" alt="OwlDrive Installer: confirm the changes" width="100%">

**4. Confirm.** The page shows exactly what will be installed, removed and kept. Nothing changes until you press
"Yes, do it". Every file is then read back from the head unit and compared.

After the install, restart iDrive. The apps appear under My Vehicle. The page also has a read-only test of the
cable-free link and can fetch the logs.

## Help us add your car

If you have an MG1 car that is not the one above, you can help in two minutes:

1. Install Tuning Owl.
2. Open **DID probe** and press **Probe**.
3. Photograph every page of the result and open an issue with the photos, your model and your engine.

That list shows which requests your engine unit answers, and that is how further engine units get added.

## Fault descriptions

Health Owl shows fault codes. The descriptions are BMW's texts and are not part of this project. If you have BMW's
workshop software, `tools/gen_dtc_text.py` builds the description files from your own installation.

## For developers

- **Sources:** `src/` holds the apps, the cable-free link and the data layers; `src/fullscreen/` the full-screen
  renderer.
- **Building:** the apps are built with the QNX 6.5 compiler against the head unit's own HMI framework libraries;
  neither can be distributed here. `tools/build.sh` shows the exact compiler options. The built apps are in
  `installer/apps/`.
- **Tests:** `bash tests/run_all.sh` (Linux or WSL with gcc and python3) runs the data layers against simulated
  control units. No car needed.

## Licence and credits

MIT, see `LICENSE`. Parts adapted from other projects keep their own notices, see `THIRD-PARTY-NOTICES.md`.

The cable-free diagnostic link, the gateway helpers and the window handling of the full-screen renderer are adapted
from the MIT-licensed ID6 Apps project by inotbarnacle.

---

<p align="center">
  Made by <a href="https://ddsperf.com">DDS Performance</a>.<br>
  Not affiliated with or endorsed by BMW AG. Use at your own risk.
</p>
