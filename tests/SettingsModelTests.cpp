#include "notify/DemoSounds.h"
#include <catch2/catch.hpp>

#include <string>

#include "ui/SettingsModel.h"

using di::config::Defaults;
using di::ui::RowKind;
using di::ui::SettingsModel;
using di::ui::Tab;

TEST_CASE("the screen opens on its first page and its first row", "[settings-screen]") {
    SettingsModel model(Defaults());

    CHECK(model.CurrentTab() == Tab::Appearance);
    REQUIRE(model.Focus() >= 0);
    CHECK(model.Rows()[static_cast<std::size_t>(model.Focus())].id == "skin");
    CHECK_FALSE(model.Changed());

    // Three rows on the look page: the surface, light or dark, and the accent.
    CHECK(model.TabRows().size() == 3);
}

TEST_CASE("each page holds only its own rows", "[settings-screen]") {
    SettingsModel model(Defaults());

    int total = 0;
    for (int index = 0; index < di::ui::kTabCount; ++index) {
        const Tab tab = static_cast<Tab>(index);
        model.SetTab(tab);
        const std::vector<int> rows = model.TabRows();
        CHECK_FALSE(rows.empty());
        for (const int row : rows) {
            CHECK(model.Rows()[static_cast<std::size_t>(row)].tab == index);
        }
        total += static_cast<int>(rows.size());
    }
    CHECK(total == static_cast<int>(model.Rows().size()));

    // Switching back starts at the top of that page again.
    model.SetTab(Tab::Prayer);
    CHECK(model.Rows()[static_cast<std::size_t>(model.Focus())].id == "method");
}

TEST_CASE("focus stays on its page", "[settings-screen]") {
    SettingsModel model(Defaults());
    model.SetTab(Tab::Adhan);

    // Walk to the end of the page: every stop is on this page, and the end of
    // the page is the end (it does not run on into the next one).
    int stops = 0;
    while (model.MoveFocus(1)) {
        CHECK(model.Rows()[static_cast<std::size_t>(model.Focus())].tab ==
              static_cast<int>(Tab::Adhan));
        CHECK(model.Rows()[static_cast<std::size_t>(model.Focus())].enabled);
        ++stops;
        if (stops > 100) {
            FAIL("the focus is going round in circles");
        }
    }
    CHECK(stops > 1);
}

TEST_CASE("picking a surface writes it to the settings", "[settings-screen]") {
    SettingsModel model(Defaults());
    const di::ui::Row* skin = model.Find("skin");
    REQUIRE(skin != nullptr);
    CHECK(skin->options.size() == 5);

    CHECK(model.Adjust(1));
    CHECK(model.Settings().theme.skin == "graphite");
    CHECK(model.Find("skin")->value == "graphite");

    // The list wraps, so going back from the first entry lands on the last.
    model.Adjust(-1);
    model.Adjust(-1);
    CHECK(model.Settings().theme.skin == "ember");
}

TEST_CASE("the prayer method is the whole list and lands in the settings", "[settings-screen]") {
    SettingsModel model(Defaults());
    model.SetTab(Tab::Prayer);

    const di::ui::Row* method = model.Find("method");
    REQUIRE(method != nullptr);
    CHECK(method->options.size() == 7);
    CHECK(method->value == "egyptian");

    CHECK(model.Adjust(1));
    CHECK(model.Settings().prayer.method != "egyptian");
    CHECK(model.Settings().prayer.method == model.Find("method")->value);
}

TEST_CASE("a switch flips once per press", "[settings-screen]") {
    SettingsModel model(Defaults());
    const bool wasLight = model.Settings().theme.light;

    model.SetTab(Tab::Appearance);
    model.MoveFocus(1);  // the surface switch
    CHECK(model.Rows()[static_cast<std::size_t>(model.Focus())].id == "surface");

    CHECK(model.Adjust(1));
    CHECK(model.Settings().theme.light == !wasLight);
    CHECK(model.Find("surface")->value == (wasLight ? "dark" : "light"));
    CHECK(model.Adjust(-1));
    CHECK(model.Settings().theme.light == wasLight);
}

TEST_CASE("a prayer row carries its own switch and lead time", "[settings-screen]") {
    SettingsModel model(Defaults());
    model.SetTab(Tab::Adhan);

    while (model.Rows()[static_cast<std::size_t>(model.Focus())].id != "prayer0") {
        REQUIRE(model.MoveFocus(1));
    }

    const di::ui::Row* fajr = model.Find("prayer0");
    REQUIRE(fajr != nullptr);
    CHECK(fajr->kind == RowKind::Prayer);
    CHECK(fajr->value == "on");
    CHECK(fajr->number == 0);

    // The lead time moves in five minute steps and stops at the ends.
    model.Adjust(1);
    CHECK(model.Settings().adhan.minutesBefore[0] == 5);
    CHECK(model.Find("prayer0")->display == L"5 min");
    for (int step = 0; step < 20; ++step) {
        model.Adjust(1);
    }
    CHECK(model.Settings().adhan.minutesBefore[0] == 60);

    auto custom = model.Settings();
    custom.adhan.minutesBefore[0] = 90;
    model.Refresh(custom);
    CHECK_FALSE(model.Adjust(1));
    CHECK(model.Settings().adhan.minutesBefore[0] == 90);
    CHECK(model.Adjust(-1));
    CHECK(model.Settings().adhan.minutesBefore[0] == 85);

    // The switch is a separate target, and it only moves its own prayer.
    const auto before = model.Settings().adhan.perPrayer;
    CHECK(model.TogglePrayer(model.Focus()));
    CHECK(model.Settings().adhan.perPrayer[0] == !before[0]);
    CHECK(model.Settings().adhan.perPrayer[3] == before[3]);
}

TEST_CASE("numbers stop at their limits instead of running away", "[settings-screen]") {
    SettingsModel model(Defaults());
    model.SetTab(Tab::Adhan);

    const int volume = [&] {
        for (std::size_t index = 0; index < model.Rows().size(); ++index) {
            if (model.Rows()[index].id == "volume") {
                return static_cast<int>(index);
            }
        }
        return -1;
    }();
    REQUIRE(volume >= 0);

    while (model.Focus() != volume) {
        REQUIRE(model.MoveFocus(1));
    }

    for (int step = 0; step < 40; ++step) {
        model.Adjust(1);
    }
    CHECK(model.Settings().adhan.volume == 100);
    for (int step = 0; step < 60; ++step) {
        model.Adjust(-1);
    }
    CHECK(model.Settings().adhan.volume == 0);
}

TEST_CASE("latitude stays on the planet", "[settings-screen]") {
    SettingsModel model(Defaults());
    model.SetTab(Tab::Prayer);
    while (model.Rows()[static_cast<std::size_t>(model.Focus())].id != "latitude") {
        REQUIRE(model.MoveFocus(1));
    }

    for (int step = 0; step < 7000; ++step) {
        model.Adjust(1);
    }
    CHECK(model.Settings().prayer.latitude == Approx(90.0));
    for (int step = 0; step < 20000; ++step) {
        model.Adjust(-1);
    }
    CHECK(model.Settings().prayer.latitude == Approx(-90.0));
}

TEST_CASE("the accent hue comes round to the system colour", "[settings-screen]") {
    SettingsModel model(Defaults());

    // A fresh install ships a mint rather than the Windows accent, so the first
    // run looks like this program and not like Windows.
    CHECK(model.Settings().theme.accentHue >= 0.0);
    CHECK(model.Find("accent")->display != L"Windows accent");

    while (model.Rows()[static_cast<std::size_t>(model.Focus())].id != "accent") {
        REQUIRE(model.MoveFocus(1));
    }

    CHECK(model.Adjust(1));
    CHECK(model.Settings().theme.accentHue >= 0.0);
    CHECK(model.Find("accent")->value != "system");

    bool backToSystem = false;
    for (int step = 0; step < 200 && !backToSystem; ++step) {
        model.Adjust(1);
        backToSystem = model.Settings().theme.accentHue < 0.0;
    }
    CHECK(backToSystem);
    CHECK(model.Find("accent")->display == L"Windows accent");

    CHECK(model.Adjust(1));
    CHECK(model.Settings().theme.accentHue >= 0.0);
}

TEST_CASE("quiet hours cross midnight", "[settings-screen]") {
    SettingsModel model(Defaults());
    model.SetTab(Tab::Adhan);

    // The times are greyed out until the quiet hours are on.
    while (model.Rows()[static_cast<std::size_t>(model.Focus())].id != "quietHours") {
        REQUIRE(model.MoveFocus(1));
    }
    REQUIRE(model.Adjust(1));
    REQUIRE(model.Find("quietStart")->enabled);

    while (model.Rows()[static_cast<std::size_t>(model.Focus())].id != "quietStart") {
        REQUIRE(model.MoveFocus(1));
    }
    CHECK(model.Settings().adhan.quietStart == "23:00");
    CHECK(model.Adjust(1));
    CHECK(model.Settings().adhan.quietStart == "23:05");

    for (int step = 0; step < 2; ++step) {
        model.Adjust(1);
    }
    CHECK(model.Settings().adhan.quietStart == "23:15");

    for (int step = 0; step < 12; ++step) {
        model.Adjust(1);
    }
    CHECK(model.Settings().adhan.quietStart == "00:15");
    CHECK(model.Adjust(-1));
    CHECK(model.Settings().adhan.quietStart == "00:10");
}

TEST_CASE("a change made elsewhere shows up in the screen", "[settings-screen]") {
    SettingsModel model(Defaults());
    CHECK_FALSE(model.Changed());

    di::config::Settings changed = model.Settings();
    changed.theme.skin = "ocean";
    changed.theme.light = true;
    changed.startup.startWithWindows = false;
    model.Refresh(changed);

    CHECK(model.Find("skin")->value == "ocean");
    CHECK(model.Find("surface")->value == "light");
    CHECK(model.Find("startWithWindows")->value == "off");
}

TEST_CASE("every row shows words, not the key from the file", "[settings-screen]") {
    SettingsModel model(Defaults());

    CHECK(model.Find("skin")->value == "midnight");
    CHECK(model.Find("skin")->display == L"Midnight");
    CHECK(model.Find("method")->value == "egyptian");
    CHECK_FALSE(model.Find("method")->display.empty());
    CHECK(model.Find("method")->display != L"egyptian");
    CHECK(model.Find("asr")->display == L"Standard");
    CHECK(model.Find("surface")->display == L"Off");
    CHECK(model.Find("resetPosition")->display == L"Reset");
    CHECK(model.Find("adhanSound")->display == L"Choose");
    CHECK(model.Find("adhanSound")->note == L"Auto");
}

TEST_CASE("malformed preferences display and edit the effective scheduling defaults", "[settings-screen]") {
    auto edited = Defaults();
    edited.prayer.highLatitude = "unknown";
    edited.adhan.quietHours = true;
    edited.adhan.quietStart = "29:00";
    edited.adhan.quietEnd = "later";
    SettingsModel model(edited);
    CHECK(model.Find("highLatitude")->value == "angle_based");
    CHECK(model.Find("quietStart")->value == "23:00");
    CHECK(model.Find("quietEnd")->value == "06:00");
    model.SetTab(Tab::Adhan);
    while (model.Rows()[static_cast<std::size_t>(model.Focus())].id != "quietStart") {
        REQUIRE(model.MoveFocus(1));
    }
    REQUIRE(model.Adjust(1));
    CHECK(model.Settings().adhan.quietStart == "23:05");
}

TEST_CASE("buttons have nothing to adjust", "[settings-screen]") {
    SettingsModel model(Defaults());
    model.SetTab(Tab::App);
    while (model.Rows()[static_cast<std::size_t>(model.Focus())].id != "resetPosition") {
        REQUIRE(model.MoveFocus(1));
    }
    CHECK_FALSE(model.Adjust(1));
    CHECK_FALSE(model.Adjust(-1));
    CHECK_FALSE(model.Changed());
}

TEST_CASE("the sound page holds one row for every prayer and one for all of them",
          "[settings-screen]") {
    SettingsModel model(Defaults());
    model.SetTab(Tab::Sound);

    // The shared row, then the six prayers in the engine's
    // order.
    const std::vector<int> rows = model.TabRows();
    REQUIRE(rows.size() == 7);
    CHECK(model.Rows()[static_cast<std::size_t>(rows[0])].id == "adhanSound");
    for (int index = 0; index < 6; ++index) {
        const di::ui::Row& row = model.Rows()[static_cast<std::size_t>(rows[static_cast<std::size_t>(index + 1)])];
        CHECK(row.id == "sound" + std::to_string(index));
        CHECK(row.kind == RowKind::Action);
        CHECK(row.display == L"Choose");
        CHECK(row.note == (index == 0 ? L"Auto  ·  Fajr call" : L"Auto"));
        CHECK(row.value == "auto");
    }

    // Nothing chosen yet, so the left arrow has nothing to undo.
    CHECK_FALSE(model.Adjust(-1));
    CHECK_FALSE(model.Changed());
}

TEST_CASE("a chosen sound shows its own name, and only that prayer gives it up",
          "[settings-screen]") {
    di::config::Settings chosen = Defaults();
    chosen.adhan.soundFile = "C:\\Users\\adhas\\Music\\adhan-maghrib.mp3";
    chosen.adhan.prayerSounds[0] = "C:\\Users\\adhas\\Music\\adhan-fajr.mp3";
    SettingsModel model(chosen);
    model.SetTab(Tab::Sound);

    // Each row shows its own file, without the folders in front of it.
    CHECK(model.Find("adhanSound")->note == L"adhan-maghrib.mp3");
    CHECK(model.Find("sound0")->note == L"adhan-fajr.mp3");
    CHECK(model.Find("sound0")->value == "chosen");
    CHECK(model.Find("sound1")->note == L"Auto");

    // The left arrow on Fajr clears Fajr's own file and leaves the rest alone.
    while (model.Rows()[static_cast<std::size_t>(model.Focus())].id != "sound0") {
        REQUIRE(model.MoveFocus(1));
    }
    REQUIRE(model.Adjust(-1));
    CHECK(model.Settings().adhan.prayerSounds[0].empty());
    CHECK(model.Find("sound0")->note == L"Auto  ·  Fajr call");
    CHECK(model.Settings().adhan.soundFile == "C:\\Users\\adhas\\Music\\adhan-maghrib.mp3");

    // The row for every prayer clears the shared file, not a prayer's.
    while (model.Rows()[static_cast<std::size_t>(model.Focus())].id != "adhanSound") {
        REQUIRE(model.MoveFocus(-1));
    }
    REQUIRE(model.Adjust(-1));
    CHECK(model.Settings().adhan.soundFile.empty());
    CHECK(model.Find("adhanSound")->note == L"Auto");
}

TEST_CASE("a long sound name reaches the row whole and is trimmed where it is drawn",
          "[settings-screen]") {
    di::config::Settings longName = Defaults();
    longName.adhan.soundFile = "C:\\sounds\\a-very-long-adhan-file-name-for-fajr.mp3";
    SettingsModel model(longName);

    // The row carries the file's whole name; the ellipsis is the renderer's job,
    // placed at the edge of the column it draws into.
    CHECK(model.Find("adhanSound")->note == L"a-very-long-adhan-file-name-for-fajr.mp3");
}

TEST_CASE("a row that cannot be changed says so and does nothing", "[settings-screen]") {
    SettingsModel model(Defaults());
    model.SetTab(Tab::Adhan);

    // Quiet hours start off, so their two times are shown but not live.
    CHECK(model.Find("quietHours")->value == "off");
    CHECK_FALSE(model.Find("quietStart")->enabled);
    CHECK_FALSE(model.Find("quietEnd")->enabled);

    const std::string before = model.Settings().adhan.quietStart;
    while (model.MoveFocus(1)) {
        // the greyed row is skipped by the keyboard, which is the point
    }
    CHECK(model.Rows()[static_cast<std::size_t>(model.Focus())].id != "quietStart");
    CHECK(model.Settings().adhan.quietStart == before);

    // Turning them on brings the times back, and turning them off takes them away.
    model.FocusFirst();
    while (model.Rows()[static_cast<std::size_t>(model.Focus())].id != "quietHours") {
        REQUIRE(model.MoveFocus(1));
    }
    CHECK(model.Adjust(1));
    CHECK(model.Find("quietStart")->enabled);
    CHECK(model.Find("quietEnd")->enabled);

    // And a prayer's lead time is only live while its reminder is on.
    CHECK(model.Find("prayer0")->enabled);
    while (model.Rows()[static_cast<std::size_t>(model.Focus())].id != "adhanEnabled") {
        REQUIRE(model.MoveFocus(-1));
    }
    CHECK(model.Adjust(1));  // reminders off
    CHECK_FALSE(model.Find("prayer0")->enabled);
    int fajr = -1;
    for (std::size_t index = 0; index < model.Rows().size(); ++index) {
        if (model.Rows()[index].id == "prayer0") {
            fajr = static_cast<int>(index);
        }
    }
    REQUIRE(fajr >= 0);
    CHECK_FALSE(model.TogglePrayer(fajr));
}

TEST_CASE("the automatic adhan is first in Demos and returning to Auto clears the override",
          "[settings-screen]") {
    SettingsModel model(Defaults());
    model.SetTab(Tab::Demos);
    const auto rows = model.TabRows();
    REQUIRE(rows.size() == di::notify::kDemoSounds.size() + 2);
    const auto& first = model.Rows()[static_cast<std::size_t>(rows.at(1))];
    CHECK(first.id == di::notify::kDefaultAdhan.key);
    CHECK(first.note.find(L"Default") != std::wstring::npos);
    CHECK(first.note.find(L"2:39") != std::wstring::npos);
    const auto& dawn = model.Rows()[static_cast<std::size_t>(rows.at(2))];
    CHECK(dawn.id == di::notify::kDefaultFajr.key);
    CHECK(dawn.note.find(L"Fajr") != std::wstring::npos);
    CHECK(dawn.note.find(L"3:30") != std::wstring::npos);
    CHECK_FALSE(model.Changed());
    REQUIRE(model.UseDemo("demo:shalqar"));
    model.SetTab(Tab::Sound);
    REQUIRE(model.Adjust(-1));
    CHECK(model.Settings().adhan.soundFile.empty());
    CHECK(model.Find("adhanSound")->value == "auto");
}

TEST_CASE("the demo destination is temporary and respects per-prayer choices", "[settings-screen]") {
    auto initial = Defaults();
    initial.adhan.soundFile = "mine.wav";
    initial.adhan.prayerSounds[3] = "asr.wav";
    SettingsModel model(initial);
    model.SetTab(Tab::Demos);
    CHECK(model.Find("demoTarget")->display == L"Shared voice");
    REQUIRE(model.Adjust(1));
    CHECK(model.Find("demoTarget")->display == L"Fajr");
    CHECK_FALSE(model.Changed());
    CHECK(model.Settings() == initial);
    CHECK_FALSE(model.UseDemo("demo:missing"));

    const auto& demo = di::notify::kDemoSounds.back();
    REQUIRE(model.UseDemo(demo.key));
    CHECK(model.Find(demo.key)->value == "selected");
    CHECK(model.Find("sound0")->note.find(demo.title) != std::wstring::npos);
    CHECK(model.Settings().adhan.soundFile == "mine.wav");
    CHECK(model.Settings().adhan.prayerSounds[0] == demo.key);
    REQUIRE(model.Adjust(-1));
    CHECK(model.Find(demo.key)->value.empty());
    for (const auto& voice : di::notify::kDemoSounds) {
        REQUIRE(model.UseDemo(voice.key));
        CHECK(model.Settings().adhan.soundFile == voice.key);
        CHECK(model.Settings().adhan.prayerSounds[0] == demo.key);
        CHECK(model.Settings().adhan.prayerSounds[3] == "asr.wav");
    }
    model.SetTab(Tab::Sound);
    REQUIRE(model.Adjust(-1));
    CHECK(model.Settings().adhan.soundFile.empty());
    CHECK(model.Settings().adhan.prayerSounds[0] == demo.key);
}
