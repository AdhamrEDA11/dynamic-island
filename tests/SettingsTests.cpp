#include <catch2/catch.hpp>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <system_error>

#include "app/Log.h"
#include "config/Settings.h"

namespace {

// A throwaway directory per test case, removed when the case ends.
class TempDir {
public:
    TempDir() {
        const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
        path_ = std::filesystem::temp_directory_path() / "dynamic-island-tests" /
                ("case-" + std::to_string(stamp));
        std::error_code ignored;
        std::filesystem::remove_all(path_, ignored);
        std::filesystem::create_directories(path_, ignored);
    }

    ~TempDir() {
        std::error_code ignored;
        std::filesystem::remove_all(path_, ignored);
    }

    TempDir(const TempDir&) = delete;
    TempDir& operator=(const TempDir&) = delete;

    std::filesystem::path file(const std::string& name) const { return path_ / name; }

private:
    std::filesystem::path path_;
};

std::string ReadAll(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::in | std::ios::binary);
    std::ostringstream buffer;
    buffer << file.rdbuf();
    return buffer.str();
}

void WriteAll(const std::filesystem::path& path, const std::string& text) {
    std::ofstream file(path, std::ios::out | std::ios::trunc | std::ios::binary);
    file << text;
}

}  // namespace

TEST_CASE("defaults describe a visible island at the top of the screen", "[settings]") {
    const di::config::Settings defaults = di::config::Defaults();

    CHECK(defaults.schemaVersion == 1);
    CHECK(defaults.window.width > 0);
    CHECK(defaults.window.height > 0);
    CHECK(defaults.window.alwaysOnTop);
    CHECK(defaults.logging.level == "info");
}

TEST_CASE("settings survive a save and load round-trip", "[settings]") {
    TempDir directory;
    const std::filesystem::path path = directory.file("config.json");

    di::config::Settings written;
    written.schemaVersion = 1;
    written.window.width = 412;
    written.window.height = 61;
    written.window.alwaysOnTop = false;
    written.logging.level = "debug";

    std::string error;
    REQUIRE(di::config::Save(written, path, &error));
    CHECK(error.empty());
    REQUIRE(std::filesystem::exists(path));

    const di::config::LoadOutcome outcome = di::config::Load(path);

    CHECK(outcome.status == di::config::LoadStatus::Loaded);
    CHECK(outcome.settings == written);
    CHECK(outcome.settings.window.width == 412);
    CHECK(outcome.settings.window.height == 61);
    CHECK_FALSE(outcome.settings.window.alwaysOnTop);
    CHECK(outcome.settings.logging.level == "debug");
}

TEST_CASE("the file on disk is readable json with the documented keys", "[settings]") {
    TempDir directory;
    const std::filesystem::path path = directory.file("config.json");

    REQUIRE(di::config::Save(di::config::Defaults(), path));

    const std::string text = ReadAll(path);
    CHECK(text.find("\"schemaVersion\"") != std::string::npos);
    CHECK(text.find("\"window\"") != std::string::npos);
    CHECK(text.find("\"alwaysOnTop\"") != std::string::npos);
    CHECK(text.find("\"logging\"") != std::string::npos);
    CHECK(text.find("\"level\"") != std::string::npos);
    // Pretty-printed, so the file stays comfortable to hand-edit.
    CHECK(text.find("\n  \"window\"") != std::string::npos);
    // No leftover temporary file next to it.
    CHECK_FALSE(std::filesystem::exists(path.string() + ".tmp"));
}

TEST_CASE("a first run writes the defaults and reports it", "[settings]") {
    TempDir directory;
    const std::filesystem::path path = directory.file("nested/config.json");
    REQUIRE_FALSE(std::filesystem::exists(path));

    const di::config::LoadOutcome outcome = di::config::Load(path);

    CHECK(outcome.status == di::config::LoadStatus::CreatedDefaults);
    CHECK(outcome.settings == di::config::Defaults());
    REQUIRE(std::filesystem::exists(path));

    // The file it wrote reads back as the same settings.
    const di::config::LoadOutcome second = di::config::Load(path);
    CHECK(second.status == di::config::LoadStatus::Loaded);
    CHECK(second.settings == di::config::Defaults());
}

TEST_CASE("a damaged file keeps the defaults and is left untouched", "[settings]") {
    TempDir directory;
    const std::filesystem::path path = directory.file("config.json");
    const std::string damaged = "{ this is not json";
    WriteAll(path, damaged);

    const di::config::LoadOutcome outcome = di::config::Load(path);

    CHECK(outcome.status == di::config::LoadStatus::ParseError);
    CHECK(outcome.settings == di::config::Defaults());
    // The user's file is not overwritten; they can fix the typo themselves.
    CHECK(ReadAll(path) == damaged);
}

TEST_CASE("one bad field does not discard the rest of the file", "[settings]") {
    TempDir directory;
    const std::filesystem::path path = directory.file("config.json");
    WriteAll(path, R"({
  "schemaVersion": 1,
  "window": { "width": 500, "height": "tall", "alwaysOnTop": false },
  "logging": { "level": "warning" }
})");

    const di::config::LoadOutcome outcome = di::config::Load(path);

    CHECK(outcome.status == di::config::LoadStatus::Loaded);
    CHECK(outcome.settings.window.width == 500);
    CHECK(outcome.settings.window.alwaysOnTop == false);
    CHECK(outcome.settings.logging.level == "warning");
    // "tall" is not a number, so the default height stands.
    CHECK(outcome.settings.window.height == di::config::Defaults().window.height);
}

TEST_CASE("a save without a path reports an error instead of failing silently", "[settings]") {
    std::string error;
    CHECK_FALSE(di::config::Save(di::config::Defaults(), std::filesystem::path{}, &error));
    CHECK_FALSE(error.empty());
}

TEST_CASE("log level names parse, and anything else falls back to info", "[logging]") {
    using di::LogLevel;
    using di::ParseLogLevel;

    CHECK(ParseLogLevel("debug") == LogLevel::Debug);
    CHECK(ParseLogLevel("info") == LogLevel::Info);
    CHECK(ParseLogLevel("warning") == LogLevel::Warning);
    CHECK(ParseLogLevel("warn") == LogLevel::Warning);
    CHECK(ParseLogLevel("error") == LogLevel::Error);
    CHECK(ParseLogLevel("") == LogLevel::Info);
    CHECK(ParseLogLevel("verbose") == LogLevel::Info);
}
