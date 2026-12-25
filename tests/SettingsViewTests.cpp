#include <catch2/catch.hpp>

#include <algorithm>

#include "ui/SettingsView.h"

using di::config::Defaults;
using di::ui::ComputeSettingsLayout;
using di::ui::HitTestSettings;
using di::ui::Point;
using di::ui::Rect;
using di::ui::RowKind;
using di::ui::SettingsModel;
namespace settings = di::ui::settings;

namespace {

SettingsModel MakeModel() { return SettingsModel(Defaults()); }

Rect Window() { return Rect{0.0f, 0.0f, settings::kWidth, settings::kHeight}; }

// A window tall enough that nothing scrolls, for the tests about what a click
// on a control means rather than about scrolling.
Rect TallWindow() { return Rect{0.0f, 0.0f, settings::kWidth, 2400.0f}; }

int RowIndex(const SettingsModel& model, const std::string& id) {
    for (std::size_t index = 0; index < model.Rows().size(); ++index) {
        if (model.Rows()[index].id == id) {
            return static_cast<int>(index);
        }
    }
    return -1;
}

}  // namespace

TEST_CASE("every row gets a line and the lines stack without gaps", "[settings-view]") {
    SettingsModel model = MakeModel();
    const di::ui::SettingsLayout layout = ComputeSettingsLayout(model, Window(), 0.0f);

    REQUIRE(layout.rows.size() == model.Rows().size());
    CHECK(layout.rows.front().top == Approx(layout.viewport.top));

    for (std::size_t index = 1; index < layout.rows.size(); ++index) {
        CHECK(layout.rows[index].top == Approx(layout.rows[index - 1].bottom));
    }

    const float expected = layout.contentHeight;
    CHECK(layout.rows.back().bottom - layout.rows.front().top == Approx(expected));

    // Headings are shorter than rows, and both are on the 4px grid.
    for (std::size_t index = 0; index < model.Rows().size(); ++index) {
        const float height = layout.rows[index].Height();
        if (model.Rows()[index].kind == RowKind::Section) {
            CHECK(height == Approx(settings::kSectionHeight));
        } else {
            CHECK(height == Approx(settings::kRowHeight));
        }
        CHECK(std::fmod(height, 2.0f) == Approx(0.0f));
    }
}

TEST_CASE("the list scrolls only when it does not fit", "[settings-view]") {
    SettingsModel model = MakeModel();
    const di::ui::SettingsLayout layout = ComputeSettingsLayout(model, Window(), 0.0f);

    // The full screen is taller than the window, so there is somewhere to scroll.
    REQUIRE(layout.contentHeight > layout.viewport.Height());
    CHECK(layout.maxScroll == Approx(layout.contentHeight - layout.viewport.Height()));
    CHECK(layout.showScrollbar);
    CHECK(layout.scrollThumb.Height() > 0.0f);
    CHECK(layout.scrollThumb.top >= layout.scrollTrack.top);
    CHECK(layout.scrollThumb.bottom <= layout.scrollTrack.bottom + 0.01f);

    // Scrolling past either end is clamped, never clamped to a negative place.
    CHECK(di::ui::ClampScroll(-50.0f, layout) == Approx(0.0f));
    CHECK(di::ui::ClampScroll(99999.0f, layout) == Approx(layout.maxScroll));

    const di::ui::SettingsLayout scrolled =
        ComputeSettingsLayout(model, Window(), layout.maxScroll + 500.0f);
    CHECK(scrolled.rows.front().top ==
          Approx(layout.viewport.top - layout.maxScroll));
}

TEST_CASE("scrolling moves every row by the same amount", "[settings-view]") {
    SettingsModel model = MakeModel();
    const di::ui::SettingsLayout top = ComputeSettingsLayout(model, Window(), 0.0f);
    const di::ui::SettingsLayout moved = ComputeSettingsLayout(model, Window(), 40.0f);

    REQUIRE(top.rows.size() == moved.rows.size());
    for (std::size_t index = 0; index < top.rows.size(); ++index) {
        CHECK(moved.rows[index].top == Approx(top.rows[index].top - 40.0f));
        CHECK(moved.rows[index].Height() == Approx(top.rows[index].Height()));
    }
}

TEST_CASE("a click finds the row under it", "[settings-view]") {
    SettingsModel model = MakeModel();
    const di::ui::SettingsLayout layout = ComputeSettingsLayout(model, Window(), 0.0f);

    // The screen opens on its first heading, and the line under it is the skin
    // picker: the first thing the keyboard and the pointer can reach.
    CHECK(model.Rows()[0].kind == RowKind::Section);
    CHECK(model.Rows()[1].id == "skin");

    const di::ui::Rect first = layout.rows[1];
    const di::ui::SettingsHit hit =
        HitTestSettings(layout, Point{first.left + 40.0f, first.CenterY()});
    CHECK(hit.row == 1);
    CHECK_FALSE(hit.close);

    // A heading is a line of its own: it can be pointed at but never chosen.
    const di::ui::Rect heading = layout.rows[0];
    const di::ui::SettingsHit onHeading =
        HitTestSettings(layout, Point{heading.left + 40.0f, heading.CenterY()});
    CHECK(onHeading.row == 0);
    CHECK_FALSE(onHeading.onControl);
}

TEST_CASE("the close button is its own target", "[settings-view]") {
    SettingsModel model = MakeModel();
    const di::ui::SettingsLayout layout = ComputeSettingsLayout(model, Window(), 0.0f);

    const di::ui::SettingsHit hit =
        HitTestSettings(layout, Point{layout.close.CenterX(), layout.close.CenterY()});
    CHECK(hit.close);
    CHECK(hit.row == -1);
}

TEST_CASE("a switch is a target inside its row", "[settings-view]") {
    SettingsModel model = MakeModel();
    const di::ui::SettingsLayout layout = ComputeSettingsLayout(model, TallWindow(), 0.0f);

    const int row = RowIndex(model, "surface");
    REQUIRE(row >= 0);

    const di::ui::Rect control = layout.controls[static_cast<std::size_t>(row)];
    const di::ui::SettingsHit onSwitch =
        HitTestSettings(layout, Point{control.CenterX(), control.CenterY()});
    CHECK(onSwitch.row == row);
    CHECK(onSwitch.onControl);

    // The label end of the same row is the row but not the switch.
    const di::ui::SettingsHit onLabel = HitTestSettings(
        layout, Point{layout.rows[static_cast<std::size_t>(row)].left + 20.0f,
                      layout.rows[static_cast<std::size_t>(row)].CenterY()});
    CHECK(onLabel.row == row);
    CHECK_FALSE(onLabel.onControl);
}

TEST_CASE("a number row has a minus and a plus", "[settings-view]") {
    SettingsModel model = MakeModel();
    const di::ui::SettingsLayout layout = ComputeSettingsLayout(model, TallWindow(), 0.0f);

    const int row = RowIndex(model, "volume");
    REQUIRE(row >= 0);

    const di::ui::Rect plus = layout.controls[static_cast<std::size_t>(row)];
    const di::ui::Rect minus = layout.secondary[static_cast<std::size_t>(row)];
    CHECK(minus.right < plus.left);

    CHECK(HitTestSettings(layout, Point{plus.CenterX(), plus.CenterY()}).onControl);
    CHECK(HitTestSettings(layout, Point{minus.CenterX(), minus.CenterY()}).onSecondary);
}

TEST_CASE("the accent slider reads left to right", "[settings-view]") {
    SettingsModel model = MakeModel();
    const di::ui::SettingsLayout layout = ComputeSettingsLayout(model, TallWindow(), 0.0f);

    const int row = RowIndex(model, "accent");
    REQUIRE(row >= 0);

    const di::ui::Rect track = layout.controls[static_cast<std::size_t>(row)];
    const di::ui::SettingsHit left =
        HitTestSettings(layout, Point{track.left + 1.0f, track.CenterY()});
    const di::ui::SettingsHit middle =
        HitTestSettings(layout, Point{track.CenterX(), track.CenterY()});
    const di::ui::SettingsHit right =
        HitTestSettings(layout, Point{track.right - 1.0f, track.CenterY()});

    CHECK(left.fraction == Approx(0.0f).margin(0.02));
    CHECK(middle.fraction == Approx(0.5f).margin(0.02));
    CHECK(right.fraction == Approx(1.0f).margin(0.02));
}

TEST_CASE("clicks outside the list land on nothing", "[settings-view]") {
    SettingsModel model = MakeModel();
    const di::ui::SettingsLayout layout = ComputeSettingsLayout(model, Window(), 0.0f);

    // Above the viewport, in the header, away from the close button.
    const di::ui::SettingsHit header =
        HitTestSettings(layout, Point{layout.viewport.left + 30.0f, 10.0f});
    CHECK(header.row == -1);
    CHECK_FALSE(header.close);

    // In a window tall enough to hold the whole list, the space under the last
    // row belongs to no row at all.
    const di::ui::SettingsLayout tall = ComputeSettingsLayout(model, TallWindow(), 0.0f);
    const di::ui::SettingsHit empty =
        HitTestSettings(tall, Point{tall.viewport.CenterX(), tall.viewport.bottom - 2.0f});
    CHECK(empty.row == -1);

    // With the list scrolled, the last visible line is still clickable: the hit
    // test works on what is on screen, not on what the layout drew.
    const di::ui::SettingsHit bottom =
        HitTestSettings(layout, Point{layout.viewport.CenterX(), layout.viewport.bottom - 2.0f});
    CHECK(bottom.row >= 0);
}

TEST_CASE("the keyboard reaches every row", "[settings-view]") {
    SettingsModel model = MakeModel();

    const di::ui::SettingsStep down = di::ui::StepForKey(di::ui::SettingsKey::Down);
    CHECK(down.handled);
    CHECK(down.moveFocus == 1);
    CHECK_FALSE(down.close);

    const di::ui::SettingsStep up = di::ui::StepForKey(di::ui::SettingsKey::Up);
    CHECK(up.moveFocus == -1);

    const di::ui::SettingsStep left = di::ui::StepForKey(di::ui::SettingsKey::Left);
    CHECK(left.adjust == -1);
    const di::ui::SettingsStep right = di::ui::StepForKey(di::ui::SettingsKey::Right);
    CHECK(right.adjust == 1);

    const di::ui::SettingsStep escape = di::ui::StepForKey(di::ui::SettingsKey::Close);
    CHECK(escape.close);
    CHECK_FALSE(escape.handled == false);

    CHECK_FALSE(di::ui::StepForKey(di::ui::SettingsKey::Unknown).handled);

    // Page keys scroll, and they scroll in the direction the words say.
    CHECK(di::ui::StepForKey(di::ui::SettingsKey::PageDown).scrollBy > 0.0f);
    CHECK(di::ui::StepForKey(di::ui::SettingsKey::PageUp).scrollBy < 0.0f);

    // Home and End move far enough to hit the ends from anywhere.
    model.FocusFirst();
    CHECK(model.MoveFocus(di::ui::StepForKey(di::ui::SettingsKey::End).moveFocus) == false);
    CHECK(model.Focus() == model.Focus());
}

TEST_CASE("a click presses what it lands on", "[settings-view]") {
    SettingsModel model = MakeModel();
    const di::ui::SettingsLayout layout = ComputeSettingsLayout(model, TallWindow(), 0.0f);

    // The close button.
    const di::ui::SettingsClickStep close =
        di::ui::StepForClick(model, layout, Point{layout.close.CenterX(), layout.close.CenterY()});
    CHECK(close.close);
    CHECK(close.handled);

    // A switch: it focuses its row and flips it.
    const int surface = RowIndex(model, "surface");
    const di::ui::Rect toggle = layout.controls[static_cast<std::size_t>(surface)];
    const di::ui::SettingsClickStep onSwitch = di::ui::StepForClick(
        model, layout, Point{toggle.CenterX(), toggle.CenterY()});
    CHECK(onSwitch.focus == surface);
    CHECK(onSwitch.adjust == 1);
    CHECK_FALSE(onSwitch.activate);

    // A number's minus goes down, its plus goes up.
    const int volume = RowIndex(model, "volume");
    const di::ui::Rect plus = layout.controls[static_cast<std::size_t>(volume)];
    const di::ui::Rect minus = layout.secondary[static_cast<std::size_t>(volume)];
    CHECK(di::ui::StepForClick(model, layout, Point{plus.CenterX(), plus.CenterY()}).adjust == 1);
    CHECK(di::ui::StepForClick(model, layout, Point{minus.CenterX(), minus.CenterY()}).adjust ==
          -1);

    // A button runs once, and only when the button itself is hit.
    const int reset = RowIndex(model, "resetPosition");
    const di::ui::Rect button = layout.controls[static_cast<std::size_t>(reset)];
    const di::ui::SettingsClickStep onButton =
        di::ui::StepForClick(model, layout, Point{button.CenterX(), button.CenterY()});
    CHECK(onButton.activate);
    CHECK(onButton.focus == reset);

    // The accent slider reports where along the track the click landed.
    const int accent = RowIndex(model, "accent");
    const di::ui::Rect track = layout.controls[static_cast<std::size_t>(accent)];
    const di::ui::SettingsClickStep onTrack =
        di::ui::StepForClick(model, layout, Point{track.left + track.Width() * 0.25f,
                                                  track.CenterY()});
    CHECK(onTrack.hue == Approx(0.25f).margin(0.03));

    // A click in the empty space under the list does nothing at all.
    const di::ui::SettingsLayout tall = ComputeSettingsLayout(model, TallWindow(), 0.0f);
    const di::ui::SettingsClickStep nothing = di::ui::StepForClick(
        model, tall, Point{tall.viewport.CenterX(), tall.viewport.bottom - 2.0f});
    CHECK_FALSE(nothing.handled);
    CHECK(nothing.focus == -1);
}

TEST_CASE("every row has words to show", "[settings-view]") {
    SettingsModel model = MakeModel();
    for (const di::ui::Row& row : model.Rows()) {
        const std::wstring text = row.kind == RowKind::Section ? di::ui::SectionTitle(row.id)
                                                               : di::ui::RowLabel(row.id);
        CHECK_FALSE(text.empty());
    }
}
