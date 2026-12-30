#include "prayer/Planner.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace di::prayer {
namespace {

using namespace std::chrono;

std::string Stamp(sys_seconds time) {
    const auto date = floor<days>(time);
    const year_month_day ymd{date};
    const hh_mm_ss clock{time - date};
    char buffer[40]{};
    std::snprintf(buffer, sizeof(buffer), "%04d%02u%02uT%02d%02d%02d",
                  int(ymd.year()), unsigned(ymd.month()), unsigned(ymd.day()),
                  int(clock.hours().count()), int(clock.minutes().count()), int(clock.seconds().count()));
    return buffer;
}

}  // namespace

double LocalClock::ElapsedHour(double wallHour) const {
    if (!zone || !std::isfinite(wallHour)) return wallHour;
    const auto instant = date + std::chrono::seconds{std::llround((wallHour - currentOffset) * 3600)};
    const double delta = currentOffset - zone(instant);
    if (delta == 0) return wallHour;
    // A hand-adjusted time in the spring gap may have no unique inverse.
    // In that case keep the wall-clock estimate.
    const auto adjusted = instant + std::chrono::seconds{std::llround(delta * 3600)};
    return currentOffset - zone(adjusted) == delta ? wallHour + delta : wallHour;
}

std::optional<FastingInterval> FastingAt(const Day& yesterday, const Day& today,
                                         const Day& tomorrow, double now,
                                         const LocalClock& clock) {
    if (!std::isfinite(now) || !std::isfinite(today.fajr) || !std::isfinite(today.maghrib) ||
        today.fajr >= today.maghrib) return std::nullopt;
    const bool daytime = now >= today.fajr && now < today.maghrib;
    const double start = daytime ? today.fajr :
        now < today.fajr ? yesterday.maghrib - 24 : today.maghrib;
    const double end = daytime ? today.maghrib :
        now < today.fajr ? today.fajr : tomorrow.fajr + 24;
    const double from = clock.ElapsedHour(start);
    const double to = clock.ElapsedHour(end);
    if (!std::isfinite(from) || !std::isfinite(to) || from > now || to <= now) return std::nullopt;
    return FastingInterval{daytime, start, end, (to - now) * 60,
                           static_cast<float>((now - from) / (to - from))};
}

std::wstring DateLabel(Date date, bool shortForm) {
    static constexpr const wchar_t* names[]{L"Sun", L"Mon", L"Tue", L"Wed", L"Thu", L"Fri", L"Sat"};
    static constexpr const wchar_t* months[]{L"Jan", L"Feb", L"Mar", L"Apr", L"May", L"Jun",
                                             L"Jul", L"Aug", L"Sep", L"Oct", L"Nov", L"Dec"};
    const std::chrono::year_month_day civil{date};
    const std::wstring label = names[std::chrono::weekday{date}.c_encoding()];
    const auto dayNumber = std::to_wstring(unsigned(civil.day()));
    if (shortForm) return label + L" " + dayNumber;
    return label + L", " + dayNumber + L" " + months[unsigned(civil.month()) - 1] +
        L" " + std::to_wstring(int(civil.year()));
}

Day LocalDay(Date date, Settings settings, const Corrections& corrections, const ZoneOffset& offset) {
    using namespace std::chrono;
    const year_month_day civil{date};
    // Noon is a starting estimate. On a transition day the morning can have
    // a different offset, so resolve each solar instant separately.
    if (offset) settings.utcOffsetHours = offset(date + hours{12});
    Day result = ComputeDay(int(civil.year()), int(unsigned(civil.month())),
                            int(unsigned(civil.day())), settings);
    double* fields[]{&result.fajr, &result.sunrise, &result.dhuhr, &result.asr,
                     &result.maghrib, &result.isha};
    for (std::size_t i = 0; i < corrections.size(); ++i) {
        auto& time = *fields[i];
        if (!std::isfinite(time)) continue;
        const auto instant = date + seconds{std::llround((time - settings.utcOffsetHours) * 3600.0)};
        const double shift = offset ? offset(instant) - settings.utcOffsetHours : 0.0;
        const auto minutes = std::clamp(corrections[i], -30, 30);
        time = std::fmod(time + shift + minutes / 60.0 + 24.0, 24.0);
    }
    return result;
}

Week PlanWeek(Date first, const Settings& settings, const Corrections& corrections,
              const ZoneOffset& offset) {
    Week week;
    week.first = first;
    Date date = first;
    for (auto& day : week.days) {
        day = LocalDay(date, settings, corrections, offset);
        date += std::chrono::days{1};
    }
    return week;
}

std::wstring WeekText(const Week& week, const std::wstring& place) {
    std::wstring text = place + L" · Local time\r\nDate";
    for (int i = 0; i < kPrayerCount; ++i) {
        text += L"\t";
        text += Name(static_cast<Prayer>(i));
    }
    auto date = week.first;
    for (const auto& day : week.days) {
        text += L"\r\n" + DateLabel(date);
        for (int i = 0; i < kPrayerCount; ++i)
            text += L"\t" + FormatTime(TimeOf(day, static_cast<Prayer>(i)));
        date += std::chrono::days{1};
    }
    return text + L"\r\n";
}

std::string Calendar(const Week& week, std::chrono::sys_seconds generated) {
    // Floating local wall times match the grid when imported into the PC
    // calendar. Stable UIDs, transparent events, no alarms or location data.
    std::string text = "BEGIN:VCALENDAR\r\nVERSION:2.0\r\nPRODID:-//Dynamic Island//Prayer Week//EN\r\n";
    auto date = week.first;
    for (const auto& day : week.days) {
        for (int i = 0; i < kPrayerCount; ++i) {
            const auto prayer = static_cast<Prayer>(i);
            const double time = TimeOf(day, prayer);
            if (!std::isfinite(time)) continue;
            const auto start = date + std::chrono::minutes{std::llround(time * 60.0)};
            // Name returns the six canonical ASCII prayer names.
            std::string name;
            for (const wchar_t* c = Name(prayer); *c; ++c) name.push_back(static_cast<char>(*c));
            text += "BEGIN:VEVENT\r\nUID:" + Stamp(date).substr(0, 8) + "-" + std::to_string(i) +
                "@prayers.dynamicisland.local\r\nDTSTAMP:" + Stamp(generated) + "Z\r\nDTSTART:" +
                Stamp(start) + "\r\nDURATION:PT1M\r\nTRANSP:TRANSPARENT\r\nSUMMARY:" +
                name + "\r\nEND:VEVENT\r\n";
        }
        date += std::chrono::days{1};
    }
    return text + "END:VCALENDAR\r\n";
}

}  // namespace di::prayer
