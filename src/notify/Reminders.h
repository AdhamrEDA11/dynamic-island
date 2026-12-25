#pragma once

#include <array>
#include <string>
#include <vector>

#include "prayer/PrayerSchedule.h"
#include "prayer/PrayerTimes.h"

namespace di::notify {

// A window of the day when the adhan must not make a sound. It wraps midnight,
// which is why it is stored as two minutes-of-day values rather than two times.
struct QuietHours {
    bool enabled = false;
    int startMinutes = 23 * 60;
    int endMinutes = 6 * 60;

    // True when `minutesOfDay` falls inside the window, wrap included.
    bool Contains(int minutesOfDay) const;

    bool operator==(const QuietHours&) const = default;
};

// "23:00" to 1380 minutes past midnight. Returns `fallback` for anything that is
// not a clock time, so a hand-edited settings file cannot silence the adhan by
// accident.
int ParseClockTime(const std::string& text, int fallback);

// What the reminder should do. Read from the settings file.
struct Settings {
    bool enabled = true;
    // Sunrise is a time to know, not a prayer to call: it is off by default.
    std::array<bool, prayer::kPrayerCount> perPrayer{true, false, true, true, true, true};

    // Minutes before each prayer for an early reminder; zero means none.
    std::array<int, prayer::kPrayerCount> minutesBefore{0, 0, 0, 0, 0, 0};

    bool sound = true;
    bool silentMode = false;
    QuietHours quiet{};

    // How late a reminder may still fire. A laptop that wakes up ten minutes
    // after Fajr should not shout about a prayer that started while it slept;
    // one that wakes up a minute late should.
    int graceMinutes = 2;

    bool operator==(const Settings&) const = default;
};

// One reminder that is due.
struct Event {
    prayer::Prayer prayer = prayer::Prayer::Fajr;
    // True for the "a few minutes before" reminder, false for the prayer itself.
    bool isBefore = false;
    // The reminder shows but makes no sound: quiet hours or silent mode.
    bool silent = false;
    // How many minutes late this fire is; 0 when it is on time.
    int minutesLate = 0;
};

// Decides what to remind about, and remembers what already happened.
//
// The application arms a timer for the next moment something is due and calls
// Take() when it fires; a clock that runs twice, a resume from sleep or a
// daylight saving change cannot make a reminder repeat, and a machine that slept
// through one either fires it late or skips it, by the grace window.
class Schedule {
public:
    // Starts a new day. The fired record is kept per day, so yesterday's Fajr
    // cannot block today's.
    void SetDay(int dayKey, const prayer::Day& today, const prayer::Day& tomorrow,
                const Settings& settings);

    // Every reminder due at `localHours` that has not fired yet, marked as fired.
    std::vector<Event> Take(double localHours);

    // The next local hour at which a reminder will be due, looking up to a day
    // ahead (so late at night it returns tomorrow's Fajr), or a negative number
    // when nothing is armed at all. Used to arm a single timer.
    double NextDueAfter(double localHours) const;

    bool Fired(prayer::Prayer prayer, bool isBefore) const;

    int DayKey() const { return dayKey_; }

private:
    // The moment a reminder for `prayer` is due, in local hours, or NaN when that
    // reminder is switched off.
    double MomentFor(int prayerIndex, bool isBefore) const;

    int dayKey_ = -1;
    prayer::Day today_{};
    prayer::Day tomorrow_{};
    Settings settings_{};
    std::array<std::array<bool, 2>, prayer::kPrayerCount> fired_{};
};

}  // namespace di::notify
