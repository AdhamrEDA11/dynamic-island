#include "notify/Reminders.h"

#include <cmath>
#include <limits>
#include <string>

namespace di::notify {
namespace {

constexpr double kMinutesPerDay = 24.0 * 60.0;

double FixHours(double hours) {
    double fixed = std::fmod(hours, 24.0);
    if (fixed < 0.0) {
        fixed += 24.0;
    }
    return fixed;
}

// Minutes from `from` to `to`, wrapping past midnight into 0..1440.
double MinutesFrom(double from, double to) {
    double difference = to - from;
    while (difference < 0.0) {
        difference += 24.0;
    }
    while (difference >= 24.0) {
        difference -= 24.0;
    }
    return difference * 60.0;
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

void Schedule::SetDay(int dayKey, const prayer::Day& today, const prayer::Day& tomorrow,
                      const Settings& settings) {
    if (dayKey != dayKey_) {
        // A new day starts with a clean record of what has fired.
        for (std::array<bool, 2>& prayerFired : fired_) {
            prayerFired = {false, false};
        }
        dayKey_ = dayKey;
    }
    today_ = today;
    tomorrow_ = tomorrow;
    settings_ = settings;
}

double Schedule::MomentFor(int prayerIndex, bool isBefore) const {
    if (!settings_.enabled || prayerIndex < 0 || prayerIndex >= prayer::kPrayerCount) {
        return std::numeric_limits<double>::quiet_NaN();
    }
    if (!settings_.perPrayer[static_cast<std::size_t>(prayerIndex)]) {
        return std::numeric_limits<double>::quiet_NaN();
    }

    const double time = prayer::TimeOf(today_, static_cast<prayer::Prayer>(prayerIndex));
    if (!std::isfinite(time)) {
        // The sun never reaches this angle today; there is nothing to remind
        // about rather than a made-up time.
        return std::numeric_limits<double>::quiet_NaN();
    }

    if (!isBefore) {
        return time;
    }

    const int before = settings_.minutesBefore[static_cast<std::size_t>(prayerIndex)];
    if (before <= 0) {
        return std::numeric_limits<double>::quiet_NaN();
    }
    return FixHours(time - static_cast<double>(before) / 60.0);
}

std::vector<Event> Schedule::Take(double localHours) {
    std::vector<Event> due;

    const int minuteOfDay = static_cast<int>(std::floor(localHours * 60.0)) % 1440;
    const bool quiet = settings_.silentMode || settings_.quiet.Contains(minuteOfDay);

    for (int index = 0; index < prayer::kPrayerCount; ++index) {
        for (int variant = 0; variant < 2; ++variant) {
            const bool isBefore = variant == 1;
            if (fired_[static_cast<std::size_t>(index)][static_cast<std::size_t>(variant)]) {
                continue;
            }

            const double moment = MomentFor(index, isBefore);
            if (!std::isfinite(moment)) {
                continue;
            }

            // How long ago the moment was. A moment still in the future wraps to
            // nearly a whole day, which is larger than the grace window.
            const double late = MinutesFrom(moment, localHours);
            if (late > static_cast<double>(settings_.graceMinutes)) {
                continue;
            }

            fired_[static_cast<std::size_t>(index)][static_cast<std::size_t>(variant)] = true;

            Event event;
            event.prayer = static_cast<prayer::Prayer>(index);
            event.isBefore = isBefore;
            event.silent = quiet || !settings_.sound;
            event.minutesLate = static_cast<int>(std::lround(late));
            due.push_back(event);
        }
    }

    return due;
}

double Schedule::NextDueAfter(double localHours) const {
    double soonest = std::numeric_limits<double>::infinity();

    for (int index = 0; index < prayer::kPrayerCount; ++index) {
        for (int variant = 0; variant < 2; ++variant) {
            const bool isBefore = variant == 1;
            if (fired_[static_cast<std::size_t>(index)][static_cast<std::size_t>(variant)]) {
                continue;
            }
            const double moment = MomentFor(index, isBefore);
            if (!std::isfinite(moment)) {
                continue;
            }
            const double until = MinutesFrom(localHours, moment);
            if (until > 0.0 && until < soonest) {
                soonest = until;
            }
        }
    }

    if (!std::isfinite(soonest)) {
        return -1.0;
    }
    return FixHours(localHours + soonest / 60.0);
}

bool Schedule::Fired(prayer::Prayer prayer, bool isBefore) const {
    const std::size_t index = static_cast<std::size_t>(static_cast<int>(prayer));
    if (index >= prayer::kPrayerCount) {
        return false;
    }
    return fired_[index][isBefore ? 1u : 0u];
}

}  // namespace di::notify
