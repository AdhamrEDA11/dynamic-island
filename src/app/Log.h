#pragma once

#include <filesystem>
#include <string>
#include <string_view>

namespace di {

// Severity of a log record, ordered from most to least chatty.
enum class LogLevel {
    Debug = 0,
    Info = 1,
    Warning = 2,
    Error = 3,
};

std::string_view ToString(LogLevel level);

// Parses "debug", "info", "warning" (or "warn"), "error". Unknown text yields Info.
LogLevel ParseLogLevel(std::string_view text);

// A small append-only text log on disk.
//
// The widget has no console, so a file is the only place a user can look when
// something goes wrong. Every call is thread-safe and never throws: logging is
// diagnostics, and it must not be the reason the application fails.
class Log {
public:
    Log() = delete;

    // Opens the log file for appending, creating parent directories as needed.
    // Returns false when the file cannot be opened; the logger then stays silent
    // and records the failure so callers can report it once.
    static bool Initialize(const std::filesystem::path& filePath, LogLevel minimumLevel = LogLevel::Info);

    // Flushes and closes the file. Safe to call more than once.
    static void Shutdown();

    static bool IsOpen();

    static std::filesystem::path FilePath();

    static void Write(LogLevel level, std::string_view message);

    static void Debug(std::string_view message);
    static void Info(std::string_view message);
    static void Warning(std::string_view message);
    static void Error(std::string_view message);
};

}  // namespace di
