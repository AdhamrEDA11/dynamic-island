#include <catch2/catch.hpp>

#include <string>

#include "ui/SettingsModel.h"

using di::config::Defaults;
using di::ui::RowKind;
using di::ui::SettingsModel;

TEST_CASE("the settings screen starts on the first real row", "[settings-screen]") {
    SettingsModel model(Defaults());

    REQUIRE(model.Focus() >= 0);
    const di::ui::Row& first = model.Rows()[static_cast<std::size_t>(model.Focus())];
    CHECK(first.id == "skin");
    CHECK_FALSE(model.Changed());

    // Every section heading is there and none of them can be focused.
    int sections = 0;
    for (const di::ui::Row& row : model.Rows()) {
        if (row.kind == RowKind::Section) {
            ++sections;
            CHECK_FALSE(row.focusable);
        }
    }
    CHECK(sections == 4);
}

TEST_CASE("focus moves by one and stops at the ends", "[settings-screen]") {
    SettingsModel model(Defaults());
    const int start = model.Focus();

    CHECK(model.MoveFocus(1));
    CHECK(model.Focus() == start + 1);
    CHECK(model.MoveFocus(-1));
    CHECK(model.Focus() == start);

    // Up from the first row does nothing rather than wrapping to the bottom.
    CHECK_FALSE(model.MoveFocus(-1));
    CHECK(model.Focus() == start);

    model.FocusFirst();
    CHECK(model.Focus() == start);
}

TEST_CASE("focus never lands on a heading", "[settings-screen]") {
    SettingsModel model(Defaults());
    const int rows = static_cast<int>(model.Rows().size());

    model.FocusFirst();
    for (int step = 0; step < rows; ++step) {
        const di::ui::Row& row = model.Rows()[static_cast<std::size_t>(model.Focus())];
        CHECK(row.kind != RowKind::Section);
        if (!model.MoveFocus(1)) {
            break;
        }
    }
}

TEST_CASE("picking a surface writes it to the settings", "[settings-screen]") {
    SettingsModel model(Defaults());
    const di::ui::Row* skin = model.Find("skin");
    REQUIRE(skin != nullptr);
    CHECK(skin->options.size() == 5);

    while (model.Rows()[static_cast<std::size_t>(model.Focus())].id != "skin") {
        REQUIRE(model.MoveFocus(1));
    }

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
    const di::ui::Row* method = model.Find("method");
    REQUIRE(method != nullptr);
    CHECK(method->options.size() == 7);
    CHECK(method->value == "egyptian");

    model.FocusFirst();
    while (model.Rows()[static_cast<std::size_t>(model.Focus())].id != "method") {
        REQUIRE(model.MoveFocus(1));
    }
    CHECK(model.Adjust(1));
    CHECK(model.Settings().prayer.method == model.Find("method")->value);
    CHECK(model.Settings().prayer.method != "egyptian");
}

TEST_CASE("a switch flips once per press", "[settings-screen]") {
    SettingsModel model(Defaults());
    const bool wasLight = model.Settings().theme.light;

    model.FocusFirst();
    while (model.Rows()[static_cast<std::size_t>(model.Focus())].id != "surface") {
        REQUIRE(model.MoveFocus(1));
    }
    CHECK(model.Adjust(1));
    CHECK(model.Settings().theme.light == !wasLight);
    CHECK(model.Find("surface")->value == (wasLight ? "dark" : "light"));
    CHECK(model.Adjust(-1));
    CHECK(model.Settings().theme.light == wasLight);
}

TEST_CASE("a switch for one prayer leaves the others alone", "[settings-screen]") {
    SettingsModel model(Defaults());
    const auto before = model.Settings().adhan.perPrayer;

    model.FocusFirst();
    while (model.Rows()[static_cast<std::size_t>(model.Focus())].id != "prayer2") {
        REQUIRE(model.MoveFocus(1));
    }
    CHECK(model.Adjust(1));

    const auto after = model.Settings().adhan.perPrayer;
    CHECK(after[2] == !before[2]);
    CHECK(after[0] == before[0]);
    CHECK(after[5] == before[5]);
}

TEST_CASE("numbers stop at their limits instead of running away", "[settings-screen]") {
    SettingsModel model(Defaults());
    model.FocusFirst();
    while (model.Rows()[static_cast<std::size_t>(model.Focus())].id != "volume") {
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
    model.FocusFirst();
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
    CHECK(model.Settings().theme.accentHue < 0.0);  // the Windows accent until picked

    model.FocusFirst();
    while (model.Rows()[static_cast<std::size_t>(model.Focus())].id != "accent") {
        REQUIRE(model.MoveFocus(1));
    }

    CHECK(model.Adjust(1));
    CHECK(model.Settings().theme.accentHue >= 0.0);
    CHECK(model.Find("accent")->value != "system");

    // The wheel comes back round to the system colour on its own.
    bool backToSystem = false;
    for (int step = 0; step < 200 && !backToSystem; ++step) {
        model.Adjust(1);
        backToSystem = model.Settings().theme.accentHue < 0.0;
    }
    CHECK(backToSystem);
    CHECK(model.Find("accent")->value == "system");

    // And one step past it starts the hues again from the top.
    CHECK(model.Adjust(1));
    CHECK(model.Settings().theme.accentHue >= 0.0);
}

TEST_CASE("quiet hours cross midnight", "[settings-screen]") {
    SettingsModel model(Defaults());
    model.FocusFirst();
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

TEST_CASE("buttons and headings have nothing to adjust", "[settings-screen]") {
    SettingsModel model(Defaults());
    model.FocusFirst();
    while (model.Rows()[static_cast<std::size_t>(model.Focus())].id != "resetPosition") {
        REQUIRE(model.MoveFocus(1));
    }
    CHECK_FALSE(model.Adjust(1));
    CHECK_FALSE(model.Adjust(-1));
    CHECK_FALSE(model.Changed());
}

TEST_CASE("every row shows words, not the key from the file", "[settings-screen]") {
    SettingsModel model(Defaults());

    // The value is the stable key the settings file holds; the display is what a
    // person reads. They differ for every choice that has a name.
    CHECK(model.Find("skin")->value == "midnight");
    CHECK(model.Find("skin")->display == L"Midnight");
    CHECK(model.Find("method")->value == "egyptian");
    CHECK_FALSE(model.Find("method")->display.empty());
    CHECK(model.Find("method")->display != L"egyptian");
    CHECK(model.Find("asr")->display == L"Standard");
    CHECK(model.Find("surface")->display == L"Off");
    CHECK(model.Find("accent")->display == L"Windows accent");
    CHECK(model.Find("resetPosition")->display == L"Reset");

    // And the display follows the value when it changes.
    model.FocusFirst();
    CHECK(model.Adjust(1));
    CHECK(model.Find("skin")->value == "graphite");
    CHECK(model.Find("skin")->display == L"Graphite");
}
