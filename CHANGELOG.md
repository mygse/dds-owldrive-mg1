# Changelog

Full-screen apps carry one version number (v2.xx, shown at the top right of every page). The menu-page apps carry
their own (v1.xx). Newest first.

**Tested on the car** means the development car (BMW G30, NBT Evo iDrive 6, MG1CS201) ran that build.
Everything marked **not yet tested on the car** passed the host tests only, or the host tests and the HMI emulator.

## v2.32 — 2026-12-12 · not yet tested on the car

- **Track Owl (menu page): the Change buttons on the Configure gauges page did nothing** (reported in issue #1).
  Their internal action numbers were the same as the numbers of the eight value texts, so the head unit never
  called them. Reproduced and checked in the HMI emulator. The full-screen Track Owl was not affected.
- No change in the other apps; the full-screen apps only carry the new version number.

## v2.31 — 2026-12-10 · not yet tested on the car

- **One boost reading in every app.** Track Owl and Engine Owl showed the intake manifold pressure (a vacuum
  value at idle) against a fixed outside pressure, while Sport Owl and Tuning Owl showed the charge pressure
  before the throttle against the measured outside pressure. All four now use the second: about zero at idle,
  rising with boost, and the same number in every app.

## v2.30 — 2026-12-10 · not yet tested on the car

- **A live page could lose every value for a few seconds and then get them back one by one** (seen on the
  development car in Track Owl a few minutes after a cold start; the same rule was in Tuning, Sport, Engine and
  Launch Owl). Cause: when no read had succeeded for 4 seconds the app dropped the link and connected again, and
  the page showed nothing meanwhile, although the cable-free link itself was still answering. The apps now keep
  the link as long as it answers and reconnect only when nothing at all arrives for 4 seconds, or when no read
  has succeeded for 20 seconds.

## v2.29 — 2026-12-09 · not yet tested on the car

- **xDrive Owl: the rear-wheel drive switch no longer needs the ENET cable.** The cable-free link now lets exactly
  one write through: the drive-mode command to the stability control unit. Every other write to a unit other than
  the engine unit is still refused. Same rules as before: it asks first and works only when the car stands in Park.
- xDrive Owl (full screen): pressing Confirm while the car moves now says at once that the switch only works when
  stationary and in Park. On the car with v2.28 the page could drop back to BMW's own page there and the controller
  stopped responding; stopping the live reader no longer waits for a whole round of reads, which is the suspected
  cause.
- Health Owl: the unit at address 0x2C is named PDC (parking sensors) and the unit at 0x61 ATM (telematics); they
  were labelled PMA and TEL. The faults of the selected unit are listed while a scan is still running.

## v2.28 — 2026-12-09 · tested on the car

- **Health Owl could miss the faults of every unit except the engine unit** (v2.20 to v2.27, seen on the development
  car). Cause: the cable-free link gave the late answer of an unanswered request to the next request. A unit the car
  does not have, asked early in the scan, could therefore knock out or mix up the units after it. The link now drops
  such late answers, and fault-memory reads wait longer for a unit before moving on.
- Health Owl asks the units every car has first and the V8-only second engine unit last. A unit is only remembered as
  "not fitted" after two silent scans, and a unit that answers with a refusal is kept.
- The same link fault may be behind values going blank now and then in the live apps.

## v2.27 — 2026-12-08 · tested on the car (Sport Owl; xDrive Owl after a switch not yet)

- A value that normally answers is no longer left blank for 30 seconds after two failed reads in a row; it is asked
  again after 1.5 seconds. This should stop Sport Owl losing torque and power now and then, and xDrive Owl's values
  staying blank right after a switch. Both were seen on the car with v2.25.

## v2.26 — 2026-12-08 · tested on the car

- Track Owl: engine oil temperature can be chosen for a gauge ("OIL TEMP"), in both versions.

## v2.25 — 2026-12-08 · tested on the car

- xDrive Owl: the rear-wheel drive switch works on the car. The request is repeated when the stability-control unit
  answers "busy".
- Sport Owl: the bars start at 40 psi, 700 Nm and 600 hp, and still grow when the car shows more.

## v2.24 — 2026-12-08 · tested on the car

- xDrive Owl: the Park check now matches what the development car's gearbox unit reports. Before, the switch always
  answered "Needs the car stationary and in Park". The engine unit has to confirm Park as well.

## v2.23 — 2026-12-07 · tested on the car 2026-12-08

- Installer: a Windows program that needs no Python (see the release page), and an [installation guide](INSTALL.md).
- Touch in the full-screen apps: the keys at the bottom can be tapped. The key row is now centred and every key keeps
  its place and width on all pages of an app. The controller works as before.

## v2.22 — 2026-12-07 · tested on the car 2026-12-08

- One Tuning Owl for three, four, six and eight cylinders. The knock page shows the cylinders in two columns, half
  in each, and leaves out cylinders the engine does not have.
- V8 engines (S63, N63) are recognised by the engine unit's identification. They have two engine units, one per
  bank; Tuning Owl reads the knock values of cylinders 5-8 from the second one. This comes from BMW's files only: no
  V8 car has run it yet. If you own an F90 M5, M550i or 750i with iDrive 6, a photo of the probe page would help.
- Menu-page Tuning Owl v1.12.

## v2.21 — 2026-12-07 · tested on the car 2026-12-08

- Sport Owl, Engine Owl and Track Owl ask for several values in one request from the second round on. A round needs
  2-3 requests instead of 6-9, so the values refresh faster. The first round, and every round after a refusal by the
  engine unit, uses single requests as before.
- Engine Owl no longer sends a request the engine unit refuses.
- Tuning Owl probe page: four more lines that show whether the engine unit accepts grouped requests, with the time
  each one took.
- Health Owl menu page: the status line names the two scans.
- Menu-page apps: Health, Tuning, Sport and Track Owl v1.11.

## v2.20 — 2026-12-07 · tested on the car 2026-12-08

- Health Owl: **Primary scan** (the twelve main control units: engine, second engine unit, gearbox, stability
  control, body, airbag, steering, transfer case, instrument cluster, gateway, gear selector, high-voltage battery)
  and **Full scan** (all 76 addresses BMW lists for these cars). The units a full scan finds are remembered.

## v2.19 — 2026-12-07 · tested on the car 2026-12-08

- A request that fails twice in a row is skipped for 30 seconds, so one unanswered request cannot slow down the
  shared cable-free link round after round.

## v2.18 — 2026-12-06 · tested on the car 2026-12-08

- The cable-free link is opened once, about 12 seconds after iDrive starts, and stays open. An app only attaches to
  it, which shortens the wait for the first values.
- Probe page shows the time of every request.
- Sport Owl: peak marks are dimmed while a value is not live.

## v2.17 — 2026-12-06 · tested on the car 2026-12-08

- Every app tries the cable-free link first. The cable port is used only if the link fails. (The xDrive switch still
  needs the cable.)
- Menu-page apps no longer read in the background from iDrive start. An app reads only while its page is open and
  stops when you leave, so apps do not hold each other up.
- Tuning Owl: SPEED key with four refresh modes and the measured refresh rate on the live page.

## v2.16 — 2026-12-06 · tested on the car 2026-12-08

- Other MG1 engine units are recognised by their identification (B38, B48, B58, first and second generation). The
  cylinder count follows the engine. Units checked only in BMW's files show a notice.
- Sport Owl: boost bar ends at 25 psi and grows to 35 and 50 psi when needed. The menu-page scales grow the same way.
- Engine Owl: the rev ring grows from 7000 to 8000 and 9000 rpm.
- Full-screen apps take the screen size from the installer instead of assuming 1440 x 540.

## v2.10 to v2.15 — 2026-12-04 and 2026-12-05 · v2.10 tested on the car

- Oil temperature and oil pressure are read as plain values. The dashes seen on the first test are gone (confirmed
  on the car).
- Gearbox temperature ignores empty answers (the -40 C of the first test).
- Sport Owl g-meter reads acceleration from the engine unit instead of deriving it from road speed.
- xDrive Owl: zero torque on overrun, AWD / RWD keys with a confirm step (needs the ENET cable).
- Engine Owl: boost in psi or bar, power in hp.
- Full-screen apps open when the page is entered, not on the menu preview.
- Installer: step-by-step browser installer, backup before every change, demo mode.

## v2.07 to v2.09 — 2026-12-04 · tested on the car

- First test on the car. Six full-screen apps and the menu-page apps read without a cable.
- DDS Performance wordmark on every page.

## v2.00 to v2.06 — 2026-12-02 and 2026-12-03

- First full-screen versions of Tuning, Health, xDrive, Sport, Track and Engine Owl beside the menu-page apps.
- Tuning Owl: Knock page, Customise page, probe page. Health Owl: Vehicle info page. Track and Engine Owl: Configure
  page and colour key. xDrive Owl: driveline picture with live torque per axle.

## v1.00 — 2026-12-02

- Menu-page apps as the starting point: Health, Tuning, xDrive, Sport, Track, Exhaust and Launch Owl, with the
  cable-free link.
