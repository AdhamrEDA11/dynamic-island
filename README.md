# Dynamic Island for Windows

A lightweight desktop widget for Windows 10 and 11 that sits on the screen like a phone-style dynamic island: playback controls for several media apps at once, local prayer times, and adhan reminders.

![Platform](https://img.shields.io/badge/platform-Windows%2010%20%7C%2011%20x64-0078D4)
![Language](https://img.shields.io/badge/language-C%2B%2B20-00599C)
![UI](https://img.shields.io/badge/UI-Win32%20%2B%20Direct2D-2F6F4E)
![License](https://img.shields.io/badge/license-MIT-green)

> **Status: the planned features are in the repository.** A layered window with per-pixel alpha, a Direct2D and DirectWrite renderer, a spring for the collapse and expand animation, drag with a remembered position, per-monitor DPI and multi-monitor handling, a tray icon and start with Windows. The panel carries the Windows media sessions - discovery, live metadata, artwork, per-session transport controls, a seek bar when the app reports a timeline, and a switcher between several apps at once - and the day's prayer times with a countdown in the pill. Adhan reminders, themes and a settings screen inside the island complete it. CI compiles it on `windows-latest`, runs the unit tests, renders preview images from the real renderer, and then launches the built program with `--self-test`, which drags the window with real input, reads back the tray icon's pixels, opens the settings screen and checks that a change reached the settings file.

## Overview

Dynamic Island is a small always-on-top widget for the Windows desktop. It rests as a compact pill at the top of the screen and expands into a wider panel when you hover or click it. The panel carries three things a desktop user checks all day: what is playing right now across every media app, the next prayer time and the full day of prayer times, and a reminder when a prayer comes in.

The pill itself is built around the next prayer: a prayer icon, a divider, the prayer name in Arabic, the countdown to it, another divider, the current clock, and a thin progress line along the bottom that tracks the span of that prayer.

It is built to feel like part of Windows rather than an app bolted on top of it: native windowing, native rendering, native media session data, native notifications. It runs as one small executable, keeps no background services, needs no account, and computes prayer times on the machine without a network call.

## Features

What the program does today.

### Media controls

Shipped.

- Picks up every app that publishes a media session to Windows: browsers, Spotify, VLC, Groove, and any other player that reports through the system media transport controls. No per-app integrations, no injected code, no UI automation.
- Shows all active sessions at once, with a compact switcher between them.
- Per-session controls: play and pause, next and previous track, and seek when the app reports a timeline.
- Live metadata: title, artist, album, app name and artwork, updated as the track changes.
- Reacts to sessions opening and closing without a restart.
- Never waits on a media app: presses are handed to the owning app and the panel shows what that app reports, so an app that has stopped answering cannot freeze the widget. An app that keeps refusing commands is marked as not responding instead of swallowing presses.

### Prayer times

The engine is in the repository; the panel lists the day and the pill counts down to the next prayer.

- Local calculation of Fajr, Sunrise, Dhuhr, Asr, Maghrib and Isha from coordinates and date. No API key, no paid service, no account, no network.
- Calculation method presets, including Egyptian General Authority of Survey, Muslim World League, Umm al-Qura, ISNA, Karachi, Tehran and Jafari, plus custom twilight angles and Asr shadow factor.
- High-latitude adjustment rules for places where the sun does not reach the standard twilight angle.
- Location from manual coordinates, or from Windows location services when the user grants permission.
- Time zone and daylight saving time taken from Windows, so the schedule follows the machine's clock.
- Next prayer and a live countdown in the compact pill; the full day in the expanded panel.

### Adhan reminders

Shipped.

- Per-prayer switches, with an optional reminder a few minutes before the adhan.
- Adhan audio played from a `sounds` folder next to the executable. Any format Windows can decode works - mp3, wav, m4a, wma, flac - because Media Foundation decodes the file and XAudio2 plays it; no codec or library ships with the app. Name a file after a prayer (`fajr.mp3`, `adhan-maghrib.wav`) to give that prayer its own, or drop a single file in the folder to use it for all of them.
- Sound files can also be chosen from the settings screen: the **Sound** page carries one row for every prayer together and one row per prayer. Each row shows `Auto` (the `sounds` folder decides) or the file you picked, and its **Choose** button opens the Windows file dialog. A prayer's own file wins over the one chosen for every prayer, and both win over the folder while the file is still there; the **Auto** button beside Choose, or the left arrow, puts a row back to `Auto`. The choices are saved in `config.json` as `adhan.soundFile` and `adhan.prayerSounds`.
- A notification for each prayer, as a real Windows toast: title, the prayer's Arabic name and the time, attributed to Dynamic Island through its own AppUserModelID, so it lands in the notification centre and follows the system's focus and do-not-disturb settings. The program registers that identity itself at startup, which means a folder unzipped from the portable build can raise one too; where the system refuses a toast, the tray icon's balloon is used instead.
- Quiet hours and a silent mode that show the reminder without sound.
- A machine that was asleep through a prayer fires it late if it wakes within a couple of minutes, and otherwise skips it rather than sounding an adhan an hour late.

### Widget behavior

Shipped.

- Always on top, frameless, rounded, drawn with per-pixel alpha so the shape sits cleanly over any wallpaper.
- Collapses to a pill and expands into a panel on hover or click, with a short eased animation. A click pins the panel open, Escape closes it, and quitting lives in the tray menu where it cannot happen by accident.
- The pill follows the reference layout: prayer icon, divider, the prayer name in Arabic, the countdown to it, divider, then the clock, with a thin progress line along the bottom. DirectWrite shapes the Arabic and keeps the mixed Arabic and Latin runs in their intended order, at 100% and at 150% scaling alike.
- The clock is the real local time, and the prayer name, the countdown to it and the progress line along the bottom are computed from the day's times.
- Drag to move, with the position and the monitor remembered between runs. The position is stored as an offset from that monitor's work area in logical units, so it survives a resolution change, a scaling change or a rearranged desk.
- Multi-monitor aware and per-monitor DPI aware: every size is authored at 96 DPI and scaled by the display the island is on, and the island re-lays out when it crosses to a display with different scaling.
- Hidden from the taskbar and Alt-Tab, with a tray icon for show, hide, settings and exit.
- Start with Windows, through the per-user Run key, on from the first run. It can be turned off from the tray menu or the settings file, and the entry is repaired at startup if it was removed or the executable moved.
- Theme, light or dark surface and accent colour from the tray menu, saved in the settings file.
- Settings stored as a JSON file in the user's application data folder. No service, no background process.

### Look

- Five surface palettes - midnight, graphite, ocean, plum and ember - each in a dark glass version and a light paper one. They are picked from a strip at the bottom of the panel itself: a swatch per skin, a sun or crescent for the light surface, and a dot per accent. The tray menu and a right click on the island offer the same choices, so the tray icon is never the only way in.
- A free accent colour: follow Windows, or pick a hue, which the island uses for the progress line, the playing marker and the next prayer. Everything else stays neutral so the accent is the only colour on screen.
- The theme is applied the moment it is picked, and the whole island is re-rendered from the same code the previews come from.

### Deliberately out of scope for v1

Online sync, telemetry, user accounts, a background service, an updater, per-app plugins, and anything that needs administrator rights.

## Architecture and stack

| Layer | Choice | Why |
| --- | --- | --- |
| Language | C++20 | Native Windows APIs without a runtime or a garbage collector; small binary, low idle cost. |
| Windowing and UI | Win32 with Direct2D and DirectWrite | One top-level layered window with per-pixel alpha. Direct2D draws the rounded shape, the gradients and the text into a bitmap that `UpdateLayeredWindow` hands to the desktop compositor, and DirectWrite gives clean typography at any DPI, including Arabic. The shape is drawn rather than borrowed from a system backdrop, so it looks the same on Windows 10 and Windows 11. |
| Media | Windows system media transport controls, read through WinRT (`Windows.Media.Control`, `GlobalSystemMediaTransportControlsSessionManager`) via C++/WinRT | The documented system interface for media sessions. It reports every participating app and routes play, pause, next, previous and seek to the owning app. No hooks, no per-app code. |
| Prayer times | In-house C++ implementation of standard solar equations (NOAA and low-precision Meeus solar coordinates, equation of time, solar declination) | Deterministic, offline, unit-testable. Twilight angles come from the selected method, so adding a method is data, not code. |
| Scheduling and audio | In-process scheduler on a minute timer, WAV playback through XAudio2, toasts through WinRT notifications with the tray balloon as the fallback | Reminders fire inside the widget's own process. No service, no scheduled task, nothing left behind after exit. |
| Settings | JSON file in `%APPDATA%\DynamicIsland\config.json`, parsed with a vendored header-only JSON library | Readable, easy to back up, easy to hand-edit. |
| Tests | Catch2 (header-only) for the settings layer, the layout and animation maths, monitor selection, and the whole media layer | Those are the parts a quiet bug hides in and that a headless CI run can still prove. The media layer sits behind `IMediaSource`, so sessions appearing and closing, tracks changing, apps with no timeline, apps that stop answering and artwork that will not decode are all driven from a fake source in the tests. The prayer engine is tested against published reference tables, and the settings screen is driven through its keyboard and pointer without a window. |
| Build | CMake 3.24 or newer, MSVC 2022 (v143), Windows SDK 10.0.19041 or newer, x64 | Standard Windows toolchain. GitHub Actions builds every push on `windows-latest`. |
| Packaging | Portable ZIP first, MSIX or an Inno Setup installer later | Start with the simplest distribution that works, add an installer once the app is stable. |

Runtime dependencies: none. The C++ runtime is linked into the executable, so the portable build runs on a clean Windows 10 or 11 machine with nothing installed. The only libraries in the build are header-only and vendored.

## Repository structure

The layout the implementation follows. Everything listed here exists today.

```
dynamic-island/
├─ CMakeLists.txt              top-level build definition
├─ cmake/                      compiler flags shared by every target
├─ third_party/                vendored single-header libraries (JSON, Catch2)
├─ src/
│  ├─ app/                     entry point, single-instance guard, message loop, window lifetime
│  ├─ core/                    the small helpers the rest of the tree shares
│  ├─ config/                  settings model, JSON load and save, defaults
│  ├─ media/                   session model, store, artwork cache, controller, WinRT source and a fake for tests
│  ├─ platform/                DPI and monitor handling, tray icon, autostart, media sessions
│  └─ ui/                      layout and animation maths, panel geometry, Direct2D renderer, layered surface, theme
├─ installer/                  the Inno Setup script that builds the installer
├─ packaging/                  what the portable ZIP carries besides the executable
├─ tools/map/                  turns Natural Earth's land outlines into the picker's coastlines
├─ tools/preview/              renders the real renderer off-screen and writes PNG previews
├─ tests/                      unit tests for settings, layout, animation, monitor selection and the media layer
├─ .github/workflows/          CI: build, test, render previews, build and install the installer
├─ LICENSE
└─ README.md
```

## Building and running

CI runs these exact steps on `windows-latest` for every push, and they are all you need locally:

```powershell
git clone https://github.com/AdhamrEDA11/dynamic-island.git
cd dynamic-island
cmake -S . -B build -A x64
cmake --build build --config Release
build\bin\Release\DynamicIsland.exe
```

`-A x64` builds with whichever Visual Studio CMake finds; add `-G "Visual Studio 17 2022"` (or another generator) only to pin a specific version.

The unit tests build with the application and run from the same build tree:

```powershell
ctest --test-dir build -C Release --output-on-failure
```

The preview renderer draws the island with the shipping renderer into off-screen bitmaps and writes PNGs. CI runs it on every push and attaches the images to the build:

```powershell
build\bin\Release\DynamicIslandPreview.exe previews
```

### The portable build

Every green run of CI also packs a portable ZIP: the executable, the licence, and a
`sounds` folder with a note on where adhan audio goes. Unpack it anywhere and run
`DynamicIsland.exe`; nothing is installed and nothing is written outside
`%APPDATA%\DynamicIsland`.

### Installing instead of unzipping

The release also ships an installer, built from `installer/DynamicIsland.iss` by
every green run of CI. It installs for the current user only - no administrator
prompt, nothing machine-wide - into `%LOCALAPPDATA%\DynamicIsland`, adds a Start
menu shortcut and an uninstaller, and keeps the sounds folder and the settings
file where the portable build keeps them. The shortcut carries the program's
AppUserModelID, which is what lets Windows attribute its notifications to
Dynamic Island.

CI installs it silently, checks that the program, the shortcut and the
uninstaller are in place, then uninstalls it and checks they are gone, so the
installer is never shipped untested.

Requirements:

- Windows 10 version 2004 or newer, or Windows 11, x64.
- Visual Studio 2022 or newer: the IDE, or the matching Build Tools, with the Desktop development with C++ workload.
- Windows SDK 10.0.19041 or newer.
- CMake 3.24 or newer.

The place the times are calculated for can be typed in as coordinates or picked on a map: the Prayer page's **Pick on map** row opens a world map drawn from coastlines carried inside the executable (Natural Earth's 1:110m land layer, public domain), so picking a place needs no tiles and no network. A click sets the latitude and longitude, the plus and minus buttons zoom around the place, and the coordinate rows stay for fine tuning.

First run creates `%APPDATA%\DynamicIsland\config.json`, registers the per-user Run entry and writes its log to `%APPDATA%\DynamicIsland\dynamic-island.log`. Location, prayer, theme and adhan settings live in the same file, and the settings screen writes it as each change is made. Adhan audio files are placed in the `sounds` folder next to the executable, or picked from the settings screen's **Sound** page and remembered in `adhan.soundFile` (every prayer) and `adhan.prayerSounds` (one prayer); the repository ships none.

## Settings file

Everything the island remembers lives in one readable JSON file. Sizes are in DIPs (logical units at 96 DPI) and are scaled by the display the island is on, so the same numbers mean the same physical size at 100% and at 150%.

```json
{
  "schemaVersion": 4,
  "window": {
    "collapsedWidth": 224,
    "collapsedHeight": 40,
    "expandedWidth": 392,
    "expandedHeight": 272,
    "alwaysOnTop": true,
    "position": {
      "saved": false,
      "centerX": 0,
      "top": 10,
      "monitor": ""
    }
  },
  "startup": { "startWithWindows": true },
  "theme": {
    "skin": "midnight",
    "light": false,
    "accentHue": -1
  },
  "adhan": {
    "enabled": true,
    "sound": true,
    "silentMode": false,
    "perPrayer": [true, false, true, true, true, true],
    "minutesBefore": [0, 0, 0, 0, 0, 0],
    "quietHours": false,
    "quietStart": "23:00",
    "quietEnd": "06:00",
    "volume": 100
  },
  "prayer": {
    "method": "egyptian",
    "asr": "standard",
    "highLatitude": "angle_based",
    "latitude": 30.0444,
    "longitude": 31.2357
  },
  "logging": { "level": "info" }
}
```

| Key | Meaning |
| --- | --- |
| `window.collapsedWidth`, `collapsedHeight` | Size of the pill, in DIPs. |
| `window.expandedWidth`, `expandedHeight` | Size of the open panel, in DIPs. |
| `window.alwaysOnTop` | Whether the island stays above other windows. Read at startup. |
| `window.position.saved` | False until the island has been dragged; until then it centres itself. |
| `window.position.centerX` | DIPs from the left edge of that monitor's work area to the centre of the pill. |
| `window.position.top` | DIPs from the top edge of the work area to the top of the island. |
| `window.position.monitor` | Display device name, for example `\\.\DISPLAY1`. Empty means the primary display. |
| `startup.startWithWindows` | Mirrors the per-user Run entry; the file wins at startup. On by default, so a fresh install starts with the machine. |
| `theme.skin` | Surface palette: `midnight`, `graphite`, `ocean`, `plum` or `ember`. |
| `theme.light` | True for the light (paper) surface, false for the dark (glass) one. |
| `theme.accentHue` | Hue of the accent in degrees, or a negative number to follow the Windows accent colour. |
| `prayer.method` | Calculation method: `egyptian`, `mwl`, `umm_al_qura`, `isna`, `karachi`, `tehran` or `jafari`. |
| `prayer.asr` | `standard` (shadow equal to the object) or `hanafi` (twice the object). |
| `prayer.highLatitude` | What to do when the sun never reaches the twilight angle: `none`, `middle_of_the_night`, `one_seventh` or `angle_based`. |
| `prayer.latitude`, `prayer.longitude` | Where the times are for, in degrees; east and north are positive. |
| `adhan.enabled` | Whether reminders fire at all. |
| `adhan.sound` | Whether a reminder may make a sound. |
| `adhan.silentMode` | Show the reminder, never play the adhan. |
| `adhan.perPrayer` | Six switches in order: Fajr, Sunrise, Dhuhr, Asr, Maghrib, Isha. Sunrise is off by default; it is a time, not a call. |
| `adhan.minutesBefore` | Six values: minutes before each prayer for an early reminder, zero for none. |
| `adhan.quietHours`, `quietStart`, `quietEnd` | A window where reminders still show but stay silent; it may cross midnight. |
| `adhan.volume` | 0 to 100. |
| `logging.level` | `debug`, `info`, `warning` or `error`. |

A damaged file is never overwritten: the island falls back to the defaults, leaves the file alone and logs the reason. A single bad value only costs that one setting.

## Previews

The preview renderer is not a mock-up tool. It builds the same `ui::Renderer` the application builds, computes the same layout, and draws into an off-screen Direct2D bitmap instead of the layered window, then writes the result as PNG. CI renders the collapsed pill, the open panel and a mid-animation frame at 100% and 150% scaling, and the panel with one, two and three media sessions - including a session with no timeline and one whose artwork will not decode - and uploads them as the `DynamicIsland-previews` artifact.

The media sessions in those previews are not drawings of a panel: the tool builds the same `media::MediaController` the application builds, fills it from a fake source with fixed sample sessions, generates cover art as PNG bytes and hands them to the renderer, which decodes them the way it decodes a real cover.

What the previews show: geometry, colours, typography, the Arabic shaping, the per-pixel alpha of the shape, and the media block at one, two and three sessions. What they cannot show: window behaviour on a real desktop, hover and drag, the tray icon in the notification area, how the animation feels, and whether a real media app reports what it says it does.

## Roadmap

| Phase | Scope | Done when |
| --- | --- | --- |
| 0. Foundation | CMake project, CI build on `windows-latest`, empty always-on-top window, logging, settings load and save | CI is green and the empty window runs on Windows 10 and 11 |
| 1. Island shell | Layered window with per-pixel alpha, Direct2D renderer, collapse and expand animation, drag and position persistence, DPI and monitor handling, tray icon, autostart | The pill behaves like a native widget on two monitors at 100% and 150% scaling |
| 2. Media | Media session discovery, artwork cache, per-session controls, multi-session switcher, live metadata updates | Three apps playing at once, each control acting on the right session |
| 3. Prayer times | Solar engine, method presets, high-latitude rules, location input, unit tests against reference tables, next-prayer display | Reference cities and dates match published tables within a minute |
| 4. Adhan | Minute scheduler, audio playback, toasts, per-prayer settings, quiet hours | Adhan fires at the correct minute through simulated clock tests, including a daylight saving change |
| 5. Polish and release | Settings view, portable ZIP, installer, documentation, screenshots, `v1.0.0` tag | Clean install and first run on a fresh Windows 11 virtual machine |

Phases 0 to 4 are in the repository, and so is the settings screen from phase 5. What remains is the installer, the `v1.0.0` tag and a run on a fresh Windows 11 machine.

## Design principles

- Native first. If it would look foreign next to Windows' own surfaces, it does not ship.
- Small. Idle CPU near zero, memory in the tens of megabytes, one process, no service, no updater.
- Offline by default. Prayer times are computed locally. The only optional network use is artwork the media apps already publish.
- Boring reliability. It has to survive sleep and resume, monitor and DPI changes, media sessions coming and going, and weeks of uptime.

## Contributing

This is a personal project. Bug reports and suggestions are welcome through issues. For anything larger than a small fix, open an issue first so the direction can be agreed before code is written.

## License

Released under the MIT License. See [LICENSE](LICENSE).
