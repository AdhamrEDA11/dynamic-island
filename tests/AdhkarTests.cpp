#include <catch2/catch.hpp>

#include <chrono>
#include <limits>
#include <set>
#include <string_view>

#include "prayer/Adhkar.h"
#include "ui/DailyView.h"
#include "ui/SettingsModel.h"

using namespace std::chrono;
using di::prayer::Adhkar;
using di::prayer::AdhkarSeason;
using di::prayer::Season;

TEST_CASE("daily hover phrases start in Arabic and remain stable across repaints", "[adhkar]") {
    Adhkar rotation;
    CHECK(rotation.Current().text.empty());
    for (const auto phrase : {L"لا إله إلا الله", L"صلِّ على النبي",
                               L"لا إله إلا الله، محمد رسول الله",
                               L"لا إله إلا أنت سبحانك إني كنت من الظالمين"}) {
        rotation.Next(Season::Daily);
        const auto current = rotation.Current();
        CHECK(current.text == phrase);
        CHECK(rotation.Current().text == current.text);
        CHECK(current.season == Season::Daily);
    }
    rotation.Next(Season::Off);
    CHECK(rotation.Current().text.empty());
    rotation.Next(Season::Daily);
    CHECK(rotation.Current().text == L"لا إله إلا الله");
}

TEST_CASE("all twenty texts rotate without repeats within each season", "[adhkar]") {
    Adhkar rotation;
    std::set<std::wstring_view> catalog;
    for (auto season : {Season::Daily, Season::Ramadan, Season::DhulHijjah}) {
        const auto before = rotation.Current().text;
        std::set<std::wstring_view> cycle;
        const int count = season == Season::Daily ? 12 : season == Season::Ramadan ? 18 : 14;
        std::wstring_view first;
        for (int i = 0; i < count; ++i) {
            rotation.Next(season);
            const auto entry = rotation.Current();
            REQUIRE(entry.season == season);
            REQUIRE_FALSE(entry.text.empty());
            CHECK(cycle.insert(entry.text).second);
            catalog.insert(entry.text);
            if (i == 0) first = entry.text;
        }
        CHECK(first != before);
        rotation.Next(season);
        CHECK(rotation.Current().text == first);
    }
    CHECK(catalog.size() == 20);
    rotation.Next(Season::Ramadan);
    CHECK(rotation.Current().text == L"اللهم إنك عفو تحب العفو فاعف عني");
    rotation.Next(Season::Ramadan);
    const auto lastPhrase = rotation.Current().text;
    rotation.Next(Season::Daily);
    CHECK(rotation.Current().text != lastPhrase);
}

TEST_CASE("Umm al-Qura boundaries use local Maghrib and the correct length of Ramadan", "[adhkar]") {
    const auto dayAt = [](sys_days date, double time) {
        return AdhkarSeason("auto", date, time, 18.25);
    };
    CHECK(dayAt(2025y/2/28, 18.24) == Season::Daily);
    CHECK(dayAt(2025y/2/28, 18.25) == Season::Ramadan);
    CHECK(dayAt(2025y/3/1, 0) == Season::Ramadan);
    CHECK(dayAt(2025y/3/29, 18) == Season::Ramadan);
    CHECK(dayAt(2025y/3/29, 18.25) == Season::Daily);
    CHECK(dayAt(2026y/2/17, 19) == Season::Ramadan);
    CHECK(dayAt(2026y/3/19, 18) == Season::Ramadan);
    CHECK(dayAt(2026y/3/19, 19) == Season::Daily);
    CHECK(dayAt(2027y/2/8, 12) == Season::Ramadan);
    CHECK(dayAt(2027y/3/9, 12) == Season::Daily);
    CHECK(dayAt(2026y/5/17, 18.24) == Season::Daily);
    CHECK(dayAt(2026y/5/17, 18.25) == Season::DhulHijjah);
    CHECK(dayAt(2026y/5/27, 12) == Season::DhulHijjah);
    CHECK(dayAt(2026y/5/27, 20) == Season::Daily);
    CHECK(dayAt(2018y/1/1, 12) == Season::Daily);
    CHECK(dayAt(2078y/1/1, 12) == Season::Daily);
}

TEST_CASE("season controls respect local observance and unavailable sunsets", "[adhkar]") {
    const auto unknown = std::numeric_limits<double>::quiet_NaN();
    CHECK(AdhkarSeason("auto", 2026y/2/17, 23, unknown) == Season::Daily);
    CHECK(AdhkarSeason("auto", 2026y/2/18, 0, unknown) == Season::Ramadan);
    CHECK(AdhkarSeason("daily", 2026y/3/1, 12, 18) == Season::Daily);
    CHECK(AdhkarSeason("off", 2026y/3/1, 12, 18) == Season::Off);
    CHECK(AdhkarSeason("ramadan", 2026y/4/1, 12, 18) == Season::Ramadan);
    CHECK(AdhkarSeason("dhul_hijjah", 2026y/4/1, 12, 18) == Season::DhulHijjah);
}

TEST_CASE("Adhkar can be set in Prayer without changing fasting or alerts", "[adhkar]") {
    di::ui::SettingsModel model(di::config::Defaults());
    const auto initial = model.Settings();
    model.SetTab(di::ui::Tab::Prayer);
    while (model.Rows()[static_cast<std::size_t>(model.Focus())].id != "adhkar")
        REQUIRE(model.MoveFocus(1));
    CHECK(model.Find("adhkar")->display == L"Auto");
    for (const auto mode : {"ramadan", "dhul_hijjah", "daily", "off", "auto"}) {
        REQUIRE(model.Adjust(1));
        CHECK(model.Settings().prayer.adhkar == mode);
        CHECK(model.Find("adhkar")->value == mode);
        CHECK(model.Settings().adhan == initial.adhan);
        CHECK(model.Settings().prayer.fastingCountdown == initial.prayer.fastingCountdown);
    }
    CHECK(model.Settings() == initial);
}

TEST_CASE("adhkar fit both panels without obscuring a control", "[adhkar]") {
    using namespace di::ui;
    Metrics metrics;
    metrics.expandedWidth = 384;
    MediaView view;
    view.hasSession = view.canSeek = true;
    view.chips.resize(3);
    for (bool fast : {false, true}) {
        for (bool enabled : {false, true}) {
            metrics.expandedHeight = HomeHeight(true, true, true, fast, enabled);
            const auto layout = ComputeIslandLayout(metrics, 1);
            const auto home = HomePositions(layout, view, fast, enabled);
            if (enabled) {
                CHECK(home.dhikr.top > home.scene.bottom);
                CHECK(home.dhikr.bottom < home.date.top);
                CHECK(HomeHit(home, {home.dhikr.CenterX(), home.dhikr.CenterY()}).action == Action::None);
            } else {
                CHECK(home.dhikr == Rect{});
                CHECK(home.date.top == home.scene.bottom + 4);
            }
            CHECK(home.media.chips.back().bottom < layout.shape.bottom);
            CHECK(HomeHit(home, {home.week.CenterX(), home.week.CenterY()}).action == Action::Week);
            CHECK(HomeHit(home, {home.pin.CenterX(), home.pin.CenterY()}).action == Action::Pin);
        }
    }
    metrics.expandedHeight = panel::kRequiredHeight + kDhikrHeight;
    const auto layout = ComputeIslandLayout(metrics, 1);
    const auto classic = ComputePanelLayout(layout, view);
    const auto area = DhikrArea(layout, false);
    CHECK(area.top > classic.prayerRows.back().bottom);
    CHECK(area.top > classic.settingsButton.bottom);
    CHECK(area.bottom < classic.skinSwatches.front().top);
}
