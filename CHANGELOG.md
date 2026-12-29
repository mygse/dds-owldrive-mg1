# Changelog

Every app has its own version number, which moves only when that app changes: v2.xx for the full-screen apps (shown at
the top right of every page), v1.xx for the menu-page apps. Until v2.39 all full-screen apps shared one number; from
v2.40 a release is named after the highest app version in it. Newest first.

**Tested on the car** means the development car (BMW G30, NBT Evo iDrive 6, MG1CS201) ran that build and its user
used the apps. Every build is installed on that car and driven; what does not work comes back as a fix in a later entry.
A single point that has not been seen on the car yet is named in its entry.

## v2.43 — 2026-12-28 · not yet tested on the car

**Install all apps together.** Every app changed.

| App | Menu page | Full screen | What changed |
| --- | --- | --- | --- |
| Health Owl | 1.18 to 1.19 | 2.41 to 2.42 | languages, cut-off fix, pause fix |
| Tuning Owl | 1.22 to 1.23 | 2.42 to 2.43 | languages, cut-off fix, pause fix |
| Track Owl | 1.25 to 1.26 | 2.42 to 2.43 | languages, cut-off fix, pause fix, km/h |
| Sport Owl | 1.19 to 1.20 | 2.41 to 2.42 | languages, cut-off fix, pause fix |
| xDrive Owl | 1.21 to 1.22 | 2.41 to 2.42 | languages, cut-off fix, pause fix, whole safety line on the confirm page |
| Dyno Owl | - | 2.42 to 2.43 | languages, cut-off fix, pause fix |
| Launch Owl | 1.15 to 1.16 | - | languages, pause fix, no ENET cable asked for |
| Exhaust Owl | 1.13 to 1.14 | - | languages, pause fix |

Drawing program build 3. Link program build 3 (it reads the same pause marker).

- **The apps in Turkish and Russian.** Every app now exists three times: English, Turkish, Russian. They are separate
  builds without a language setting. Name, menu slot and version are the same in each language, so a car has one language
  at a time. The usual technical terms, BMW's short unit names and BMW's fault descriptions stay English. The Russian has
  not been read by a native speaker yet: corrections are welcome.
- **The installer and the documents in three languages.** The installer installs the apps in the language its page is
  shown in, and shows apps on the car that are in another language as a change.
- **Fix: lines on full-screen pages were cut off.** On the car, a line ended after its first middle dot or degree sign, for
  example "Gear 3 ·" on Dyno Owl's result page. The cause is most likely that the head unit's text function stops at such a
  sign in a pattern; no pattern contains one any more. Seen on the car as a fault, not yet as a fix.
- **Fix: the pause after repeated restarts did not work in v2.42.** The hardened check of the marker file refused the head
  unit's own files, because the system there reports two names for every file in that folder. The apps ran as if there
  were no pause. Found in the emulator, where the pause now works again; not measured on the car.
- **xDrive Owl:** the page that confirms rear-wheel drive showed only the beginning of its safety line. It now shows all of it,
  and the result line below has the full width.
- **Three small corrections in English:** Health Owl names the key NEXT as it is written on the key, Track Owl (full screen)
  says km/h, and Launch Owl no longer asks for the ENET cable.

## v2.42 — 2026-12-28 · installed and running on the car

**Install all apps together.** Two hardening changes after a security review of the last build. Nothing new to see or use.

| App | Menu page | Full screen | What changed |
| --- | --- | --- | --- |
| Health Owl | 1.17 to 1.18 | 2.40 to 2.41 | pause marker, new link program |
| Tuning Owl | 1.21 to 1.22 | 2.41 to 2.42 | pause marker, new link program |
| Track Owl | 1.24 to 1.25 | 2.41 to 2.42 | pause marker, new link program |
| Sport Owl | 1.18 to 1.19 | 2.40 to 2.41 | pause marker, new link program |
| xDrive Owl | 1.20 to 1.21 | 2.40 to 2.41 | pause marker, new link program |
| Dyno Owl | - | 2.41 to 2.42 | pause marker, new link program |
| Launch Owl | 1.14 to 1.15 | - | pause marker, new link program |
| Exhaust Owl | 1.12 to 1.13 | - | pause marker, new link program |

Link program build 2. Drawing program unchanged (build 2).

- **The link program checks standstill for headlight test commands itself.** It already did this for clearing faults. Now a
  command that moves or dims a headlight passes only on a connection that has seen "speed 0" and "Park" from the car within
  the last nine seconds. Stop commands and reads always pass. If any app sees the car move, the check is void for all.
  Until now only the app that sends these commands checked this.
- **Tested on the car since the last entry:** Dyno Owl records pulls and draws them (seen with v2.38), and the gearbox
  temperature now reads.
- **The pause marker cannot be redirected.** The small file in which the apps tell each other "paused" is no longer read or
  written through a link, or when the file has a second name. If it looks wrong, the apps behave as if there were no pause.
  **Correction:** this check also refused the head unit's own files, so the pause did not work in this version (seen in the
  emulator, not measured on the car). Fixed in v2.43.

## v2.41 — 2026-12-27 · tested on the car (a clear request reached the unit, which refused it; the pause has never been needed)

**Install all apps together.** Every app changed, because all of them learned the pause and carry the new link program.

| App | Menu page | Full screen | What changed |
| --- | --- | --- | --- |
| Health Owl | 1.16 to 1.17 | 2.39 to 2.40 | clearing faults, pause |
| Tuning Owl | 1.20 to 1.21 | 2.40 to 2.41 | pause |
| Track Owl | 1.23 to 1.24 | 2.40 to 2.41 | pause |
| Sport Owl | 1.17 to 1.18 | 2.39 to 2.40 | pause, reader fix of v2.40 |
| xDrive Owl | 1.19 to 1.20 | 2.39 to 2.40 | pause, reader fix |
| Dyno Owl | - | 2.40 to 2.41 | pause |
| Launch Owl | 1.13 to 1.14 | - | pause, reader fix |
| Exhaust Owl | 1.11 to 1.12 | - | pause, reader fix |

Drawing program build 2 (new Health Owl pages). The link program has its own build number now: 1.

- **Health Owl: clear faults**, in both versions. One unit, or all units that showed faults in a full scan. The request
  goes to one unit at a time and only while the car stands in Park; speed and selector are read again before each one. It
  asks twice, and scans again by itself afterwards. The result names what is cleared, what came back, what was refused
  and with which number, and what gave no answer. A silent unit is not asked again.
- **Health Owl, full screen:** a fifth key CLEAR FAULTS, and a tap on a tile selects that unit.
- **The link program is stricter.** Until now it passed any clear request to the engine unit. It now passes exactly one form,
  only to units Health Owl knows, and only on a connection that has just been told "speed 0" and "Park". It writes
  every clear into its log. An older link program beside the new Health Owl is recognised, and the app says so.
- **Pause after repeated restarts.** Three starts of iDrive that each end within a minute pause all apps: they show a
  notice with a Resume button and start nothing. A normal start takes one step off the count. The count is one small file
  of ours; if it cannot be read or written, the apps behave as before.
- **Installer:** shows the count with a button to reset it, shows BMW's own crash counter (read only; where BMW stores it
  is our inference and not yet confirmed on a car), and warns when older OwlDrive apps would stay beside the new ones.
- **Reader fix of v2.40** (a short pause of the link no longer blanks a value for half a minute) is now in every app.

## v2.40 — 2026-12-27 · tested on the car

**Changed:** Track Owl 1.23 and full screen 2.40, Tuning Owl 1.20 and full screen 2.40, Dyno Owl 2.40.
**Not changed (same program, same version):** Sport Owl 1.17 and 2.39, Health Owl 1.16 and 2.39, xDrive Owl 1.19 and
2.39, Launch Owl 1.13, Exhaust Owl 1.11.

- **Values that went blank for a while** (seen at a red light: engine speed, coolant, power and intake temperature empty,
  the rest live). When the link paused for a moment, the reader changed to the standard OBD values, met the same pause,
  took them for "does not exist on this car" and skipped them for 30 seconds. A pause is now told apart from a refusal.
- **A value keeps its last reading for a short time** when the car does not answer: about 8 seconds, temperatures, oil pressure
  and ambient pressure 20 seconds. After that it shows "--". On a slow link Track Owl full screen allows a value two of
  its own turns, at most 30 seconds. Dyno Owl keeps its strict 3 seconds, so no old reading gets into a run.
- **The page no longer drops a working connection** when a pause lasts longer than about four seconds.
- **One refused value no longer slows down the others,** and a source that was left after a failure is tried again.
- **"Not available" answers** of the engine unit (for example lambda with the engine off) show "--" instead of a number.
- **Gearbox temperature:** the apps asked for an identifier that only newer gearbox units know, and fell back to one that
  belongs to manual gearboxes. They now ask the gearbox unit's own value (DA12) first, then the newer one, then the
  engine unit's copy (4650), and stay with the first that answers. Tuning Owl's DID probe lists all four.
- The full-screen drawing program has its own build number (now 1), shown by the installer.

## v2.37 — 2026-12-21 · tested on the car

- **New app: Dyno Owl** (full screen). It records one full-throttle pull and shows it afterwards.
  - Press ARM and drive. Recording starts when the accelerator pedal reaches 90 % and continues down to 50 %; points
    below 90 % are marked and the run is flagged "lifted".
  - A recording ends when you lift below 50 %, when the gear changes, when the engine speed stops rising for two
    seconds, or after 60 seconds. A run that covers less than 1500 rpm is not saved.
  - Pages: torque and power against engine speed; boost target against actual with ignition timing and knock
    retard; two runs compared; the list of saved runs. Curves have one point per 100 rpm (averages; the worst value
    for knock retard and boost shortfall).
  - The last ten runs are kept on the head unit, outside the app folder. KEEP protects a run from being pushed out.
  - If the car gives no accelerator pedal value, START and STOP keys replace the automatic start.
  - Power is the engine unit's torque value times engine speed: for comparing runs on one car, not a dyno figure.
- **Engine Owl is retired.** Dyno Owl takes its place in the menu and the installer removes Engine Owl from the car.
  Its values (lambda, air mass, throttle, battery) are selectable in Tuning Owl and Track Owl since v2.36.
- **Accelerator pedal** is a new value in the shared list (engine unit value 5814, else the standard OBD value):
  selectable in Tuning Owl and Track Owl.
- **xDrive Owl:** when the stability control answers "busy" the switch command is repeated. Standstill and Park are
  now confirmed again before every repeat, so a car that started to roll in between gets no further command.
- **Installer, xDrive switch test:** when contact with the car is lost while switching back, the report now says that
  the car may still be in the other drive mode and that an ignition cycle returns it to all-wheel drive.
- All full-screen apps were rebuilt, because the renderer they share carries the new Dyno Owl pages. Install each
  full-screen app together with its own renderer file, as the installer does.

## v2.36 — 2026-12-20 · tested on the car

- **Track Owl (menu page) has a new look.** The sliding tapes are gone: they were hard to read while driving,
  because the whole scale moved at every redraw. Now the scales stand still. A rev arc runs over the middle of the
  page in steps of 200 rpm, with the road speed in large digits inside it and a boost bar with a peak mark below.
  Above 6500 rpm the whole arc flashes red. Left and right are six rows that you choose (Configure gauges); a row is
  blue while a temperature is cold and red when it is too high. The option menu has a new entry, Reset peaks. Your
  tape choice and colour are carried over.
- **One list of values for Tuning Owl and Track Owl.** Both apps now read through one shared reader and offer the
  same 28 values: engine speed, road speed, gear, boost, peak boost, intake temperature, air mass, throttle, engine
  load, ambient pressure, AFR, lambda, rail pressure, both fuel trims, timing, knock retard, torque, power, coolant,
  oil temperature, oil pressure, gearbox temperature, battery voltage, acceleration forward and sideways, and both
  camshaft positions. The camshaft values have never been checked on a car.
- The reader asks the car only for the values the open page shows. Where the engine unit does not answer a value,
  it falls back to the standard OBD value if there is one.
- **Tuning Owl:** 14 more entries for the rows (Customise), battery voltage with lowest and highest value, ten more
  lines on the probe page. On a V8 the menu-page knock page now shows cylinders 5 to 8 too.
- **Tuning Owl, full screen:** the SPEED key is gone, because the reader chooses its own request strategy. The other
  keys stay where they were. The row choice is also kept in the app's own folder, so it is remembered when only the
  full-screen version is installed.
- **Launch Owl:** Clear records now also works while the page is hidden behind the option menu.
- The full-screen renderer was rebuilt for the new Tuning Owl rows. The pages of the other full-screen apps are
  unchanged.

## v2.35 — 2026-12-16 · tested on the car

- **Installer: "Check my car".** Asks the car's control units over the ENET cable for every value the apps use and
  says for each app whether it works, works in part, or does not work. It only reads, needs nothing installed and
  does not touch the head unit.
- **Installer: "xDrive switch test"** (issue #1). Sends the switch command from the computer straight to the stability
  control, reads the mode back and returns to the mode the car was in. Only at 0 km/h in Park. It shows whether the
  car or the head unit's cable-free link refuses the command.
- **xDrive Owl:** when the cable-free link answers "busy" and an ENET cable is plugged in, the switch now goes over
  the cable. Until now the cable was ignored, so trying with the cable in changed nothing.
- **Tuning Owl:** gearbox oil temperature can be chosen for any row (Customise), menu page and full screen.
- The cable-free log now says when a request was refused by the head unit's link and not by the control unit.
- **xDrive Owl, texts** (issue #1): on factory cars the stability control accepts the switch only with the engine
  off and returns to all-wheel drive at engine start. The app's messages, the installer's switch test and the README
  now say so. "Busy (NRC 21)" with the engine running means exactly this.

## v2.34 — 2026-12-13 · tested on the car

- **Track Owl (menu page) has a new look: instrument tapes.** One engine speed tape runs across the top and
  seven value tapes stand below it. The scale moves behind a fixed window that shows the number, like the
  tapes of an aircraft display. You still choose what each of the seven shows (Configure gauges) from the same
  17 values. The eight tiles are gone.
- **Cold and hot at a glance.** A window turns blue while a temperature is below its working range and red
  above it: engine oil 70 to 125 °C, coolant 70 to 115 °C, gearbox oil 60 to 110 °C. The engine speed window
  turns red above 6500 rpm.
- **Six frame colours:** Amber, Green, Cyan, Magenta, Purple, White. Red, orange and blue are no longer
  offered because they now carry a meaning. The colour is now remembered (before, it went back to the first
  colour at every start). The gauge choice starts fresh with this version.
- The moving numbers use a head-unit function this project has not used before. It works in the HMI
  emulator; on a real head unit it is unproven. If the numbers on the tapes stay still or the page feels
  slow, please open an issue with your software version.
- The full-screen Track Owl and the other apps are unchanged and only carry the new version number.
- Installer: the link test uses a randomly named temporary file on the head unit (hardening of the v2.33 test).

## v2.33 — 2026-12-12 · installer only

- **The installer's cable-free link test reported "Permission denied" and "tunnel did not come up" on cars where
  every app read fine** (issues #1 and #2). It tried to start a file that has no right to be run on the head unit.
  The test now first reads the link's own log: if an app has opened the link, that record is the answer. Only
  when there is no log does it start a temporary copy of the test program, and if even that cannot be started it
  says "not tested" instead of claiming the link is down.
- The apps are unchanged and still show v2.32.

## v2.32 — 2026-12-12 · tested on the car

- **Track Owl (menu page): the Change buttons on the Configure gauges page did nothing** (reported in issue #1).
  Their internal action numbers were the same as the numbers of the eight value texts, so the head unit never
  called them. Reproduced and checked in the HMI emulator. The full-screen Track Owl was not affected.
- No change in the other apps; the full-screen apps only carry the new version number.

## v2.31 — 2026-12-10 · tested on the car

- **One boost reading in every app.** Track Owl and Engine Owl showed the intake manifold pressure (a vacuum
  value at idle) against a fixed outside pressure, while Sport Owl and Tuning Owl showed the charge pressure
  before the throttle against the measured outside pressure. All four now use the second: about zero at idle,
  rising with boost, and the same number in every app.

## v2.30 — 2026-12-10 · tested on the car

- **A live page could lose every value for a few seconds and then get them back one by one** (seen on the
  development car in Track Owl a few minutes after a cold start; the same rule was in Tuning, Sport, Engine and
  Launch Owl). Cause: when no read had succeeded for 4 seconds the app dropped the link and connected again, and
  the page showed nothing meanwhile, although the cable-free link itself was still answering. The apps now keep
  the link as long as it answers and reconnect only when nothing at all arrives for 4 seconds, or when no read
  has succeeded for 20 seconds.

## v2.29 — 2026-12-09 · tested on the car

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
