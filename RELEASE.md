# Windows release checks

## Automated

The [Windows workflow](.github/workflows/build.yml) builds x64 Release, runs Catch2, exercises the app on the runner’s desktop, renders previews, creates the portable package and builds a per-user Inno Setup installer.

- The decoder test reads each bundled MP3 through Windows Media Foundation to the end of the stream and checks for non-silent PCM samples and a duration within one second of the catalog.
- The desktop test starts and stops the default Fajr and shared voice previews before any voice assignment. It checks that changing the shared voice keeps Fajr independent and that Auto restores Solo Adhan.
- A simulated day checks the correct recording once at each of the five prayers and no reminder at sunrise.
- The desktop test saves Ramadan mode, pins the island and checks that three pointer entries advance the dhikr while movement inside keeps it stable.
- The desktop test drags the island, checks the tray icon, mutes and unmutes, navigates the week, selects a city from Qibla, clicks Settings, switches tabs, saves changes, assigns a demo, restores automatic audio and uses the map. It verifies that leaving the map restores the search and that selecting a city updates Qibla. It also checks F1, the fasting toggle, the Sunrise tile and media polling when hiding and restoring a pinned island. Exit code 8 indicates an unavailable interactive desktop. Check the log for this skip.
- CI checks the portable executable’s product version against `CMakeLists.txt`. Both packaged executables must match the tested binary by SHA-256. The same check covers all recordings and credits in `assets/adhan`. CI verifies the Start menu shortcut, removes the installed app and checks that personal recordings survive both steps.
- Pushes to `perf/**` run the [memory and CPU probe](tools/performance/Measure-Island.ps1). Look for `PERF` in the Windows job log. The probe samples private working set across the dashboard, Settings, the map, an audio preview request, 65 seconds of idle time and simulated display scales up to 200%. Use a fresh disposable Windows profile for a local run because the script writes settings and moves the pointer.

## Package and documentation

- [ ] Check the product version, release tag, package names and [download table](README.md#install) together.
- [ ] Use the installer, portable ZIP and recordings archive from one successful Windows run. Check all three against `SHA256SUMS.txt` after downloading them from GitHub.
- [ ] Verify the [gallery](README.md#screenshots), configuration links and release notes against the packaged app.

## Before tagging a release

- [ ] On clean Windows 10 and 11 x64 systems, try the portable build and the interactive installer. Verify startup after sign-in and uninstall through Windows Settings.
- [ ] Check Settings with and without media, arrow keys, focus and scrolling on a short display. Drag between displays at 100% and 150% scaling and check the map near the screen edges.
- [ ] Test the optional global shortcut, a conflicting shortcut, reduced motion and classic mode. Check the tallest dashboard at 200% scaling on a short display.
- [ ] In both layouts, check **Hover adhkar** with the panel pinned and unpinned. Try Daily, Ramadan, Dhul Hijjah and Off, then restore Auto. Check that long Arabic phrases fit on light and dark surfaces.
- [ ] Select a city, clear recent cities and check the Qibla bearing. Adjust Fajr and Maghrib, check the fasting interval and compare the copied timetable and imported iCalendar events across a daylight saving transition.
- [ ] Mute for an hour and sleep through expiry. Confirm visual reminders continue and the saved quiet hours remain unchanged.
- [ ] Listen to all six calls on speakers or headphones. Confirm that the Madinah call includes “الصلاة خير من النوم” twice and that a shared choice leaves Fajr independent. Change volume during playback, switch voices, stop, close Settings and let a scheduled reminder interrupt a preview. Try a custom file, a missing file and a portable folder moved to another path.
- [ ] Compare prayer times with a local timetable. Test overnight quiet hours, sleep and resume, Windows notification settings and toast delivery to Notification Center.
- [ ] Check real players, changing artwork, switching more than three sessions, animation smoothness and memory use over an extended run.
- [ ] Review [audio attribution](assets/adhan/CREDITS.md) and packaging. The binaries are unsigned. Code signing requires a certificate.
