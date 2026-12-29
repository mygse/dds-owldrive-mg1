<p align="center">
  <b>English</b> · <a href="README.tr.md">Türkçe</a> · <a href="README.ru.md">Русский</a>
</p>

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
  <a href="#dyno-owl-a-dyno-pull-on-your-idrive-screen"><img src="docs/img/car-dyno.jpg" alt="Dyno Owl on the iDrive screen of a BMW G30 after a full-throttle pull: torque and power against engine speed" width="100%"></a>
  <br><sub>Dyno Owl after a real pull on the development car: 451 Nm at 3050 rpm, 339 hp at 6250 rpm, as the engine unit reports them.</sub>
</p>

<p align="center">
  <a href="#whats-new">What's new</a> ·
  <a href="#dyno-owl-a-dyno-pull-on-your-idrive-screen">Dyno Owl</a> ·
  <a href="#the-apps">The apps</a> ·
  <a href="#which-cars">Which cars</a> ·
  <a href="INSTALL.md">Installation guide</a> ·
  <a href="#help-us-add-your-car">Help us add your car</a>
</p>

<p align="center">
  <b><a href="https://github.com/mygse/dds-owldrive-mg1/releases/latest">Download the installer for Windows</a></b>
  &nbsp;·&nbsp; <a href="INSTALL.md">Installation guide</a>
</p>

---

## What's new

Since v2.40 every app has its own version number, which moves only when that app changes. A release is named after the highest app version in it:

| App | Menu page | Full screen |
| --- | --- | --- |
| Sport Owl | v1.20 | v2.42 |
| Track Owl | v1.26 | v2.43 |
| Tuning Owl | v1.23 | v2.43 |
| Health Owl | v1.19 | v2.42 |
| xDrive Owl | v1.22 | v2.42 |
| Dyno Owl | - | v2.43 |
| Launch Owl | v1.16 | - |
| Exhaust Owl | v1.14 | - |

| Version | In short | On the car |
| --- | --- | --- |
| **v2.43** (2026-12-28; every app, see the table above) | All apps now also in Turkish and Russian; the installer installs the language it is shown in. Fixes: lines on full-screen pages were cut off after a middle dot or a degree sign; the pause after repeated iDrive restarts did not work in v2.42; the confirm page of xDrive Owl shows its whole safety line. Install all apps together | not yet tested |
| **v2.42** (2026-12-28; every app, see the table above) | Hardening only: the link program checks standstill itself before it passes a headlight test command, and the apps' pause marker cannot be redirected. Install all apps together | installed and running |
| **v2.41** (2026-12-27; every app) | Health Owl can clear stored faults, one unit or all, only standing in Park. All apps pause themselves after three quick iDrive restarts in a row. Install all apps together | tested; clearing reached the unit, which refused it; the pause has never been needed |
| **v2.40** (2026-12-27; Track Owl, Tuning Owl, Dyno Owl) | Fix: single values went blank for up to half a minute after a short pause of the link; gearbox temperature from the right source | tested |
| **v2.37** | New app Dyno Owl: records a full-throttle pull and shows torque, power, boost and timing against engine speed. It replaces Engine Owl. Accelerator pedal as a value in Tuning Owl and Track Owl; xDrive switch re-checks Park before every repeat | tested |
| **v2.36** | Track Owl (menu page): rev arc, large speed, boost bar and six rows in place of the tapes; Tuning Owl and Track Owl share one list of 28 values; Launch Owl: Clear records fix | tested |
| **v2.35** | Installer: "Check my car" says which apps work on your car, plus an xDrive switch test; Tuning Owl: gearbox temperature | tested |
| **v2.34** | Track Owl (menu page): new look, moving instrument tapes instead of the eight tiles | tested |
| **v2.33** | Installer only: the cable-free link test no longer reports a failure on a working car | installer change |
| **v2.32** | Fix: Track Owl (menu page), Configure gauges: the Change buttons did nothing | tested |
| **v2.31** | One boost reading in every app (Track Owl and Engine Owl now match Sport Owl) | tested |
| **v2.30** | Fix: a short silence of the car no longer blanks a whole live page | tested |
| **v2.29** | xDrive Owl: the rear-wheel drive switch no longer needs the ENET cable; switch page fix | tested |
| **v2.28** | Fix: Health Owl could miss the faults of every unit except the engine unit | tested |
| **v2.27** | A short hiccup no longer blanks a value for 30 seconds | tested (Sport Owl) |
| **v2.26** | Track Owl: engine oil temperature | tested |
| **v2.25** | xDrive Owl: the rear-wheel drive switch works; Sport Owl bars 40 psi / 700 Nm / 600 hp | tested |
| **v2.23** | Touch in the full-screen apps; Windows installer without Python | tested |
| **v2.22** | One Tuning Owl for 3, 4, 6 and 8 cylinders (V8 from BMW's files only) | tested on a six-cylinder |
| **v2.21** | Sport, Engine and Track Owl read several values per request | tested |
| **v2.20** | Health Owl: Primary scan and Full scan | tested |
| **v2.16 to v2.19** | Cable-free first, faster start, other MG1 engines recognised | tested |

The full list is in [CHANGELOG.md](CHANGELOG.md). "Tested" means the development car ran that build and its user used the apps: every build is installed on the car and driven, and what does not work comes back as a fix in a later row.

## Why OwlDrive

- **No cable, no dongle, no phone.** The apps read the car through the head unit's own internal diagnostic link.
- **A dyno pull on the iDrive screen.** [Dyno Owl](#dyno-owl-a-dyno-pull-on-your-idrive-screen) records one full-throttle pull and draws torque, power, boost and timing against engine speed.
- **Made for the MG1.** Boost target against actual, rail pressure, timing, knock per cylinder.
- **Reads only**, unless you press a button and confirm it (three apps can send a command).
- **Open.** MIT licence; sources, tests and the installer are all here.

## The apps

Most apps come in two versions that can be installed side by side: **full screen**, with our own drawing, and
**menu page**, in the standard iDrive look. All photos are from the development car, with nothing plugged into the
OBD port.

### Dyno Owl: a dyno pull on your iDrive screen

**Press ARM, find a straight road, go full throttle once. Lift, and your torque and power curve is on the screen.**
No laptop, no cable, no phone, no logging app to start: the head unit records the pull by itself and draws it.

- **Starts and stops by itself.** Recording begins at full throttle and ends when you lift, when the gear changes, or
  when the engine no longer gains speed.
- **Three pages per pull, all against engine speed, one point per 100 rpm:** torque and power; boost target against
  actual; ignition timing with the knock retard marked.
- **Before and after.** The last ten runs stay on the head unit, and two runs can be laid over each other. Change the
  map, the fuel or the intake, pull again, and see what it did.
- **Made for the MG1.** It reads the engine unit's own torque, boost target and timing values, the ones that show what a map change did.

<img src="docs/img/car-dyno.jpg" alt="Dyno Owl in the car after a full-throttle pull in third gear: 451 Nm, 339 hp, peak boost 12.6 psi, knock retard marked from 4500 rpm" width="100%">

<sub>A real pull in third gear on the development car (B58, tuned). The red marks at the bottom show where the engine unit took timing out.</sub>

<table>
  <tr>
    <td width="50%"><img src="docs/img/dyno-boost.png" alt="Dyno Owl: boost target against actual, timing and knock retard"></td>
    <td width="50%"><img src="docs/img/dyno-compare.png" alt="Dyno Owl: two runs compared"></td>
  </tr>
  <tr>
    <td align="center"><sub>Boost target against actual, timing and knock retard</sub></td>
    <td align="center"><sub>Two runs laid over each other</sub></td>
  </tr>
</table>

<details>
<summary>More pages: result page drawn, armed, saved runs</summary>
<br>
<img src="docs/img/dyno-result.png" alt="Dyno Owl: torque and power against engine speed (drawn with sample values)" width="100%">
<img src="docs/img/dyno-ready.png" alt="Dyno Owl: armed, waiting for full throttle" width="100%">
<img src="docs/img/dyno-runs.png" alt="Dyno Owl: the saved runs" width="100%">
</details>

> Honest limits: the photo is from the development car; the other pictures are drawn with sample values. Power is the
> engine unit's own torque value times engine speed: good for comparing runs on the same car, not a dyno figure.
> Tested on one car so far. Full screen only. Use it only where a full-throttle pull is legal and safe.

### Sport Owl

Four bars and a g-meter: boost, oil temperature, torque and power, each with a mark at its highest value.

<table>
  <tr>
    <td width="50%"><img src="docs/img/sport.png" alt="Sport Owl, full screen (drawn with sample values)"></td>
    <td width="50%"><img src="docs/img/menu-sport.jpg" alt="Sport Owl, menu page, in the car"></td>
  </tr>
  <tr>
    <td align="center">Full screen (drawn with sample values)</td>
    <td align="center">Menu page (photo)</td>
  </tr>
</table>

The bars start at 40 psi, 700 Nm and 600 hp and move to a larger scale when your car shows more.

### Track Owl

The page for driving. The full-screen version has eight round gauges with peak marks, and you choose what each
one shows. The menu page (from v2.36) has a rev arc that flashes red above 6500 rpm, the road speed inside it, a
boost bar with a peak mark, and six rows that you choose from 28 values. A row is blue while a temperature is cold
and red when it is too high. Six colours in both.

<table>
  <tr>
    <td width="50%"><img src="docs/img/car-track.jpg" alt="Track Owl, full screen, in the car"></td>
    <td width="50%"><img src="docs/img/menu-track-arc.png" alt="Track Owl, menu page, in the HMI emulator"></td>
  </tr>
  <tr>
    <td align="center">Full screen</td>
    <td align="center">Menu page (v2.36, picture from the HMI emulator with made-up values)</td>
  </tr>
</table>

### Tuning Owl

What the engine unit wants, what it gets, and how far each value has moved in this drive. Knock and misfires per
cylinder, for three, four, six and eight cylinders. From v2.36 you can put any of 30 entries in a row, among them
road speed, gear, air mass, lambda, fuel trims and battery voltage.

<img src="docs/img/tuning.png" alt="Tuning Owl, full screen: target, actual and session range" width="100%">

<table>
  <tr>
    <td width="50%"><img src="docs/img/menu-tuning.jpg" alt="Tuning Owl, menu page, in the car"></td>
    <td width="50%"><img src="docs/img/menu-tuning-knock2.jpg" alt="Tuning Owl, menu page: knock and misfire per cylinder, in the car"></td>
  </tr>
  <tr>
    <td align="center">Menu page: target, actual, lowest, highest</td>
    <td align="center">Menu page: knock and misfires</td>
  </tr>
</table>

<details>
<summary>More full-screen pages: knock, probe, customise</summary>
<br>
<img src="docs/img/tuning-knock.png" alt="Tuning Owl: knock and misfire per cylinder" width="100%">
<img src="docs/img/tuning-probe.png" alt="Tuning Owl: probe page, what the engine unit answers" width="100%">
<img src="docs/img/tuning-customise.png" alt="Tuning Owl: customise the rows" width="100%">
</details>

### xDrive Owl

Where the torque goes: Nm to the front and rear axle, the split in percent, speed, gear and ratio.

<table>
  <tr>
    <td width="50%"><img src="docs/img/car-xdrive-driving.jpg" alt="xDrive Owl, full screen, at 104 km/h"></td>
    <td width="50%"><img src="docs/img/menu-xdrive-live.jpg" alt="xDrive Owl, menu page, standing"></td>
  </tr>
  <tr>
    <td align="center">Full screen, at 104 km/h</td>
    <td align="center">Menu page, standing</td>
  </tr>
</table>

A key switches to rear-wheel drive. It asks first and works only when the car stands in Park. Up to v2.28 the switch
needs the ENET cable; from v2.29 it goes through the cable-free link.

**What to expect on your car.** The car's stability control decides, not the app. On the factory cars reported so far
(issue #1) it accepts the switch only with the **engine off** (ignition fully on), and it returns to all-wheel drive
by itself when the engine is started. On the car this project is developed on, which has an engine swap, the switch
also works with the engine running and lasts until the next ignition cycle; that car is the exception.

<details>
<summary>More pages: the rear-wheel drive switch</summary>
<br>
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
<img src="docs/img/menu-xdrive.jpg" alt="xDrive Owl, menu page: read the mode, request rear-wheel drive, restore all-wheel drive" width="60%">
</details>

### Health Owl

Reads the stored faults of the car's control units. **Primary scan** asks the twelve main units and is quick;
**Full scan** asks every unit the car can have. Also as a menu page.

**Clearing faults** (on the car so far: the request goes out over the cable-free link and the unit's answer is shown; the one unit tried refused it, so no fault has been cleared on the car yet): one unit, or all units that showed faults in a full scan.

- It works only while the car stands in Park. Speed and selector are read again before every single unit, by the app and
  by the link program.
- It asks twice, on different spots of the screen.
- Afterwards it scans again by itself. Only that scan decides what counts as cleared; a fault that is still present comes
  back. A unit that gives no answer is never asked a second time.
- What is lost: the stored details of a fault (when, how often, at which values). Take photos first if a workshop needs
  them. Clearing the engine unit also starts the emission self-tests over, so do not do it shortly before an emissions test.
- BMW keeps a second, hidden list in many units. Health Owl does not touch it.

<img src="docs/img/health.png" alt="Health Owl, full screen: fault scan (drawn with sample values)" width="100%">

<details>
<summary>More pages: clearing faults, vehicle info</summary>
<br>
<img src="docs/img/health-clear.png" alt="Health Owl: confirm page before clearing (drawn with sample values)" width="100%">
<img src="docs/img/health-result.png" alt="Health Owl: result after clearing and scanning again (drawn with sample values)" width="100%">
<img src="docs/img/health-info.png" alt="Health Owl: vehicle info" width="100%">
</details>

> This picture is drawn with sample values. Fault descriptions are BMW's texts and are not part of this project,
> so Health Owl shows the codes. If you have BMW's workshop software, `tools/gen_dtc_text.py` builds the description
> files from your own installation.

### If iDrive keeps restarting

BMW counts crashes of the head unit and wipes its data folder, with every installed app, when there were too many. To stay
clear of that, all OwlDrive apps count too: a start of iDrive that ends within a minute adds one, a normal start takes one
away. At three the apps pause. Each then shows only a short notice and starts nothing; RESUME brings them back, or one
normal start of iDrive does. At five there is no RESUME any more. The installer shows the count and can reset it.
This lowers the risk. It does not cover crashes that come after more than a minute.

### Launch Owl and Exhaust Owl

Menu page only. Launch Owl times 0-100 and 100-200 km/h and keeps your best run. Exhaust Owl sets the factory
exhaust flap to automatic, open or closed.

<table>
  <tr>
    <td width="50%"><img src="docs/img/menu-launch.jpg" alt="Launch Owl in the car"></td>
    <td width="50%"><img src="docs/img/menu-exhaust.jpg" alt="Exhaust Owl in the car"></td>
  </tr>
  <tr>
    <td align="center">Launch Owl</td>
    <td align="center">Exhaust Owl</td>
  </tr>
</table>

## Which cars

**Proven on one car:** BMW G30, NBT Evo with iDrive 6, Bosch MG1CS201 (B58 six-cylinder), ZF 8HP automatic, xDrive.

**In theory**, checked in BMW's software files and not on a car: every model below, with iDrive 5 or 6 and the wide
1440x540 screen. Their MG1 engine units know all the requests our apps send.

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

On an engine unit that is not confirmed on a car, the apps say so on screen. The installer checks the head unit and
the screen before it writes anything.

<details>
<summary>What this list does not promise, and which cars are not on it</summary>
<br>

- **Only cars with iDrive 5 or 6.** The same models built later with iDrive 7 have a different head unit.
- **Only the wide screen.** The full-screen apps can scale to the 1280x480 screen, but nobody has seen them on one.
  The older 800x480 and 960x480 screens are refused by the installer.
- **The numbers on screen.** That the engine unit knows a request is checked; that every value is scaled the same
  on every engine is not.
- **Tuned engine software** can differ from BMW's files.
- **xDrive Owl** needs xDrive and the 8-speed automatic. **Exhaust Owl** needs the factory exhaust flap.

Not on the list:

- **1, 2, 3 and 4 Series of the F generation** (F20 to F36): the engine unit matches in theory, the screen does not.
- **Diesel engines** (B37, B47, B57): a different engine unit family.
- **V8 engines** (S63, N63: F90 M5, M550i, 750i with iDrive 6): since v2.22 Tuning Owl recognises their engine units
  and reads the second one for cylinders 5-8. Built from BMW's files only; no V8 car has run it yet.
- **V12, front-wheel drive models and Mini:** not looked at.

</details>

<details>
<summary>What exactly is proven on the development car</summary>
<br>

| What | State |
|---|---|
| Cable-free reading in every app | Proven |
| Oil temperature and pressure, air mass, xDrive torque values while driving | Proven |
| The installer | Proven |
| Everything up to v2.28, including touch and the rear-wheel drive switch of xDrive Owl (with the ENET cable) | Proven |
| v2.29 to v2.42: the rear-wheel drive switch without the ENET cable, live pages during a short silence, one boost reading, the new Track Owl menu page, the shared value list of Tuning Owl and Track Owl, Dyno Owl with recorded pulls, gearbox temperature | Proven |
| Clearing faults in Health Owl | The request goes out over the cable-free link and the unit's answer is shown. Tried on one unit so far, which refused it (conditions not correct); no fault has been cleared on the car yet |
| The pause after repeated iDrive restarts | Built and tested on the PC and in the emulator; it has never been needed on the car. In v2.42 it did not work; fixed in v2.43 |
| Apps in Turkish and Russian | Built and checked on the PC and in the emulator; not yet on the car |
| Any other engine unit, a four-cylinder, a car without xDrive | Not tested on a car |

Apps that can send a command to the car, only when you press their button and confirm: Health Owl (clearing faults),
xDrive Owl and Exhaust Owl.
Everything else only reads.

</details>

## Install

**Windows:** download `OwlDriveInstaller-windows.zip` from the
[latest release](https://github.com/mygse/dds-owldrive-mg1/releases/latest), unpack it and double-click
`OwlDriveInstaller.exe`. Nothing else has to be installed.

You need an ENET cable and SSH enabled on the head unit. The cable is for installing only.

The apps exist in English, Turkish and Russian, as separate builds. The installer installs the language its page is
shown in; one car has one language at a time. Technical terms and BMW's fault descriptions stay English.

**The [installation guide](INSTALL.md)** has every step with pictures, Mac and Linux, and what to do when something
goes wrong.

<img src="docs/img/installer-overview.png" alt="OwlDrive Installer: check the car and see what is on the head unit" width="100%">

The installer checks the car first, shows what is on the head unit, and changes nothing until you confirm.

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
from MIT-licensed code; its copyright notice is in `THIRD-PARTY-NOTICES.md` and in the source files concerned.

---

<p align="center">
  Made by <a href="https://ddsperf.com">DDS Performance</a>.<br>
  Not affiliated with or endorsed by BMW AG. Use at your own risk.
</p>
