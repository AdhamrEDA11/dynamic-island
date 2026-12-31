# Dynamic Island v0.2.0 on Windows

Hover over the pill to see today's times. Left-click **Settings** in the upper right of the dashboard, even when no player is running.

![Collapsed island with an Arabic prayer name, countdown and local clock](collapsed-prayer-countdown.png)

| Daily dashboard | Settings → Look |
| --- | --- |
| ![Cairo at night with Settings beside Mute 1 hr and all six prayer times below](daily-prayer-dashboard.png) | ![Six Settings tabs and the controls for surface, light mode and accent colour](settings-look-and-tabs.png) |

## Choose a layout

Open **Settings → App** and turn on **Classic panel**. Close Settings to see the change. To switch back, use **Settings** at the lower left of the Classic panel and turn the same option off.

| Classic panel enabled | Result after closing Settings |
| --- | --- |
| ![App tab with the Classic panel switch on and focused](settings-app-classic-panel-enabled.png) | ![Classic panel with media controls above the demo picker and prayer times](classic-media-panel.png) |

## Configure prayer times and reminders

**Prayer** changes the timetable. **Adhan** controls when reminders arrive and how they sound. Use the mouse wheel or **Page Up** and **Page Down** on shorter screens.

| Settings → Prayer | Settings → Adhan |
| --- | --- |
| ![Calculation method, Asr school, high latitude rule, location and six time adjustments](settings-prayer.png) | ![Individual reminders and lead times, audio, volume, quiet hours and a Fajr sound test](settings-adhan.png) |

| Settings → Sound | Settings → Demos |
| --- | --- |
| ![Shared and individual file choices with Play and Choose buttons](settings-sound.png) | ![Four built-in voices with Play and Use buttons, prayer selection and volume](settings-demos.png) |

## Set up the app and location

| Settings → App | Find a city |
| --- | --- |
| ![App tab before switching to Classic panel, with startup, motion, shortcut and position controls](settings-app.png) | ![Offline city search with Cairo selected and an option to pick a point on the map](offline-city-search.png) |

| Weekly timetable | Qibla direction |
| --- | --- |
| ![Seven days of prayer times with options to copy the week or save a calendar](weekly-prayer-timetable.png) | ![Static guide showing the bearing from true north and the distance to the Kaaba from Cairo](qibla-direction.png) |

## How these were captured

The [Windows runner](https://github.com/AdhamrEDA11/dynamic-island/actions/runs/52837640952) downloaded the [published portable ZIP](https://github.com/AdhamrEDA11/dynamic-island/releases/download/v0.2.0/DynamicIsland-0.2.0-win64-portable.zip) built from [cef1e50](https://github.com/AdhamrEDA11/dynamic-island/commit/cef1e5016458d3e155486fef1ae39011c1cb5c38). It verified the ZIP's SHA-256 checksum and the app's product version before starting `DynamicIsland.exe`.

The [capture script](https://github.com/AdhamrEDA11/dynamic-island/blob/31b3688c25790453f7948e3613b4847f86c64de0/tools/screenshots/Capture-Release.ps1) used mouse and keyboard input to navigate the live app on a 1280 × 1024 desktop. The fresh profile used Cairo, the runner's clock, reduced motion and no automatic startup. The script checked that the Classic panel setting was saved before capturing the new layout. Each PNG shows the window against a plain background.
