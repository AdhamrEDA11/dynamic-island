// Tests for the prayer engine, checked against published times.
//
// The reference values come from the Aladhan prayer times API (method 5,
// Egyptian General Authority of Survey, 19.5 and 17.5 degrees) for Cairo at
// 30.0444N 31.2357E, read on 25 December 2026:
//   2026-12-25, UTC+2: Fajr 05:16 Sunrise 06:49 Dhuhr 11:55 Asr 14:43
//                      Maghrib 17:02 Isha 18:25
//   2026-06-21, UTC+3: Fajr 04:08 Sunrise 05:54 Dhuhr 12:57 Asr 16:32
//                      Maghrib 19:59 Isha 21:33
// A minute of tolerance covers the rounding those tables publish and the
// low-precision solar series this engine uses.

#include <catch2/catch.hpp>

#include <algorithm>
#include <cmath>
#include <string>

#include "prayer/PrayerTimes.h"
#include "prayer/Solar.h"

namespace {

di::prayer::Settings Cairo(double utcOffset) {
    di::prayer::Settings settings;
    settings.coordinates = di::prayer::Coordinates{30.0444, 31.2357};
    settings.utcOffsetHours = utcOffset;
    settings.method = &di::prayer::EgyptianGeneralAuthority();
    return settings;
}


// Compares two "HH:MM" times with a tolerance in minutes, for the places where a
// published table rounds the other way.
void CheckWithin(const std::wstring& actual, const std::wstring& expected, double toleranceMinutes) {
    const auto toHours = [](const std::wstring& text) {
        return std::stod(text.substr(0, 2)) + std::stod(text.substr(3, 2)) / 60.0;
    };
    const double difference = di::prayer::MinutesBetween(toHours(expected), toHours(actual));
    CHECK(std::min(difference, 24.0 * 60.0 - difference) <= toleranceMinutes);
}

}  // namespace

TEST_CASE("Cairo in December matches the published times", "[prayer]") {
    const di::prayer::Day day = di::prayer::ComputeDay(2026, 12, 25, Cairo(2.0));

    CHECK(di::prayer::FormatTime(day.fajr) == L"05:16");
    CHECK(di::prayer::FormatTime(day.sunrise) == L"06:49");
    CHECK(di::prayer::FormatTime(day.dhuhr) == L"11:55");
    CHECK(di::prayer::FormatTime(day.asr) == L"14:43");
    CheckWithin(di::prayer::FormatTime(day.maghrib), L"17:02", 1.5);
    // A minute of slack: this one lands on a rounding boundary against the
    // published table.
    CheckWithin(di::prayer::FormatTime(day.isha), L"18:25", 1.5);
}

TEST_CASE("Cairo in June matches the published times with daylight saving", "[prayer]") {
    const di::prayer::Day day = di::prayer::ComputeDay(2026, 6, 21, Cairo(3.0));

    CHECK(di::prayer::FormatTime(day.fajr) == L"04:08");
    CHECK(di::prayer::FormatTime(day.sunrise) == L"05:54");
    CHECK(di::prayer::FormatTime(day.dhuhr) == L"12:57");
    CHECK(di::prayer::FormatTime(day.asr) == L"16:32");
    CHECK(di::prayer::FormatTime(day.maghrib) == L"19:59");
    CHECK(di::prayer::FormatTime(day.isha) == L"21:33");
}

TEST_CASE("the times keep their order through the year", "[prayer]") {
    for (int month = 1; month <= 12; ++month) {
        const di::prayer::Day day = di::prayer::ComputeDay(2026, month, 15, Cairo(2.0));
        CHECK(day.fajr < day.sunrise);
        CHECK(day.sunrise < day.dhuhr);
        CHECK(day.dhuhr < day.asr);
        CHECK(day.asr < day.maghrib);
        CHECK(day.maghrib < day.isha);
    }
}

TEST_CASE("a daylight saving change moves every time by the hour", "[prayer]") {
    const di::prayer::Day winter = di::prayer::ComputeDay(2026, 12, 25, Cairo(2.0));
    const di::prayer::Day summer = di::prayer::ComputeDay(2026, 12, 25, Cairo(3.0));

    CHECK(di::prayer::MinutesBetween(winter.fajr, summer.fajr) == Approx(60.0).margin(0.01));
    CHECK(di::prayer::MinutesBetween(winter.isha, summer.isha) == Approx(60.0).margin(0.01));
}

TEST_CASE("the Hanafi school puts Asr later than the standard one", "[prayer]") {
    di::prayer::Settings settings = Cairo(2.0);
    const di::prayer::Day standard = di::prayer::ComputeDay(2026, 12, 25, settings);

    settings.asr = di::prayer::AsrSchool::Hanafi;
    const di::prayer::Day hanafi = di::prayer::ComputeDay(2026, 12, 25, settings);

    CHECK(di::prayer::MinutesBetween(standard.asr, hanafi.asr) > 30.0);
    CHECK(hanafi.asr < hanafi.maghrib);
}

TEST_CASE("each method gives its own Fajr and Isha", "[prayer]") {
    di::prayer::Settings settings = Cairo(2.0);

    settings.method = &di::prayer::MuslimWorldLeague();
    const di::prayer::Day mwl = di::prayer::ComputeDay(2026, 12, 25, settings);

    settings.method = &di::prayer::IslamicSocietyOfNorthAmerica();
    const di::prayer::Day isna = di::prayer::ComputeDay(2026, 12, 25, settings);

    // A larger twilight angle puts the sun further below the horizon, so Fajr
    // comes earlier and Isha comes later. The Muslim World League uses 18 degrees
    // against North America's 15.
    CHECK(mwl.fajr < isna.fajr);
    CHECK(mwl.isha > isna.isha);

    // Umm al-Qura fixes Isha ninety minutes after Maghrib instead of an angle.
    settings.method = &di::prayer::UmmAlQura();
    const di::prayer::Day ummAlQura = di::prayer::ComputeDay(2026, 12, 25, settings);
    CHECK(di::prayer::MinutesBetween(ummAlQura.maghrib, ummAlQura.isha) == Approx(90.0).margin(0.5));
}

TEST_CASE("inside the Arctic circle the high latitude rule fills the night", "[prayer]") {
    di::prayer::Settings settings;
    settings.coordinates = di::prayer::Coordinates{69.6492, 18.9553};  // Tromso, Norway
    settings.utcOffsetHours = 1.0;
    settings.method = &di::prayer::MuslimWorldLeague();

    // Midsummer: the sun does not set at all, so there is no sunrise or sunset to
    // measure from. Fajr and Isha still land around solar midnight rather than
    // being left empty.
    const di::prayer::Day midsummer = di::prayer::ComputeDay(2026, 6, 21, settings);
    CHECK_FALSE(std::isnan(midsummer.fajr));
    CHECK_FALSE(std::isnan(midsummer.isha));
    CHECK(std::isnan(midsummer.sunrise));
    // Both fall inside the small hours, on either side of midnight.
    CHECK(midsummer.fajr < 4.0);
    CHECK(midsummer.isha > 21.0);

    // With the rule switched off the time is honestly empty.
    settings.highLatitude = di::prayer::HighLatitudeRule::None;
    const di::prayer::Day empty = di::prayer::ComputeDay(2026, 6, 21, settings);
    CHECK(std::isnan(empty.fajr));
    CHECK(di::prayer::FormatTime(empty.fajr) == L"--:--");
}

TEST_CASE("the next prayer is the one still to come", "[prayer]") {
    const di::prayer::Day day = di::prayer::ComputeDay(2026, 12, 25, Cairo(2.0));

    CHECK(di::prayer::NextPrayerIndex(day, 0.0) == 0);   // before Fajr
    CHECK(di::prayer::NextPrayerIndex(day, 5.5) == 1);   // between Fajr and sunrise
    CHECK(di::prayer::NextPrayerIndex(day, 12.0) == 3);  // between Dhuhr and Asr
    CHECK(di::prayer::NextPrayerIndex(day, 23.0) == -1); // the day is over
}

TEST_CASE("times read the way a clock does", "[prayer]") {
    CHECK(di::prayer::FormatTime(5.2666) == L"05:16");
    CHECK(di::prayer::FormatTime(0.0) == L"00:00");
    CHECK(di::prayer::FormatTime(23.999) == L"00:00");
    CHECK(di::prayer::FormatTime(std::nan("")) == L"--:--");
}

TEST_CASE("minutes between two times wrap past midnight", "[prayer]") {
    CHECK(di::prayer::MinutesBetween(23.8333, 0.1666) == Approx(20.0).margin(0.1));
    CHECK(di::prayer::MinutesBetween(5.0, 6.0) == Approx(60.0).margin(0.01));
}
