#include "ui/SettingsModel.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <utility>

#include "media/MediaTypes.h"
#include "notify/DemoSounds.h"
#include "notify/Reminders.h"
#include "notify/SoundFiles.h"
#include "prayer/PrayerSchedule.h"
#include "prayer/PrayerTimes.h"
#include "ui/Theme.h"

namespace di::ui {
namespace {

constexpr int kMinutesStep = 5;
constexpr int kMinutesMax = 60;
constexpr double kCoordinateStep = 0.01;

const std::vector<std::string>& MethodKeys() {
    static const std::vector<std::string> keys = [] {
        std::vector<std::string> out;
        for (const prayer::Method* method : prayer::AllMethods()) {
            out.emplace_back(method->key);
        }
        return out;
    }();
    return keys;
}

std::string FormatNumber(double value, int places) {
    char buffer[32]{};
    std::snprintf(buffer, sizeof(buffer), places == 0 ? "%.0f" : "%.2f", value);
    return buffer;
}

std::wstring SoundNote(const std::string& path) {
    if (path.empty()) {
        return L"Auto";
    }

    if (const auto* demo = notify::FindDemo(path)) {
        return std::wstring(L"Demo  ·  ") + demo->title;
    }
    const std::wstring wide = notify::FromUtf8(path);
    const std::size_t slash = wide.find_last_of(L"\\/");
    std::wstring name = slash == std::wstring::npos ? wide : wide.substr(slash + 1);
    if (name.empty()) {
        return L"Auto";
    }
    return name;
}

}  // namespace

SettingsModel::SettingsModel(config::Settings settings) : settings_(std::move(settings)) {
    BuildRows();
    SyncValues();
    FocusFirst();
}

void SettingsModel::BuildRows() {
    rows_.clear();

    // A row on a page. Built through helpers so a new field on Row cannot
    // quietly shift every entry by one.
    const auto line = [this](const char* id, RowKind kind, Tab tab,
                             std::vector<std::string> options = {}) {
        Row row;
        row.id = id;
        row.kind = kind;
        row.tab = static_cast<int>(tab);
        row.options = std::move(options);
        rows_.push_back(std::move(row));
    };

    line("skin", RowKind::Choice, Tab::Appearance,
         {"midnight", "graphite", "ocean", "plum", "ember"});
    line("surface", RowKind::Toggle, Tab::Appearance);
    line("accent", RowKind::Hue, Tab::Appearance);

    line("method", RowKind::Choice, Tab::Prayer, MethodKeys());
    line("asr", RowKind::Choice, Tab::Prayer, {"standard", "hanafi"});
    line("highLatitude", RowKind::Choice, Tab::Prayer,
         {"none", "middle_of_the_night", "one_seventh", "angle_based"});
    line("cities", RowKind::Action, Tab::Prayer);
    line("week", RowKind::Action, Tab::Prayer);
    line("qibla", RowKind::Action, Tab::Prayer);
    line("fastingCountdown", RowKind::Toggle, Tab::Prayer);
    line("adhkar", RowKind::Choice, Tab::Prayer,
         {"auto", "ramadan", "dhul_hijjah", "daily", "off"});
    line("latitude", RowKind::Number, Tab::Prayer);
    line("longitude", RowKind::Number, Tab::Prayer);
    // The same place, picked on a map instead of typed in: the numbers stay, for
    // fine tuning what a click can only get close to.
    for (int index = 0; index < 6; ++index) {
        line(("adjust" + std::to_string(index)).c_str(), RowKind::Number, Tab::Prayer);
    }
    line("resetOffsets", RowKind::Action, Tab::Prayer);
    line("pickOnMap", RowKind::Action, Tab::Prayer);

    line("adhanEnabled", RowKind::Toggle, Tab::Adhan);
    for (int index = 0; index < 6; ++index) {
        line(("prayer" + std::to_string(index)).c_str(), RowKind::Prayer, Tab::Adhan);
    }
    line("playSound", RowKind::Toggle, Tab::Adhan);
    line("silentMode", RowKind::Toggle, Tab::Adhan);
    line("volume", RowKind::Number, Tab::Adhan);
    line("quietHours", RowKind::Toggle, Tab::Adhan);
    line("quietStart", RowKind::Time, Tab::Adhan);
    line("quietEnd", RowKind::Time, Tab::Adhan);
    line("testSound", RowKind::Action, Tab::Adhan);

    // The adhan's audio: one shared voice, and one per prayer on top of
    // it. A page of its own, because six more rows would make the Adhan page
    // scroll.
    line("adhanSound", RowKind::Action, Tab::Sound);
    rows_.back().soundSlot = -1;
    for (int index = 0; index < 6; ++index) {
        line(("sound" + std::to_string(index)).c_str(), RowKind::Action, Tab::Sound);
        rows_.back().soundSlot = index;
    }

    line("demoTarget", RowKind::Choice, Tab::Demos,
         {"all", "fajr", "sunrise", "dhuhr", "asr", "maghrib", "isha"});
    for (const auto& demo : notify::kDemoSounds) {
        line(demo.key, RowKind::Demo, Tab::Demos);
        rows_.back().note = std::wstring(demo.detail) + L"  ·  " + media::FormatDuration(demo.seconds);
    }
    line("demoVolume", RowKind::Number, Tab::Demos);

    line("startWithWindows", RowKind::Toggle, Tab::App);
    line("alwaysOnTop", RowKind::Toggle, Tab::App);
    line("classicPanel", RowKind::Toggle, Tab::App);
    line("reduceMotion", RowKind::Toggle, Tab::App);
    line("globalShortcut", RowKind::Toggle, Tab::App);
    line("shortcuts", RowKind::Action, Tab::App);
    line("clearCities", RowKind::Action, Tab::App);
    line("resetPosition", RowKind::Action, Tab::App);
}

void SettingsModel::SyncValues() {
    for (Row& row : rows_) {
        if (row.id == "skin") {
            const auto it = std::find(row.options.begin(), row.options.end(), settings_.theme.skin);
            row.option = it == row.options.end() ? 0 : static_cast<int>(it - row.options.begin());
            row.value = row.options[static_cast<std::size_t>(row.option)];
        } else if (row.id == "surface") {
            row.value = settings_.theme.light ? "light" : "dark";
        } else if (row.id == "accent") {
            row.value = settings_.theme.accentHue < 0.0 ? "system"
                                                       : FormatNumber(settings_.theme.accentHue, 0);
        } else if (row.id == "method") {
            const auto it = std::find(row.options.begin(), row.options.end(), settings_.prayer.method);
            row.option = it == row.options.end() ? 0 : static_cast<int>(it - row.options.begin());
            row.value = row.options[static_cast<std::size_t>(row.option)];
        } else if (row.id == "asr") {
            const auto it = std::find(row.options.begin(), row.options.end(), settings_.prayer.asr);
            row.option = it == row.options.end() ? 0 : static_cast<int>(it - row.options.begin());
            row.value = row.options[static_cast<std::size_t>(row.option)];
        } else if (row.id == "highLatitude") {
            const auto it =
                std::find(row.options.begin(), row.options.end(), settings_.prayer.highLatitude);
            // Match the calculation engine's angle-based fallback.
            row.option = it == row.options.end() ? static_cast<int>(row.options.size()) - 1
                                                  : static_cast<int>(it - row.options.begin());
            row.value = row.options[static_cast<std::size_t>(row.option)];
        } else if (row.id == "latitude") {
            row.value = FormatNumber(settings_.prayer.latitude, 2);
        } else if (row.id == "longitude") {
            row.value = FormatNumber(settings_.prayer.longitude, 2);
        } else if (row.id.starts_with("adjust")) {
            row.number = settings_.prayer.corrections[static_cast<std::size_t>(row.id.back() - '0')];
            row.value = std::to_string(row.number);
        } else if (row.id == "fastingCountdown") {
            row.value = settings_.prayer.fastingCountdown ? "on" : "off";
        } else if (row.id == "adhkar") {
            const auto it = std::find(row.options.begin(), row.options.end(), settings_.prayer.adhkar);
            row.option = it == row.options.end() ? 0 : static_cast<int>(it - row.options.begin());
            row.value = row.options[static_cast<std::size_t>(row.option)];
        } else if (row.id == "classicPanel") {
            row.value = settings_.window.classicPanel ? "on" : "off";
        } else if (row.id == "reduceMotion") {
            row.value = settings_.window.reduceMotion ? "on" : "off";
        } else if (row.id == "globalShortcut") {
            row.value = settings_.window.globalShortcut ? "on" : "off";
        } else if (row.id == "adhanEnabled") {
            row.value = settings_.adhan.enabled ? "on" : "off";
        } else if (row.kind == RowKind::Prayer && row.id.rfind("prayer", 0) == 0) {
            const std::size_t index = static_cast<std::size_t>(std::stoi(row.id.substr(6)));
            row.value = settings_.adhan.perPrayer[index] ? "on" : "off";
            row.number = settings_.adhan.minutesBefore[index];
        } else if (row.id == "playSound") {
            row.value = settings_.adhan.sound ? "on" : "off";
        } else if (row.id == "silentMode") {
            row.value = settings_.adhan.silentMode ? "on" : "off";
        } else if (row.id == "volume" || row.id == "demoVolume") {
            row.value = std::to_string(settings_.adhan.volume);
        } else if (row.id == "quietHours") {
            row.value = settings_.adhan.quietHours ? "on" : "off";
        } else if (row.kind == RowKind::Time) {
            const bool start = row.id == "quietStart";
            row.value = start ? settings_.adhan.quietStart : settings_.adhan.quietEnd;
            if (notify::ParseClockTime(row.value, -1) < 0) row.value = start ? "23:00" : "06:00";
        } else if (row.id == "demoTarget") {
            row.option = demoTarget_;
            row.value = row.options[static_cast<std::size_t>(demoTarget_)];
        } else if (row.kind == RowKind::Demo) {
            const auto& assigned = demoTarget_ == 0 ? settings_.adhan.soundFile
                : settings_.adhan.prayerSounds[static_cast<std::size_t>(demoTarget_ - 1)];
            row.value = assigned == row.id ? "selected" : "";
        } else if (row.soundSlot >= -1) {
            const auto& path = row.soundSlot < 0 ? settings_.adhan.soundFile
                : settings_.adhan.prayerSounds[static_cast<std::size_t>(row.soundSlot)];
            row.value = path.empty() ? "auto" : "chosen";
            row.note = row.soundSlot == 0 && path.empty() ? L"Auto  ·  Fajr call" : SoundNote(path);
        } else if (row.id == "startWithWindows") {
            row.value = settings_.startup.startWithWindows ? "on" : "off";
        } else if (row.id == "alwaysOnTop") {
            row.value = settings_.window.alwaysOnTop ? "on" : "off";
        }
        // A row that has nothing to act on is shown greyed rather than hidden:
        // the quiet hours are only real once the quiet hours are on, and a
        // prayer's lead time only once its reminder is on.
        if (row.kind == RowKind::Prayer) {
            row.enabled = settings_.adhan.enabled;
        } else if (row.id == "quietStart" || row.id == "quietEnd") {
            row.enabled = settings_.adhan.quietHours;
        }

        row.display = DisplayFor(row);
    }
}

std::wstring SettingsModel::DisplayFor(const Row& row) const {
    if (row.kind == RowKind::Prayer) {
        return std::to_wstring(row.number) + L" min";
    }
    if (row.kind == RowKind::Toggle) {
        return row.value == "on" ? L"On" : L"Off";
    }
    if (row.id == "skin") {
        return SkinForKey(row.value).name;
    }
    if (row.id == "method") {
        return prayer::MethodForKey(row.value).name;
    }
    if (row.id == "asr") {
        return row.value == "hanafi" ? L"Hanafi" : L"Standard";
    }
    if (row.id == "adhkar") {
        if (row.value == "ramadan") return L"Ramadan";
        if (row.value == "dhul_hijjah") return L"Dhul Hijjah";
        if (row.value == "daily") return L"Daily";
        if (row.value == "off") return L"Off";
        return L"Auto";
    }
    if (row.id == "highLatitude") {
        if (row.value == "middle_of_the_night") {
            return L"Middle of the night";
        }
        if (row.value == "one_seventh") {
            return L"One seventh";
        }
        if (row.value == "angle_based") {
            return L"Angle based";
        }
        return L"None";
    }
    if (row.id.starts_with("adjust")) {
        return (row.number > 0 ? L"+" : L"") + std::to_wstring(row.number) + L" min";
    }
    if (row.id == "cities") return L"Search";
    if (row.id == "week" || row.id == "qibla" || row.id == "shortcuts") return L"Open";
    if (row.id == "clearCities") return L"Clear";
    if (row.id == "resetPosition" || row.id == "resetOffsets") {
        return L"Reset";
    }
    if (row.id == "testSound") {
        return L"Play";
    }
    if (row.id == "demoTarget") {
        return demoTarget_ == 0 ? L"Shared voice"
            : prayer::Name(static_cast<prayer::Prayer>(demoTarget_ - 1));
    }
    if (row.id == "volume" || row.id == "demoVolume") {
        return std::to_wstring(settings_.adhan.volume) + L"%";
    }
    if (row.kind == RowKind::Demo) {
        return row.value == "selected" ? L"Selected" : L"Use";
    }
    if (row.soundSlot >= -1) {
        return L"Choose";
    }
    if (row.id == "pickOnMap") {
        return L"Open";
    }
    if (row.id == "accent") {
        if (settings_.theme.accentHue < 0.0) {
            return L"Windows accent";
        }
        return std::to_wstring(static_cast<int>(std::lround(settings_.theme.accentHue))) + L"\u00B0";
    }
    return std::wstring(row.value.begin(), row.value.end());
}

void SettingsModel::Refresh(const config::Settings& settings) {
    settings_ = settings;
    SyncValues();
    if (!FocusRow(focus_)) {
        FocusFirst();
    }
}

std::vector<int> SettingsModel::TabRows() const {
    std::vector<int> indices;
    for (std::size_t index = 0; index < rows_.size(); ++index) {
        if (rows_[index].tab == static_cast<int>(tab_)) {
            indices.push_back(static_cast<int>(index));
        }
    }
    return indices;
}

bool SettingsModel::SetTab(Tab tab) {
    if (tab == tab_) {
        return false;
    }
    tab_ = tab;
    FocusFirst();
    return true;
}

void SettingsModel::FocusFirst() {
    focus_ = -1;
    const std::vector<int> indices = TabRows();
    for (const int index : indices) {
        if (Focusable(rows_[static_cast<std::size_t>(index)]) &&
            rows_[static_cast<std::size_t>(index)].enabled) {
            focus_ = index;
            return;
        }
    }
}

bool SettingsModel::FocusRow(int index) {
    if (index < 0 || index >= static_cast<int>(rows_.size())) {
        return false;
    }
    const Row& row = rows_[static_cast<std::size_t>(index)];
    if (!row.enabled || !Focusable(row) || row.tab != static_cast<int>(tab_)) {
        return false;
    }
    focus_ = index;
    return true;
}

bool SettingsModel::UseDemo(const std::string& key) {
    if (!notify::FindDemo(key)) {
        return false;
    }
    auto& assigned = demoTarget_ == 0 ? settings_.adhan.soundFile
        : settings_.adhan.prayerSounds[static_cast<std::size_t>(demoTarget_ - 1)];
    if (assigned == key) {
        return false;
    }
    assigned = key;
    changed_ = true;
    SyncValues();
    return true;
}

bool SettingsModel::MoveFocus(int delta) {
    if (rows_.empty() || delta == 0) {
        return false;
    }

    const std::vector<int> indices = TabRows();
    if (indices.empty()) {
        return false;
    }

    // Where the focus sits in this page's list, or the first entry.
    auto position = std::find(indices.begin(), indices.end(), focus_);
    int at = position == indices.end() ? 0 : static_cast<int>(position - indices.begin());

    const int step = delta > 0 ? 1 : -1;
    for (int remaining = std::abs(delta); remaining > 0; --remaining) {
        int next = at;
        do {
            next += step;
            if (next < 0 || next >= static_cast<int>(indices.size())) {
                const int last = indices[static_cast<std::size_t>(at)];
                return last != focus_ && FocusRow(last);
            }
        } while (!Focusable(rows_[static_cast<std::size_t>(indices[static_cast<std::size_t>(next)])]) ||
                 !rows_[static_cast<std::size_t>(indices[static_cast<std::size_t>(next)])].enabled);
        at = next;
    }

    focus_ = indices[static_cast<std::size_t>(at)];
    return true;
}

bool SettingsModel::TogglePrayer(int rowIndex) {
    if (rowIndex < 0 || rowIndex >= static_cast<int>(rows_.size())) {
        return false;
    }
    Row& row = rows_[static_cast<std::size_t>(rowIndex)];
    if (row.kind != RowKind::Prayer || !row.enabled) {
        return false;
    }
    const std::size_t index = static_cast<std::size_t>(std::stoi(row.id.substr(6)));
    settings_.adhan.perPrayer[index] = !settings_.adhan.perPrayer[index];
    changed_ = true;
    SyncValues();
    return true;
}

bool SettingsModel::AdjustRow(Row& row, int delta) {
    if (row.kind == RowKind::Choice) {
        if (row.options.empty()) {
            return false;
        }
        const int count = static_cast<int>(row.options.size());
        const int next = ((row.option + delta) % count + count) % count;
        if (next == row.option) {
            return false;
        }
        row.option = next;
        if (row.id == "demoTarget") {
            demoTarget_ = next;
        } else if (row.id == "skin") {
            settings_.theme.skin = row.options[static_cast<std::size_t>(next)];
        } else if (row.id == "method") {
            settings_.prayer.method = row.options[static_cast<std::size_t>(next)];
        } else if (row.id == "asr") {
            settings_.prayer.asr = row.options[static_cast<std::size_t>(next)];
        } else if (row.id == "highLatitude") {
            settings_.prayer.highLatitude = row.options[static_cast<std::size_t>(next)];
        } else if (row.id == "adhkar") {
            settings_.prayer.adhkar = row.options[static_cast<std::size_t>(next)];
        }
        row.value = row.options[static_cast<std::size_t>(next)];
        return true;
    }

    if (row.kind == RowKind::Prayer) {
        const std::size_t index = static_cast<std::size_t>(std::stoi(row.id.substr(6)));
        // JSON accepts longer lead times. Don't snap a custom value down
        // to an hour when the user clicks + or asks for a five-minute edit.
        const int current = settings_.adhan.minutesBefore[index];
        const int next = std::clamp(current + kMinutesStep * delta, 0, std::max(kMinutesMax, current));
        if (next == current) {
            return false;
        }
        settings_.adhan.minutesBefore[index] = next;
        return true;
    }

    if (row.kind == RowKind::Toggle) {
        if (row.id == "surface") {
            settings_.theme.light = !settings_.theme.light;
        } else if (row.id == "adhanEnabled") {
            settings_.adhan.enabled = !settings_.adhan.enabled;
        } else if (row.id == "playSound") {
            settings_.adhan.sound = !settings_.adhan.sound;
        } else if (row.id == "silentMode") {
            settings_.adhan.silentMode = !settings_.adhan.silentMode;
        } else if (row.id == "quietHours") {
            settings_.adhan.quietHours = !settings_.adhan.quietHours;
        } else if (row.id == "startWithWindows") {
            settings_.startup.startWithWindows = !settings_.startup.startWithWindows;
        } else if (row.id == "fastingCountdown") {
            settings_.prayer.fastingCountdown = !settings_.prayer.fastingCountdown;
        } else if (row.id == "classicPanel") {
            settings_.window.classicPanel = !settings_.window.classicPanel;
        } else if (row.id == "reduceMotion") {
            settings_.window.reduceMotion = !settings_.window.reduceMotion;
        } else if (row.id == "globalShortcut") {
            settings_.window.globalShortcut = !settings_.window.globalShortcut;
        } else if (row.id == "alwaysOnTop") {
            settings_.window.alwaysOnTop = !settings_.window.alwaysOnTop;
        } else {
            return false;
        }
        return true;
    }

    if (row.kind == RowKind::Number) {
        if (row.id.starts_with("adjust")) {
            auto& minutes = settings_.prayer.corrections[static_cast<std::size_t>(row.id.back() - '0')];
            const int next = std::clamp(minutes + delta, -30, 30);
            if (next == minutes) return false;
            minutes = next;
        } else if (row.id == "latitude") {
            settings_.prayer.latitude =
                std::clamp(settings_.prayer.latitude + kCoordinateStep * delta, -90.0, 90.0);
        } else if (row.id == "longitude") {
            settings_.prayer.longitude =
                std::clamp(settings_.prayer.longitude + kCoordinateStep * delta, -180.0, 180.0);
        } else if (row.id == "volume" || row.id == "demoVolume") {
            settings_.adhan.volume = std::clamp(settings_.adhan.volume + 5 * delta, 0, 100);
        } else {
            return false;
        }
        return true;
    }

    if (row.kind == RowKind::Hue) {
        int current = settings_.theme.accentHue < 0.0
                          ? 360
                          : static_cast<int>(std::lround(settings_.theme.accentHue));
        // The wheel has 360 hues and one more stop after them: the Windows
        // accent. Stepping off either end comes back on the other.
        for (int remaining = std::abs(delta); remaining > 0; --remaining) {
            current += delta > 0 ? 5 : -5;
            if (current > 360) {
                current = 0;
            } else if (current < 0) {
                current = 360;
            }
        }
        settings_.theme.accentHue = current >= 360 ? -1.0 : static_cast<double>(current);
        return true;
    }

    if (row.kind == RowKind::Time) {
        std::string& value =
            row.id == "quietStart" ? settings_.adhan.quietStart : settings_.adhan.quietEnd;
        constexpr int day = 24 * 60;
        const int updated = notify::ParseClockTime(row.value, 0) + kMinutesStep * (delta % day);
        const int minutes = (updated % day + day) % day;
        char buffer[8]{};
        std::snprintf(buffer, sizeof(buffer), "%02d:%02d", minutes / 60, minutes % 60);
        value = buffer;
        return true;
    }

    if (row.kind == RowKind::Action) {
        // A sound row goes back to automatic on the left: the button picks a
        // file, and there is nothing for the right to move to.
        if (delta < 0) {
            if (row.id == "adhanSound" && !settings_.adhan.soundFile.empty()) {
                settings_.adhan.soundFile.clear();
                return true;
            }
            const int prayer = row.soundSlot;
            if (prayer >= 0) {
                std::string& path =
                    settings_.adhan.prayerSounds[static_cast<std::size_t>(prayer)];
                if (!path.empty()) {
                    path.clear();
                    return true;
                }
            }
        }
        return false;
    }

    return false;  // nothing else to move
}

bool SettingsModel::Adjust(int delta) {
    if (focus_ < 0 || focus_ >= static_cast<int>(rows_.size()) || delta == 0) {
        return false;
    }
    Row& row = rows_[static_cast<std::size_t>(focus_)];
    if (!row.enabled) {
        return false;  // greyed out: it cannot be changed
    }
    if (!AdjustRow(row, delta)) {
        return false;
    }
    if (row.id != "demoTarget") {
        changed_ = true;
    }
    SyncValues();
    return true;
}

bool SettingsModel::SetAccentFraction(float fraction) {
    const float clamped = std::clamp(fraction, 0.0f, 1.0f);
    const double hue = clamped >= 0.999f ? -1.0 : static_cast<double>(clamped) * 360.0;
    if (std::abs(settings_.theme.accentHue - hue) < 0.5 ||
        (hue < 0.0 && settings_.theme.accentHue < 0.0)) {
        return false;
    }
    settings_.theme.accentHue = hue;
    changed_ = true;
    SyncValues();
    return true;
}

const Row* SettingsModel::Find(const std::string& id) const {
    for (const Row& row : rows_) {
        if (row.id == id) {
            return &row;
        }
    }
    return nullptr;
}

}  // namespace di::ui
