<a name="dynamic-island-for-windows"></a>
<p align="center">
  <picture>
    <source media="(max-width: 680px)" srcset="docs/readme/cover-compact.webp">
    <img src="docs/readme/cover-wide.webp" width="100%" alt="Dynamic Island for Windows. A prayer countdown expands into a Cairo dashboard with Arabic adhkar, prayer times and media controls.">
  </picture>
</p>

<p align="center">
  <a href="https://github.com/AdhamrEDA11/dynamic-island/releases/download/v0.3.2/DynamicIsland-0.3.2-setup.exe"><img src="docs/readme/installer.svg" width="218" alt="Download the v0.3.2 Windows installer"></a>
  &nbsp;
  <a href="https://github.com/AdhamrEDA11/dynamic-island/releases/download/v0.3.2/DynamicIsland-0.3.2-win64-portable.zip"><img src="docs/readme/portable.svg" width="176" alt="Download the v0.3.2 portable ZIP"></a>
</p>

<div align="center">

[**v0.3.2**](https://github.com/AdhamrEDA11/dynamic-island/releases/tag/v0.3.2) · Windows 10 &amp; 11 x64 · [MIT](LICENSE) · [**العربية**](docs/README.ar.md)

</div>

**Dynamic Island for Windows** shows the next prayer, a countdown and the local clock above your windows. Hover to read an [Arabic dhikr](#hover-adhkar), check today’s times or control playback. Leave and return for the next dhikr, even when the panel is pinned.

<div align="center">

[**Install**](#install) &nbsp; &nbsp; &nbsp; [Screenshots](#screenshots) &nbsp; &nbsp; &nbsp; [Adhkar](#hover-adhkar) &nbsp; &nbsp; &nbsp; [First&nbsp;run](#first-run) &nbsp; &nbsp; &nbsp; [Shortcuts](#keyboard-shortcuts) &nbsp; &nbsp; &nbsp; [Memory](#memory-and-idle-cpu) &nbsp; &nbsp; &nbsp; [Build](#build-from-source)

</div>

<a name="contents"></a>
<details>
<summary><strong>Contents</strong></summary>

| Get started | Use the island | For developers |
| --- | --- | --- |
| [What it does](#what-it-does) | [Prayer times and location](#prayer-times-and-location) · [Adhkar](#hover-adhkar) | [Memory and idle CPU](#memory-and-idle-cpu) |
| [Screenshots](#screenshots) | [Week, Qibla and fasting](#week-qibla-and-fasting) | [Build from source](#build-from-source) |
| [Install](#install) | [Adhan voices and reminders](#adhan-voices-and-reminders) | [Tests and CI](#tests-and-continuous-integration) |
| [First run](#first-run) | [Everyday controls](#everyday-controls) | [Project structure](#project-structure) |
| [Releases](#releases) | [Keyboard shortcuts](#keyboard-shortcuts) | [Credits and license](#credits-and-license) |
| [Arabic guide](docs/README.ar.md) | [Configuration](#configuration) | [Contributing](#contributing) |

</details>

## What it does

| On the island | What you can do |
| --- | --- |
| **Daily schedule** | See Fajr, Sunrise, Dhuhr, Asr, Maghrib and Isha. The island calculates times offline from your coordinates. |
| **[Hover adhkar](#hover-adhkar)** | Read a daily phrase, a Ramadan supplication or a takbir for the first ten days of Dhul Hijjah. |
| **Reminders** | Hear the [Madinah call at Fajr and Solo Adhan at the other four prayers](#adhan-voices-and-reminders). Choose a different voice, set an early alert or mute scheduled audio for an hour. |
| **Media** | Switch between Windows media sessions. Pause, resume or seek when the player supports it. |
| **Planning** | Find the Qibla, track the fast or export a week of times to your calendar. |
| **Appearance** | Choose a palette, switch to the light surface or put media first with the Classic panel. |

## Screenshots

<p align="center">
  <a href="docs/screenshots/home.png"><img src="docs/screenshots/home.png" width="48%" alt="Daily dhikr beneath the Dhuhr countdown in Cairo, with three media sessions"></a>
  <a href="docs/screenshots/evening.png"><img src="docs/screenshots/evening.png" width="49%" alt="Ramadan supplication with gold crescents and seven minutes until iftar"></a>
</p>

**From the dashboard to the Classic panel** &nbsp; · &nbsp; [All 16 Windows screenshots →](docs/screenshots/v0.3.2/)

Open **Settings** at the top right of the [dashboard](docs/screenshots/v0.3.2/daily-prayer-dashboard.png). Choose **App**, turn on **Classic panel** and close Settings.

| 1 · Open Settings | 2 · Enable Classic panel | 3 · Control media |
| --- | --- | --- |
| [![Look and all six Settings tabs](docs/screenshots/v0.3.2/settings-look-and-tabs.png)](docs/screenshots/v0.3.2/settings-look-and-tabs.png) | [![Classic panel enabled on the App tab](docs/screenshots/v0.3.2/settings-app-classic-panel-enabled.png)](docs/screenshots/v0.3.2/settings-app-classic-panel-enabled.png) | [![Classic panel with Settings at the lower left](docs/screenshots/v0.3.2/classic-media-panel.png)](docs/screenshots/v0.3.2/classic-media-panel.png) |

The three steps above show the running Windows app. The cover, dashboard examples and expandable galleries use sample data rendered by the app. Select any screenshot to see it at full size.

<details>
<summary><strong>Morning and night</strong> · The skyline follows local prayer times</summary>

| First light | After dark |
| --- | --- |
| [![Dawn skyline and the sunrise countdown](docs/screenshots/morning.png)](docs/screenshots/morning.png) | [![Night skyline and tomorrow’s Fajr countdown](docs/screenshots/night.png)](docs/screenshots/night.png) |

</details>

<details>
<summary><strong>Media controls</strong> · From an idle panel to three players</summary>

| No player open | Three active sessions |
| --- | --- |
| [![Classic panel with a shortcut to the adhan recordings](docs/screenshots/panel-idle.png)](docs/screenshots/panel-idle.png) | [![Spotify, Microsoft Edge and VLC in the Classic panel](docs/island.png)](docs/island.png) |

</details>

<details>
<summary><strong>Prayer tools</strong> · City search, weekly timetable and Qibla</summary>

| Find a city | Plan a week | Check the Qibla |
| --- | --- | --- |
| [![Offline city search and map picker](docs/screenshots/cities.png)](docs/screenshots/cities.png) | [![Copy or export seven days of local times](docs/screenshots/week.png)](docs/screenshots/week.png) | [![True-north bearing to the Kaaba](docs/screenshots/qibla.png)](docs/screenshots/qibla.png) |

</details>

<details>
<summary><strong>Adhan and settings</strong> · Preview a voice, assign it and find shortcuts</summary>

| Preview | Assign a voice | Shortcut guide |
| --- | --- | --- |
| [![Preview with elapsed time and volume](docs/screenshots/playback.png)](docs/screenshots/playback.png) | [![The Demos tab with six recordings](docs/voices.png)](docs/voices.png) | [![Keyboard controls on the island](docs/screenshots/shortcuts.png)](docs/screenshots/shortcuts.png) |

</details>

## Install

Choose **one** [Windows x64 package](https://github.com/AdhamrEDA11/dynamic-island/releases/tag/v0.3.2) for Windows 10 (version 2004 or later) or Windows 11. Both the installer and portable ZIP include all six adhan recordings and their credits. If the island is running, select **Exit** from its tray menu first.

| Download | Size | How to use it |
| --- | ---: | --- |
| [Installer](https://github.com/AdhamrEDA11/dynamic-island/releases/download/v0.3.2/DynamicIsland-0.3.2-setup.exe) | 14.33 MB | Run the EXE to install for your account, with a Start menu shortcut and uninstaller. |
| [Portable ZIP](https://github.com/AdhamrEDA11/dynamic-island/releases/download/v0.3.2/DynamicIsland-0.3.2-win64-portable.zip) | 12.46 MB | Extract the entire archive and open `DynamicIsland.exe`. Keep the `demos` and `sounds` folders beside it. |
| [Recordings only](https://github.com/AdhamrEDA11/dynamic-island/releases/download/v0.3.2/DynamicIsland-0.3.2-adhan-demos.zip) | 11.86 MB | Extract the six MP3s and their license credits without installing the app. |

> [!NOTE]
> The binaries are unsigned. Windows SmartScreen may show a warning. Check your download against [SHA256SUMS.txt](https://github.com/AdhamrEDA11/dynamic-island/releases/download/v0.3.2/SHA256SUMS.txt).

<details>
<summary><strong>Verify a download with PowerShell</strong></summary>

Open PowerShell in your download folder. Run the command for your package and compare the result with the row for that filename.

```powershell
Get-FileHash -Algorithm SHA256 .\DynamicIsland-0.3.2-setup.exe
Get-FileHash -Algorithm SHA256 .\DynamicIsland-0.3.2-win64-portable.zip
Get-FileHash -Algorithm SHA256 .\DynamicIsland-0.3.2-adhan-demos.zip
```

</details>

## First run

1. **Set your location.** Click **Cairo** on the dashboard. Search the 133 city centres by city or country, or choose **Pick on map**. Many cities also accept Arabic names.
2. **Check today’s times.** Open **Settings → Prayer**, choose the calculation method, Asr school and high-latitude rule, then compare the result with your local timetable.
3. **Try the adhan.** In **Settings → Adhan**, press **Play** beside **Test Fajr sound**. You’ll hear the Madinah Fajr call. The other four prayers use Solo Adhan. Both recordings are included.

> [!IMPORTANT]
> Prayer times follow **your PC’s time zone**. Choosing a city changes the coordinates. Check the Windows time zone as well, especially when travelling.

**Start with Windows** is on by default. Change it in **Settings → App**. Both packages use the same Windows profile for preferences.

## Prayer times and location

- **Location.** Fine-tune latitude and longitude in **Settings → Prayer**. Each step changes a coordinate by 0.01°.
- **Time adjustments.** Shift any of the six times by up to 30 minutes in either direction. This updates the countdown, reminder, timetable and calendar export.
- **Early alerts.** Click a time on the dashboard to open its reminder controls. An alert set five minutes before Maghrib leaves Maghrib itself at the scheduled time.

### Hover adhkar

Hover over the island to read one of **20 Arabic phrases**. The text stays still while you use the controls. Move away and come back for the next phrase. This works in the dashboard and the Classic panel, even with **Pin** on. The reminders are silent.

| Daily · Supplication of Yunus | Dhul Hijjah · Takbir |
| --- | --- |
| [![Daily supplication on the dark dashboard](docs/screenshots/adhkar-daily.png)](docs/screenshots/adhkar-daily.png) | [![Dhul Hijjah takbir on the light dashboard](docs/screenshots/dhul-hijjah.png)](docs/screenshots/dhul-hijjah.png) |

In [**Settings → Prayer → Hover adhkar**](docs/screenshots/v0.3.2/settings-prayer.png), **Auto** follows the offline Umm al-Qura calendar. It rotates through 12 daily phrases, adding six supplications in [Ramadan](docs/screenshots/v0.3.2/adhkar-ramadan.png) or two takbirs in the first ten days of Dhul Hijjah. Each phrase appears once per cycle.

The season changes on your first visit after local Maghrib. If local moon sightings differ, select **Daily**, **Ramadan** or **Dhul Hijjah** manually. Choose **Off** to hide the row. See [calendar coverage and settings](docs/configuration.md#hover-adhkar).

## Week, qibla and fasting

| Tool | How to use it |
| --- | --- |
| **View week** | Browse seven days at a time with the arrows or scroll wheel, up to 52 weeks in either direction. Click the date to return to today. |
| **Copy week** | Copy a tab-separated timetable for a spreadsheet. |
| **Save calendar** | Export a local `.ics` file. Each available time becomes a one-minute event with no alarm. It leaves you free and omits your location. |
| **Qibla** | Align the guide with true north to read the bearing and distance to the Kaaba. The guide stays fixed as you turn your device. |
| **Fasting countdown** | Enable it in **Settings → Prayer**. The dashboard tracks Fajr to Maghrib during the fast and the wait for Fajr overnight. It adds no alerts. |

In the timetable, press <kbd>←</kbd> or <kbd>→</kbd> to change weeks, <kbd>Home</kbd> for today, <kbd>Ctrl</kbd> + <kbd>C</kbd> to copy or <kbd>Ctrl</kbd> + <kbd>S</kbd> to export.

## Adhan voices and reminders

**Fajr** plays Sheikh Faisal Numan’s call from Madinah. He recites **«الصلاة خير من النوم»** twice after “Hayya ‘ala al-falah”. Press **Play** beside [Test Fajr sound](docs/screenshots/v0.3.2/settings-adhan.png) to hear the same recording the island uses at dawn.

**Dhuhr, Asr, Maghrib and Isha** use **Solo Adhan** by default. Changing **Shared voice** leaves Fajr independent. Both calls work offline from the first launch.

| Recording | Duration | What to listen for | License |
| --- | ---: | --- | --- |
| [**Faisal Numan**](assets/adhan/madinah-fajr.mp3) | 3:30 | Default for Fajr, recorded in Madinah | CC0 1.0 |
| [**Solo Adhan**](assets/adhan/solo-adhan.mp3) | 2:39 | Default for Dhuhr, Asr, Maghrib and Isha | CC BY-SA 4.0 |
| [Aaqib Azeez](assets/adhan/aaqib-azeez.mp3) | 1:27 | Short solo recitation | CC0 1.0 |
| [Shalqar](assets/adhan/shalqar.mp3) | 2:11 | Mosque recording from Kazakhstan | CC BY-SA 4.0 |
| [Makkah](assets/adhan/makkah-maghrib.mp3) | 2:57 | Maghrib at Masjid al-Haram | CC BY 3.0 |
| [Besim Azemi](assets/adhan/malmo-fajr.mp3) | 3:51 | Fajr at Malmö Mosque, with the additional dawn phrase | CC BY 3.0 |

All six calls play offline. The mosque recordings include natural background sounds. See [sources, attribution and edits](assets/adhan/CREDITS.md). Keep the credits with redistributed copies.

<details>
<summary><strong>Preview, assign or change a recording</strong></summary>

[![Adhan demos with the selected voice, elapsed time and volume](docs/screenshots/playback.png)](docs/screenshots/playback.png)

1. Set **Adhan volume**. This controls both previews and scheduled calls.
2. Select **Play** to listen. Use **Stop** to end a preview or **Play** on another row to switch. Leaving the page stops playback. You can preview during quiet hours and silent mode.
3. Set **Apply to** to **Shared voice** or a specific prayer, then select **Use**. Listening alone leaves your selection unchanged.
4. In **Sound**, choose a local file with **Choose** or clear a choice with **Auto**. Assigning a shared recording preserves individual choices.

</details>

### How a reminder picks its sound

A file or demo assigned to an individual prayer takes priority. Select **Auto** on that prayer’s row in **Settings → Sound** to clear the assignment.

- **Fajr** looks in `sounds` for a file such as `fajr.mp3`, then a partial match such as `adhan-fajr.wav`. Otherwise it plays the Madinah recording. If that file is missing, the island tries the Malmö Fajr call before using shared audio.
- **Other prayers** use the shared selection first, then an exact or partial match for the prayer name in `sounds`. A single file without “fajr” in its name works as a shared fallback. Otherwise the island plays Solo Adhan.

The app can play MP3, WAV, M4A, WMA, FLAC and AAC when Windows has the corresponding codecs. Keep the `demos` folder beside `DynamicIsland.exe` when moving a portable copy.

**Settings → Adhan** controls scheduled notifications, lead times, sound and quiet hours. Sunrise reminders start disabled. Keep the island running for reminders. On resume it allows up to two minutes for a missed alert. A tray notification can appear if Windows cannot show a toast.

**Mute 1 hr** pauses scheduled audio while visual alerts continue. Select the remaining minutes to resume. Use **Stop adhan** on the dashboard or in the tray menu to stop a call in progress.

## Everyday controls

| Control | Action |
| --- | --- |
| **Pin** | Keep the panel open. You can also click its unused space. Drag the island to move it. |
| Tray icon | Show or hide the island. Right-click for **Settings** and **Exit**. |
| Player name | Switch between active sessions. Select **+N** to cycle through extra players. Windows supplies the track and cover art. |
| Colour circles | Open **Look** to change the palette, accent or light surface. |
| **Settings → App** | Toggle reduced motion and Classic panel, clear recent cities or enable the global shortcut. The island also follows the Windows animation preference. |

<details>
<summary><strong>Classic panel</strong> · Choose a palette or a light surface</summary>

In the **Classic panel**, the colour strip is just below **Settings**. Choose a palette on the left, an accent on the right or use the switch for the light surface.

| Graphite | Light surface |
| --- | --- |
| [![Graphite Classic panel with one player and a teal accent](docs/screenshots/panel-graphite.png)](docs/screenshots/panel-graphite.png) | [![Light Classic panel with two players and the surface switch on](docs/screenshots/panel-light.png)](docs/screenshots/panel-light.png) |
| Open **Settings** at the lower left to adjust the palette. | Select a player by name to control its playback. |

</details>

## Keyboard shortcuts

Focus the island to use these shortcuts. To bring it forward from any app, enable **Show island** under **Settings → App**, then press <kbd>Ctrl</kbd> + <kbd>Alt</kbd> + <kbd>I</kbd>.

| Dashboard | Action |
| --- | --- |
| <kbd>F1</kbd> | Open the [shortcut guide](docs/screenshots/shortcuts.png) from the dashboard or a Settings tab |
| <kbd>Ctrl</kbd> + <kbd>,</kbd> | Open Settings |
| <kbd>Ctrl</kbd> + <kbd>L</kbd> | Find a city |
| <kbd>Ctrl</kbd> + <kbd>W</kbd> | View the week |
| <kbd>Ctrl</kbd> + <kbd>Q</kbd> | Check the Qibla |
| <kbd>M</kbd> | Activate the dashboard’s audio control |
| <kbd>Space</kbd> | Play or pause the selected session |
| <kbd>←</kbd> / <kbd>→</kbd> | Seek ten seconds when the player allows it |
| <kbd>Tab</kbd> / <kbd>Shift</kbd> + <kbd>Tab</kbd> | Move forward or back through players |
| <kbd>Esc</kbd> | Stop a scheduled call or unpin the panel |

<details>
<summary><strong>Settings and city search shortcuts</strong></summary>

| Settings | Action |
| --- | --- |
| Tab / Shift + Tab | Move forward or back through pages |
| ↑ / ↓ or Home / End | Move through enabled controls |
| ← / → | Adjust a value. Left clears a file choice in Sound |
| Enter | Activate the row or assign the focused demo |
| P | Preview or stop the focused sound. Space also previews a demo |
| Page Up / Page Down or mouse wheel | Scroll on shorter displays |
| Esc | Stop an active adhan, return from a tool or close Settings |

In city search, use **Ctrl + V** to paste a name and **Delete** to clear the query.

</details>

## Configuration

Save changes through **Settings** or edit [`%APPDATA%\DynamicIsland\config.json`](docs/configuration.md) with the island closed. The same folder contains `dynamic-island.log`. If the JSON is malformed, the island leaves the file untouched and changes stay temporary until you repair it.

[Default configuration](docs/configuration.md#defaults) · [Window and appearance](docs/configuration.md#window-and-appearance) · [Prayer calculation](docs/configuration.md#prayer) · [Audio settings](docs/configuration.md#adhan)

## Memory and idle CPU

The [v0.3.2 Windows test](https://github.com/AdhamrEDA11/dynamic-island/actions/runs/53269165636) recorded **2.57 MiB at idle** and a **4.62 MiB peak** across all tested display scales.

[![Private working set in MiB. Startup 1.49, idle 2.57, peak at 100% scale 3.95, overall peak 4.62. Target 5 MiB.](docs/readme/memory.svg)](https://github.com/AdhamrEDA11/dynamic-island/actions/runs/53269165636)

The 5 MiB target applies to private resident memory. **Total working set** includes shared Windows libraries and measured 26.93 MiB at idle. Active players, displays and audio drivers can affect both readings.

<details>
<summary><strong>Measurement method and resource limits</strong></summary>

The [desktop probe](tools/performance/Measure-Island.ps1) sampled the private working set about every 20 ms. It opened the dashboard, visited every Settings tab, used the map and requested an audio preview. After 65 seconds idle, it simulated 125%, 150%, 175% and 200% scaling and returned to 100%. The 100% peak includes that final step. The runner had no audio output device.

| Sample | Private working set |
| --- | ---: |
| Startup | 1.49 MiB |
| After 65 seconds idle | 2.57 MiB |
| Peak at 100% scale | 3.95 MiB |
| Peak across the entire test | 4.62 MiB |

- The window uses one bitmap of up to 2 MiB including the shadow. The renderer clears only visible pixels during animation and releases idle Settings buffers.
- Long pages scroll. Large panels scale down to fit the bitmap and the available screen area.
- Opening the panel starts media discovery. The island checks the timeline every two seconds only during playback of a selected, seekable track.
- The artwork cache holds up to three 96 × 96 thumbnails within 128 KiB. The audio decoder loads on demand.

</details>

## Build from source

[![Windows build on main](https://github.com/AdhamrEDA11/dynamic-island/actions/workflows/build.yml/badge.svg?branch=main)](https://github.com/AdhamrEDA11/dynamic-island/actions/workflows/build.yml) &nbsp; [C++20](CMakeLists.txt) · Windows x64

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
| Catch2 unit tests | Suites under [tests](tests), from solar calculations, seasonal adhkar and reminder rules to layout, hit testing, settings and the media session store. |
| [GitHub Actions](.github/workflows/build.yml) | Runs on pushes to main and `perf/**`, pull requests and manual dispatch. Builds x64 Release, runs Catch2 including Windows decoding of every demo, exercises the desktop UI when an interactive desktop is available, renders previews and checks both packages. |
| Package checks | Check the product version and match the packaged and installed executables, recordings and credits by SHA-256. Verify that installation and removal preserve personal audio. |

The [release build](https://github.com/AdhamrEDA11/dynamic-island/actions/runs/53269165636) passed **212 tests** with **7,472 assertions**, the interactive desktop test and the install and uninstall checks. See [release checks](RELEASE.md) for hardware and desktop testing.

## Project structure

<details>
<summary><strong>Source tree, tests and packaging</strong></summary>

| Directory | Responsibility |
| --- | --- |
| [src/app](src/app) | Window lifetime, input, timers, settings actions and desktop self-test |
| [src/ui](src/ui) | Shared layout and hit testing, animation, themes, map, a BGRA scanline renderer and GDI text |
| [src/media](src/media) | Media session selection, controls, artwork cache and fake source |
| [src/platform](src/platform) | Windows media events, Media Foundation and XAudio2 playback, tray, startup and displays |
| [src/prayer](src/prayer) and [src/notify](src/notify) | Offline solar calculations, adhkar, locations, Qibla, calendar, fasting intervals, reminder rules, sound selection and toasts |
| [src/config](src/config) and [src/core](src/core) | JSON persistence and shared helpers |
| [tests](tests) and [tools](tools) | Catch2 suites, renderer previews, memory measurements and coastline data tools |
| [assets/adhan](assets/adhan), [packaging](packaging) and [installer](installer) | Audio, attribution, portable files and Inno Setup |

</details>

## Releases

| Version | Date | Notes |
| --- | --- | --- |
| [v0.3.2](https://github.com/AdhamrEDA11/dynamic-island/releases/tag/v0.3.2) | 2 January 2027 | Fajr plays the Madinah call automatically. The other four prayers share a separate voice. |

See [Install](#install) for direct downloads and verification instructions. The [Windows gallery](docs/screenshots/v0.3.2/) shows the adhkar in both layouts and all six Settings tabs.

## Credits and license

The application uses the [MIT license](LICENSE). The [recordings](assets/adhan/CREDITS.md) and vendored dependencies retain their own licenses.

## Contributing

[Open an issue](https://github.com/AdhamrEDA11/dynamic-island/issues) with the steps to reproduce a problem, your Windows version and display scale. For a media issue, include the player name. Please discuss larger changes in an issue first.

---

<p align="center"><a href="#dynamic-island-for-windows">Back to top ↑</a> &nbsp; · &nbsp; <a href="docs/README.ar.md">الدليل العربي</a> &nbsp; · &nbsp; <a href="https://github.com/AdhamrEDA11/dynamic-island/releases/tag/v0.3.2">Download v0.3.2</a></p>
