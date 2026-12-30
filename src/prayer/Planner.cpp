#include "prayer/Planner.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <limits>

namespace di::prayer {
namespace {

using namespace std::chrono;

constexpr std::array<double Day::*, kPrayerCount> fields{
    &Day::fajr, &Day::sunrise, &Day::dhuhr, &Day::asr, &Day::maghrib, &Day::isha};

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

Day LocalClock::ElapsedDay(const Day& day, int dayOffset) const {
    if (!zone) return day;
    Day elapsed;
    const double base = 24.0 * dayOffset;
    for (std::size_t i = 0; i < fields.size(); ++i) {
        const auto wall = day.*fields[i];
        elapsed.*fields[i] = day.offsets ? wall + (currentOffset - (*day.offsets)[i])
                                         : ElapsedHour(wall + base) - base;
    }
    return elapsed;
}

std::optional<FastingInterval> FastingAt(const Day& yesterday, const Day& today,
                                         const Day& tomorrow, double now,
                                         const LocalClock& clock) {
    if (!std::isfinite(now) || !std::isfinite(today.fajr) || !std::isfinite(today.maghrib) ||
        today.fajr >= today.maghrib) return std::nullopt;
    const auto times = clock.ElapsedDay(today);
    const bool beforeDawn = now < times.fajr;
    const bool daytime = !beforeDawn && now < times.maghrib;
    const double start = daytime ? today.fajr : beforeDawn ? yesterday.maghrib - 24 : today.maghrib;
    const double end = daytime ? today.maghrib : beforeDawn ? today.fajr : tomorrow.fajr + 24;
    const double from = daytime ? times.fajr :
        beforeDawn ? clock.ElapsedDay(yesterday, -1).maghrib - 24 : times.maghrib;
    const double to = daytime ? times.maghrib :
        beforeDawn ? times.fajr : clock.ElapsedDay(tomorrow, 1).fajr + 24;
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
    const double fixedOffset = settings.utcOffsetHours;
    // Compute in mean solar time first, where the two morning events
    // precede solar noon and the three evening events follow it.
    const double longitudeHours = settings.coordinates.longitude / 15.0;
    settings.utcOffsetHours = longitudeHours;
    Day result;
    for (const auto field : fields) result.*field = std::numeric_limits<double>::quiet_NaN();
    if (offset) result.offsets.emplace();
    // The selected city and PC can be on opposite sides of the date line.
    // Keep the date until after adjustment, then take the first occurrence
    // in the requested local day. A missing event stays unavailable.
    for (int delta = -2; delta <= 2; ++delta) {
        const year_month_day civil{date + days{delta}};
        const auto solar = ComputeDay(int(civil.year()), int(unsigned(civil.month())),
                                      int(unsigned(civil.day())), settings);
        for (std::size_t i = 0; i < fields.size(); ++i) {
            auto& time = result.*fields[i];
            double hour = solar.*fields[i];
            if (std::isfinite(time) || !std::isfinite(hour)) continue;
            if (i < 2 && hour > solar.dhuhr) hour -= 24;
            if (i > 2 && hour < solar.dhuhr) hour += 24;
            const double utc = 24.0 * delta + hour - longitudeHours +
                               std::clamp(corrections[i], -30, 30) / 60.0;
            if (utc < -14 || utc >= 38) continue;
            const auto instant = date + seconds{static_cast<long long>(std::floor(utc * 3600))};
            const double bias = offset ? offset(instant) : fixedOffset;
            const auto wall = utc + bias;
            if (wall >= 0 && wall < 24) {
                time = wall;
                if (result.offsets) (*result.offsets)[i] = bias;
            }
        }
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
