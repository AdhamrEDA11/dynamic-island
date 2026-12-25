#include "prayer/Solar.h"

#include <cmath>

namespace di::prayer {
namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kDegreesToRadians = kPi / 180.0;
constexpr double kRadiansToDegrees = 180.0 / kPi;

// The Julian day of 2000-01-01 12:00 UT, the epoch the low-precision series is
// written against.
constexpr double kJulianEpoch = 2451545.0;

double FixAngle(double degrees) { return degrees - 360.0 * std::floor(degrees / 360.0); }

}  // namespace

double JulianDay(int year, int month, int day) {
    int adjustedYear = year;
    int adjustedMonth = month;
    if (adjustedMonth <= 2) {
        adjustedYear -= 1;
        adjustedMonth += 12;
    }

    const double a = std::floor(static_cast<double>(adjustedYear) / 100.0);
    const double b = 2.0 - a + std::floor(a / 4.0);

    return std::floor(365.25 * static_cast<double>(adjustedYear + 4716)) +
           std::floor(30.6001 * static_cast<double>(adjustedMonth + 1)) + static_cast<double>(day) +
           b - 1524.5;
}

SunPosition SunAtJulianDay(double julianDay) {
    const double days = julianDay - kJulianEpoch;

    // Mean anomaly and mean longitude of the sun.
    const double meanAnomaly = FixAngle(357.529 + 0.98560028 * days);
    const double meanLongitude = FixAngle(280.459 + 0.98564736 * days);

    // Ecliptic longitude, corrected for the equation of the centre.
    const double anomalyRadians = meanAnomaly * kDegreesToRadians;
    const double eclipticLongitude =
        FixAngle(meanLongitude + 1.915 * std::sin(anomalyRadians) +
                 0.020 * std::sin(2.0 * anomalyRadians));

    // Obliquity of the ecliptic, which drifts slowly.
    const double obliquity = 23.439 - 0.00000036 * days;

    const double longitudeRadians = eclipticLongitude * kDegreesToRadians;
    const double obliquityRadians = obliquity * kDegreesToRadians;

    const double rightAscension = std::atan2(std::cos(obliquityRadians) * std::sin(longitudeRadians),
                                             std::cos(longitudeRadians)) *
                                  kRadiansToDegrees / 15.0;

    SunPosition position;
    position.declinationDegrees =
        std::asin(std::sin(obliquityRadians) * std::sin(longitudeRadians)) * kRadiansToDegrees;

    // The equation of time is the difference between the mean sun and the real
    // one, in hours. Both terms are angles on a circle, so the difference is
    // wrapped into half a day before it is used.
    double hours = meanLongitude / 15.0 - rightAscension;
    hours -= 24.0 * std::round(hours / 24.0);
    position.equationOfTimeMinutes = hours * 60.0;

    return position;
}

}  // namespace di::prayer
