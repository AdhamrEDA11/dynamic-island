# Dynamic Island for Windows

A native Windows 10 and 11 widget for media controls, local prayer times and adhan reminders. The compact pill shows the next prayer in Arabic, the countdown and the local clock. Hover to expand it, then **left-click Settings** below the next prayer. The button stays visible even when nothing is playing.

<p>
  <img src="docs/island.png" width="49%" alt="Expanded island with media controls, prayer times and the Settings button">
  <img src="docs/voices.png" width="44%" alt="The Demos tab with four recordings, playback controls and a prayer selector">
</p>

These screens come from the Windows renderer with sample media and a fixed day in Cairo.

## Get started

Use a successful [Windows build](https://github.com/AdhamrEDA11/dynamic-island/actions/workflows/build.yml) or [build from source](#build-and-test). The builds are unsigned, so Windows may show a SmartScreen warning.

- **DynamicIsland-portable** contains a ZIP. Extract the entire ZIP and run `DynamicIsland.exe`. Keep `demos` and `sounds` beside it.
- **DynamicIsland-setup** installs for the current user in `%LOCALAPPDATA%\DynamicIsland`, adds a Start menu shortcut and includes an uninstaller.
- **DynamicIsland-adhan-demos** contains just the four MP3s and their credits.
- **DynamicIsland-x64-Release** contains just the executable. Use one of the packages above for the bundled recordings.

**On first run**, open **Settings → Prayer**. The initial location is Cairo. Choose **Pick on map**, click your location, zoom in to refine it, then use **Back**. The coordinates and calculation method take effect immediately. Times use your PC’s time zone and daylight saving offset, even if you choose a location in a different zone. Check the results against your local timetable.

**Start with Windows** is enabled by default. You can turn it off under **Settings → App**. Both builds use the same per-user preferences.

## Try the adhan voices

Open **Settings → Demos** or click **Adhan demos** directly on the idle panel.

1. Set **Adhan volume** to a comfortable level. This volume also applies to reminders.
2. Press **Play** to listen, **Stop** to end a preview or **Play** on another recording to switch. Previews are explicit, so they work during quiet hours and silent mode. Leaving the page stops the preview.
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

- Click unused space to pin or unpin the panel. Drag to move it. Position and monitor are saved in display-independent units. The tray icon shows or hides the island, and its menu includes Settings and Exit.
- Select a player by name. Use **+N** to cycle through extra sessions in the last slot. Track details and artwork come from Windows media sessions. Transport and seeking depend on what each app supports.
- Pick a palette, accent and light or dark surface from the bottom strip. Use **Look** for the full hue control.
- **Adhan** controls reminders, per-prayer lead times, audio, silent mode, volume and overnight quiet hours. Sunrise starts disabled. Keep the app running for reminders. On resume, the scheduler allows up to two minutes for a missed reminder. Windows toasts fall back to the tray when unavailable.

| Keyboard while the island has focus | Action |
| --- | --- |
| Ctrl + , | Open Settings |
| Tab / Shift + Tab | Next / previous page |
| ↑ / ↓ or Home / End | Move through enabled controls |
| ← / → | Adjust a value. Left clears a file choice in Sound |
| Enter | Activate the row or assign the focused demo |
| P | Preview or stop the focused sound. Space also previews a demo |
| Page Up / Page Down or mouse wheel | Scroll on shorter displays |
| Esc | Leave the map, close Settings or unpin the panel |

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
| [src/prayer](src/prayer) and [src/notify](src/notify) | Offline solar calculations, daily schedule, reminder rules, sound selection and toasts |
| [src/config](src/config) and [src/core](src/core) | JSON persistence and shared helpers |
| [tests](tests) and [tools](tools) | Catch2 suites, renderer previews and coastline data tooling |
| [assets/adhan](assets/adhan), [packaging](packaging) and [installer](installer) | Audio, attribution, portable files and Inno Setup |

## Contributing and licensing

Bug reports and suggestions are welcome through issues. Please discuss larger changes in an issue first.

The application uses the [MIT license](LICENSE). The [recordings](assets/adhan/CREDITS.md) and vendored dependencies retain their own licenses.
