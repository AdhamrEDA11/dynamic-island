#include "prayer/PrayerTimes.h"

#include <algorithm>
#include <cmath>
#include <cwchar>
#include <iterator>
#include <limits>

#include "prayer/Solar.h"

namespace di::prayer {
namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kDegreesToRadians = kPi / 180.0;
constexpr double kRadiansToDegrees = 180.0 / kPi;

// The sun's apparent altitude at sunrise and sunset: the disc's radius plus the
// refraction that lifts it above the horizon.
constexpr double kHorizonAngle = 0.833;

constexpr double kNotANumber = std::numeric_limits<double>::quiet_NaN();

double SinD(double degrees) { return std::sin(degrees * kDegreesToRadians); }
double CosD(double degrees) { return std::cos(degrees * kDegreesToRadians); }
double TanD(double degrees) { return std::tan(degrees * kDegreesToRadians); }

double ArcCotD(double value) {
    if (std::abs(value) < 1e-12) {
        return 90.0;
    }
    return std::atan(1.0 / value) * kRadiansToDegrees;
}

double FixHour(double hours) {
    double fixed = hours - 24.0 * std::floor(hours / 24.0);
    if (fixed < 0.0) {
        fixed += 24.0;
    }
    return fixed;
}

// Solar noon, before the longitude and time zone are applied.
double MidDay(double julianDay) {
    const SunPosition sun = SunAtJulianDay(julianDay);
    return FixHour(12.0 - sun.equationOfTimeMinutes / 60.0);
}

// The moment the sun is `angle` degrees below the horizon, rising or setting.
// NaN when the sun never gets there on that date.
double SunAngleTime(double julianDay, double latitude, double angle, bool rising) {
    const SunPosition sun = SunAtJulianDay(julianDay);
    const double numerator = -SinD(angle) - SinD(latitude) * SinD(sun.declinationDegrees);
    const double denominator = CosD(latitude) * CosD(sun.declinationDegrees);
    if (std::abs(denominator) < 1e-12) {
        return kNotANumber;
    }

    const double ratio = numerator / denominator;
    if (ratio < -1.0 || ratio > 1.0) {
        // The sun stays above or below that altitude all day.
        return kNotANumber;
    }

    const double hourAngle = std::acos(ratio) * kRadiansToDegrees / 15.0;
    return FixHour(MidDay(julianDay) + (rising ? -hourAngle : hourAngle));
}

// Asr: when an object's shadow is `shadow` times its own length.
double AsrTime(double julianDay, double latitude, double shadow) {
    const SunPosition sun = SunAtJulianDay(julianDay);
    const double angle = -ArcCotD(shadow + TanD(std::abs(latitude - sun.declinationDegrees)));
    return SunAngleTime(julianDay, latitude, angle, false);
}

// How much of the night one prayer takes when the sun never reaches the
// twilight angle. The published rules differ, so the choice is the user's.
double NightPortion(HighLatitudeRule rule, double nightHours, double angle) {
    switch (rule) {
        case HighLatitudeRule::MiddleOfTheNight:
            return nightHours * 0.5;
        case HighLatitudeRule::OneSeventh:
            return nightHours / 7.0;
        case HighLatitudeRule::AngleBased:
            return nightHours * (angle / 60.0);
        case HighLatitudeRule::None:
            break;
    }
    return 0.0;
}

const Method kEgyptian{"egyptian", L"Egyptian General Authority of Survey", 19.5, 17.5, 0.0, 0.0};
const Method kMuslimWorldLeague{"mwl", L"Muslim World League", 18.0, 17.0, 0.0, 0.0};
const Method kUmmAlQura{"umm_al_qura", L"Umm al-Qura, Makkah", 18.5, 0.0, 90.0, 0.0};
const Method kNorthAmerica{"isna", L"Islamic Society of North America", 15.0, 15.0, 0.0, 0.0};
const Method kKarachi{"karachi", L"University of Islamic Sciences, Karachi", 18.0, 18.0, 0.0, 0.0};
const Method kTehran{"tehran", L"Institute of Geophysics, University of Tehran", 17.7, 14.0, 0.0, 4.0};
const Method kShia{"jafari", L"Shia Ithna Ashari (Jafari)", 16.0, 14.0, 0.0, 4.0};

}  // namespace

const Method& EgyptianGeneralAuthority() { return kEgyptian; }
const Method& MuslimWorldLeague() { return kMuslimWorldLeague; }
const Method& UmmAlQura() { return kUmmAlQura; }
const Method& IslamicSocietyOfNorthAmerica() { return kNorthAmerica; }
const Method& UniversityOfIslamicSciencesKarachi() { return kKarachi; }
const Method& InstituteOfGeophysicsUniversityOfTehran() { return kTehran; }
const Method& ShiaIthnaAshari() { return kShia; }

const std::vector<const Method*>& AllMethods() {
    static const std::vector<const Method*> methods{&kEgyptian,      &kMuslimWorldLeague,
                                                    &kUmmAlQura,     &kNorthAmerica,
                                                    &kKarachi,       &kTehran,
                                                    &kShia};
    return methods;
}

const Method& MethodForKey(const std::string& key) {
    for (const Method* method : AllMethods()) {
        if (key == method->key) {
            return *method;
        }
    }
    return kEgyptian;
}

Day ComputeDay(int year, int month, int day, const Settings& settings) {
    const double julianDay = JulianDay(year, month, day);
    const double latitude = settings.coordinates.latitude;
    const Method& method = *settings.method;

    Day times;
    times.fajr = SunAngleTime(julianDay, latitude, method.fajrAngle, true);
    times.sunrise = SunAngleTime(julianDay, latitude, kHorizonAngle, true);
    times.dhuhr = MidDay(julianDay);
    times.asr = AsrTime(julianDay, latitude, settings.asr == AsrSchool::Hanafi ? 2.0 : 1.0);
    times.maghrib = SunAngleTime(julianDay, latitude, kHorizonAngle, false);
    times.isha = method.ishaMinutes > 0.0
                     ? times.maghrib + method.ishaMinutes / 60.0
                     : SunAngleTime(julianDay, latitude, method.ishaAngle, false);

    // Everything so far is in solar time. Longitude and the time zone turn it into
    // the clock on the wall.
    const double offset = settings.utcOffsetHours - settings.coordinates.longitude / 15.0;
    times.fajr = FixHour(times.fajr + offset);
    times.sunrise = FixHour(times.sunrise + offset);
    times.dhuhr = FixHour(times.dhuhr + offset);
    times.asr = FixHour(times.asr + offset);
    times.maghrib = FixHour(times.maghrib + offset);
    times.isha = FixHour(times.isha + offset);

    if (method.maghribMinutes > 0.0) {
        times.maghrib = FixHour(times.maghrib + method.maghribMinutes / 60.0);
    }

    // High latitude: a day when the sun never reaches the twilight angle has no
    // Fajr or Isha by the angle alone. The chosen rule divides the night instead.
    //
    // In a polar summer the sun never sets at all, so there is no night to divide.
    // The engine then works around solar midnight with a nominal six-hour night,
    // which keeps Fajr and Isha in a stable place instead of leaving them empty.
    double nightHours = FixHour(times.sunrise - times.maghrib);
    const bool polar = !std::isfinite(nightHours) || nightHours <= 0.0;
    if (polar) {
        nightHours = 6.0;
    }

    const double solarMidnight = FixHour(times.dhuhr + 12.0);
    const double nightStart = polar ? FixHour(solarMidnight - nightHours * 0.5) : times.maghrib;
    const double nightEnd = polar ? FixHour(solarMidnight + nightHours * 0.5) : times.sunrise;

    if (std::isnan(times.fajr)) {
        const double portion = NightPortion(settings.highLatitude, nightHours, method.fajrAngle);
        if (portion > 0.0) {
            times.fajr = FixHour(nightEnd - portion);
        }
    }
    if (std::isnan(times.isha)) {
        const double angle = method.ishaMinutes > 0.0 ? 18.0 : method.ishaAngle;
        const double portion = NightPortion(settings.highLatitude, nightHours, angle);
        if (portion > 0.0) {
            times.isha = FixHour(nightStart + portion);
        }
    }

    return times;
}

int NextPrayerIndex(const Day& day, double localHours) {
    const double times[6] = {day.fajr, day.sunrise, day.dhuhr, day.asr, day.maghrib, day.isha};
    for (int index = 0; index < 6; ++index) {
        if (std::isnan(times[index])) {
            continue;
        }
        if (times[index] > localHours) {
            return index;
        }
    }
    return -1;
}

std::wstring FormatTime(double localHours) {
    if (!std::isfinite(localHours)) {
        return L"--:--";
    }

    const double fixed = FixHour(localHours);
    // Round to the nearest minute, then carry an hour if that lands on 24:00.
    auto totalMinutes = static_cast<long long>(std::llround(fixed * 60.0));
    totalMinutes %= 24 * 60;
    if (totalMinutes < 0) {
        totalMinutes += 24 * 60;
    }

    wchar_t buffer[8] = {};
    if (std::swprintf(buffer, std::size(buffer), L"%02lld:%02lld", totalMinutes / 60,
                      totalMinutes % 60) < 0) {
        return L"--:--";
    }
    return buffer;
}

double MinutesBetween(double fromHours, double toHours) {
    double difference = toHours - fromHours;
    while (difference < 0.0) {
        difference += 24.0;
    }
    while (difference >= 24.0) {
        difference -= 24.0;
    }
    return difference * 60.0;
}

}  // namespace di::prayer
