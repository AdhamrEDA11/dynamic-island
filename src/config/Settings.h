#pragma once

#include <array>
#include <filesystem>
#include <string>

namespace di::config {

// Where the island was left, in DIPs relative to the top-left corner of the
// monitor's work area.
//
// Offsets rather than absolute screen coordinates: the same saved numbers then
// keep meaning "this far from the top of this monitor" when the resolution, the
// DPI or the arrangement of the displays changes.
struct WindowPosition {
    bool saved = false;   // false until the user drags the island somewhere
    int centerX = 0;      // work-area left edge to the centre of the pill
    int top = 10;         // work-area top edge to the top of the island
    std::string monitor;  // display device name, empty for the primary monitor

    bool operator==(const WindowPosition&) const = default;
};

// The island's two shapes, in DIPs. Both are authored at 96 DPI and scaled for
// the monitor the island is on.
struct WindowSettings {
    int collapsedWidth = 224;
    int collapsedHeight = 40;
    int expandedWidth = 404;
    int expandedHeight = 344;
    bool alwaysOnTop = true;
    WindowPosition position{};
    bool classicPanel = false;
    bool reduceMotion = false;
    bool globalShortcut = false;

    bool operator==(const WindowSettings&) const = default;
};

struct StartupSettings {
    // On by default: the island is meant to be there when the machine starts, not
    // something the user has to find in a menu first.
    bool startWithWindows = true;

    bool operator==(const StartupSettings&) const = default;
};

// Where the island is and how it calculates prayer times.
//
// The strings are the stable keys the prayer engine already uses, so a settings
// file can be hand-edited to any method without the application knowing them.
struct PrayerSettings {
    std::string method = "egyptian";            // key from prayer::AllMethods()
    std::string asr = "standard";               // "standard" or "hanafi"
    std::string highLatitude = "angle_based";   // "none", "middle_of_the_night",
                                                // "one_seventh", "angle_based"
    double latitude = 30.0444;                  // Cairo, until the user says otherwise
    double longitude = 31.2357;
    std::array<int, 6> corrections{};
    bool fastingCountdown = false;
    std::string adhkar = "auto";  // auto, ramadan, dhul_hijjah, daily or off
    std::array<std::string, 3> recentCities{};

    bool operator==(const PrayerSettings&) const = default;
};

// How the island looks. The skin names a palette, `light` picks the paper or the
// glass version of it, and the accent is either the system colour or a hue the
// user picked.
struct ThemeSettings {
    std::string skin = "midnight";
    bool light = false;
    // A mint by default rather than the Windows accent: a fresh install should
    // look like this program, not like the colour Windows happened to pick.
    // Negative still means "follow Windows", and the settings screen offers it.
    double accentHue = 168.0;

    bool operator==(const ThemeSettings&) const = default;
};

// The adhan reminder. The order of the arrays is the engine's: Fajr, Sunrise,
// Dhuhr, Asr, Maghrib, Isha.
struct AdhanSettings {
    bool enabled = true;
    bool sound = true;
    bool silentMode = false;
    std::array<bool, 6> perPrayer{true, false, true, true, true, true};
    std::array<int, 6> minutesBefore{0, 0, 0, 0, 0, 0};
    bool quietHours = false;
    std::string quietStart = "23:00";
    std::string quietEnd = "06:00";
    int volume = 100;  // percent
    // A UTF-8 file path or portable demo key for all prayers. An empty string
    // keeps automatic matching in the sounds folder beside the executable.
    std::string soundFile;
    // A sound for one prayer, in the engine's order, which wins over the one
    // above. Empty means "use the sound for every prayer".
    std::array<std::string, 6> prayerSounds{};

    bool operator==(const AdhanSettings&) const = default;
};

struct LoggingSettings {
    std::string level = "info";

    bool operator==(const LoggingSettings&) const = default;
};

// Everything the application persists between runs.
struct Settings {
    int schemaVersion = 6;
    WindowSettings window{};
    StartupSettings startup{};
    PrayerSettings prayer{};
    ThemeSettings theme{};
    AdhanSettings adhan{};
    LoggingSettings logging{};

    bool operator==(const Settings&) const = default;
};

Settings Defaults();

// Keep diagnostics independent of the user's Windows ANSI code page.
std::string PathForLog(const std::filesystem::path& path);

// %APPDATA%\DynamicIsland\config.json
std::filesystem::path DefaultConfigPath();

// %APPDATA%\DynamicIsland\dynamic-island.log
std::filesystem::path DefaultLogPath();

enum class LoadStatus {
    Loaded,          // An existing file was read and applied.
    CreatedDefaults, // No file yet; defaults were written so the user can edit them.
    ParseError,      // The file exists but is not usable; defaults are returned and it is left alone.
};

struct LoadOutcome {
    Settings settings{};
    LoadStatus status = LoadStatus::Loaded;
};

// Reads settings, tolerating a missing or damaged file. Never throws.
LoadOutcome Load(const std::filesystem::path& path);

// Writes settings as pretty-printed JSON, creating parent directories. Returns
// false and fills `error` when the file cannot be written.
bool Save(const Settings& settings, const std::filesystem::path& path, std::string* error = nullptr);

}  // namespace di::config
