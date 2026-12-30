#include "notify/Reminders.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <limits>
#include <string>

namespace di::notify {
namespace {

std::chrono::sys_days Date(int key) {
    using namespace std::chrono;
    return year{key / 10000} / month{static_cast<unsigned>(key / 100 % 100)} /
           day{static_cast<unsigned>(key % 100)};
}

}  // namespace

int ParseClockTime(const std::string& text, int fallback) {
    const std::size_t colon = text.find(':');
    if (colon == std::string::npos || colon == 0 || colon + 1 >= text.size()) {
        return fallback;
    }

    const auto digits = [](const std::string& part) {
        for (const char character : part) {
            if (character < '0' || character > '9') {
                return false;
            }
        }
        return !part.empty() && part.size() <= 2;
    };

    const std::string hoursText = text.substr(0, colon);
    const std::string minutesText = text.substr(colon + 1);
    if (!digits(hoursText) || !digits(minutesText)) {
        return fallback;
    }

    const int hours = std::stoi(hoursText);
    const int minutes = std::stoi(minutesText);
    if (hours > 23 || minutes > 59) {
        return fallback;
    }
    return hours * 60 + minutes;
}

bool QuietHours::Contains(int minutesOfDay) const {
    if (!enabled) {
        return false;
    }

    const int start = ((startMinutes % 1440) + 1440) % 1440;
    const int end = ((endMinutes % 1440) + 1440) % 1440;
    const int minute = ((minutesOfDay % 1440) + 1440) % 1440;

    if (start == end) {
        return false;  // an empty window, not a whole day of silence
    }
    if (start < end) {
        return minute >= start && minute < end;
    }
    return minute >= start || minute < end;
}

bool Settings::AllowsAudio(prayer::Prayer prayer, double localHours) const {
    const auto index = static_cast<std::size_t>(prayer);
    // A clock minute converted to hours and back can land just below an integer.
    const int minute = static_cast<int>(std::floor(localHours * 60.0 + 1e-9));
    return enabled && sound && !silentMode && index < perPrayer.size() &&
           perPrayer[index] && !quiet.Contains(minute);
}

void Schedule::SetDay(int dayKey, const prayer::Day& today, const prayer::Day& tomorrow,
                      const Settings& settings, const prayer::LocalClock& clock,
                      const prayer::Day* dayAfterTomorrow) {
    if (dayKey != dayKey_) {
        haveYesterday_ = dayKey_ > 0 && Date(dayKey_) + std::chrono::days{1} == Date(dayKey);
        if (haveYesterday_) {
            days_[0] = days_[1];
            days_[1] = days_[2];
            days_[2] = days_[3];
            days_[3] = {};
        } else {
            days_ = {};
        }
        dayKey_ = dayKey;
    }
    days_[1].times = today;
    days_[2].times = tomorrow;
    // Calculate lead times and lateness in elapsed minutes. Retain the
    // wall times for notification text and for quiet hours.
    if (haveYesterday_) days_[0].elapsed = clock.ElapsedDay(days_[0].times, -1);
    days_[1].elapsed = clock.ElapsedDay(today);
    days_[2].elapsed = clock.ElapsedDay(tomorrow, 1);
    dayCount_ = dayAfterTomorrow ? 4 : 3;
    if (dayAfterTomorrow) {
        days_[3].times = *dayAfterTomorrow;
        days_[3].elapsed = clock.ElapsedDay(*dayAfterTomorrow, 2);
    }
    settings_ = settings;
}

double Schedule::MomentFor(std::size_t day, std::size_t index, bool isBefore) const {
    const auto& record = days_[day];
    const int lead = isBefore ? settings_.minutesBefore[index] : 0;
    if (!settings_.enabled || !settings_.perPrayer[index] || record.fired[index][isBefore] ||
        (isBefore && lead <= 0)) {
        return std::numeric_limits<double>::quiet_NaN();
    }
    // Preserve the date offset so 23:59 tonight is never 1 minute late at 00:00.
    const double time = prayer::TimeOf(record.elapsed, static_cast<prayer::Prayer>(index));
    return (static_cast<double>(day) - 1.0) * 24.0 + time - lead / 60.0;
}

std::vector<Event> Schedule::Take(double localHours) {
    std::vector<Event> due;
    for (std::size_t day = haveYesterday_ ? 0 : 1; day < dayCount_; ++day) {
        for (std::size_t index = 0; index < settings_.perPrayer.size(); ++index) {
            for (const bool early : {false, true}) {
                const double moment = MomentFor(day, index, early);
                const double late = (localHours - moment) * 60.0;
                if (!std::isfinite(late) || late < -1e-9 || late > settings_.graceMinutes + 1e-9) {
                    continue;
                }
                days_[day].fired[index][early] = true;
                // On resume, do not announce an early warning for a prayer already due.
                if (early && late >= settings_.minutesBefore[index] - 1e-9) {
                    continue;
                }
                Event event;
                event.prayer = static_cast<prayer::Prayer>(index);
                event.prayerTime = prayer::TimeOf(days_[day].times, event.prayer);
                event.isBefore = early;
                event.silent = !settings_.AllowsAudio(event.prayer, localHours);
                event.minutesLate = static_cast<int>(std::lround(late));
                if (early) {
                    event.minutesUntilPrayer = static_cast<int>(
                        std::ceil(settings_.minutesBefore[index] - late - 1e-9));
                }
                due.push_back(event);
            }
        }
    }
    return due;
}

double Schedule::NextDueAfter(double localHours) const {
    double soonest = std::numeric_limits<double>::infinity();
    for (std::size_t day = 1; day < dayCount_; ++day) {
        for (std::size_t index = 0; index < settings_.perPrayer.size(); ++index) {
            for (const bool early : {false, true}) {
                const double moment = MomentFor(day, index, early);
                if (moment > localHours && moment < soonest) {
                    soonest = moment;
                }
            }
        }
    }
    return std::isfinite(soonest) ? std::fmod(soonest, 24.0) : -1.0;
}

unsigned Schedule::NextWakeMilliseconds(double localHours) const {
    if (!std::isfinite(localHours)) return 60000;
    const double now = localHours * 60.0;
    double next = std::floor(now + 1e-9) + 1.0;
    const int transition = prayer::NextPrayerIndex(days_[1].elapsed, localHours);
    if (transition >= 0) {
        const auto prayer = static_cast<prayer::Prayer>(transition);
        next = std::min(next, prayer::TimeOf(days_[1].elapsed, prayer) * 60.0);
    }
    const double due = NextDueAfter(localHours);
    if (due > localHours) next = std::min(next, due * 60.0);
    // Avoid spinning at floating-point boundaries and allow Windows' timer
    // to land just after the minute, even on clocks with coarse resolution.
    return static_cast<unsigned>(std::clamp(std::ceil((next - now) * 60000.0) + 16.0,
                                            16.0, 60016.0));
}

bool Schedule::Fired(prayer::Prayer prayer, bool isBefore) const {
    const auto index = static_cast<std::size_t>(prayer);
    return index < days_[1].fired.size() && days_[1].fired[index][isBefore];
}

}  // namespace di::notify
