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

Done: `installer/DynamicIsland.iss` builds a per-user installer with Inno Setup,
and CI builds it, installs it silently, checks the program, the shortcut and the
uninstaller, then uninstalls it and checks they are gone. What has not happened
yet is a person running it on a real Windows 11 machine: the wizard, the
SmartScreen prompt on an unsigned installer, and the uninstall from Settings.

## 3. A real toast, not a tray balloon

Done: reminders are real toasts, raised through WinRT and attributed to the
program's own AppUserModelID, which the installer writes onto the Start menu
shortcut and the program also registers at startup so a portable copy works too.
A system that refuses the toast - notifications switched off, an identity the
shell will not take - falls back to the tray balloon. What has not been seen is a
toast on a real Windows 11 machine with the focus assist settings a person
actually uses.

## 4. Code signing

The executable is not signed, so Windows shows a SmartScreen prompt on first run.
Signing needs a certificate; until then the README tells the user what the prompt
means and how to get past it.

## 5. The settings screen's remaining gaps

The five pages cover the look, the prayer calculation, the adhan, the adhan's
sound and the program itself. The sound can be chosen from the screen: the
**Sound** page has a row for every prayer together and a row per prayer, each
showing `Auto` or the chosen file and opening the Windows file dialog. The place
can now be picked on a map too: the Prayer page's **Pick on map** row opens a
world map drawn from coastlines carried inside the executable, with a click to
set the latitude and longitude and plus and minus to zoom. What has not been
seen is that map on a display whose scaling is not 100%.

## 6. What the CI cannot prove

Worth writing down so nobody mistakes a green run for a finished product:

- How the animation feels. The spring is tested numerically; whether it reads as
  smooth on a real display is a judgement no test makes.
- Whether audio is audible. The self test loads the sound files and can play one,
  but a runner has no speakers.
- Multiple monitors. The self test drags the window on the monitor it starts on.
- Long-running behaviour: a machine left on for a week, a laptop waking from
  sleep, a display being plugged in.
