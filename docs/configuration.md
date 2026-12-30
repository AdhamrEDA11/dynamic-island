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
    "longitude": 31.2357
  },
  "logging": { "level": "info" }
}
```

## Window and appearance

Window dimensions and offsets use device-independent pixels at 96 DPI. The app enforces a minimum open panel size of 384 × 336 to fit all controls. The collapsed pill keeps its own dimensions. Dragging saves the monitor device name, horizontal centre and top edge relative to that monitor’s work area. **App → Reset position** restores automatic placement.

- `window.alwaysOnTop` keeps the widget above other windows.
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

Times use the current Windows UTC offset. The place picker draws public-domain Natural Earth coastlines locally. Use the coordinate rows for adjustments in steps of 0.01°.

## Adhan

The six entries in each array follow **Fajr, Sunrise, Dhuhr, Asr, Maghrib, Isha**.

- `enabled` controls the scheduler. `perPrayer` sets individual reminders and `minutesBefore` adds early reminders. A lead time of zero leaves just the scheduled reminder. Settings offers up to 60 minutes. The file accepts whole minutes up to 24 hours ahead.
- `sound`, `silentMode` and `quietHours` control scheduled audio. `quietStart` and `quietEnd` use local 24-hour time and can cross midnight. Equal endpoints give an empty interval.
- `volume` is a percentage shared by previews and scheduled audio.
- `soundFile` is the shared choice. An entry in `prayerSounds` overrides it. An empty entry inherits the shared choice, and an empty or missing shared file allows [automatic matching](../README.md#how-a-reminder-picks-its-sound).

Use a full file path with escaped backslashes or one of the portable demo keys. For example, these two fields set the solo voice as the default and the Malmö Fajr call for dawn.

```json
{
  "soundFile": "demo:aaqib-azeez",
  "prayerSounds": ["demo:malmo-fajr", "", "", "", "", ""]
}
```

The other keys are `demo:shalqar` and `demo:makkah-maghrib`. The app resolves keys through the [catalog](../src/notify/DemoSounds.h) relative to the executable. Keep the `demos` directory alongside the app when moving a portable installation.
