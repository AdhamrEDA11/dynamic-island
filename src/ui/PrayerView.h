#pragma once

#include <string>
#include <vector>

#include "prayer/Planner.h"
#include "prayer/PrayerTimes.h"

namespace di::ui {

// One row of the panel's day list.
struct PrayerRow {
    std::wstring name;   // "Fajr", "Sunrise", ...
    std::wstring time;   // "05:16", or "--:--" when it does not happen that day
    bool isNext = false;  // the prayer the pill is counting down to
    bool isPast = false;  // already behind the clock
};

// Everything the panel and the pill say about the day's prayers.
struct PrayerView {
    // The pill: the next prayer's name in Arabic, the countdown and how far
    // through the wait the clock is.
    std::wstring arabicName;
    std::wstring countdown;   // "1:13"
    float progress = 0.0f;

    // The panel: the same prayer by its English name and time, with the method
    // that produced the times named underneath.
    bool tomorrow = false;
    std::wstring remaining;
    std::wstring nextName;
    std::wstring nextTime;
    std::wstring caption;

    std::vector<PrayerRow> rows;
};

// Builds the view for `localHours` of `today`.
PrayerView BuildPrayerView(const prayer::Day& today, const prayer::Day& tomorrow,
                           const prayer::Settings& settings, double localHours,
                           const prayer::Day* yesterday = nullptr,
                           const prayer::LocalClock& clock = {});

// A fixed day for the preview tool.
PrayerView SamplePrayerView();

// The optional fasting row follows the next-prayer countdown's rounding.
std::wstring FastingText(const prayer::FastingInterval& span);

}  // namespace di::ui
