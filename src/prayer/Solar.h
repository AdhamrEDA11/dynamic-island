#pragma once

namespace di::prayer {

// The sun's position on a given day, in the two numbers prayer times need.
//
// Low-precision solar coordinates (Meeus, as used by every published prayer
// time implementation): accurate to well under a minute of prayer time for
// dates between 1900 and 2100, which is all a widget needs.
struct SunPosition {
    double declinationDegrees = 0.0;   // the sun's tilt relative to the equator
    double equationOfTimeMinutes = 0.0;  // clock time minus apparent solar time
};

// Julian day number at 0h UT for a Gregorian date.
double JulianDay(int year, int month, int day);

// The sun at 0h UT on the day with that Julian day number.
SunPosition SunAtJulianDay(double julianDay);

}  // namespace di::prayer
