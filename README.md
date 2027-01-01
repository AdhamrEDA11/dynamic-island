<div align="center">

# Dynamic Island for Windows

A native Windows 10 and 11 widget that keeps prayer times and adhan reminders beside the media controls for every app you have open. It stays above other windows as a pill and expands into a panel on hover.

[![release](https://img.shields.io/github/v/release/AdhamrEDA11/dynamic-island?style=flat-square&label=release&color=0f9d8f)](https://github.com/AdhamrEDA11/dynamic-island/releases/tag/v0.2.0)
[![license](https://img.shields.io/github/license/AdhamrEDA11/dynamic-island?style=flat-square)](LICENSE)
[![platform](https://img.shields.io/badge/platform-Windows%2010%20%7C%2011%20x64-1f6feb?style=flat-square)](#build-from-source)
[![build](https://github.com/AdhamrEDA11/dynamic-island/actions/workflows/build.yml/badge.svg)](https://github.com/AdhamrEDA11/dynamic-island/actions/workflows/build.yml)
[![downloads](https://img.shields.io/github/downloads/AdhamrEDA11/dynamic-island/total?style=flat-square)](https://github.com/AdhamrEDA11/dynamic-island/releases)
[![C++20](https://img.shields.io/badge/C%2B%2B-20-00599c?style=flat-square)](CMakeLists.txt)

[Download](#install) · [Screenshots](#screenshots) · [Shortcuts](#keyboard-shortcuts) · [Build from source](#build-from-source) · [Configuration](docs/configuration.md) · [Releases](https://github.com/AdhamrEDA11/dynamic-island/releases)

</div>

<p>
  <img src="docs/screenshots/home.png" width="48%" alt="Cairo dashboard with Settings at the top right, six prayer times and three media players">
  <img src="docs/screenshots/evening.png" width="49%" alt="Sunset dashboard with an optional countdown to iftar and no media player">
</p>

## Contents

- [What it does](#what-it-does)
- [Screenshots](#screenshots)
- [Install](#install)
- [First run](#first-run)
- [Prayer times and location](#prayer-times-and-location)
- [Week, qibla and fasting](#week-qibla-and-fasting)
- [Adhan voices and reminders](#adhan-voices-and-reminders)
- [Everyday controls](#everyday-controls)
- [Keyboard shortcuts](#keyboard-shortcuts)
- [Configuration](#configuration)
- [Build from source](#build-from-source)
- [Tests and continuous integration](#tests-and-continuous-integration)
- [Project structure](#project-structure)
- [Releases](#releases)
- [Credits and license](#credits-and-license)
- [Contributing](#contributing)

## What it does

| Area | What you get |
| --- | --- |
| Next prayer | The pill shows the next prayer, its countdown and the local clock. |
| Daily times | Fajr, Sunrise, Dhuhr, Asr, Maghrib and Isha, calculated offline from your coordinates. |
| Location | Offline search over 133 city centres, including Arabic names, plus a map picker for a precise spot. |
| Media controls | Every Windows media session, with artwork, transport and seeking wherever the app supports it. |
| Adhan reminders | Four bundled recordings, per-prayer assignment, lead times, volume, silent mode and quiet hours. |
| Planning | A seven-day timetable with clipboard copy and `.ics` export, qibla bearing and an optional fasting countdown. |
| Look | Palettes, accent colours, a light surface, reduced motion and the classic panel layout. |
| System | Optional start with Windows, a tray menu, and a window position that survives monitor changes. |

## Screenshots

**Settings and Classic panel in v0.2.0**

Hover over the island and left-click **Settings** at the top right of the [dashboard](docs/screenshots/v0.2.0/daily-prayer-dashboard.png). Select a tab or press **Tab** to switch pages. For the media-first layout, turn on **App → Classic panel** and close Settings.

| Settings tabs | App → Classic panel | Classic panel |
| --- | --- | --- |
| [![Look selected with all six Settings tabs visible](docs/screenshots/v0.2.0/settings-look-and-tabs.png)](docs/screenshots/v0.2.0/settings-look-and-tabs.png) | [![App tab with Classic panel switched on](docs/screenshots/v0.2.0/settings-app-classic-panel-enabled.png)](docs/screenshots/v0.2.0/settings-app-classic-panel-enabled.png) | [![Classic layout with media above prayer times and Settings at the lower left](docs/screenshots/v0.2.0/classic-media-panel.png)](docs/screenshots/v0.2.0/classic-media-panel.png) |

[Browse all 13 live Windows screenshots](docs/screenshots/v0.2.0/), including each Settings tab. The examples below and at the top of this page use the Windows renderer with sample data for a fixed day in Cairo.

**Dashboard and skyline**

| Morning | Night |
| --- | --- |
| [![Dawn skyline behind the next prayer](docs/screenshots/morning.png)](docs/screenshots/morning.png) | [![Night skyline behind the next prayer](docs/screenshots/night.png)](docs/screenshots/night.png) |
| The skyline follows local dawn, day, sunset and night. | The same dashboard after dark, with the palette unchanged. |

**Media and the panel**

| Nothing playing | Three players at once |
| --- | --- |
| [![Panel with no media session and an Adhan demos row](docs/screenshots/panel-idle.png)](docs/screenshots/panel-idle.png) | [![Expanded panel with Spotify, Microsoft Edge and VLC](docs/island.png)](docs/island.png) |
| With no session open, the panel offers the adhan demos instead. | Select a player by name, or use `+N` for extra sessions. |

**Prayer tools**

| City search | Seven-day timetable | Qibla |
| --- | --- | --- |
| [![Search by city name or pick a point on the map](docs/screenshots/cities.png)](docs/screenshots/cities.png) | [![Seven days of local times with copy and calendar export](docs/screenshots/week.png)](docs/screenshots/week.png) | [![True-north bearing and distance to the Kaaba](docs/screenshots/qibla.png)](docs/screenshots/qibla.png) |
| Type a city or country, or pick a point on the map. | Seven days per view, with copy and calendar export. | Great-circle bearing and distance to the Kaaba. |

**Adhan and settings**

| Demo picker | Settings → Demos | Shortcut guide |
| --- | --- | --- |
| [![Demo picker with the selected voice, elapsed time and volume](docs/screenshots/playback.png)](docs/screenshots/playback.png) | [![Settings Demos page with four voices, Apply to and Adhan volume](docs/voices.png)](docs/voices.png) | [![On-island shortcut guide](docs/screenshots/shortcuts.png)](docs/screenshots/shortcuts.png) |
| Play a recording, then assign it with **Use**. | Four voices, **Apply to** and the shared volume. | Press **F1** anywhere on the island or in Settings. |

## Install

Choose one of the [v0.2.0 Windows x64 packages](https://github.com/AdhamrEDA11/dynamic-island/releases/tag/v0.2.0). Both application packages include the four offline recordings and their credits.

| Download | Size | How to use it |
| --- | ---: | --- |
| [Installer](https://github.com/AdhamrEDA11/dynamic-island/releases/download/v0.2.0/DynamicIsland-0.2.0-setup.exe) | 9.78 MB | Run the EXE to install for your account, with a Start menu shortcut and uninstaller. |
| [Portable ZIP](https://github.com/AdhamrEDA11/dynamic-island/releases/download/v0.2.0/DynamicIsland-0.2.0-win64-portable.zip) | 7.87 MB | Extract the entire archive and open `DynamicIsland.exe`. Keep the `demos` and `sounds` folders beside it. |
| [Recordings only](https://github.com/AdhamrEDA11/dynamic-island/releases/download/v0.2.0/DynamicIsland-0.2.0-adhan-demos.zip) | 7.29 MB | Extract the four MP3s and their license credits without installing the app. |

The binaries are unsigned, so Windows may show a SmartScreen warning. To verify a download, run the following command in PowerShell from your download folder and compare the result with the matching line in [SHA256SUMS.txt](https://github.com/AdhamrEDA11/dynamic-island/releases/download/v0.2.0/SHA256SUMS.txt). For a ZIP, substitute its filename.

```powershell
Get-FileHash -Algorithm SHA256 .\DynamicIsland-0.2.0-setup.exe
```

## First run

1. Click **Cairo** at the top left and type a city or country. Search works offline with 133 city centres and includes Arabic names for many cities.
2. Click a result, or use the arrow keys and Enter. For a more precise location, choose **Pick on map**, zoom in and click your neighbourhood.
3. Fine-tune coordinates in **Settings → Prayer**.
4. Check your calculation method, Asr school and high-latitude rule against a local timetable.

**Start with Windows** is enabled by default and can be turned off under **Settings → App**. Both builds use the same per-user preferences.

## Prayer times and location

- **Times follow the PC's time zone**, including Windows daylight saving rules. Choosing a city changes the coordinates and keeps that time zone.
- **Manual adjustment.** Under **Prayer**, move an individual time by up to 30 minutes in either direction. This changes the schedule, countdown, export and reminder. An early alert under **Adhan** leaves the scheduled time in place.
- **Hover over a time** to see its alert and any lead time. Click it to open that row in Adhan settings.
- **Mute 1 hr** silences scheduled audio while visual reminders continue. Click the remaining minutes to resume sooner. The mute expires automatically and resets on exit. During a call, click **Stop adhan** or use the tray menu. Silent mode and quiet hours are separate saved preferences.

## Week, qibla and fasting

| Tool | What it does |
| --- | --- |
| **View week** | Starts today. Use the arrows or wheel to move by seven days, up to 52 weeks either way. Click the date to return to today. |
| **Copy week** | Puts a tab-separated table on the clipboard. |
| **Save calendar** | Writes a local `.ics` file with the six daily times including sunrise. Missing times are skipped. Events last one minute, leave you free and have no built-in alarms. The file uses local wall times and leaves out your location. |
| **Qibla** | Shows the great-circle bearing and distance to the Kaaba. Align N with true north. This is a static guide and uses no device sensors. Choosing a city from Qibla returns you to the updated bearing. |
| **Fasting countdown** | **Settings → Prayer → Fasting countdown** adds a progress bar from Fajr to Maghrib and a countdown to iftar. Overnight it shows the wait for Fajr. The feature starts off and adds no reminders. If a boundary is missing or out of order, the dashboard reports that the interval is unavailable. |

In the timetable, use **← / →** to change week, **Home** for today, **Ctrl + C** to copy and **Ctrl + S** to save.

## Adhan voices and reminders

Click **Adhan demos** on the dashboard or open **Settings → Demos**.

<img src="docs/screenshots/playback.png" width="420" alt="Demo picker showing the selected voice, elapsed playback time and volume">

1. Set **Adhan volume** to a comfortable level. This volume also applies to reminders.
2. Press **Play** to listen, **Stop** to end a preview, or **Play** on another recording to switch. The active row shows elapsed time and progress. Previews work during quiet hours and silent mode. Leaving the page stops playback.
3. Click **Apply to** to cycle through **All prayers** and the individual times. Press **Use** beside a voice to assign it. Listening alone leaves your choices untouched.
4. Open **Sound** to see your choices, preview a prayer, **Choose** a local file, or clear an assignment with **Auto**. **All prayers** sets the shared default and preserves individual overrides.

| Recording | Duration | What to listen for | License |
| --- | ---: | --- | --- |
| [Aaqib Azeez](assets/adhan/aaqib-azeez.mp3) | 1:27 | Short solo recitation | CC0 1.0 |
| [Shalqar](assets/adhan/shalqar.mp3) | 2:11 | Mosque recording from Kazakhstan | CC BY-SA 4.0 |
| [Makkah](assets/adhan/makkah-maghrib.mp3) | 2:57 | Maghrib at Masjid al-Haram | CC BY 3.0 |
| [Besim Azemi](assets/adhan/malmo-fajr.mp3) | 3:51 | Fajr at Malmö Mosque, with the additional dawn phrase | CC BY 3.0 |

The four calls play offline. The mosque recordings include natural background sounds. See [sources, attribution and edits](assets/adhan/CREDITS.md). Keep the credits with redistributed copies.

### How a reminder picks its sound

The island checks the individual prayer choice first, then the shared choice. If neither file is available, it looks in `sounds\` for an exact name like `fajr.mp3`, then a name containing the prayer like `adhan-fajr.wav`. A single supported file in that folder works for every prayer. The supported extensions are MP3, WAV, M4A, WMA, FLAC and AAC, subject to the codecs installed in Windows.

The separate `demos\` folder keeps the recordings opt-in. A fresh install with no sound selected and an empty `sounds\` folder shows notifications silently. Existing installations keep their file choices and automatic matching.

**Adhan** in Settings controls reminders, per-prayer lead times, audio, silent mode, volume and overnight quiet hours. Sunrise starts disabled. Keep the app running for reminders. On resume, the scheduler allows up to two minutes for a missed reminder. Windows toasts fall back to the tray when unavailable.

## Everyday controls

| Control | What it does |
| --- | --- |
| **Pin** or click unused space | Keeps the panel open. Drag to move it. Position and monitor are saved in display-independent units. |
| Tray icon | Shows or hides the island. Its menu includes Settings and Exit. |
| Player name | Selects a session. **+N** cycles through extra sessions in the last slot. Track details and artwork come from Windows media sessions; transport and seeking depend on what each app supports. |
| Colour circles | Open **Look** to change the palette, accent or light surface. |
| **Settings → App** | Reduced motion, the classic panel, clearing the three recent cities and an optional global shortcut. Disabling animations in Windows also disables the expansion animation. |

Two renders of the same panel, from the commit that added the Settings button to it:

| Earlier panel | Current panel |
| --- | --- |
| [![Expanded panel with the NEXT PRAYER label and no Settings button](docs/screenshots/panel-before.png)](docs/screenshots/panel-before.png) | [![Expanded panel with the countdown line and a Settings button](docs/screenshots/panel-after.png)](docs/screenshots/panel-after.png) |
| Next prayer, six times and media controls. | The same view with the countdown line and **Settings** in the panel. |

## Keyboard shortcuts

| Dashboard | Action |
| --- | --- |
| Ctrl + Alt + I | Show and pin the island from another app. Enable this in **App** first |
| F1 | Open the [shortcut guide](docs/screenshots/shortcuts.png) on the island or in Settings |
| Ctrl + , | Open Settings |
| Ctrl + L / W / Q | Search cities / open week / open Qibla |
| M | Activate the audio button on the expanded panel |
| Space or ← / → | Play or pause media, or seek ten seconds |
| Tab / Shift + Tab | Select the next / previous player |
| Esc | Stop a scheduled call or unpin the panel |

| Settings | Action |
| --- | --- |
| Tab / Shift + Tab | Next / previous page |
| ↑ / ↓ or Home / End | Move through enabled controls |
| ← / → | Adjust a value. Left clears a file choice in Sound |
| Enter | Activate the row or assign the focused demo |
| P | Preview or stop the focused sound. Space also previews a demo |
| Page Up / Page Down or mouse wheel | Scroll on shorter displays |
| Esc | Stop an active adhan, return from a tool or close Settings |

In city search, use **Ctrl + V** to paste a name and **Delete** to clear the query. All shortcuts except the optional global one require focus.

## Configuration

Edits save immediately to [`%APPDATA%\DynamicIsland\config.json`](docs/configuration.md). The log is in the same directory as `dynamic-island.log`. A malformed JSON document is left untouched and edits are temporary until it is repaired. The [configuration reference](docs/configuration.md) includes defaults, method names and portable demo keys.

## Memory and idle CPU

The island paints directly into one Windows bitmap, limited to 2 MiB including the shadow. During animation only the visible pixels are cleared. Long settings pages scroll at the requested scale, and very large panels can scale down to fit the bitmap or work area. Idle settings pages give back their drawing buffers.

Opening the dashboard starts media discovery. The two-second timeline timer runs only while the selected player is playing a seekable track on the open panel. Windows still reports playback changes. The artwork cache holds up to three 96 × 96 thumbnails. Local audio decoding starts on demand.

The target is **5 MiB of private working set** on a clean Windows desktop. This is a measurement goal. Display scaling, active players, audio drivers and shell dialogs can change the result. Total working set also counts shared Windows libraries.

Pushes to `perf/**` run [a desktop comparison](tools/performance/Measure-Island.ps1) with the checksum-verified v0.2.0 portable build. Look for `PERF` in the Windows job log. Each build gets the same interactions, including all Settings tabs, the map, repeated expansion, hide and restore, a demo preview request and 65 seconds idle. The probe samples private resident memory every 20 ms and reports total residency, private commit and process CPU time separately. A runner without speakers tests the audio error path.

In the same process the candidate then receives simulated `WM_DPICHANGED` messages for 125%, 150%, 175%, 200% and a return to 100%. The probe checks the pill size, opens the panel, visits the tabs and the map, and checks that the pill collapses again. These are application scaling checks. Physical monitor changes still need a separate test. Use a disposable Windows profile for this script because it creates a configuration and moves the pointer.

## Build from source

| Requirement | Version |
| --- | --- |
| Windows | 10 version 2004 or later, or Windows 11, x64 |
| Visual Studio | 2022 or newer, with Desktop development with C++ |
| Windows SDK | 10.0.19041 or newer |
| CMake | 3.24 or newer |

The C++ runtime is statically linked. Catch2 and nlohmann/json are vendored.

```powershell
git clone https://github.com/AdhamrEDA11/dynamic-island.git
cd dynamic-island
cmake -S . -B build -A x64
cmake --build build --config Release --parallel
ctest --test-dir build -C Release --output-on-failure
build\bin\Release\DynamicIsland.exe
```

To render sample PNGs with the same software renderer as the window, run `build\bin\Release\DynamicIslandPreview.exe previews`. The optional `DynamicIsland.exe --self-test` drives the mouse and keyboard on an interactive desktop. It uses a temporary settings file and sound fixture.

## Tests and continuous integration

| Suite | Covers |
| --- | --- |
| Catch2 unit tests | Suites under [tests](tests), from solar calculations and reminder rules to layout, hit testing, settings and the media session store. |
| [GitHub Actions](.github/workflows/build.yml) | Runs on pushes to main and `perf/**`, pull requests and manual dispatch. Builds x64 Release, runs Catch2 including Windows decoding of every demo, exercises the desktop UI when an interactive desktop is available, renders previews and checks both packages. |
| Package checks | Compare demo files and credits by hash after extraction and installation, then exercise uninstall. |

See [release checks](RELEASE.md) for hardware and desktop testing.

## Project structure

| Directory | Responsibility |
| --- | --- |
| [src/app](src/app) | Window lifetime, input, timers, settings actions and desktop self-test |
| [src/ui](src/ui) | Shared layout and hit testing, animation, themes, map, a BGRA scanline renderer and GDI text |
| [src/media](src/media) | Media session selection, controls, artwork cache and fake source |
| [src/platform](src/platform) | Windows media events, Media Foundation and XAudio2 playback, tray, startup and displays |
| [src/prayer](src/prayer) and [src/notify](src/notify) | Offline solar calculations, locations, Qibla, calendar, fasting intervals, reminder rules, sound selection and toasts |
| [src/config](src/config) and [src/core](src/core) | JSON persistence and shared helpers |
| [tests](tests) and [tools](tools) | Catch2 suites, renderer previews and coastline data tooling |
| [assets/adhan](assets/adhan), [packaging](packaging) and [installer](installer) | Audio, attribution, portable files and Inno Setup |

## Releases

| Version | Date | Notes |
| --- | --- | --- |
| [v0.2.0](https://github.com/AdhamrEDA11/dynamic-island/releases/tag/v0.2.0) | 30 December 2026 | Installer, portable ZIP, adhan demo pack and `SHA256SUMS.txt`. The only published release. |

Each release ships the same four assets: `DynamicIsland-<version>-setup.exe`, `DynamicIsland-<version>-win64-portable.zip`, `DynamicIsland-<version>-adhan-demos.zip` and `SHA256SUMS.txt`.

## Credits and license

The application uses the [MIT license](LICENSE). The [recordings](assets/adhan/CREDITS.md) and vendored dependencies retain their own licenses.

## Contributing

Bug reports and suggestions are welcome through issues. Please discuss larger changes in an issue first.
