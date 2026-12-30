# Windows release checks

## Automated

The [Windows workflow](.github/workflows/build.yml) builds x64 Release, runs Catch2, exercises the app on the runner’s desktop, renders previews, creates the portable package and builds a per-user Inno Setup installer.

- The decoder test reads each bundled MP3 through Windows Media Foundation to the end of the stream and checks for non-silent PCM samples and a duration within one second of the catalog.
- The desktop test drags the island, checks the tray icon, mutes and unmutes, navigates the week, selects a city from Qibla, clicks Settings, switches tabs, saves changes, assigns a demo, restores automatic audio and uses the map. It verifies that leaving the map restores the search and that selecting a city updates Qibla. It also checks F1, the fasting toggle, the Sunrise tile and media polling when hiding and restoring a pinned island. Exit code 8 indicates an unavailable interactive desktop. Check the log for this skip.
- CI compares all files in `assets/adhan` against the extracted ZIP and installed copy by hash. It also checks the Start menu shortcut and uninstall behavior.

## Before tagging a release

- [ ] On clean Windows 10 and 11 x64 systems, try the portable build and the interactive installer. Verify startup after sign-in and uninstall through Windows Settings.
- [ ] Check Settings with and without media, arrow keys, focus and scrolling on a short display. Drag between displays at 100% and 150% scaling and check the map near the screen edges.
- [ ] Test the optional global shortcut, a conflicting shortcut, reduced motion and classic mode. Check the tallest dashboard at 200% scaling on a short display.
- [ ] Select a city, clear recent cities and check the Qibla bearing. Adjust Fajr and Maghrib, check the fasting interval and compare the copied timetable and imported iCalendar events across a daylight saving transition.
- [ ] Mute for an hour and sleep through expiry. Confirm visual reminders continue and the saved quiet hours remain unchanged.
- [ ] Listen to all four calls on speakers or headphones. Change volume during playback, switch voices, stop, close Settings and let a scheduled reminder interrupt a preview. Try a custom file, a missing file and a portable folder moved to another path.
- [ ] Compare prayer times with a local timetable. Test overnight quiet hours, sleep and resume, Windows notification settings and toast delivery to Notification Center.
- [ ] Check real players, changing artwork, switching more than three sessions, animation smoothness and memory use over an extended run.
- [ ] Review [audio attribution](assets/adhan/CREDITS.md) and packaging. The binaries are unsigned. Code signing requires a certificate.
