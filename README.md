# Dynamic Island for Windows

**[v0.2.0](https://github.com/AdhamrEDA11/dynamic-island/releases/tag/v0.2.0)** · [Windows installer](https://github.com/AdhamrEDA11/dynamic-island/releases/download/v0.2.0/DynamicIsland-0.2.0-setup.exe) · [Portable ZIP](https://github.com/AdhamrEDA11/dynamic-island/releases/download/v0.2.0/DynamicIsland-0.2.0-win64-portable.zip) · [Adhan demo pack](https://github.com/AdhamrEDA11/dynamic-island/releases/download/v0.2.0/DynamicIsland-0.2.0-adhan-demos.zip) · [SHA-256 checksums](https://github.com/AdhamrEDA11/dynamic-island/releases/download/v0.2.0/SHA256SUMS.txt)

A native Windows 10 and 11 widget for prayer times, adhan reminders and media controls. The pill shows the next prayer in Arabic, the countdown and the local clock. Hover over it, then **left-click Settings in the upper right**. You can open Settings and the four adhan demos whether or not a player is running.

<p>
  <img src="docs/screenshots/home.png" width="48%" alt="Cairo dashboard with Settings at the top, six prayer times and three media players">
  <img src="docs/screenshots/evening.png" width="49%" alt="Sunset dashboard with an optional countdown to iftar and no media player">
</p>

These screens come from the Windows renderer with sample media and a fixed day in Cairo.

## Get started

Choose one of the [v0.2.0 Windows x64 packages](https://github.com/AdhamrEDA11/dynamic-island/releases/tag/v0.2.0). Both include the four offline recordings and their credits.

| Download | How to use it |
| --- | --- |
| [Installer](https://github.com/AdhamrEDA11/dynamic-island/releases/download/v0.2.0/DynamicIsland-0.2.0-setup.exe) | Run the EXE to install for your account, with a Start menu shortcut and uninstaller. |
| [Portable ZIP](https://github.com/AdhamrEDA11/dynamic-island/releases/download/v0.2.0/DynamicIsland-0.2.0-win64-portable.zip) | Extract the entire archive and open `DynamicIsland.exe`. Keep the `demos` and `sounds` folders beside it. |
| [Recordings only](https://github.com/AdhamrEDA11/dynamic-island/releases/download/v0.2.0/DynamicIsland-0.2.0-adhan-demos.zip) | Extract the four MP3s and their license credits without installing the app. |

The binaries are unsigned, so Windows may show a SmartScreen warning. To verify the installer, run the following command in PowerShell from your download folder and compare the result with the matching line in [SHA256SUMS.txt](https://github.com/AdhamrEDA11/dynamic-island/releases/download/v0.2.0/SHA256SUMS.txt). For a ZIP, substitute its filename.

```powershell
Get-FileHash -Algorithm SHA256 .\DynamicIsland-0.2.0-setup.exe
```

**On first run**, click **Cairo** at the top left and type a city or country. Search works offline with 133 city centres and includes Arabic names for many cities. Click a result or use the arrow keys and Enter. For a more precise location, choose **Pick on map**, zoom in and click your neighbourhood. You can fine-tune coordinates in **Settings → Prayer**.

**Times follow the PC’s time zone**, including Windows daylight saving rules. Choosing a city changes the coordinates and keeps that time zone. Check your calculation method, Asr school and high-latitude rule against a local timetable. Under **Prayer**, adjust an individual time by up to 30 minutes in either direction. This changes the schedule, countdown, export and reminder. An early alert under **Adhan** leaves the scheduled time in place.

**Start with Windows** is enabled by default. You can turn it off under **Settings → App**. Both builds use the same per-user preferences.

## Plan your day

| [Offline city search](docs/screenshots/cities.png) | [Seven-day timetable](docs/screenshots/week.png) | [Qibla direction](docs/screenshots/qibla.png) |
| --- | --- | --- |
| ![Search by name or use the map](docs/screenshots/cities.png) | ![Seven days of local times with copy and calendar export](docs/screenshots/week.png) | ![True-north bearing and distance to the Kaaba](docs/screenshots/qibla.png) |

- **View week** starts today. Use the arrows or wheel to move by seven days, up to 52 weeks either way. Click the date to return to today. **Copy week** puts a tab-separated table on the clipboard. **Save calendar** writes a local `.ics` file with the six daily times including sunrise. Missing times are skipped. Events last one minute, leave you free and have no built-in alarms. The file uses local wall times and leaves out your location.
- **Qibla** shows the great-circle bearing and distance to the Kaaba. Align N with true north. This is a static guide and uses no device sensors. Choosing a city from Qibla returns you to the updated bearing. If you open the map and leave without changing the location, your search and selection are still there.
- **Settings → Prayer → Fasting countdown** adds a progress bar from Fajr to Maghrib and a countdown to iftar. Overnight it shows the wait for Fajr. The feature starts off and adds no reminders. If a boundary is missing or out of order, the dashboard reports that the interval is unavailable.
- **Hover over a time** to see its alert and any lead time. Click it to open that row in Adhan settings. The skyline follows local [dawn](docs/screenshots/morning.png), day, sunset and [night](docs/screenshots/night.png).
- **Mute 1 hr** temporarily silences scheduled audio while visual reminders continue. Click the remaining minutes to resume sooner. The mute expires automatically and resets on exit. During a call, click **Stop adhan** or use the tray menu. Silent mode and quiet hours are separate saved preferences.

## Try the adhan voices

Click **Adhan demos** on the dashboard or open **Settings → Demos**.

<img src="docs/screenshots/playback.png" width="420" alt="Demo picker showing the selected voice, elapsed playback time and volume">

1. Set **Adhan volume** to a comfortable level. This volume also applies to reminders.
2. Press **Play** to listen, **Stop** to end a preview or **Play** on another recording to switch. The active row shows elapsed time and progress. Previews work during quiet hours and silent mode. Leaving the page stops playback.
3. Click **Apply to** to cycle through **All prayers** and the individual times. Press **Use** beside a voice to assign it. Listening alone leaves your choices untouched.
4. Open **Sound** to see your choices, preview a prayer, **Choose** a local file or clear an assignment with **Auto**. **All prayers** sets the shared default and preserves individual overrides.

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

## Everyday controls

- Click **Pin** or unused space to keep the panel open. Drag to move it. Position and monitor are saved in display-independent units. The tray icon shows or hides the island, and its menu includes Settings and Exit.
- Select a player by name. Use **+N** to cycle through extra sessions in the last slot. Track details and artwork come from Windows media sessions. Transport and seeking depend on what each app supports.
- Click the colour circles to open **Look** and change the palette, accent or light surface. **Settings → App** includes reduced motion, the [classic panel](docs/screenshots/panel-after.png), a way to clear the three recent cities and an optional global shortcut. Disabling animations in Windows also disables the expansion animation.
- **Adhan** controls reminders, per-prayer lead times, audio, silent mode, volume and overnight quiet hours. Sunrise starts disabled. Keep the app running for reminders. On resume, the scheduler allows up to two minutes for a missed reminder. Windows toasts fall back to the tray when unavailable.

| Dashboard shortcut | Action |
| --- | --- |
| Ctrl + Alt + I | Show and pin the island from another app. Enable this in **App** first |
| F1 | Open the [shortcut guide](docs/screenshots/shortcuts.png) on the island or in Settings |
| Ctrl + , | Open Settings |
| Ctrl + L / W / Q | Search cities / open week / open Qibla |
| M | Activate the audio button on the expanded panel |
| Space or ← / → | Play or pause media, or seek ten seconds |
| Tab / Shift + Tab | Select the next / previous player |
| Esc | Stop a scheduled call or unpin the panel |

In the timetable, use **← / →** to change week, **Home** for today, **Ctrl + C** to copy and **Ctrl + S** to save. In city search, use **Ctrl + V** to paste a name and **Delete** to clear the query. All shortcuts except the optional global one require focus.

| Settings shortcut | Action |
| --- | --- |
| Tab / Shift + Tab | Next / previous page |
| ↑ / ↓ or Home / End | Move through enabled controls |
| ← / → | Adjust a value. Left clears a file choice in Sound |
| Enter | Activate the row or assign the focused demo |
| P | Preview or stop the focused sound. Space also previews a demo |
| Page Up / Page Down or mouse wheel | Scroll on shorter displays |
| Esc | Stop an active adhan, return from a tool or close Settings |

## Configuration

Edits save immediately to [`%APPDATA%\DynamicIsland\config.json`](docs/configuration.md). The log is in the same directory as `dynamic-island.log`. A malformed JSON document is left untouched and edits are temporary until it is repaired. The [configuration reference](docs/configuration.md) includes defaults, method names and portable demo keys.

## Build and test

Use Windows 10 version 2004 or later or Windows 11 x64, Visual Studio 2022 or newer with Desktop development with C++, a Windows 10.0.19041 or newer SDK and CMake 3.24+. The C++ runtime is statically linked. Catch2 and nlohmann/json are vendored.

```powershell
git clone https://github.com/AdhamrEDA11/dynamic-island.git
cd dynamic-island
cmake -S . -B build -A x64
cmake --build build --config Release --parallel
ctest --test-dir build -C Release --output-on-failure
build\bin\Release\DynamicIsland.exe
```

To render sample PNGs with Direct2D, run `build\bin\Release\DynamicIslandPreview.exe previews`. The optional `DynamicIsland.exe --self-test` drives the mouse and keyboard on an interactive desktop. It uses a temporary settings file and sound fixture.

[GitHub Actions](.github/workflows/build.yml) runs on pushes to main, pull requests and manual dispatch. It builds x64 Release, runs Catch2 including Windows decoding of every demo, exercises the desktop UI when an interactive desktop is available, renders previews and checks both packages. The packaging checks compare demo files and credits by hash after extraction and installation, then exercise uninstall. See [release checks](RELEASE.md) for hardware and desktop testing.

## Code map

| Directory | Responsibility |
| --- | --- |
| [src/app](src/app) | Window lifetime, input, timers, settings actions and desktop self-test |
| [src/ui](src/ui) | Shared layout and hit testing, animation, themes, map, Direct2D and DirectWrite rendering |
| [src/media](src/media) | Media session selection, controls, artwork cache and fake source |
| [src/platform](src/platform) | Windows media events, Media Foundation and XAudio2 playback, tray, startup and displays |
| [src/prayer](src/prayer) and [src/notify](src/notify) | Offline solar calculations, locations, Qibla, calendar, fasting intervals, reminder rules, sound selection and toasts |
| [src/config](src/config) and [src/core](src/core) | JSON persistence and shared helpers |
| [tests](tests) and [tools](tools) | Catch2 suites, renderer previews and coastline data tooling |
| [assets/adhan](assets/adhan), [packaging](packaging) and [installer](installer) | Audio, attribution, portable files and Inno Setup |

## Contributing and licensing

Bug reports and suggestions are welcome through issues. Please discuss larger changes in an issue first.

The application uses the [MIT license](LICENSE). The [recordings](assets/adhan/CREDITS.md) and vendored dependencies retain their own licenses.
