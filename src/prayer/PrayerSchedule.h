#pragma once

#include <string>

#include "prayer/PrayerTimes.h"

namespace di::prayer {

// The six entries of a day, in the order they happen.
enum class Prayer {
    Fajr = 0,
    Sunrise = 1,
    Dhuhr = 2,
    Asr = 3,
    Maghrib = 4,
    Isha = 5,
};

constexpr int kPrayerCount = 6;

const wchar_t* Name(Prayer prayer);

// The names the pill uses, in Arabic. Written as escapes so the sources stay
// plain ASCII; the comment names each one.
const wchar_t* ArabicName(Prayer prayer);

// Where the clock is relative to the day's prayers.
struct Moment {
    // The prayer still to come. After Isha it is tomorrow's Fajr, so the pill
    // always has something to count down to.
    Prayer next = Prayer::Fajr;
    bool nextIsTomorrow = false;

    // Minutes from now to that prayer, and the span it belongs to.
    double minutesToNext = 0.0;
    double spanMinutes = 0.0;

    // 0..1 through the span between the previous prayer and the next one.
    float progress = 0.0f;
};

// The state at `localHours` of a day, given that day and the one after it.
Moment At(const Day& today, const Day& tomorrow, double localHours,
          const Day* yesterday = nullptr);

// "1:13" for 73 minutes; the pill's countdown.
std::wstring FormatCountdown(double minutes);

// The time of a prayer in a day, by index.
double TimeOf(const Day& day, Prayer prayer);

}  // namespace di::prayer
