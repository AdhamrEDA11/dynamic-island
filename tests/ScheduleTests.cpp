// Tests for what the island shows about the day's prayers: which one is next,
// how long is left, and how far along the wait is.

#include <catch2/catch.hpp>

#include <limits>
#include <string>

#include "prayer/PrayerSchedule.h"
#include "ui/PrayerView.h"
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

TEST_CASE("the panel lists all six times with the next one marked", "[schedule]") {
    const di::prayer::Settings settings = Cairo(2.0);
    const di::prayer::Day today = di::prayer::ComputeDay(2026, 12, 25, settings);
    const di::prayer::Day tomorrow = di::prayer::ComputeDay(2026, 12, 26, settings);

    const di::ui::PrayerView view = di::ui::BuildPrayerView(today, tomorrow, settings, 12.0);

    REQUIRE(view.rows.size() == 6);
    CHECK(view.rows[0].name == L"Fajr");
    CHECK(view.rows[0].time == L"05:16");
    CHECK(view.rows[5].name == L"Isha");

    // At noon Dhuhr has already passed, so Asr is the one ahead.
    CHECK(view.nextName == L"Asr");
    CHECK(view.nextTime == L"14:43");
    CHECK(view.rows[0].isPast);
    CHECK(view.rows[1].isPast);
    CHECK(view.rows[2].isPast);
    CHECK(view.rows[3].isNext);
    CHECK_FALSE(view.rows[4].isNext);

    // The countdown in the pill belongs to the same prayer.
    CHECK(view.countdown == di::prayer::FormatCountdown(
                                di::prayer::At(today, tomorrow, 12.0).minutesToNext));
    CHECK(view.arabicName == L"\u0627\u0644\u0639\u0635\u0631");
    CHECK(view.caption == std::wstring(settings.method->name));
}

TEST_CASE("a day whose twilight never comes still fills the list", "[schedule]") {
    di::prayer::Settings settings;
    settings.coordinates = di::prayer::Coordinates{69.6492, 18.9553};
    settings.utcOffsetHours = 1.0;
    settings.method = &di::prayer::MuslimWorldLeague();

    const di::prayer::Day today = di::prayer::ComputeDay(2026, 6, 21, settings);
    const di::prayer::Day tomorrow = di::prayer::ComputeDay(2026, 6, 22, settings);
    const di::ui::PrayerView view = di::ui::BuildPrayerView(today, tomorrow, settings, 10.0);

    REQUIRE(view.rows.size() == 6);
    // The sun never rises, so that row says so instead of showing a made-up time.
    CHECK(view.rows[1].time == L"--:--");
    CHECK(view.rows[0].time != L"--:--");
}

TEST_CASE("the panel spells out the countdown and identifies tomorrow", "[schedule]") {
    const auto settings = Cairo(2.0);
    const auto today = di::prayer::ComputeDay(2026, 12, 25, settings);
    const auto tomorrow = di::prayer::ComputeDay(2026, 12, 26, settings);
    const auto view = [&](double now) {
        return di::ui::BuildPrayerView(today, tomorrow, settings, now);
    };
    CHECK(view(today.dhuhr - 1.25).remaining == L"In 1 hr 15 min");
    CHECK(view(today.dhuhr - 0.5).remaining == L"In 30 min");
    CHECK(view(today.dhuhr - 0.01).remaining == L"Less than a minute");
    CHECK_FALSE(view(today.isha - 0.25).tomorrow);
    CHECK(view(today.isha + 0.25).tomorrow);
}

TEST_CASE("next prayer follows local clock order when a time wraps past midnight", "[schedule]") {
    const di::prayer::Day day{5.0, 6.0, 12.0, 16.0, 22.0, 0.5};
    CHECK(di::prayer::NextPrayerIndex(day, 0.25) == 5);
    const auto evening = di::prayer::At(day, day, 23.0);
    CHECK(evening.nextIsTomorrow);
    CHECK(evening.next == di::prayer::Prayer::Isha);
    CHECK(evening.minutesToNext == Approx(90.0));
    CHECK(evening.progress == Approx(0.4f));
    const auto midnight = di::prayer::At(day, day, 0.25);
    CHECK(midnight.next == di::prayer::Prayer::Isha);
    CHECK_FALSE(midnight.nextIsTomorrow);
    CHECK(midnight.minutesToNext == Approx(15.0));
}

TEST_CASE("the countdown skips missing twilight times on both days", "[schedule]") {
    const double missing = std::numeric_limits<double>::quiet_NaN();
    const di::prayer::Day day{missing, 4.0, 12.0, 16.0, 22.0, missing};
    const auto view = di::ui::BuildPrayerView(day, day, Cairo(2.0), 23.0);
    CHECK(view.tomorrow);
    CHECK(view.nextName == L"Sunrise");
    CHECK(view.nextTime == L"04:00");
    CHECK(view.remaining == L"In 5 hr");
    CHECK(di::prayer::At(day, day, 23.0).progress == Approx(1.0f / 6.0f));
}
