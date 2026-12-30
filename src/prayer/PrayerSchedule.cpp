#include "prayer/PrayerSchedule.h"

#include <algorithm>
#include <cmath>
#include <cwchar>
#include <iterator>
#include <limits>

namespace di::prayer {
namespace {

double TimeAt(const Day& day, int index) {
    switch (index) {
        case 0:
            return day.fajr;
        case 1:
            return day.sunrise;
        case 2:
            return day.dhuhr;
        case 3:
            return day.asr;
        case 4:
            return day.maghrib;
        case 5:
            return day.isha;
        default:
            break;
    }
    return 0.0;
}

}  // namespace

const wchar_t* Name(Prayer prayer) {
    switch (prayer) {
        case Prayer::Fajr:
            return L"Fajr";
        case Prayer::Sunrise:
            return L"Sunrise";
        case Prayer::Dhuhr:
            return L"Dhuhr";
        case Prayer::Asr:
            return L"Asr";
        case Prayer::Maghrib:
            return L"Maghrib";
        case Prayer::Isha:
            return L"Isha";
    }
    return L"";
}

const wchar_t* ArabicName(Prayer prayer) {
    switch (prayer) {
        case Prayer::Fajr:
            return L"\u0627\u0644\u0641\u062C\u0631";  // al-fajr
        case Prayer::Sunrise:
            return L"\u0627\u0644\u0634\u0631\u0648\u0642";  // al-shuruq
        case Prayer::Dhuhr:
            return L"\u0627\u0644\u0638\u0647\u0631";  // al-zuhr
        case Prayer::Asr:
            return L"\u0627\u0644\u0639\u0635\u0631";  // al-asr
        case Prayer::Maghrib:
            return L"\u0627\u0644\u0645\u063A\u0631\u0628";  // al-maghrib
        case Prayer::Isha:
            return L"\u0627\u0644\u0639\u0634\u0627\u0621";  // al-isha
    }
    return L"";
}

double TimeOf(const Day& day, Prayer prayer) { return TimeAt(day, static_cast<int>(prayer)); }

Moment At(const Day& today, const Day& tomorrow, double localHours, const Day* yesterday) {
    Moment moment;

    // Local clock order can differ from the display order, for example
    // when Isha falls after midnight. Skip missing times on either date.
    int next = NextPrayerIndex(today, localHours);
    if (next < 0) {
        moment.nextIsTomorrow = true;
        next = NextPrayerIndex(tomorrow, -std::numeric_limits<double>::infinity());
    }
    if (next < 0) {
        moment.minutesToNext = std::numeric_limits<double>::quiet_NaN();
        return moment;
    }
    moment.next = static_cast<Prayer>(next);
    const double nextTime = moment.nextIsTomorrow ? 24.0 + TimeAt(tomorrow, next)
                                                  : TimeAt(today, next);
    moment.minutesToNext = (nextTime - localHours) * 60.0;
    double previous = -std::numeric_limits<double>::infinity();
    for (int index = 0; index < kPrayerCount; ++index) {
        const double time = TimeAt(today, index);
        if (std::isfinite(time) && time <= localHours && time > previous) {
            previous = time;
        }
    }
    if (!std::isfinite(previous) && yesterday) {
        // The interval that started at Isha continues past midnight.
        for (int index = 0; index < kPrayerCount; ++index) {
            const double time = TimeAt(*yesterday, index);
            if (std::isfinite(time) && time > previous) previous = time;
        }
        previous -= 24.0;
    }
    if (!std::isfinite(previous)) previous = localHours;
    moment.spanMinutes = (nextTime - previous) * 60.0;
    if (moment.spanMinutes > 0.0) {
        moment.progress = static_cast<float>(
            std::clamp(1.0 - moment.minutesToNext / moment.spanMinutes, 0.0, 1.0));
    }
    return moment;
}

std::wstring FormatCountdown(double minutes) {
    if (!std::isfinite(minutes) || minutes < 0.0) {
        return L"--:--";
    }

    const auto total = static_cast<long long>(minutes);
    const long long hours = total / 60;
    const long long remainder = total % 60;

    wchar_t buffer[16] = {};
    if (hours > 0) {
        if (std::swprintf(buffer, std::size(buffer), L"%lld:%02lld", hours, remainder) < 0) {
            return L"--:--";
        }
    } else if (std::swprintf(buffer, std::size(buffer), L"%lld", remainder) < 0) {
        return L"--:--";
    }
    return buffer;
}

}  // namespace di::prayer
