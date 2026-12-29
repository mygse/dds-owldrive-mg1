<p align="center">
  <b>English</b> · <a href="INSTALL.tr.md">Türkçe</a> · <a href="INSTALL.ru.md">Русский</a>
</p>

# Installing OwlDrive

The installer runs on your computer and sends the apps to the head unit over the ENET cable. The cable is needed for
installing only; afterwards the apps read the car without it.

Contents: [What you need](#what-you-need) · [Windows](#windows) · [The installer page](#the-installer-page) ·
[After the install](#after-the-install) · [Mac, Linux and running from the sources](#mac-linux-and-running-from-the-sources) ·
[If something goes wrong](#if-something-goes-wrong)

## What you need

- A BMW with the NBT Evo head unit (iDrive 5 or 6) and the wide screen. See
  [Which cars](README.md#which-cars) in the main page.
- An **ENET cable** (OBD to network plug) and a computer with a network port or adapter.
- **SSH enabled on the head unit.** The [Bavarian SSH Client](https://ssh.bavarian-aa.uk/) does this. SSH locks again
  every time the head unit restarts, so enable it right before you install.

Before you start: park the car, wake iDrive, and plug the cable into the OBD port and into the computer.

## Windows

Nothing else has to be installed.

**1. Download** `OwlDriveInstaller-windows.zip` from the
[latest release](https://github.com/mygse/dds-owldrive-mg1/releases/latest) and unpack it. You get this folder:

<img src="docs/img/install-folder.png" alt="The unpacked folder: apps, backups, OwlDriveInstaller.exe, README.txt" width="656">

| Item | What it is |
|---|---|
| `OwlDriveInstaller.exe` | The installer. Keep it next to the `apps` folder. |
| `apps` | The apps it can install. |
| `backups` | Created on first start. Copies of other people's apps are saved here before they are removed or replaced. |
| `README.txt` | A short version of this guide. |

**2. Double-click `OwlDriveInstaller.exe`.**

The first time, Windows may show "Windows protected your PC", because the program is not signed. Choose **More info**,
then **Run anyway**. Some virus scanners are also suspicious of self-contained programs like this one.

A small text window opens, and the installer page opens in your browser:

<img src="docs/img/install-window.png" alt="The installer's text window: OwlDrive Installer is running" width="100%">

**Keep this window open** while you use the page. Closing it stops the installer. If the page did not open by itself,
copy the address from the window into your browser.

## The installer page

The page leads through numbered steps. Nothing changes on the car until you confirm in step 4.

<img src="docs/img/installer-overview.png" alt="Installer page: check the car and see what is on the head unit" width="100%">

**Will it work on my car?** With the cable in and the ignition on, "Check my car" asks the control units for every value
the apps use and lists which apps work. It only reads and needs nothing installed. "xDrive switch test" sends the
rear-wheel drive command once over the cable, in Park only, and switches back. Both reports can be shared: they contain
no vehicle number.

**1. Check the car.** This only reads. It identifies the head unit's firmware, framework and screen, and refuses a
head unit that does not match these apps. The log on the right shows every step.

**2. See what is on the head unit.** Every app folder is listed, from this installer or any other. You choose Keep or
Remove for each one. Apps from other installers are never touched unless you choose Remove.

<img src="docs/img/installer-apps.png" alt="Installer page: choose the apps" width="100%">

**3. Choose the apps.** Tick what you want. Each app shows its menu slot, whether it is already on the car, and
whether it can send commands. Two apps that use the same menu slot cannot both load: the page tells you which two
clash and will not install until that is solved. To keep both, give the OwlDrive app another slot here.
The apps are installed in the language this page is shown in: English, Turkish or Russian.

<img src="docs/img/installer-confirm.png" alt="Installer page: confirm the changes" width="100%">

**4. Confirm.** The page shows exactly what will be installed, replaced, removed and kept. Press "Yes, do it". Every
file is then read back from the head unit and compared.

**5. Saved copies.** Before someone else's app is removed or replaced, a copy is downloaded into the `backups` folder
and checked. This step lists the copies; Restore puts one back exactly as it was saved.

## After the install

1. Restart iDrive: hold the volume knob until the screen goes dark.
2. The apps are under **My Vehicle**.
3. Unplug the cable. The apps read without it.

The page also has a read-only test of the cable-free link and can fetch the logs, in case you want to report a
problem.

## Mac, Linux and running from the sources

There is no ready-made program for Mac and Linux yet. The installer is a Python program, so it runs there with Python
installed (tested with Python 3.11).

Open **Terminal** (on Windows: PowerShell) in the downloaded repository folder and type:

```
cd installer
python -m pip install paramiko==2.8.1 cryptography==41.0.2 six
python deck_installer.py
```

These are terminal commands. Typed at Python's own `>>>` prompt they give "SyntaxError: invalid syntax".

## If something goes wrong

| What you see | What to do |
|---|---|
| "Windows protected your PC" | More info, then Run anyway. |
| The page does not open | Copy the address from the text window into your browser. |
| The Bavarian SSH Client stops at "Opening the debug gate" with "connection was forcibly closed" | Close it and start it again with **Run as administrator**. |
| The check cannot reach the head unit | Is the cable in, iDrive awake, and SSH enabled since the last head-unit restart? |
| "SyntaxError: invalid syntax" after `cd installer` | You are inside Python. Close it and use Terminal or PowerShell, or use the Windows program instead. |
| The library install fails with a build error | Your Python is probably too new for the pinned libraries. Use Python 3.11, or the Windows program. |
| The head unit is refused by the check | It does not match the framework these apps were built for. Nothing was changed. Please open an issue with the log. |
| An app shows "Our apps are paused" | iDrive restarted several times within a minute each. Press Resume, let iDrive run for more than a minute, or use "End the pause" in step 2 of the installer. |
| An app does not appear under My Vehicle | Restart iDrive once more. If two apps share a menu slot, only one loads; step 3 shows the slots. |

**Trying it without a car:** `OwlDriveInstaller.exe --demo` (or `python deck_installer.py --demo`) simulates a head
unit, so you can look at every step safely.

**What the installer talks to:** only your computer and the head unit. Nothing is sent to the internet.

**Apps that can send a command to the car**, only when you press their button and confirm: Health Owl (clearing faults),
xDrive Owl and Exhaust Owl.
Everything else only reads.
