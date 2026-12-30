#include <catch2/catch.hpp>

#include <chrono>
#include <limits>
#include <set>

#include "ui/DailyView.h"
#include "ui/PrayerView.h"
#include "ui/SettingsModel.h"

using namespace di;

TEST_CASE("offline places accept aliases and preserve three recent choices", "[cities]") {
    const auto all = prayer::FindCities(L"");
    REQUIRE(all.size() >= 100);
    std::set<std::string> seen;
    for (const auto* city : all) {
        REQUIRE(seen.insert(city->name).second);
        CHECK(prayer::CityAt(city->point) == city);
        CHECK(std::abs(city->point.latitude) <= 90);
        CHECK(std::abs(city->point.longitude) <= 180);
    }
    CHECK(ui::PlaceName({}) == L"Cairo");
    CHECK(ui::PlaceName({0, 0}) == L"Custom location");
    CHECK(prayer::FindCities(L"  meCCa ").at(0)->Name() == L"Makkah");
    CHECK(prayer::FindCities(L"القاهرة").at(0)->Name() == L"Cairo");
    CHECK(prayer::FindCities(L"مَكَّـة").at(0)->Name() == L"Makkah");
    CHECK(prayer::FindCities(L"MALMÖ").at(0)->Name() == L"Malmo");
    CHECK(prayer::FindCities(L"SÃO PAULO").at(0)->Name() == L"Sao Paulo");
    CHECK(prayer::FindCities(L"İSTANBUL").at(0)->Name() == L"Istanbul");
    CHECK(prayer::FindCities(L"nyc").at(0)->Name() == L"New York");
    CHECK(prayer::FindCities(L"LA").at(0)->Name() == L"Los Angeles");
    CHECK(ui::PlaceName({30.0444 + 1e-14, 31.2357}) == L"Cairo");
    CHECK(prayer::FindCities(L"no such city").empty());
    prayer::RecentPlaces history{};
    for (int index : {0, 1, 2, 3, 2}) prayer::RememberCity(history, *all.at(index));
    const auto fresh = prayer::FindCities(L"", history);
    REQUIRE(fresh.size() == all.size());
    CHECK(fresh[0] == all[2]);
    CHECK(fresh[1] == all[3]);
    CHECK(fresh[2] == all[1]);
}

TEST_CASE("Qibla uses true north with circular bearings and a safe singularity", "[qibla]") {
    const auto cairo = prayer::Qibla({});
    REQUIRE(cairo.degrees);
    CHECK(*cairo.degrees == Approx(136.14).margin(0.15));
    CHECK(cairo.kilometres == Approx(1285).margin(10));
    const auto ny = prayer::Qibla({40.7128, -74.006});
    CHECK(ny.degrees.value() == Approx(58.48).margin(0.15));
    CHECK(prayer::Qibla({-6.21, 106.85}).degrees.value() == Approx(295.2).margin(0.5));
    CHECK_FALSE(prayer::Qibla({21.4225, 39.8262}).degrees.has_value());
    CHECK_FALSE(prayer::Qibla({-21.4225, -140.1738}).degrees.has_value());
    CHECK_FALSE(prayer::Qibla({90, 32}).degrees.has_value());
}

TEST_CASE("the timetable and calendar share one local schedule across year end", "[week]") {
    using namespace std::chrono;
    const sys_days start = 2026y/December/29;
    auto week = prayer::PlanWeek(start, {}, {}, {});
    CHECK(prayer::DateLabel(start) == L"Tue, 29 Dec 2026");
    CHECK(prayer::WeekText(week, L"Cairo").find(L"Mon, 4 Jan 2027") != std::wstring::npos);
    week.days[0].fajr = 5.25;
    week.days[1].sunrise = std::numeric_limits<double>::quiet_NaN();
    const auto ics = prayer::Calendar(week, start + hours{10});
    CHECK(ics.starts_with("BEGIN:VCALENDAR\r\n"));
    CHECK(ics.ends_with("END:VCALENDAR\r\n"));
    CHECK(ics.find("DTSTAMP:20261229T100000Z\r\nDTSTART:20261229T051500") != std::string::npos);
    CHECK(ics.find("DTSTART:20270104T") != std::string::npos);
    CHECK(ics.find("UID:20261230-1@") == std::string::npos);
    CHECK(ics.find("VALARM") == std::string::npos);
    std::set<std::string> uids;
    for (auto p = ics.find("UID:"); p != std::string::npos; p = ics.find("UID:", p + 1))
        uids.insert(ics.substr(p, ics.find('\r', p) - p));
    CHECK(uids.size() == 41);
}

TEST_CASE("daylight transitions use the offset at each prayer", "[week]") {
    using namespace std::chrono;
    const sys_days date = 2028y/February/29;
    const auto normal = prayer::LocalDay(date, {}, {}, {});
    const auto shifted = prayer::LocalDay(date, {}, {}, [date](sys_seconds instant) {
        return instant >= date + hours{7} ? 3.0 : 2.0;
    });
    CHECK(shifted.fajr == Approx(normal.fajr));
    CHECK(shifted.isha == Approx(normal.isha + 1));
    auto adjusted = prayer::LocalDay(date, {}, {5, 0, -8, 0, 0, 1}, {});
    CHECK(adjusted.fajr == Approx(normal.fajr + 5.0 / 60.0));
    CHECK(adjusted.dhuhr == Approx(normal.dhuhr - 8.0 / 60.0));
    CHECK(adjusted.asr == Approx(normal.asr));
}

TEST_CASE("each prayer adjustment is independent of alert lead time", "[settings]") {
    ui::SettingsModel model(config::Defaults());
    REQUIRE(model.SetTab(ui::Tab::Prayer));
    while (model.Rows()[model.Focus()].id != "adjust2") REQUIRE(model.MoveFocus(1));
    REQUIRE(model.Adjust(1));
    CHECK(model.Find("adjust2")->display == L"+1 min");
    CHECK(model.Settings().adhan.minutesBefore[2] == 0);
    CHECK(model.Settings().prayer.corrections[2] == 1);
    REQUIRE(model.Adjust(-90));
    CHECK(model.Settings().prayer.corrections[2] == -30);
}

TEST_CASE("city list bounds stay clickable on short screens", "[cities]") {
    ui::ToolView view;
    view.page = ui::Tool::Cities;
    view.cities = prayer::FindCities(L"");
    for (float height : {310.f, 420.f}) {
        const auto grid = ui::ToolPositions({0, 0, 384, height}, view.page);
        ui::MoveCity(view, grid.count, grid.count);
        CHECK(view.scroll == grid.count);
        CHECK(view.selected == grid.count);
        ui::MoveCity(view, -grid.count, grid.count);
        CHECK(view.scroll == 0);
        ui::MoveCity(view, 999, grid.count);
        CHECK(view.selected == static_cast<int>(view.cities.size()) - 1);
        const auto last = grid.Row(grid.count - 1);
        const auto hit = ui::ToolHit(grid, view, {last.CenterX(), last.CenterY()});
        CHECK(hit.action == ui::Action::City);
        CHECK(hit.index == view.selected);
        ui::MoveCity(view, 0, 1);
        CHECK(view.scroll == view.selected);
        ui::MoveCity(view, -999, grid.count);
        CHECK(view.scroll == 0);
    }
    view.cities.clear();
    ui::MoveCity(view, 1, 3);
    CHECK(view.selected == 0);
}

TEST_CASE("home targets and the optional media dock never overlap", "[home]") {
    for (float width : {384.f, 404.f, 520.f}) {
        ui::Metrics metrics;
        metrics.expandedWidth = width;
        for (bool active : {true, false}) {
            ui::MediaView media;
            media.hasSession = media.canSeek = active;
            if (active) media.chips.resize(3);
            metrics.expandedHeight = ui::HomeHeight(active, active, active);
            const auto island = ui::ComputeIslandLayout(metrics, 1);
            const auto h = ui::HomePositions(island, media);
            CHECK(h.location.right < h.quiet.left);
            CHECK(h.quiet.right < h.settings.left);
            CHECK(h.qibla.right < h.demos.left);
            CHECK(h.demos.right < h.palette.left);
            CHECK(h.pin.bottom < island.shape.bottom);
            CHECK(ui::HomeHit(h, {h.settings.CenterX(), h.settings.CenterY()}).action ==
                  ui::Action::Settings);
            for (int i = 0; i < 6; ++i) {
                const auto tile = h.times[static_cast<std::size_t>(i)];
                const auto action = ui::HomeHit(h, {tile.CenterX(), tile.CenterY()});
                CHECK(action.action == ui::Action::Prayer);
                CHECK(action.index == i);
            }
            if (active) {
                CHECK(h.media.artwork.top > h.pin.bottom);
                CHECK(h.media.chips.back().bottom < island.shape.bottom);
            }
        }
    }
}

TEST_CASE("the scene follows local sunrise and sunset", "[home]") {
    const prayer::Day day{5, 6, 12, 16, 18, 20};
    CHECK(ui::SkyFor(day, 5.9) == ui::Sky::Dawn);
    CHECK(ui::SkyFor(day, 12) == ui::Sky::Day);
    CHECK(ui::SkyFor(day, 18.1) == ui::Sky::Sunset);
    CHECK(ui::SkyFor(day, 23) == ui::Sky::Night);
}

TEST_CASE("fasting countdown switches at the corrected boundaries and handles missing times", "[home]") {
    prayer::Day d{5, 6, 12, 15, 17, 19};
    auto next = d;
    next.fajr = 5.25;
    const auto midday = prayer::FastingAt(d, d, next, 11);
    REQUIRE(midday);
    CHECK(midday->daylight);
    CHECK(midday->progress == Approx(0.5));
    CHECK(midday->remainingMinutes == Approx(360));
    const auto halfHour = ui::BuildPrayerView(d, next, {}, 16.475);
    CHECK(halfHour.remaining == L"In 31 min");
    CHECK(ui::FastingText(*prayer::FastingAt(d, d, next, 16.475)) == L"Iftar in 31 min");
    CHECK(ui::FastingText(*prayer::FastingAt(d, d, next, 4.999)) == L"Fajr in <1 min");
    CHECK(prayer::FastingAt(d, d, next, 5)->progress == Approx(0));
    const auto dusk = prayer::FastingAt(d, d, next, 17);
    REQUIRE(dusk);
    CHECK_FALSE(dusk->daylight);
    CHECK(dusk->remainingMinutes == Approx(735));
    CHECK(prayer::FastingAt(d, next, next, 0)->progress == Approx(7.0 / 12.25));
    next.fajr = std::numeric_limits<double>::quiet_NaN();
    CHECK_FALSE(prayer::FastingAt(d, d, next, 20));
    CHECK_FALSE(prayer::FastingAt(d, next, d, 11));
    d.fajr = 18;
    CHECK_FALSE(prayer::FastingAt(d, d, d, 13));
}

TEST_CASE("the pill and fasting countdown use elapsed time across both clock changes", "[week]") {
    using namespace std::chrono;
    const sys_days date = 2027y/March/28;
    const prayer::Day d{5, 6, 12, 15, 17, 19};
    for (int shift : {-1, 1}) {
        const prayer::LocalClock local{date, 0, [=](sys_seconds utc) {
            return utc < date + hours{2} ? 0.0 : static_cast<double>(shift);
        }};
        const auto fast = prayer::FastingAt(d, d, d, 0, local);
        REQUIRE(fast);
        CHECK(fast->remainingMinutes == Approx(60 * (5 - shift)));
        const auto view = ui::BuildPrayerView(d, d, {}, 0, &d, local);
        CHECK(view.countdown == (shift == 1 ? L"4:00" : L"6:00"));
        CHECK(view.nextTime == L"05:00");
        CHECK(view.progress == Approx(5.0 / (10 - shift)));
    }
}

TEST_CASE("optional fasting row keeps the media and all controls reachable", "[home]") {
    ui::Metrics m;
    m.expandedWidth = 384;
    m.expandedHeight = ui::HomeHeight(true, true, true, true);
    ui::MediaView media;
    media.hasSession = media.canSeek = true;
    media.chips.resize(3);
    const auto island = ui::ComputeIslandLayout(m, 1);
    const auto home = ui::HomePositions(island, media, true);
    CHECK(home.fasting.top > home.times.front().bottom);
    CHECK(home.fasting.bottom < home.pin.top);
    CHECK(home.media.artwork.top > home.pin.bottom);
    CHECK(home.media.chips.back().bottom < island.shape.bottom);
    CHECK(ui::HomeHit(home, {home.fasting.CenterX(), home.fasting.CenterY()}).action == ui::Action::Week);
    CHECK(ui::HomeHit(home, {home.demos.CenterX(), home.demos.CenterY()}).action == ui::Action::Demos);
}

TEST_CASE("pill progress continues overnight through the first prayer", "[schedule]") {
    const prayer::Day yesterday{5, 6, 12, 15, 17, 19};
    const prayer::Day today{5, 6, 12, 15, 17, 20};
    const auto midnight = prayer::At(today, today, 0.0, &yesterday);
    const auto morning = prayer::At(today, today, 4.0, &yesterday);
    CHECK(midnight.progress == Approx(0.5f));
    CHECK(morning.progress == Approx(0.9f));
    CHECK(morning.minutesToNext == Approx(60.0));
}

TEST_CASE("a corrected Isha belongs to the civil date on which it occurs", "[week]") {
    using namespace std::chrono;
    const sys_days date = 2026y/May/11;
    prayer::Settings settings;
    settings.coordinates = {50.8503, 4.3517}; // Brussels
    const auto previous = prayer::ComputeDay(2026, 5, 10, settings);
    REQUIRE(previous.isha > 23.5);
    const auto week = prayer::PlanWeek(date, settings, {0, 0, 0, 0, 0, 30}, {});
    CHECK(week.days.front().isha == Approx(previous.isha + 0.5 - 24));
    CHECK(prayer::Calendar(week, date).find("DTSTART:20260511T002000") != std::string::npos);
}

TEST_CASE("a correction across a spring clock change cannot land in the missing hour", "[week]") {
    using namespace std::chrono;
    const sys_days date = 2027y/March/28;
    const auto raw = prayer::ComputeDay(2027, 3, 28, {});
    const auto transition = date + seconds{std::llround((raw.fajr - 2.0) * 3600)} + minutes{10};
    const auto adjusted = prayer::LocalDay(date, {}, {20}, [=](sys_seconds utc) {
        return utc < transition ? 2.0 : 3.0;
    });
    CHECK(adjusted.fajr == Approx(raw.fajr + 1.0 + 20.0 / 60));
}

TEST_CASE("the skyline uses the previous day's dusk across midnight", "[home]") {
    const prayer::Day d{5, 6, 12, 15, 23.75, 1};
    CHECK(ui::SkyFor(d, 0.1) == ui::Sky::Sunset);
    CHECK(ui::SkyFor(d, 1.1) == ui::Sky::Night);
}
