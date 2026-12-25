#include "app/Log.h"

#include <chrono>
#include <cstdio>
#include <ctime>
#include <fstream>
#include <mutex>
#include <system_error>

namespace di {
namespace {

std::mutex g_mutex;
std::ofstream g_stream;
std::filesystem::path g_path;
LogLevel g_minimumLevel = LogLevel::Info;

// "2026-12-25 10:27:03.123" in local time.
std::string TimestampNow() {
    const auto now = std::chrono::system_clock::now();
    const auto millis =
        std::chrono::duration_cast<std::chrono::milliseconds>(now.time_since_epoch()) % 1000;
    const std::time_t seconds = std::chrono::system_clock::to_time_t(now);

    std::tm local{};
    if (localtime_s(&local, &seconds) != 0) {
        return "0000-00-00 00:00:00.000";
    }

    char buffer[32] = {};
    std::snprintf(buffer, sizeof(buffer), "%04d-%02d-%02d %02d:%02d:%02d.%03lld",
                  local.tm_year + 1900, local.tm_mon + 1, local.tm_mday, local.tm_hour,
                  local.tm_min, local.tm_sec, static_cast<long long>(millis.count()));
    return buffer;
}

}  // namespace

std::string_view ToString(LogLevel level) {
    switch (level) {
        case LogLevel::Debug:
            return "debug";
        case LogLevel::Info:
            return "info";
        case LogLevel::Warning:
            return "warning";
        case LogLevel::Error:
            return "error";
    }
    return "info";
}

LogLevel ParseLogLevel(std::string_view text) {
    if (text == "debug") {
        return LogLevel::Debug;
    }
    if (text == "warning" || text == "warn") {
        return LogLevel::Warning;
    }
    if (text == "error") {
        return LogLevel::Error;
    }
    return LogLevel::Info;
}

bool Log::Initialize(const std::filesystem::path& filePath, LogLevel minimumLevel) {
    std::lock_guard<std::mutex> lock(g_mutex);

    if (g_stream.is_open()) {
        g_stream.flush();
        g_stream.close();
    }

    std::error_code error;
    if (filePath.has_parent_path()) {
        std::filesystem::create_directories(filePath.parent_path(), error);
        if (error) {
            g_path.clear();
            return false;
        }
    }

    g_stream.open(filePath, std::ios::out | std::ios::app);
    if (!g_stream.is_open()) {
        g_path.clear();
        return false;
    }

    g_path = filePath;
    g_minimumLevel = minimumLevel;
    return true;
}

void Log::Shutdown() {
    std::lock_guard<std::mutex> lock(g_mutex);
    if (g_stream.is_open()) {
        g_stream.flush();
        g_stream.close();
    }
    g_path.clear();
}

bool Log::IsOpen() {
    std::lock_guard<std::mutex> lock(g_mutex);
    return g_stream.is_open();
}

std::filesystem::path Log::FilePath() {
    std::lock_guard<std::mutex> lock(g_mutex);
    return g_path;
}

void Log::Write(LogLevel level, std::string_view message) {
    std::lock_guard<std::mutex> lock(g_mutex);
    if (!g_stream.is_open() || level < g_minimumLevel) {
        return;
    }

    g_stream << TimestampNow() << " [" << ToString(level) << "] " << message << '\n';
    g_stream.flush();
}

void Log::Debug(std::string_view message) { Write(LogLevel::Debug, message); }
void Log::Info(std::string_view message) { Write(LogLevel::Info, message); }
void Log::Warning(std::string_view message) { Write(LogLevel::Warning, message); }
void Log::Error(std::string_view message) { Write(LogLevel::Error, message); }

}  // namespace di
