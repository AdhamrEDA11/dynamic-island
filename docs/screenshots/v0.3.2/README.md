# Dynamic Island v0.3.2 on Windows

Hover over the island to see the prayer timetable and an Arabic dhikr. These 16 screenshots show the app running on Windows.

![Collapsed island with an Arabic prayer name, countdown and local clock](collapsed-prayer-countdown.png)

## Hover adhkar

Move the pointer off the island and back. The text changes on entry and stays in place while you read, even when the panel is pinned.

| First visit · لا إله إلا الله | Next visit · صلِّ على النبي |
| --- | --- |
| ![Daily dashboard showing the first dhikr](daily-prayer-dashboard.png) | ![A reminder to send blessings upon the Prophet on the next visit](adhkar-next.png) |

Use **Settings → Prayer → Hover adhkar** to try either season. The two examples below use manual selection. [Auto](../../configuration.md#hover-adhkar) follows the offline Umm al-Qura calendar.

| Ramadan | Dhul Hijjah |
| --- | --- |
| ![Ramadan supplication with gold crescents](adhkar-ramadan.png) | ![Dhul Hijjah takbir with gold diamonds](adhkar-dhul-hijjah.png) |

## Choose a layout

Select **Settings** at the upper right of the dashboard. The **Look** tab lets you choose a palette, surface and accent.

![Six Settings tabs and the controls for surface, light mode and accent colour](settings-look-and-tabs.png)

Open **App** and turn on **Classic panel**. Close Settings to see the change. To switch back, use **Settings** at the lower left of the Classic panel and turn the same option off.

| Classic panel enabled | Result after closing Settings |
| --- | --- |
| ![App tab with the Classic panel switch on and focused](settings-app-classic-panel-enabled.png) | ![Classic panel with media controls above the demo picker and prayer times](classic-media-panel.png) |

## Configure prayer times and reminders

Press **Play** beside **Test Fajr sound** to hear the Madinah call by **Faisal Numan**. The other four prayers use **Solo Adhan** by default. To change the recording, select **Use** in **Demos** or **Choose** in **Sound**.

**Prayer** controls the timetable, fasting countdown and hover adhkar. **Adhan** controls when reminders arrive and how they sound. Use the mouse wheel or **Page Up** and **Page Down** on shorter screens or at high display scales.

| Settings → Prayer | Settings → Adhan |
| --- | --- |
| ![Calculation method, Asr school, high latitude rule, hover adhkar, location and six time adjustments](settings-prayer.png) | ![Individual reminders and lead times, audio, volume, quiet hours and a Fajr sound test](settings-adhan.png) |

| Settings → Sound | Settings → Demos |
| --- | --- |
| ![Shared and individual file choices with Play and Choose buttons](settings-sound.png) | ![Madinah Fajr, Solo Adhan and four more voices with Play and Use buttons, prayer selection and volume](settings-demos.png) |

## Set up the app and location

| Settings → App | Find a city |
| --- | --- |
| ![App tab before switching to Classic panel, with startup, motion, shortcut and position controls](settings-app.png) | ![Offline city search with Cairo selected and an option to pick a point on the map](offline-city-search.png) |

| Weekly timetable | Qibla direction |
| --- | --- |
| ![Seven days of prayer times with options to copy the week or save a calendar](weekly-prayer-timetable.png) | ![Static guide showing the bearing from true north and the distance to the Kaaba from Cairo](qibla-direction.png) |

## How these were captured

The [Windows capture run](https://github.com/AdhamrEDA11/dynamic-island/actions/runs/53269842581) unpacked the [v0.3.2 portable package](https://github.com/AdhamrEDA11/dynamic-island/releases/download/v0.3.2/DynamicIsland-0.3.2-win64-portable.zip) from the [verified Windows build](https://github.com/AdhamrEDA11/dynamic-island/actions/runs/53269165636). It checked the product version and matched the executable’s SHA-256 hash to the tested application. The same run installed the app into a clean directory and tested the Fajr and shared voice previews without assigning a recording. The runner had no audio output device.

The [capture script](https://github.com/AdhamrEDA11/dynamic-island/blob/a8e213d1aa7b3c6a234d7a530fc3a0da28cdc169/tools/screenshots/Capture-Release.ps1) navigated the live window by mouse and keyboard on a 1280 × 1024 desktop. The profile used Cairo, the runner’s clock, reduced motion and no automatic startup. It pinned the dashboard, moved the pointer out and back, selected each seasonal mode and checked the Classic panel setting before capturing the layout.

[Back to the project](../../../README.md) · [Download and install](../../../README.md#install) · [Keyboard shortcuts](../../../README.md#keyboard-shortcuts)
