# Dynamic Island for Windows

A lightweight desktop widget for Windows 10 and 11 that sits on the screen like a phone-style dynamic island: playback controls for several media apps at once, local prayer times, and adhan reminders.

![Platform](https://img.shields.io/badge/platform-Windows%2010%20%7C%2011%20x64-0078D4)
![Language](https://img.shields.io/badge/language-C%2B%2B20-00599C)
![UI](https://img.shields.io/badge/UI-Win32%20%2B%20Direct2D-2F6F4E)
![License](https://img.shields.io/badge/license-MIT-green)

> **Status: Phase 0 is in place.** The CMake project, the Windows CI build, the empty always-on-top window, file logging and the settings layer are in the repository, and CI compiles the application and runs the unit tests on `windows-latest`. The window has not been launched on a physical Windows machine yet; Phase 1, the island shell, is next.

## Overview

Dynamic Island is a small always-on-top widget for the Windows desktop. It rests as a compact pill at the top of the screen and expands into a wider panel when you hover or click it. The panel carries three things a desktop user checks all day: what is playing right now across every media app, the next prayer time and the full day of prayer times, and a reminder when a prayer comes in.

It is built to feel like part of Windows rather than an app bolted on top of it: native windowing, native rendering, native media session data, native notifications. It runs as one small executable, keeps no background services, needs no account, and computes prayer times on the machine without a network call.

## Features

Planned features for the first public release. Nothing here is implemented yet.

### Media controls

- Picks up every app that publishes a media session to Windows: browsers, Spotify, VLC, Groove, and any other player that reports through the system media transport controls. No per-app integrations, no injected code, no UI automation.
- Shows all active sessions at once, with a compact switcher between them.
- Per-session controls: play and pause, next and previous track, and seek when the app reports a timeline.
- Live metadata: title, artist, album, app name and artwork, updated as the track changes.
- Reacts to sessions opening and closing without a restart.

### Prayer times

- Local calculation of Fajr, Sunrise, Dhuhr, Asr, Maghrib and Isha from coordinates and date. No API key, no paid service, no account, no network.
- Calculation method presets, including Egyptian General Authority of Survey, Muslim World League, Umm al-Qura, ISNA, Karachi, Tehran and Jafari, plus custom twilight angles and Asr shadow factor.
- High-latitude adjustment rules for places where the sun does not reach the standard twilight angle.
- Location from manual coordinates, or from Windows location services when the user grants permission.
- Time zone and daylight saving time taken from Windows, so the schedule follows the machine's clock.
- Next prayer and a live countdown in the compact pill; the full day in the expanded panel.

### Adhan reminders

- Per-prayer switches, with an optional reminder a few minutes before the adhan.
- Adhan audio played from a local sounds folder the user controls.
- Optional Windows toast notification for each prayer.
- Quiet hours and a silent mode that shows the reminder without sound.

### Widget behavior

- Always on top, frameless, rounded, drawn with per-pixel alpha so the shape sits cleanly over any wallpaper.
- Collapses to a pill and expands on hover or click, with a short animation.
- Drag to move, with position and monitor remembered between runs.
- Multi-monitor aware and per-monitor DPI aware, so it stays sharp when moved between screens with different scaling.
- Hidden from the taskbar and Alt-Tab, with a tray icon for show, hide, settings and exit.
- Optional start with Windows.
- Settings stored as a JSON file in the user's application data folder. No registry dependency, no service.

### Deliberately out of scope for v1

Online sync, telemetry, user accounts, a background service, an updater, per-app plugins, and anything that needs administrator rights.

## Architecture and stack

| Layer | Choice | Why |
| --- | --- | --- |
| Language | C++20 | Native Windows APIs without a runtime or a garbage collector; small binary, low idle cost. |
| Windowing and UI | Win32 with Direct2D and DirectWrite | One top-level layered window with per-pixel alpha, drawn on the GPU. Direct2D gives smooth rounded geometry, gradients and text; DirectWrite gives clean typography at any DPI. Windows 11 backdrop and rounded corners are used when available, with a plain alpha fallback on Windows 10. |
| Media | Windows system media transport controls, read through WinRT (`Windows.Media.Control`, `GlobalSystemMediaTransportControlsSessionManager`) via C++/WinRT | The documented system interface for media sessions. It reports every participating app and routes play, pause, next, previous and seek to the owning app. No hooks, no per-app code. |
| Prayer times | In-house C++ implementation of standard solar equations (NOAA and low-precision Meeus solar coordinates, equation of time, solar declination) | Deterministic, offline, unit-testable. Twilight angles come from the selected method, so adding a method is data, not code. |
| Scheduling and audio | In-process scheduler on a minute timer, WAV playback through XAudio2, optional toast through WinRT notifications | Reminders fire inside the widget's own process. No service, no scheduled task, nothing left behind after exit. |
| Settings | JSON file in `%APPDATA%\DynamicIsland\config.json`, parsed with a vendored header-only JSON library | Readable, easy to back up, easy to hand-edit. |
| Tests | Catch2 (header-only) for the prayer-time engine and settings layer | The astronomy is where a quiet bug costs the most, so it is tested against published reference tables. |
| Build | CMake 3.24 or newer, MSVC 2022 (v143), Windows SDK 10.0.19041 or newer, x64 | Standard Windows toolchain. GitHub Actions builds every push on `windows-latest`. |
| Packaging | Portable ZIP first, MSIX or an Inno Setup installer later | Start with the simplest distribution that works, add an installer once the app is stable. |

Runtime dependencies: none beyond the Windows runtime and the Visual C++ runtime that ships with the app. The only libraries in the build are header-only and vendored.

## Repository structure

The layout the implementation follows:

```
dynamic-island/
├─ CMakeLists.txt              top-level build definition
├─ cmake/                      toolchain helpers, compiler flags, packaging scripts
├─ third_party/                vendored single-header libraries (JSON, Catch2)
├─ src/
│  ├─ app/                     entry point, single-instance guard, message loop, app lifetime
│  ├─ ui/                      Direct2D renderer, layout, animations, expanded and compact views
│  ├─ media/                   media session manager, session model, artwork cache, command dispatch
│  ├─ prayer/                  solar position, prayer time engine, method presets, scheduler
│  ├─ notify/                  toast notifications and adhan audio playback
│  ├─ config/                  settings model, JSON load and save, defaults
│  └─ platform/                tray icon, autostart, DPI and monitor handling, location provider
├─ assets/                     icons and default resources (user adhan audio is not committed)
├─ docs/                       architecture notes and prayer-time method reference
├─ tests/                      unit tests for the prayer engine and settings layer
├─ .github/workflows/          CI: build and test on Windows x64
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

Requirements:

- Windows 10 version 2004 or newer, or Windows 11, x64.
- Visual Studio 2022 or newer: the IDE, or the matching Build Tools, with the Desktop development with C++ workload.
- Windows SDK 10.0.19041 or newer.
- CMake 3.24 or newer.

First run creates `%APPDATA%\DynamicIsland\config.json` with the defaults (window size, always-on-top, log level) and writes its log to `%APPDATA%\DynamicIsland\dynamic-island.log`. Location and prayer-time settings join the same file in Phase 3. Adhan audio files are placed in the `sounds` folder next to the executable; the repository ships none.

## Roadmap

| Phase | Scope | Done when |
| --- | --- | --- |
| 0. Foundation | CMake project, CI build on `windows-latest`, empty always-on-top window, logging, settings load and save | CI is green and the empty window runs on Windows 10 and 11 |
| 1. Island shell | Layered window with per-pixel alpha, Direct2D renderer, collapse and expand animation, drag and position persistence, DPI and monitor handling, tray icon, autostart | The pill behaves like a native widget on two monitors at 100% and 150% scaling |
| 2. Media | Media session discovery, artwork cache, per-session controls, multi-session switcher, live metadata updates | Three apps playing at once, each control acting on the right session |
| 3. Prayer times | Solar engine, method presets, high-latitude rules, location input, unit tests against reference tables, next-prayer display | Reference cities and dates match published tables within a minute |
| 4. Adhan | Minute scheduler, audio playback, toasts, per-prayer settings, quiet hours | Adhan fires at the correct minute through simulated clock tests, including a daylight saving change |
| 5. Polish and release | Settings view, portable ZIP, installer, documentation, screenshots, `v1.0.0` tag | Clean install and first run on a fresh Windows 11 virtual machine |

## Design principles

- Native first. If it would look foreign next to Windows' own surfaces, it does not ship.
- Small. Idle CPU near zero, memory in the tens of megabytes, one process, no service, no updater.
- Offline by default. Prayer times are computed locally. The only optional network use is artwork the media apps already publish.
- Boring reliability. It has to survive sleep and resume, monitor and DPI changes, media sessions coming and going, and weeks of uptime.

## Contributing

This is a personal project. Bug reports and suggestions are welcome through issues. For anything larger than a small fix, open an issue first so the direction can be agreed before code is written.

## License

Released under the MIT License. See [LICENSE](LICENSE).
