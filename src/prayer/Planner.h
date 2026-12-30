#pragma once

#include <array>
#include <chrono>
#include <functional>
#include <optional>
#include <string>

#include "prayer/PrayerSchedule.h"

namespace di::prayer {

using Date = std::chrono::sys_days;
using Corrections = std::array<int, kPrayerCount>;
// Returns the PC's UTC offset in hours at an instant, including daylight saving.
using ZoneOffset = std::function<double(std::chrono::sys_seconds)>;

// Measure spans on the current clock's UTC offset. A local interval that
// includes a spring-forward transition has one fewer elapsed hour.
struct LocalClock {
    Date date{};
    double currentOffset = 0;
    ZoneOffset zone;
    double ElapsedHour(double wallHour) const;
    Day ElapsedDay(const Day& day, int dayOffset = 0) const;
};

struct FastingInterval {
    bool daylight;
    double start, end; // local hours relative to today's midnight
    double remainingMinutes;
    float progress;
};

std::optional<FastingInterval> FastingAt(const Day& yesterday, const Day& today,
                                         const Day& tomorrow, double now,
                                         const LocalClock& clock = {});
struct Week {
    Date first{};
    std::array<Day, 7> days{};
};

std::wstring DateLabel(Date date, bool shortForm = false);
Day LocalDay(Date date, Settings settings, const Corrections& corrections, const ZoneOffset& offset);
Week PlanWeek(Date first, const Settings& settings, const Corrections& corrections,
              const ZoneOffset& offset);
std::wstring WeekText(const Week& week, const std::wstring& place);
std::string Calendar(const Week& week, std::chrono::sys_seconds generated);

}  // namespace di::prayer
