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

    CHECK(defaults.schemaVersion == di::config::Defaults().schemaVersion);
    CHECK(defaults.window.collapsedWidth > 0);
    CHECK(defaults.window.collapsedHeight > 0);
    CHECK(defaults.window.expandedWidth > defaults.window.collapsedWidth);
    CHECK(defaults.window.expandedHeight > defaults.window.collapsedHeight);
    CHECK(defaults.window.alwaysOnTop);

    // Nothing has been dragged yet, so the island centres itself on the monitor
    // instead of using a stored position.
    CHECK_FALSE(defaults.window.position.saved);
    CHECK(defaults.window.position.monitor.empty());

    // The island starts with the machine from the first run; the tray menu and the
    // settings file can both turn that off.
    CHECK(defaults.startup.startWithWindows);
    CHECK(defaults.logging.level == "info");

    // Prayer times start in Cairo with the Egyptian method, which is the sensible
    // default for this project's owner and a working one for anyone else.
    CHECK(defaults.prayer.method == "egyptian");
    CHECK(defaults.prayer.asr == "standard");
    CHECK(defaults.prayer.highLatitude == "angle_based");
    CHECK(defaults.prayer.latitude == Approx(30.0444));
    CHECK(defaults.prayer.longitude == Approx(31.2357));
}

TEST_CASE("the prayer block survives a round-trip and a bad value", "[settings]") {
    TempDir directory;
    const std::filesystem::path path = directory.file("config.json");

    di::config::Settings written = di::config::Defaults();
    written.prayer.method = "mwl";
    written.prayer.asr = "hanafi";
    written.prayer.highLatitude = "one_seventh";
    written.prayer.latitude = 51.5074;
    written.prayer.longitude = -0.1278;

    CHECK(di::config::Save(written, path));
    const di::config::LoadOutcome loaded = di::config::Load(path);
    CHECK(loaded.settings.prayer == written.prayer);

    // A coordinate that is not a number keeps the default instead of resetting the
    // rest of the file.
    WriteAll(path, R"({
  "schemaVersion": 3,
  "prayer": { "method": "karachi", "latitude": "north", "longitude": 31.5 }
})");
    const di::config::LoadOutcome patched = di::config::Load(path);
    CHECK(patched.settings.prayer.method == "karachi");
    // A file from before version 4 takes the taller panel, so the appearance strip
    // is not clipped, and is upgraded in memory.
    CHECK(patched.settings.window.expandedHeight == di::config::Defaults().window.expandedHeight);
    CHECK(patched.settings.schemaVersion == di::config::Defaults().schemaVersion);
    CHECK(patched.settings.prayer.longitude == Approx(31.5));
    CHECK(patched.settings.prayer.latitude == Approx(di::config::Defaults().prayer.latitude));
}

TEST_CASE("invalid settings cannot corrupt neighboring prayer choices", "[settings]") {
    TempDir directory;
    const auto path = directory.file("config.json");
    WriteAll(path, R"({
        "window": {"expandedWidth": 1e80},
        "theme": {"accentHue": 721.5},
        "prayer": {"latitude": 92, "longitude": -35.5},
        "adhan": {
            "volume": -3,
            "minutesBefore": [-1, 10, 1e90, 90, 2147483647, 5],
            "perPrayer": [false, false, "oops", false],
            "soundFile": "old.wav\u0000new.wav",
            "prayerSounds": ["demo:malmo-fajr", null, "demo:aaqib-azeez", "bad\u0000.mp3"]
        }
    })");
    const auto loaded = di::config::Load(path);
    REQUIRE(loaded.status == di::config::LoadStatus::Loaded);
    const auto& settings = loaded.settings;
    CHECK(settings.window.expandedWidth == di::config::Defaults().window.expandedWidth);
    CHECK(settings.theme.accentHue == Approx(1.5));
    CHECK(settings.prayer.latitude == Approx(di::config::Defaults().prayer.latitude));
    CHECK(settings.prayer.longitude == Approx(-35.5));
    CHECK(settings.adhan.volume == 0);
    const std::array<int, 6> leads{0, 10, 0, 90, 0, 5};
    CHECK(settings.adhan.minutesBefore == leads);
    CHECK_FALSE(settings.adhan.perPrayer[0]);
    CHECK(settings.adhan.perPrayer[2]);
    CHECK_FALSE(settings.adhan.perPrayer[3]);
    CHECK(settings.adhan.prayerSounds[0] == "demo:malmo-fajr");
    CHECK(settings.adhan.prayerSounds[1].empty());
    CHECK(settings.adhan.prayerSounds[2] == "demo:aaqib-azeez");
    CHECK(settings.adhan.prayerSounds[3].empty());
    CHECK(settings.adhan.soundFile.empty());
}

TEST_CASE("Unicode paths survive saving, logging and a failed replacement", "[settings]") {
    TempDir directory;
    const auto path = directory.file("preferences") / L"الأذان 音声.json";
    REQUIRE(di::config::Save(di::config::Defaults(), path));
    CHECK(di::config::PathForLog(path.filename()) == "الأذان 音声.json");
    const auto original = ReadAll(path);
    REQUIRE_FALSE(original.empty());
    // A directory in the way of the staging file prevents any new write.
    auto temporary = path;
    temporary += ".tmp";
    REQUIRE(std::filesystem::create_directory(temporary));
    auto changed = di::config::Defaults();
    changed.adhan.volume = 35;
    std::string error;
    CHECK_FALSE(di::config::Save(changed, path, &error));
    CHECK(error.find("الأذان 音声.json") != std::string::npos);
    CHECK(ReadAll(path) == original);
}

TEST_CASE("settings survive a save and load round-trip", "[settings]") {
    TempDir directory;
    const std::filesystem::path path = directory.file("config.json");

    di::config::Settings written;
    written.schemaVersion = di::config::Defaults().schemaVersion;
    written.window.collapsedWidth = 232;
    written.window.collapsedHeight = 42;
    written.window.expandedWidth = 410;
    written.window.expandedHeight = 250;
    written.window.alwaysOnTop = false;
    written.window.position.saved = true;
    written.window.position.centerX = 1337;
    written.window.position.top = 27;
    written.window.position.monitor = "\\\\.\\DISPLAY2";
    written.startup.startWithWindows = true;
    written.adhan.soundFile = "C:\\Users\\adhas\\Music\\adhan-maghrib.mp3";
    written.adhan.prayerSounds[0] = "C:\\Users\\adhas\\Music\\adhan-fajr.mp3";
    written.logging.level = "debug";

    std::string error;
    REQUIRE(di::config::Save(written, path, &error));
    CHECK(error.empty());
    REQUIRE(std::filesystem::exists(path));

    const di::config::LoadOutcome outcome = di::config::Load(path);

    CHECK(outcome.status == di::config::LoadStatus::Loaded);
    CHECK(outcome.settings == written);

    // The fields the island actually reads back, spelled out so a rename cannot
    // pass unnoticed.
    CHECK(outcome.settings.window.collapsedWidth == 232);
    CHECK(outcome.settings.window.collapsedHeight == 42);
    CHECK(outcome.settings.window.expandedWidth == 410);
    CHECK(outcome.settings.window.expandedHeight == 250);
    CHECK_FALSE(outcome.settings.window.alwaysOnTop);
    CHECK(outcome.settings.window.position.saved);
    CHECK(outcome.settings.window.position.centerX == 1337);
    CHECK(outcome.settings.window.position.top == 27);
    CHECK(outcome.settings.window.position.monitor == "\\\\.\\DISPLAY2");
    CHECK(outcome.settings.startup.startWithWindows);
    CHECK(outcome.settings.adhan.soundFile == "C:\\Users\\adhas\\Music\\adhan-maghrib.mp3");
    CHECK(outcome.settings.adhan.prayerSounds[0] == "C:\\Users\\adhas\\Music\\adhan-fajr.mp3");
    // The other five prayers keep the file chosen for every prayer.
    CHECK(outcome.settings.adhan.prayerSounds[3].empty());
    CHECK(outcome.settings.logging.level == "debug");
}

TEST_CASE("the file on disk is readable json with the documented keys", "[settings]") {
    TempDir directory;
    const std::filesystem::path path = directory.file("config.json");

    di::config::Settings settings = di::config::Defaults();
    settings.window.position.saved = true;
    settings.window.position.monitor = "\\\\.\\DISPLAY1";
    REQUIRE(di::config::Save(settings, path));

    const std::string text = ReadAll(path);
    CHECK(text.find("\"schemaVersion\"") != std::string::npos);
    CHECK(text.find("\"window\"") != std::string::npos);
    CHECK(text.find("\"collapsedWidth\"") != std::string::npos);
    CHECK(text.find("\"expandedHeight\"") != std::string::npos);
    CHECK(text.find("\"alwaysOnTop\"") != std::string::npos);
    CHECK(text.find("\"position\"") != std::string::npos);
    CHECK(text.find("\"centerX\"") != std::string::npos);
    CHECK(text.find("\"monitor\"") != std::string::npos);
    CHECK(text.find("\"soundFile\"") != std::string::npos);
    CHECK(text.find("\"prayerSounds\"") != std::string::npos);
    CHECK(text.find("\"startup\"") != std::string::npos);
    CHECK(text.find("\"startWithWindows\"") != std::string::npos);
    CHECK(text.find("\"logging\"") != std::string::npos);
    CHECK(text.find("\"level\"") != std::string::npos);
    // Pretty-printed, so the file stays comfortable to hand-edit.
    CHECK(text.find("\n  \"window\"") != std::string::npos);
    // No leftover temporary file next to it.
    CHECK_FALSE(std::filesystem::exists(path.string() + ".tmp"));
}

TEST_CASE("the chosen adhan sound is automatic until the file names one", "[settings]") {
    TempDir directory;
    const std::filesystem::path path = directory.file("config.json");

    // A fresh install has no choice stored: the sounds folder decides.
    CHECK(di::config::Defaults().adhan.soundFile.empty());

    WriteAll(path, R"({
  "schemaVersion": 4,
  "adhan": { "enabled": true, "volume": 60 }
})");
    const di::config::LoadOutcome older = di::config::Load(path);
    CHECK(older.settings.adhan.volume == 60);
    CHECK(older.settings.adhan.soundFile.empty());
    for (const std::string& prayerSound : older.settings.adhan.prayerSounds) {
        CHECK(prayerSound.empty());
    }
    // The file is brought up to the current schema in memory, so the next save
    // writes the key.
    CHECK(older.settings.schemaVersion == di::config::Defaults().schemaVersion);

    // A path that is not text keeps the default instead of breaking the file.
    WriteAll(path, R"({
  "schemaVersion": 5,
  "adhan": { "soundFile": 12 }
})");
    const di::config::LoadOutcome damaged = di::config::Load(path);
    CHECK(damaged.settings.adhan.soundFile.empty());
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
  "schemaVersion": 2,
  "window": {
    "collapsedWidth": 260,
    "collapsedHeight": "tall",
    "alwaysOnTop": false,
    "position": { "saved": true, "centerX": 640, "top": 14, "monitor": "\\\\.\\DISPLAY3" }
  },
  "logging": { "level": "warning" }
})");

    const di::config::LoadOutcome outcome = di::config::Load(path);

    CHECK(outcome.status == di::config::LoadStatus::Loaded);
    CHECK(outcome.settings.window.collapsedWidth == 260);
    CHECK_FALSE(outcome.settings.window.alwaysOnTop);
    CHECK(outcome.settings.window.position.saved);
    CHECK(outcome.settings.window.position.centerX == 640);
    CHECK(outcome.settings.window.position.top == 14);
    CHECK(outcome.settings.window.position.monitor == "\\\\.\\DISPLAY3");
    CHECK(outcome.settings.logging.level == "warning");
    // "tall" is not a number, so the default height stands.
    CHECK(outcome.settings.window.collapsedHeight == di::config::Defaults().window.collapsedHeight);
}

TEST_CASE("a file from the previous schema keeps every value it still has", "[settings]") {
    TempDir directory;
    const std::filesystem::path path = directory.file("config.json");
    WriteAll(path, R"({
  "schemaVersion": 1,
  "window": { "width": 380, "height": 44, "alwaysOnTop": true },
  "logging": { "level": "debug" }
})");

    const di::config::LoadOutcome outcome = di::config::Load(path);

    CHECK(outcome.status == di::config::LoadStatus::Loaded);
    CHECK(outcome.settings.logging.level == "debug");
    CHECK(outcome.settings.window.alwaysOnTop);
    // The old size keys are gone; the new ones fall back to their defaults.
    CHECK(outcome.settings.window.collapsedWidth == di::config::Defaults().window.collapsedWidth);
    CHECK_FALSE(outcome.settings.window.position.saved);
}

TEST_CASE("a position saved without a monitor name still loads", "[settings]") {
    TempDir directory;
    const std::filesystem::path path = directory.file("config.json");
    WriteAll(path, R"({
  "schemaVersion": 2,
  "window": { "position": { "saved": true, "centerX": 900, "top": 0 } }
})");

    const di::config::LoadOutcome outcome = di::config::Load(path);

    CHECK(outcome.status == di::config::LoadStatus::Loaded);
    CHECK(outcome.settings.window.position.saved);
    CHECK(outcome.settings.window.position.centerX == 900);
    CHECK(outcome.settings.window.position.top == 0);
    // No monitor recorded: the island falls back to the primary display.
    CHECK(outcome.settings.window.position.monitor.empty());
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

TEST_CASE("portable voice keys and custom files survive a settings round trip", "[settings][demos]") {
    TempDir directory;
    const auto path = directory.file("config.json");
    auto settings = di::config::Defaults();
    settings.adhan.soundFile = "demo:aaqib-azeez";
    settings.adhan.prayerSounds[0] = "demo:malmo-fajr";
    settings.adhan.prayerSounds[3] = R"(D:\My calls\Asr.wav)";
    REQUIRE(di::config::Save(settings, path));
    const auto saved = di::config::Load(path);
    REQUIRE(saved.status == di::config::LoadStatus::Loaded);
    CHECK(saved.settings == settings);
}

TEST_CASE("existing preferences upgrade to dashboard controls and keep clock corrections", "[settings]") {
    TempDir dir;
    auto path = dir.file("config.json");
    WriteAll(path, R"({"schemaVersion":6,"prayer":{"corrections":[-99,0,1,2,3,99]}})");
    auto settings = di::config::Load(path).settings;
    CHECK_FALSE(settings.window.globalShortcut);
    CHECK_FALSE(settings.window.classicPanel);
    CHECK_FALSE(settings.prayer.fastingCountdown);
    CHECK(settings.prayer.adhkar == "auto");
    settings.prayer.adhkar = "ramadan";
    settings.prayer.fastingCountdown = true;
    CHECK(settings.prayer.corrections.front() == -30);
    CHECK(settings.prayer.corrections.back() == 30);
    settings.prayer.recentCities = {"Riyadh", "London", "Cairo"};
    settings.window.classicPanel = true;
    settings.window.reduceMotion = true;
    settings.window.globalShortcut = true;
    REQUIRE(di::config::Save(settings, path));
    CHECK(di::config::Load(path).settings == settings);
    WriteAll(path, R"({"schemaVersion":6,"prayer":{"adhkar":"unknown"}})");
    CHECK(di::config::Load(path).settings.prayer.adhkar == "auto");
}
