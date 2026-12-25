#pragma once

#include <filesystem>
#include <string>

namespace di::config {

// Size and placement rules of the island window. Phase 1 replaces the fixed
// size with the collapsed and expanded layouts; the shape stays the same.
struct WindowSettings {
    int width = 380;
    int height = 44;
    bool alwaysOnTop = true;

    bool operator==(const WindowSettings&) const = default;
};

struct LoggingSettings {
    std::string level = "info";

    bool operator==(const LoggingSettings&) const = default;
};

// Everything the application persists between runs.
struct Settings {
    int schemaVersion = 1;
    WindowSettings window{};
    LoggingSettings logging{};

    bool operator==(const Settings&) const = default;
};

Settings Defaults();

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
