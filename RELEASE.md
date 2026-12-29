# What is left before v1.0.0

The program runs, the CI proves what it can, and a portable ZIP is built from
every green run. This is the honest list of what is still missing, in the order
it should be done.

## 1. A run on a clean Windows 11 machine

Every check so far ran either on a CI runner or on one Windows 10 laptop that
already had the tools installed. Before a release, the ZIP should be unpacked on
a Windows 11 machine with nothing else on it: first run, SmartScreen, the tray
icon, start with Windows surviving a reboot, the settings file being created,
and an adhan playing from the `sounds` folder.

## 2. The installer

There is no installer yet. The portable ZIP is the whole story: unpack it and
run the executable. An installer would put it under `%LOCALAPPDATA%`, add a
shortcut, register the uninstaller, and stop the "which folder did I put it in"
problem. Inno Setup or WiX, decided when it is written.

## 3. A real toast, not a tray balloon

Reminders go through the tray icon's balloon, which Windows 10 and 11 show as a
system notification. It works with no installation and no AppUserModelID, which
is why it was chosen. A proper toast needs an AppUserModelID and a shortcut in
the Start menu, which means the installer has to exist first. Until then the
balloon is the honest choice, and the README says so.

## 4. Code signing

The executable is not signed, so Windows shows a SmartScreen prompt on first run.
Signing needs a certificate; until then the README tells the user what the prompt
means and how to get past it.

## 5. The settings screen's remaining gaps

The four pages cover the look, the prayer calculation, the adhan and the program
itself. The adhan sound can now be chosen from the screen: the Adhan page's
**Adhan sound** row shows `Auto` or the chosen file and opens the Windows file
dialog. What is still missing is one sound per prayer (today a single chosen file
covers every prayer, and the `sounds` folder can still name one per prayer), and
picking the place by clicking on a map rather than typing coordinates.

## 6. What the CI cannot prove

Worth writing down so nobody mistakes a green run for a finished product:

- How the animation feels. The spring is tested numerically; whether it reads as
  smooth on a real display is a judgement no test makes.
- Whether audio is audible. The self test loads the sound files and can play one,
  but a runner has no speakers.
- Multiple monitors. The self test drags the window on the monitor it starts on.
- Long-running behaviour: a machine left on for a week, a laptop waking from
  sleep, a display being plugged in.
