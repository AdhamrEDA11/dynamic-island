#include "ui/SettingsModel.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

#include "prayer/PrayerTimes.h"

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

}  // namespace

SettingsModel::SettingsModel(config::Settings settings) : settings_(std::move(settings)) {
    BuildRows();
    SyncValues();
    FocusFirst();
}

void SettingsModel::BuildRows() {
    rows_.clear();

    rows_.push_back({"appearance", RowKind::Section, false, {}, {}, 0});
    rows_.push_back({"skin", RowKind::Choice, true, {}, {"midnight", "graphite", "ocean", "plum", "ember"}, 0});
    rows_.push_back({"surface", RowKind::Toggle, true, {}, {}, 0});
    rows_.push_back({"accent", RowKind::Hue, true, {}, {}, 0});

    rows_.push_back({"prayer", RowKind::Section, false, {}, {}, 0});
    rows_.push_back({"method", RowKind::Choice, true, {}, MethodKeys(), 0});
    rows_.push_back({"asr", RowKind::Choice, true, {}, {"standard", "hanafi"}, 0});
    rows_.push_back({"highLatitude", RowKind::Choice, true, {}, {"none", "middle_of_the_night", "one_seventh", "angle_based"}, 0});
    rows_.push_back({"latitude", RowKind::Number, true, {}, {}, 0});
    rows_.push_back({"longitude", RowKind::Number, true, {}, {}, 0});

    rows_.push_back({"adhan", RowKind::Section, false, {}, {}, 0});
    rows_.push_back({"adhanEnabled", RowKind::Toggle, true, {}, {}, 0});
    for (int index = 0; index < 6; ++index) {
        rows_.push_back({"prayer" + std::to_string(index), RowKind::Toggle, true, {}, {}, 0});
        rows_.push_back({"before" + std::to_string(index), RowKind::Number, true, {}, {}, 0});
    }
    rows_.push_back({"volume", RowKind::Number, true, {}, {}, 0});
    rows_.push_back({"quietHours", RowKind::Toggle, true, {}, {}, 0});
    rows_.push_back({"quietStart", RowKind::Time, true, {}, {}, 0});
    rows_.push_back({"quietEnd", RowKind::Time, true, {}, {}, 0});
    rows_.push_back({"testSound", RowKind::Action, true, {}, {}, 0});

    rows_.push_back({"app", RowKind::Section, false, {}, {}, 0});
    rows_.push_back({"startWithWindows", RowKind::Toggle, true, {}, {}, 0});
    rows_.push_back({"alwaysOnTop", RowKind::Toggle, true, {}, {}, 0});
    rows_.push_back({"resetPosition", RowKind::Action, true, {}, {}, 0});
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
            const auto it = std::find(row.options.begin(), row.options.end(), settings_.prayer.highLatitude);
            row.option = it == row.options.end() ? 0 : static_cast<int>(it - row.options.begin());
            row.value = row.options[static_cast<std::size_t>(row.option)];
        } else if (row.id == "latitude") {
            row.value = FormatNumber(settings_.prayer.latitude, 2);
        } else if (row.id == "longitude") {
            row.value = FormatNumber(settings_.prayer.longitude, 2);
        } else if (row.id == "adhanEnabled") {
            row.value = settings_.adhan.enabled ? "on" : "off";
        } else if (row.id.rfind("prayer", 0) == 0 && row.id.size() == 7) {
            const std::size_t index = static_cast<std::size_t>(std::stoi(row.id.substr(6)));
            row.value = settings_.adhan.perPrayer[index] ? "on" : "off";
        } else if (row.id.rfind("before", 0) == 0) {
            const std::size_t index = static_cast<std::size_t>(std::stoi(row.id.substr(6)));
            row.value = std::to_string(settings_.adhan.minutesBefore[index]);
        } else if (row.id == "volume") {
            row.value = std::to_string(settings_.adhan.volume);
        } else if (row.id == "quietHours") {
            row.value = settings_.adhan.quietHours ? "on" : "off";
        } else if (row.id == "quietStart") {
            row.value = settings_.adhan.quietStart;
        } else if (row.id == "quietEnd") {
            row.value = settings_.adhan.quietEnd;
        } else if (row.id == "startWithWindows") {
            row.value = settings_.startup.startWithWindows ? "on" : "off";
        } else if (row.id == "alwaysOnTop") {
            row.value = settings_.window.alwaysOnTop ? "on" : "off";
        }
    }
}

void SettingsModel::Refresh(const config::Settings& settings) {
    settings_ = settings;
    SyncValues();
}

void SettingsModel::FocusFirst() {
    focus_ = -1;
    for (std::size_t index = 0; index < rows_.size(); ++index) {
        if (Focusable(rows_[index])) {
            focus_ = static_cast<int>(index);
            return;
        }
    }
}

bool SettingsModel::MoveFocus(int delta) {
    if (rows_.empty() || delta == 0) {
        return false;
    }
    int index = focus_ < 0 ? 0 : focus_;
    const int step = delta > 0 ? 1 : -1;
    for (int remaining = std::abs(delta); remaining > 0; --remaining) {
        int next = index;
        do {
            next += step;
            if (next < 0 || next >= static_cast<int>(rows_.size())) {
                return false;  // the ends do not wrap: the screen does not jump
            }
        } while (!Focusable(rows_[static_cast<std::size_t>(next)]));
        index = next;
    }
    focus_ = index;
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
        if (row.id == "skin") {
            settings_.theme.skin = row.options[static_cast<std::size_t>(next)];
        } else if (row.id == "method") {
            settings_.prayer.method = row.options[static_cast<std::size_t>(next)];
        } else if (row.id == "asr") {
            settings_.prayer.asr = row.options[static_cast<std::size_t>(next)];
        } else if (row.id == "highLatitude") {
            settings_.prayer.highLatitude = row.options[static_cast<std::size_t>(next)];
        }
        row.value = row.options[static_cast<std::size_t>(next)];
        return true;
    }

    if (row.kind == RowKind::Toggle) {
        if (row.id == "surface") {
            settings_.theme.light = !settings_.theme.light;
        } else if (row.id == "adhanEnabled") {
            settings_.adhan.enabled = !settings_.adhan.enabled;
        } else if (row.id == "quietHours") {
            settings_.adhan.quietHours = !settings_.adhan.quietHours;
        } else if (row.id == "startWithWindows") {
            settings_.startup.startWithWindows = !settings_.startup.startWithWindows;
        } else if (row.id == "alwaysOnTop") {
            settings_.window.alwaysOnTop = !settings_.window.alwaysOnTop;
        } else if (row.id.rfind("prayer", 0) == 0 && row.id.size() == 7) {
            const std::size_t index = static_cast<std::size_t>(std::stoi(row.id.substr(6)));
            settings_.adhan.perPrayer[index] = !settings_.adhan.perPrayer[index];
        } else {
            return false;
        }
        return true;
    }

    if (row.kind == RowKind::Number) {
        if (row.id == "latitude") {
            settings_.prayer.latitude =
                std::clamp(settings_.prayer.latitude + kCoordinateStep * delta, -90.0, 90.0);
        } else if (row.id == "longitude") {
            settings_.prayer.longitude =
                std::clamp(settings_.prayer.longitude + kCoordinateStep * delta, -180.0, 180.0);
        } else if (row.id == "volume") {
            settings_.adhan.volume = std::clamp(settings_.adhan.volume + 5 * delta, 0, 100);
        } else if (row.id.rfind("before", 0) == 0) {
            const std::size_t index = static_cast<std::size_t>(std::stoi(row.id.substr(6)));
            settings_.adhan.minutesBefore[index] =
                std::clamp(settings_.adhan.minutesBefore[index] + kMinutesStep * delta, 0, kMinutesMax);
        } else {
            return false;
        }
        return true;
    }

    if (row.kind == RowKind::Hue) {
        // 360 means "the Windows accent", so the wheel ends where it starts.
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
        int hour = 0;
        int minute = 0;
        if (std::sscanf(value.c_str(), "%d:%d", &hour, &minute) != 2) {
            hour = 0;
            minute = 0;
        }
        minute += kMinutesStep * delta;
        while (minute < 0) {
            minute += 60;
            hour = (hour + 23) % 24;
        }
        while (minute >= 60) {
            minute -= 60;
            hour = (hour + 1) % 24;
        }
        char buffer[8]{};
        std::snprintf(buffer, sizeof(buffer), "%02d:%02d", hour, minute);
        value = buffer;
        return true;
    }

    return false;  // Section and Action rows have no value to move
}

bool SettingsModel::Adjust(int delta) {
    if (focus_ < 0 || focus_ >= static_cast<int>(rows_.size()) || delta == 0) {
        return false;
    }
    Row& row = rows_[static_cast<std::size_t>(focus_)];
    if (!AdjustRow(row, delta)) {
        return false;
    }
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
