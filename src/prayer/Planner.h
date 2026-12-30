#pragma once

#include <array>
#include <chrono>
#include <functional>
#include <string>

#include "prayer/PrayerSchedule.h"

namespace di::prayer {

using Date = std::chrono::sys_days;
using Corrections = std::array<int, kPrayerCount>;
// Returns the PC's UTC offset in hours at an instant, including daylight saving.
using ZoneOffset = std::function<double(std::chrono::sys_seconds)>;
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
