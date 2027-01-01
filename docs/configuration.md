# Configuration reference

The island loads `%APPDATA%\DynamicIsland\config.json` at startup. Exit from the tray before editing the file by hand. Most settings are available directly in the [on-screen Settings panel](../README.md#everyday-controls).

## Defaults

```json
{
  "schemaVersion": 6,
  "window": {
    "collapsedWidth": 224,
    "collapsedHeight": 40,
    "expandedWidth": 404,
    "expandedHeight": 344,
    "alwaysOnTop": true,
    "classicPanel": false,
    "reduceMotion": false,
    "globalShortcut": false,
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
    "accentHue": 168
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
    "volume": 100,
    "soundFile": "",
    "prayerSounds": ["", "", "", "", "", ""]
  },
  "prayer": {
    "method": "egyptian",
    "asr": "standard",
    "highLatitude": "angle_based",
    "latitude": 30.0444,
    "longitude": 31.2357,
    "corrections": [0, 0, 0, 0, 0, 0],
    "fastingCountdown": false,
    "adhkar": "auto",
    "recentCities": ["", "", ""]
  },
  "logging": { "level": "info" }
}
```

## Window and appearance

Window dimensions and offsets use device-independent pixels at 96 DPI. The dashboard starts at 364 units tall with hover adhkar enabled or 318 with them off. It grows to fit the optional fasting row and active media controls. An `expandedHeight` above the default sets a minimum. The minimum width is 384. The island limits its window bitmap to 2 MiB, including the shadow. Long settings pages scroll, and oversized panels scale down to fit the bitmap and the monitor’s work area. These adjustments leave the saved dimensions unchanged. Dragging saves the monitor device name, horizontal centre and top edge relative to that work area. **App → Reset position** restores automatic placement.

- `window.alwaysOnTop` keeps the widget above other windows.
- `window.classicPanel` shows media controls above prayer times and adds a colour strip. The three planning tools remain in **Settings → Prayer**. The fasting row appears only on the dashboard.
- `window.reduceMotion` switches instantly between the pill and panel. The app also follows the Windows animation preference.
- `window.globalShortcut` requests Ctrl + Alt + I to show and pin the widget from anywhere. If the combination is busy at startup, **Settings → App** reports the conflict. The saved preference survives so the app can try again at the next launch.
- `startup.startWithWindows` controls the current user's Windows Run entry.
- `theme.skin` accepts `midnight`, `graphite`, `ocean`, `plum` and `ember`. Set `light` to true for a light surface. `accentHue` is in degrees. A negative value follows the Windows accent.
- `logging.level` supports `debug`, `info`, `warning` and `error`.

## Prayer

| Key in `prayer` | Values |
| --- | --- |
| `method` | `egyptian`, `mwl`, `umm_al_qura`, `isna`, `karachi`, `tehran`, `jafari` |
| `asr` | `standard` or `hanafi` |
| `highLatitude` | `none`, `middle_of_the_night`, `one_seventh`, `angle_based` |
| `latitude`, `longitude` | Decimal degrees, positive north and east |
| `corrections` | Six signed whole minutes from −30 to +30 in Fajr, Sunrise, Dhuhr, Asr, Maghrib, Isha order. Applies before any early alerts |
| `fastingCountdown` | Show the time to Maghrib during the fast and to Fajr overnight |
| `adhkar` | [Hover adhkar](#hover-adhkar) in either panel. Choose `auto`, `ramadan`, `dhul_hijjah`, `daily` or `off` |
| `recentCities` | Up to three names selected in offline city search, most recent first. Clear them in **App → Recent cities** without changing your coordinates |

The app applies each correction before looking up the Windows time-zone offset at that instant. A prayer shifted across midnight appears on its new local date. The six columns show the first occurrence of each event on that date. A missing event appears as **--:--** and is skipped in calendar exports.

Choosing a city keeps the PC’s time zone. The place picker draws public-domain Natural Earth coastlines locally. Use the coordinate rows for adjustments in steps of 0.01°. The city list, location search, timetable and Qibla calculation work offline.

### Hover adhkar

Choose **Settings → Prayer → Hover adhkar**. Each pointer entry shows one Arabic reminder. Leave the island and return to advance, even while pinned. Moving inside, playing media or opening a tool keeps the same text. The mode is saved. The rotation starts again when you restart the app or change modes.

**Auto** uses 12 daily phrases, adding six supplications during Ramadan or two takbirs during the first ten days of Dhul Hijjah. The panel displays each entry once per cycle. Gold crescents mark Ramadan. The texts are silent and independent of adhan alerts and the fasting countdown.

The offline [Umm al-Qura dates](../src/prayer/Adhkar.cpp) cover AH 1440–1500. The season changes on the first visit after local Maghrib, or at the change of date if Maghrib is unavailable. Outside these dates Auto uses daily phrases. If local moon sightings differ, choose **Ramadan**, **Dhul Hijjah** or **Daily** and return to **Auto** when ready. **Off** hides the row.

## Adhan

The six entries in each array follow **Fajr, Sunrise, Dhuhr, Asr, Maghrib, Isha**.

- `enabled` controls the scheduler. `perPrayer` sets individual reminders and `minutesBefore` adds early reminders. A lead time of zero leaves just the scheduled reminder. Settings offers up to 60 minutes. The file accepts whole minutes up to 24 hours ahead. Lead times count elapsed minutes across clock changes. For example, if clocks jump from 02:00 to 03:00, a 30-minute warning for 03:15 arrives at 01:45.
- `sound`, `silentMode` and `quietHours` control scheduled audio. `quietStart` and `quietEnd` use local 24-hour time and can cross midnight. Equal endpoints give an empty interval.
- `volume` is a percentage shared by previews and scheduled audio.
- **Mute 1 hr** lasts only in the current session. It keeps visual reminders and explicit previews available and leaves saved audio preferences alone.
- `soundFile` is the shared choice. An entry in `prayerSounds` overrides it. An empty entry inherits the shared choice, and an empty or missing shared file allows [automatic matching](../README.md#how-a-reminder-picks-its-sound). If no personal recording applies, the island plays **Solo Adhan** from `demos/solo-adhan.mp3`. A fresh profile needs no audio assignments.

Use a full file path with escaped backslashes or one of the portable demo keys. For example, these two fields explicitly assign Solo Adhan to all prayers and the Malmö Fajr call to dawn.

```json
{
  "soundFile": "demo:solo-adhan",
  "prayerSounds": ["demo:malmo-fajr", "", "", "", "", ""]
}
```

The other keys are `demo:aaqib-azeez`, `demo:shalqar` and `demo:makkah-maghrib`. The app resolves keys through the [catalog](../src/notify/DemoSounds.h) relative to the executable. Keep the `demos` directory alongside the app when moving a portable installation.
