// Tests for what the island shows about the day's prayers: which one is next,
// how long is left, and how far along the wait is.

#include <catch2/catch.hpp>

#include <string>

#include "prayer/PrayerSchedule.h"
#include "prayer/PrayerTimes.h"

namespace {

di::prayer::Settings Cairo(double utcOffset) {
    di::prayer::Settings settings;
    settings.coordinates = di::prayer::Coordinates{30.0444, 31.2357};
    settings.utcOffsetHours = utcOffset;
    settings.method = &di::prayer::EgyptianGeneralAuthority();
    return settings;
}

}  // namespace

TEST_CASE("the next prayer is the one still ahead in the day", "[schedule]") {
    const di::prayer::Day today = di::prayer::ComputeDay(2026, 12, 25, Cairo(2.0));
    const di::prayer::Day tomorrow = di::prayer::ComputeDay(2026, 12, 26, Cairo(2.0));

    // Just after Fajr: the next one is sunrise.
    const di::prayer::Moment morning = di::prayer::At(today, tomorrow, today.fajr + 0.1);
    CHECK(morning.next == di::prayer::Prayer::Sunrise);
    CHECK_FALSE(morning.nextIsTomorrow);
    CHECK(morning.minutesToNext > 80.0);
    CHECK(morning.minutesToNext < 100.0);

    // Mid afternoon: Asr has passed, Maghrib is next.
    const di::prayer::Moment afternoon = di::prayer::At(today, tomorrow, today.asr + 0.5);
    CHECK(afternoon.next == di::prayer::Prayer::Maghrib);
    CHECK(afternoon.progress > 0.0f);
    CHECK(afternoon.progress < 1.0f);
}

TEST_CASE("after Isha the countdown runs to tomorrow's Fajr", "[schedule]") {
    const di::prayer::Day today = di::prayer::ComputeDay(2026, 12, 25, Cairo(2.0));
    const di::prayer::Day tomorrow = di::prayer::ComputeDay(2026, 12, 26, Cairo(2.0));

    const di::prayer::Moment night = di::prayer::At(today, tomorrow, today.isha + 1.0);
    CHECK(night.next == di::prayer::Prayer::Fajr);
    CHECK(night.nextIsTomorrow);
    // Fajr the next morning is about nine and three quarter hours after Isha in Cairo.
    CHECK(night.minutesToNext > 400.0);
    CHECK(night.minutesToNext < 620.0);
    CHECK(night.progress >= 0.0f);
    CHECK(night.progress <= 1.0f);
}

TEST_CASE("the progress line fills as the wait runs out", "[schedule]") {
    const di::prayer::Day today = di::prayer::ComputeDay(2026, 12, 25, Cairo(2.0));
    const di::prayer::Day tomorrow = di::prayer::ComputeDay(2026, 12, 26, Cairo(2.0));

    const double spanStart = today.maghrib;
    const double spanEnd = today.isha;

    const di::prayer::Moment early = di::prayer::At(today, tomorrow, spanStart + 0.01);
    const di::prayer::Moment middle = di::prayer::At(today, tomorrow, (spanStart + spanEnd) * 0.5);
    const di::prayer::Moment late = di::prayer::At(today, tomorrow, spanEnd - 0.02);

    CHECK(early.next == di::prayer::Prayer::Isha);
    CHECK(early.progress < 0.1f);
    CHECK(middle.progress > 0.4f);
    CHECK(middle.progress < 0.6f);
    CHECK(late.progress > 0.9f);
}

TEST_CASE("the countdown reads the way the pill shows it", "[schedule]") {
    CHECK(di::prayer::FormatCountdown(73.0) == L"1:13");
    CHECK(di::prayer::FormatCountdown(5.0) == L"5");
    CHECK(di::prayer::FormatCountdown(0.0) == L"0");
    CHECK(di::prayer::FormatCountdown(-1.0) == L"--:--");
}

TEST_CASE("prayers have names in both languages", "[schedule]") {
    CHECK(std::wstring(di::prayer::Name(di::prayer::Prayer::Fajr)) == L"Fajr");
    CHECK(std::wstring(di::prayer::ArabicName(di::prayer::Prayer::Dhuhr)) == L"\u0627\u0644\u0638\u0647\u0631");
    // Every prayer has both names.
    for (int index = 0; index < di::prayer::kPrayerCount; ++index) {
        const auto prayer = static_cast<di::prayer::Prayer>(index);
        CHECK(std::wstring(di::prayer::Name(prayer)).empty() == false);
        CHECK(std::wstring(di::prayer::ArabicName(prayer)).empty() == false);
    }
}
