#include "config/Settings.h"

#include <windows.h>
#include <shlobj.h>

#include <algorithm>
#include <cmath>
#include <fstream>
#include <limits>
#include <system_error>
#include <type_traits>

#include <nlohmann/json.hpp>

namespace di::config {
namespace {

constexpr int kSchemaVersion = 6;

std::filesystem::path RoamingAppDataPath() {
    PWSTR rawPath = nullptr;
    if (FAILED(SHGetKnownFolderPath(FOLDERID_RoamingAppData, KF_FLAG_CREATE, nullptr, &rawPath))) {
        if (rawPath != nullptr) {
            CoTaskMemFree(rawPath);
        }
        return {};
    }

    std::filesystem::path path(rawPath);
    CoTaskMemFree(rawPath);
    return path;
}

nlohmann::json ToJson(const Settings& settings) {
    return nlohmann::json{
        {"schemaVersion", settings.schemaVersion},
        {"window",
         {
             {"collapsedWidth", settings.window.collapsedWidth},
             {"collapsedHeight", settings.window.collapsedHeight},
             {"expandedWidth", settings.window.expandedWidth},
             {"expandedHeight", settings.window.expandedHeight},
             {"alwaysOnTop", settings.window.alwaysOnTop},
             {"classicPanel", settings.window.classicPanel},
             {"reduceMotion", settings.window.reduceMotion},
             {"globalShortcut", settings.window.globalShortcut},
             {"position",
              {
                  {"saved", settings.window.position.saved},
                  {"centerX", settings.window.position.centerX},
                  {"top", settings.window.position.top},
                  {"monitor", settings.window.position.monitor},
              }},
         }},
        {"startup", {{"startWithWindows", settings.startup.startWithWindows}}},
        {"prayer",
         {
             {"method", settings.prayer.method},
             {"asr", settings.prayer.asr},
             {"highLatitude", settings.prayer.highLatitude},
             {"latitude", settings.prayer.latitude},
             {"longitude", settings.prayer.longitude},
             {"corrections", settings.prayer.corrections},
             {"fastingCountdown", settings.prayer.fastingCountdown},
             {"adhkar", settings.prayer.adhkar},
             {"recentCities", settings.prayer.recentCities},
         }},
        {"theme",
         {
             {"skin", settings.theme.skin},
             {"light", settings.theme.light},
             {"accentHue", settings.theme.accentHue},
         }},
        {"adhan",
         {
             {"enabled", settings.adhan.enabled},
             {"sound", settings.adhan.sound},
             {"silentMode", settings.adhan.silentMode},
             {"perPrayer", settings.adhan.perPrayer},
             {"minutesBefore", settings.adhan.minutesBefore},
             {"quietHours", settings.adhan.quietHours},
             {"quietStart", settings.adhan.quietStart},
             {"quietEnd", settings.adhan.quietEnd},
             {"volume", settings.adhan.volume},
             {"soundFile", settings.adhan.soundFile},
             {"prayerSounds", settings.adhan.prayerSounds},
         }},
        {"logging", {{"level", settings.logging.level}}},
    };
}

// JSON permits numbers much larger than a Windows int. Validate before
// narrowing and keep other entries in a partially edited array intact.
template <typename T>
void ReadValue(const nlohmann::json& value, T& target) {
    if constexpr (std::is_same_v<T, int>) {
        if (!value.is_number()) {
            return;
        }
        const double number = value.get<double>();
        if (number >= std::numeric_limits<int>::min() &&
            number <= std::numeric_limits<int>::max() && std::trunc(number) == number) {
            target = static_cast<int>(number);
        }
    } else if constexpr (std::is_same_v<T, double>) {
        if (value.is_number()) {
            target = value.get<double>();
        }
    } else if constexpr (std::is_same_v<T, bool>) {
        if (value.is_boolean()) {
            target = value.get<bool>();
        }
    } else if (value.is_string()) {
        // Win32 treats a NUL as the end of a path. Reject the entry
        // instead of letting the displayed and opened names disagree.
        const auto& text = value.get_ref<const std::string&>();
        if (text.find('\0') == std::string::npos) target = text;
    }
}

template <typename T, std::size_t N>
void ReadValue(const nlohmann::json& value, std::array<T, N>& target) {
    if (value.is_array()) {
        for (std::size_t i = 0; i < std::min(N, value.size()); ++i) {
            ReadValue(value[i], target[i]);
        }
    }
}

template <typename T>
void ReadIfPresent(const nlohmann::json& object, const char* key, T& target) {
    const auto it = object.find(key);
    if (it != object.end()) {
        ReadValue(*it, target);
    }
}

Settings FromJson(const nlohmann::json& root) {
    Settings settings = Defaults();

    ReadIfPresent(root, "schemaVersion", settings.schemaVersion);

    const auto window = root.find("window");
    if (window != root.end() && window->is_object()) {
        ReadIfPresent(*window, "collapsedWidth", settings.window.collapsedWidth);
        ReadIfPresent(*window, "collapsedHeight", settings.window.collapsedHeight);
        ReadIfPresent(*window, "expandedWidth", settings.window.expandedWidth);
        ReadIfPresent(*window, "expandedHeight", settings.window.expandedHeight);
        ReadIfPresent(*window, "alwaysOnTop", settings.window.alwaysOnTop);

        ReadIfPresent(*window, "classicPanel", settings.window.classicPanel);
        ReadIfPresent(*window, "reduceMotion", settings.window.reduceMotion);
        ReadIfPresent(*window, "globalShortcut", settings.window.globalShortcut);

        const auto position = window->find("position");
        if (position != window->end() && position->is_object()) {
            ReadIfPresent(*position, "saved", settings.window.position.saved);
            ReadIfPresent(*position, "centerX", settings.window.position.centerX);
            ReadIfPresent(*position, "top", settings.window.position.top);
            ReadIfPresent(*position, "monitor", settings.window.position.monitor);
        }
    }

    const auto startup = root.find("startup");
    if (startup != root.end() && startup->is_object()) {
        ReadIfPresent(*startup, "startWithWindows", settings.startup.startWithWindows);
    }

    const auto prayer = root.find("prayer");
    if (prayer != root.end() && prayer->is_object()) {
        ReadIfPresent(*prayer, "method", settings.prayer.method);
        ReadIfPresent(*prayer, "asr", settings.prayer.asr);
        ReadIfPresent(*prayer, "highLatitude", settings.prayer.highLatitude);
        ReadIfPresent(*prayer, "latitude", settings.prayer.latitude);
        ReadIfPresent(*prayer, "longitude", settings.prayer.longitude);
        ReadIfPresent(*prayer, "corrections", settings.prayer.corrections);
        ReadIfPresent(*prayer, "fastingCountdown", settings.prayer.fastingCountdown);
        ReadIfPresent(*prayer, "adhkar", settings.prayer.adhkar);
        auto& mode = settings.prayer.adhkar;
        if (mode != "auto" && mode != "ramadan" && mode != "dhul_hijjah" &&
            mode != "daily" && mode != "off") mode = "auto";
        ReadIfPresent(*prayer, "recentCities", settings.prayer.recentCities);
        for (int& correction : settings.prayer.corrections) {
            correction = std::clamp(correction, -30, 30);
        }
        if (std::abs(settings.prayer.latitude) > 90.0) {
            settings.prayer.latitude = PrayerSettings{}.latitude;
        }
        if (std::abs(settings.prayer.longitude) > 180.0) {
            settings.prayer.longitude = PrayerSettings{}.longitude;
        }
    }

    const auto theme = root.find("theme");
    if (theme != root.end() && theme->is_object()) {
        ReadIfPresent(*theme, "skin", settings.theme.skin);
        ReadIfPresent(*theme, "light", settings.theme.light);
        ReadIfPresent(*theme, "accentHue", settings.theme.accentHue);
        if (settings.theme.accentHue >= 360.0) {
            settings.theme.accentHue = std::fmod(settings.theme.accentHue, 360.0);
        }
    }

    const auto adhan = root.find("adhan");
    if (adhan != root.end() && adhan->is_object()) {
        ReadIfPresent(*adhan, "enabled", settings.adhan.enabled);
        ReadIfPresent(*adhan, "sound", settings.adhan.sound);
        ReadIfPresent(*adhan, "silentMode", settings.adhan.silentMode);
        ReadIfPresent(*adhan, "perPrayer", settings.adhan.perPrayer);
        ReadIfPresent(*adhan, "minutesBefore", settings.adhan.minutesBefore);
        ReadIfPresent(*adhan, "quietHours", settings.adhan.quietHours);
        ReadIfPresent(*adhan, "quietStart", settings.adhan.quietStart);
        ReadIfPresent(*adhan, "quietEnd", settings.adhan.quietEnd);
        ReadIfPresent(*adhan, "volume", settings.adhan.volume);
        ReadIfPresent(*adhan, "soundFile", settings.adhan.soundFile);
        ReadIfPresent(*adhan, "prayerSounds", settings.adhan.prayerSounds);
        settings.adhan.volume = std::clamp(settings.adhan.volume, 0, 100);
        for (int& minutes : settings.adhan.minutesBefore) {
            // Hand-edited leads can be longer than the UI's one-hour range.
            if (minutes < 0 || minutes > 24 * 60) {
                minutes = 0;
            }
        }
    }

    const auto logging = root.find("logging");
    if (logging != root.end() && logging->is_object()) {
        ReadIfPresent(*logging, "level", settings.logging.level);
    }

    return settings;
}

}  // namespace

std::string PathForLog(const std::filesystem::path& path) {
    const auto utf8 = path.u8string();
    return {utf8.begin(), utf8.end()};
}

Settings Defaults() {
    Settings settings{};
    settings.schemaVersion = kSchemaVersion;
    return settings;
}

std::filesystem::path DefaultConfigPath() {
    const std::filesystem::path base = RoamingAppDataPath();
    if (base.empty()) {
        return {};
    }
    return base / "DynamicIsland" / "config.json";
}

std::filesystem::path DefaultLogPath() {
    const std::filesystem::path base = RoamingAppDataPath();
    if (base.empty()) {
        return {};
    }
    return base / "DynamicIsland" / "dynamic-island.log";
}

LoadOutcome Load(const std::filesystem::path& path) {
    LoadOutcome outcome;
    outcome.settings = Defaults();

    std::error_code fileError;
    const bool exists = !path.empty() && std::filesystem::exists(path, fileError);
    if (fileError) {
        outcome.status = LoadStatus::ParseError;
        return outcome;
    }
    if (!exists) {
        // First run: write the defaults out so the file can be edited by hand.
        if (Save(outcome.settings, path)) {
            outcome.status = LoadStatus::CreatedDefaults;
        } else {
            outcome.status = LoadStatus::ParseError;
        }
        return outcome;
    }

    std::ifstream file(path, std::ios::in | std::ios::binary);
    if (!file.is_open()) {
        outcome.status = LoadStatus::ParseError;
        return outcome;
    }

    const nlohmann::json root = nlohmann::json::parse(file, nullptr, /*allow_exceptions=*/false);
    if (root.is_discarded() || !root.is_object()) {
        outcome.status = LoadStatus::ParseError;
        return outcome;
    }

    outcome.settings = FromJson(root);

    // Version 4 made the panel taller to carry the appearance strip. A file from
    // an older version keeps its place, its theme and its prayer settings, but
    // takes the new size: the old height would clip the strip.
    if (outcome.settings.schemaVersion < 4) {
        outcome.settings.window.expandedHeight = Defaults().window.expandedHeight;
        outcome.settings.window.expandedWidth = Defaults().window.expandedWidth;
        outcome.settings.schemaVersion = kSchemaVersion;
    }

    // Version 5 adds the sound chosen from the screen, and version 6 the one
    // chosen for a single prayer. A file from an older version has neither key,
    // which reads as "automatic": the sounds folder decides, exactly as before.
    if (outcome.settings.schemaVersion < 6) {
        outcome.settings.schemaVersion = kSchemaVersion;
    }

    outcome.status = LoadStatus::Loaded;
    return outcome;
}

bool Save(const Settings& settings, const std::filesystem::path& path, std::string* error) {
    if (path.empty()) {
        if (error != nullptr) {
            *error = "the settings path is empty";
        }
        return false;
    }

    std::error_code directoryError;
    if (path.has_parent_path()) {
        std::filesystem::create_directories(path.parent_path(), directoryError);
        if (directoryError) {
            if (error != nullptr) {
                *error = "cannot create " + PathForLog(path.parent_path()) + ": " + directoryError.message();
            }
            return false;
        }
    }

    // Write a sibling file first and swap it in, so a crash mid-write cannot
    // leave a truncated config behind.
    std::filesystem::path temporaryPath = path;
    temporaryPath += ".tmp";

    {
        std::ofstream file(temporaryPath, std::ios::out | std::ios::trunc | std::ios::binary);
        if (!file.is_open()) {
            if (error != nullptr) {
                *error = "cannot open " + PathForLog(temporaryPath) + " for writing";
            }
            return false;
        }
        file << ToJson(settings).dump(2) << '\n';
        // The final buffered write can fail during close, for example on a
        // full disk. Keep the original until the temporary file is complete.
        file.close();
        if (!file.good()) {
            if (error != nullptr) {
                *error = "cannot write " + PathForLog(temporaryPath);
            }
            std::error_code ignored;
            std::filesystem::remove(temporaryPath, ignored);
            return false;
        }
    }

    if (MoveFileExW(temporaryPath.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING) == FALSE) {
        if (error != nullptr) {
            const DWORD code = GetLastError();
            *error = "cannot replace " + PathForLog(path) + " (error " + std::to_string(code) + ")";
        }
        std::error_code ignored;
        std::filesystem::remove(temporaryPath, ignored);
        return false;
    }

    if (error != nullptr) {
        error->clear();
    }
    return true;
}

}  // namespace di::config
