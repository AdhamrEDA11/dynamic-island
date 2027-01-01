#include <catch2/catch.hpp>

#include <algorithm>
#include <cmath>

#include "ui/SettingsView.h"
#include "ui/Layout.h"

using di::config::Defaults;
using di::ui::ComputeSettingsLayout;
using di::ui::HitTestSettings;
using di::ui::Point;
using di::ui::Rect;
using di::ui::RowKind;
using di::ui::SettingsModel;
using di::ui::Tab;
namespace settings = di::ui::settings;

namespace {

SettingsModel MakeModel() { return SettingsModel(Defaults()); }

Rect Window() { return Rect{0.0f, 0.0f, settings::kWidth, settings::kHeight}; }

int RowIndex(const SettingsModel& model, const std::string& id) {
    for (std::size_t index = 0; index < model.Rows().size(); ++index) {
        if (model.Rows()[index].id == id) {
            return static_cast<int>(index);
        }
    }
    return -1;
}

// Where a model row sits in the page's own list, which is what the layout
// stores.
std::size_t Position(const di::ui::SettingsLayout& layout, int modelRow) {
    const auto it = std::find(layout.rowIndices.begin(), layout.rowIndices.end(), modelRow);
    return it == layout.rowIndices.end() ? layout.rowIndices.size()
                                         : static_cast<std::size_t>(it - layout.rowIndices.begin());
}

}  // namespace

TEST_CASE("the tabs sit across the top and mark the page on screen", "[settings-view]") {
    SettingsModel model = MakeModel();
    const di::ui::SettingsLayout layout = ComputeSettingsLayout(model, Window(), 0.0f);

    REQUIRE(layout.tabs.size() == di::ui::kTabCount);
    for (std::size_t index = 1; index < layout.tabs.size(); ++index) {
        CHECK(layout.tabs[index].left == Approx(layout.tabs[index - 1].right));
        CHECK(layout.tabs[index].Height() == Approx(layout.tabs[index - 1].Height()));
    }
    CHECK(layout.tabs.front().top > layout.close.top);

    // The bar sits under the page that is showing, and moves with it.
    CHECK(layout.tabIndicator.CenterX() == Approx(layout.tabs[0].CenterX()));
    model.SetTab(Tab::Adhan);
    const di::ui::SettingsLayout moved = ComputeSettingsLayout(model, Window(), 0.0f);
    CHECK(moved.tabIndicator.CenterX() == Approx(moved.tabs[2].CenterX()));

    // A click on a tab is a click on that page.
    const di::ui::SettingsHit hit = HitTestSettings(
        layout, Point{layout.tabs[1].CenterX(), layout.tabs[1].CenterY()});
    CHECK(hit.tab == 1);
    CHECK(hit.row == -1);
}

TEST_CASE("each page is as tall as its own rows, and never scrolls", "[settings-view]") {
    SettingsModel model = MakeModel();
    for (int index = 0; index < di::ui::kTabCount; ++index) {
        model.SetTab(static_cast<Tab>(index));
        const Rect window{0.0f, 0.0f, settings::kWidth, di::ui::SettingsHeightFor(model)};
        const di::ui::SettingsLayout layout = ComputeSettingsLayout(model, window, 0.0f);
        CHECK(layout.maxScroll == Approx(0.0f));
        CHECK_FALSE(layout.showScrollbar);
        CHECK(layout.contentHeight <= layout.viewport.Height());

        // The last row ends at the bottom padding, so the page is not taller
        // than the rows it holds.
        CHECK(layout.rows.back().bottom <= layout.viewport.bottom + 0.01f);
        CHECK(layout.viewport.bottom <= window.bottom - settings::kPadding + 0.01f);
    }
}

TEST_CASE("scaled settings keep their last control reachable within the bitmap budget",
          "[settings-view][memory]") {
    SettingsModel model = MakeModel();
    constexpr float padding = 22;
    for (unsigned dpi : {96u, 120u, 144u, 168u, 192u}) {
        for (int index = 0; index < di::ui::kTabCount; ++index) {
            CAPTURE(dpi, index);
            model.SetTab(static_cast<Tab>(index));
            const float full = di::ui::SettingsHeightFor(model);
            const auto h = di::ui::SettingsViewportHeight(full, 200, padding, dpi, 2160);
            REQUIRE(h >= 200);
            CHECK(h <= full);
            if (dpi == 96) CHECK(h == full);
            const float scale = static_cast<float>(dpi) / 96;
            CHECK(std::lround((settings::kWidth + 2 * padding) * scale) *
                  std::lround((h + 2 * padding) * scale) <= di::ui::kSurfacePixels);
            const Rect bounds{0, 0, settings::kWidth, h};
            auto layout = ComputeSettingsLayout(model, bounds, 0);
            REQUIRE_FALSE(layout.rows.empty());
            const auto offset = di::ui::RevealRow(0, layout, layout.rowIndices.back());
            layout = ComputeSettingsLayout(model, bounds, offset);
            CHECK(layout.rows.back().bottom <= layout.viewport.bottom + 0.001f);
            CHECK(layout.rows.back().top >= layout.viewport.top - 0.001f);
            CHECK(layout.showScrollbar == (h < full));
        }
    }
    CHECK(di::ui::SettingsViewportHeight(774, 200, padding, 96, 370) == 358);
    CHECK(di::ui::SettingsViewportHeight(414, 310, padding, 192, 400) == 310);
}

TEST_CASE("the rows stack without gaps and stay on the grid", "[settings-view]") {
    SettingsModel model = MakeModel();
    model.SetTab(Tab::Adhan);
    // Each page is as tall as its own rows, so the Adhan page - the longest one -
    // is taller than the nominal settings height.
    const Rect window{0.0f, 0.0f, settings::kWidth, di::ui::SettingsHeightFor(model)};
    const di::ui::SettingsLayout layout = ComputeSettingsLayout(model, window, 0.0f);

    REQUIRE(layout.rows.size() == model.TabRows().size());
    CHECK(layout.rows.front().top == Approx(layout.viewport.top));
    for (std::size_t index = 1; index < layout.rows.size(); ++index) {
        CHECK(layout.rows[index].top == Approx(layout.rows[index - 1].bottom));
    }
    for (const di::ui::Rect& line : layout.rows) {
        CHECK(line.Height() == Approx(settings::kRowHeight));
        CHECK(line.bottom <= layout.viewport.bottom + 0.01f);
    }
}

TEST_CASE("a click finds the row under it", "[settings-view]") {
    SettingsModel model = MakeModel();
    const di::ui::SettingsLayout layout = ComputeSettingsLayout(model, Window(), 0.0f);

    const di::ui::Rect first = layout.rows[0];
    const di::ui::SettingsHit hit =
        HitTestSettings(layout, Point{first.left + 40.0f, first.CenterY()});
    CHECK(hit.row == layout.rowIndices[0]);
    CHECK(model.Rows()[static_cast<std::size_t>(hit.row)].id == "skin");
    CHECK_FALSE(hit.close);
    CHECK(hit.tab == -1);
}

TEST_CASE("the close button is its own target", "[settings-view]") {
    SettingsModel model = MakeModel();
    const di::ui::SettingsLayout layout = ComputeSettingsLayout(model, Window(), 0.0f);

    const di::ui::SettingsHit hit =
        HitTestSettings(layout, Point{layout.close.CenterX(), layout.close.CenterY()});
    CHECK(hit.close);
    CHECK(hit.row == -1);
    CHECK(hit.tab == -1);
}

TEST_CASE("a switch is a target inside its row", "[settings-view]") {
    SettingsModel model = MakeModel();
    const di::ui::SettingsLayout layout = ComputeSettingsLayout(model, Window(), 0.0f);

    const int surface = RowIndex(model, "surface");
    const std::size_t position = Position(layout, surface);
    REQUIRE(position < layout.rows.size());

    const di::ui::Rect control = layout.controls[position];
    const di::ui::SettingsHit onSwitch =
        HitTestSettings(layout, Point{control.CenterX(), control.CenterY()});
    CHECK(onSwitch.row == surface);
    CHECK(onSwitch.onControl);

    const di::ui::SettingsHit onLabel = HitTestSettings(
        layout, Point{layout.rows[position].left + 20.0f, layout.rows[position].CenterY()});
    CHECK(onLabel.row == surface);
    CHECK_FALSE(onLabel.onControl);
}

TEST_CASE("a prayer row has a switch and two buttons", "[settings-view]") {
    SettingsModel model = MakeModel();
    model.SetTab(Tab::Adhan);
    const di::ui::SettingsLayout layout = ComputeSettingsLayout(model, Window(), 0.0f);

    const int fajr = RowIndex(model, "prayer0");
    const std::size_t position = Position(layout, fajr);
    REQUIRE(position < layout.rows.size());

    const di::ui::Rect toggle = layout.controls[position];
    const di::ui::Rect plus = layout.tertiary[position];
    const di::ui::Rect minus = layout.secondary[position];

    CHECK(minus.right < plus.left);
    CHECK(plus.right < toggle.left);

    CHECK(HitTestSettings(layout, Point{toggle.CenterX(), toggle.CenterY()}).onControl);
    CHECK(HitTestSettings(layout, Point{plus.CenterX(), plus.CenterY()}).onTertiary);
    CHECK(HitTestSettings(layout, Point{minus.CenterX(), minus.CenterY()}).onSecondary);

    // The three targets do three different things.
    const di::ui::SettingsClickStep onSwitch =
        di::ui::StepForClick(model, layout, Point{toggle.CenterX(), toggle.CenterY()});
    CHECK(onSwitch.togglePrayer);
    CHECK(onSwitch.adjust == 0);

    const di::ui::SettingsClickStep onPlus =
        di::ui::StepForClick(model, layout, Point{plus.CenterX(), plus.CenterY()});
    CHECK(onPlus.adjust == 1);
    CHECK_FALSE(onPlus.togglePrayer);
}

TEST_CASE("the accent slider reads left to right", "[settings-view]") {
    SettingsModel model = MakeModel();
    const di::ui::SettingsLayout layout = ComputeSettingsLayout(model, Window(), 0.0f);

    const std::size_t position = Position(layout, RowIndex(model, "accent"));
    REQUIRE(position < layout.rows.size());
    const di::ui::Rect track = layout.controls[position];

    CHECK(HitTestSettings(layout, Point{track.left + 1.0f, track.CenterY()})
              .fraction == Approx(0.0f).margin(0.02));
    CHECK(HitTestSettings(layout, Point{track.CenterX(), track.CenterY()})
              .fraction == Approx(0.5f).margin(0.02));
    CHECK(HitTestSettings(layout, Point{track.right - 1.0f, track.CenterY()})
              .fraction == Approx(1.0f).margin(0.02));

    // The slider ends where the values end, not at the shape's edge.
    CHECK(track.right == Approx(layout.rows[position].right));
    CHECK(track.right - track.left == Approx(settings::kSliderWidth));
}

TEST_CASE("clicks outside the list land on nothing", "[settings-view]") {
    SettingsModel model = MakeModel();
    const di::ui::SettingsLayout layout = ComputeSettingsLayout(model, Window(), 0.0f);

    const di::ui::SettingsHit header =
        HitTestSettings(layout, Point{layout.viewport.left + 30.0f, 6.0f});
    CHECK(header.row == -1);
    CHECK_FALSE(header.close);
    CHECK(header.tab == -1);

    // Under the last row of a short page there is nothing to press.
    const di::ui::SettingsHit empty =
        HitTestSettings(layout, Point{layout.viewport.CenterX(), layout.viewport.bottom - 2.0f});
    CHECK(empty.row == -1);
}

TEST_CASE("a sound row offers Auto once it holds a file", "[settings-view]") {
    SettingsModel plain = MakeModel();
    plain.SetTab(Tab::Sound);
    const di::ui::SettingsLayout plainLayout = ComputeSettingsLayout(plain, Window(), 0.0f);
    const std::size_t emptyPosition = Position(plainLayout, RowIndex(plain, "adhanSound"));
    REQUIRE(emptyPosition < plainLayout.rows.size());
    // Nothing chosen, so the slot beside Choose is held but empty: the file name
    // column then keeps the same width on every row of the page.
    CHECK(plainLayout.secondary[emptyPosition].Width() == Approx(di::ui::settings::kResetWidth));

    // Pressing the empty slot changes nothing.
    const di::ui::SettingsClickStep emptyStep =
        di::ui::StepForClick(plain, plainLayout,
                             Point{plainLayout.secondary[emptyPosition].CenterX(),
                                   plainLayout.secondary[emptyPosition].CenterY()});
    CHECK_FALSE(emptyStep.reset);
    CHECK_FALSE(emptyStep.activate);

    di::config::Settings chosen = Defaults();
    chosen.adhan.soundFile = "C:\\Users\\adhas\\Music\\adhan.mp3";
    SettingsModel withFile(chosen);
    withFile.SetTab(Tab::Sound);
    const di::ui::SettingsLayout layout = ComputeSettingsLayout(withFile, Window(), 0.0f);
    const std::size_t position = Position(layout, RowIndex(withFile, "adhanSound"));
    REQUIRE(position < layout.rows.size());
    REQUIRE(layout.secondary[position].Width() > 0.0f);

    // The Auto button sits beside Choose, inside the same row, in the slot the
    // automatic row already holds open.
    CHECK(layout.secondary[position].right <= layout.controls[position].left);
    CHECK(layout.secondary[position].left >= layout.values[position].left);
    CHECK(layout.secondary[position].left == Approx(plainLayout.secondary[emptyPosition].left));

    // The name has a column of its own under the buttons: the row is a line
    // taller for it, and the column starts and ends in the same place whether or
    // not a file is chosen.
    const di::ui::Rect& note = layout.notes[position];
    CHECK(layout.rows[position].Height() == Approx(di::ui::settings::kNoteRowHeight));
    CHECK(note.top >= layout.controls[position].bottom);
    CHECK(note.left == Approx(plainLayout.notes[emptyPosition].left));
    CHECK(note.Width() == Approx(plainLayout.notes[emptyPosition].Width()));
    // Wide enough for a file's name, not the sliver left between a label and a
    // button.
    CHECK(note.Width() > 300.0f);

    const di::ui::SettingsClickStep step =
        di::ui::StepForClick(withFile, layout,
                             Point{layout.secondary[position].CenterX(),
                                   layout.secondary[position].CenterY()});
    CHECK(step.reset);
    CHECK_FALSE(step.activate);
    CHECK(step.focus == RowIndex(withFile, "adhanSound"));
}

TEST_CASE("every sound row gives its name the same column", "[settings-view]") {
    SettingsModel model = MakeModel();
    model.SetTab(Tab::Sound);
    const di::ui::SettingsLayout layout =
        ComputeSettingsLayout(model, Window(), 0.0f);

    const std::size_t first = Position(layout, RowIndex(model, "adhanSound"));
    REQUIRE(first < layout.rows.size());
    const di::ui::Rect column = layout.notes[first];
    REQUIRE(column.Width() > 0.0f);

    int soundRows = 0;
    for (std::size_t position = 0; position < layout.rows.size(); ++position) {
        const di::ui::Row& row = model.Rows()[static_cast<std::size_t>(layout.rowIndices[position])];
        if (row.note.empty()) {
            // Every other row keeps the usual single-line height.
            CHECK(layout.rows[position].Height() == Approx(di::ui::settings::kRowHeight));
            continue;
        }
        ++soundRows;
        CHECK(layout.rows[position].Height() == Approx(di::ui::settings::kNoteRowHeight));
        CHECK(layout.notes[position].left == Approx(column.left));
        CHECK(layout.notes[position].right == Approx(column.right));
    }
    CHECK(soundRows == 7);
}

TEST_CASE("the keyboard reaches every row", "[settings-view]") {
    CHECK(di::ui::StepForKey(di::ui::SettingsKey::Down).moveFocus == 1);
    CHECK(di::ui::StepForKey(di::ui::SettingsKey::Up).moveFocus == -1);
    CHECK(di::ui::StepForKey(di::ui::SettingsKey::Left).adjust == -1);
    CHECK(di::ui::StepForKey(di::ui::SettingsKey::Right).adjust == 1);
    CHECK(di::ui::StepForKey(di::ui::SettingsKey::Close).close);
    CHECK_FALSE(di::ui::StepForKey(di::ui::SettingsKey::Unknown).handled);
    CHECK(di::ui::StepForKey(di::ui::SettingsKey::PageDown).scrollBy > 0.0f);
    CHECK(di::ui::StepForKey(di::ui::SettingsKey::PageUp).scrollBy < 0.0f);
}

TEST_CASE("a click presses what it lands on", "[settings-view]") {
    SettingsModel model = MakeModel();
    const di::ui::SettingsLayout layout = ComputeSettingsLayout(model, Window(), 0.0f);

    const di::ui::SettingsClickStep close =
        di::ui::StepForClick(model, layout, Point{layout.close.CenterX(), layout.close.CenterY()});
    CHECK(close.close);
    CHECK(close.handled);

    const int surface = RowIndex(model, "surface");
    const std::size_t position = Position(layout, surface);
    const di::ui::Rect toggle = layout.controls[position];
    const di::ui::SettingsClickStep onSwitch =
        di::ui::StepForClick(model, layout, Point{toggle.CenterX(), toggle.CenterY()});
    CHECK(onSwitch.focus == surface);
    CHECK(onSwitch.adjust == 1);
    CHECK_FALSE(onSwitch.activate);

    // The look page has no button and no prayer row: an empty space is nothing.
    const di::ui::SettingsClickStep nothing = di::ui::StepForClick(
        model, layout, Point{layout.viewport.CenterX(), layout.viewport.bottom - 2.0f});
    CHECK_FALSE(nothing.handled);
    CHECK(nothing.focus == -1);
}

TEST_CASE("every row and every page has words to show", "[settings-view]") {
    SettingsModel model = MakeModel();
    for (const di::ui::Row& row : model.Rows()) {
        CHECK_FALSE(std::wstring(di::ui::RowLabel(row.id)).empty());
    }
    for (int index = 0; index < di::ui::kTabCount; ++index) {
        CHECK_FALSE(std::wstring(di::ui::TabTitle(static_cast<Tab>(index))).empty());
    }
}

TEST_CASE("pointer adjustments focus the clicked row and ignore disabled rows", "[settings-view]") {
    SettingsModel model = MakeModel();
    model.SetTab(Tab::Adhan);
    const auto layout = ComputeSettingsLayout(model, Window(), 0.0f);
    const int volume = RowIndex(model, "volume");
    const Rect minus = layout.secondary[Position(layout, volume)];
    const auto step = di::ui::StepForClick(model, layout, {minus.CenterX(), minus.CenterY()});
    REQUIRE(step.focus == volume);
    REQUIRE(model.FocusRow(step.focus));
    REQUIRE(model.Adjust(step.adjust));
    CHECK(model.Settings().adhan.volume == 95);
    CHECK(model.Settings().adhan.enabled);

    const int quiet = RowIndex(model, "quietStart");
    CHECK_FALSE(model.FocusRow(quiet));
    CHECK_FALSE(model.FocusRow(RowIndex(model, "skin")));
    CHECK_FALSE(model.FocusRow(-1));
    CHECK(model.Focus() == volume);
    const auto full = ComputeSettingsLayout(
        model, {0, 0, settings::kWidth, di::ui::SettingsHeightFor(model)}, 0);
    const Rect plus = full.controls[Position(full, quiet)];
    CHECK_FALSE(di::ui::StepForClick(model, full, {plus.CenterX(), plus.CenterY()}).handled);
}

TEST_CASE("short screens keep keyboard focus visible on later tabs", "[settings-view]") {
    SettingsModel model = MakeModel();
    model.SetTab(Tab::Sound);
    const Rect small{22, 22, 406, 288};
    auto layout = ComputeSettingsLayout(model, small, 0);
    REQUIRE(layout.showScrollbar);
    REQUIRE(model.MoveFocus(di::ui::StepForKey(di::ui::SettingsKey::End).moveFocus));
    CHECK(model.Focus() == layout.rowIndices.back());
    const float end = di::ui::RevealRow(0, layout, model.Focus());
    layout = ComputeSettingsLayout(model, small, end);
    CHECK(layout.rows.back().bottom == Approx(layout.viewport.bottom));
    CHECK_FALSE(HitTestSettings(layout, {layout.rows[0].CenterX(), layout.rows[0].CenterY()}).row >= 0);
    REQUIRE(model.MoveFocus(di::ui::StepForKey(di::ui::SettingsKey::Home).moveFocus));
    CHECK(model.Focus() == layout.rowIndices.front());
    CHECK(di::ui::RevealRow(end, layout, model.Focus()) == Approx(0));
}

TEST_CASE("manual scrolling keeps keyboard actions on visible settings", "[settings-view]") {
    SettingsModel model = MakeModel();
    model.SetTab(Tab::Sound);
    const Rect small{22, 22, 406, 288};
    const auto top = ComputeSettingsLayout(model, small, 0);
    const int first = model.Focus();
    REQUIRE(top.maxScroll > 0);
    const auto bottom = ComputeSettingsLayout(model, small, top.maxScroll);
    di::ui::FocusAfterScroll(model, bottom);
    CHECK(model.Focus() != first);
    const auto& row = bottom.rows[Position(bottom, model.Focus())];
    CHECK(row.top >= bottom.viewport.top);
    CHECK(row.bottom <= bottom.viewport.bottom);
    REQUIRE(model.FocusRow(bottom.rowIndices.back()));
    di::ui::FocusAfterScroll(model, bottom);
    CHECK(model.Focus() == bottom.rowIndices.back());
    di::ui::FocusAfterScroll(model, top);
    CHECK(di::ui::RevealRow(0, top, model.Focus()) == 0);
    CHECK(model.Settings() == Defaults());
}

TEST_CASE("scrolling skips disabled settings even when they fill the screen", "[settings-view]") {
    auto settings = Defaults();
    settings.adhan.enabled = false;
    SettingsModel model(settings);
    model.SetTab(Tab::Adhan);
    const Rect small{0, 0, 384, 238};
    const auto disabled = ComputeSettingsLayout(model, small, 80);
    di::ui::FocusAfterScroll(model, disabled);
    CHECK(model.Focus() == RowIndex(model, "adhanEnabled"));
    CHECK(di::ui::RevealRow(80, disabled, model.Focus()) == 0);
    const auto partial = ComputeSettingsLayout(model, small, 220);
    di::ui::FocusAfterScroll(model, partial);
    CHECK(model.Focus() == RowIndex(model, "playSound"));
    CHECK(model.Settings() == settings);
}

TEST_CASE("playing a demo or sound is independent of assigning it", "[settings-view]") {
    SettingsModel model = MakeModel();
    for (const auto tab : {Tab::Sound, Tab::Demos}) {
        model.SetTab(tab);
        const auto layout = ComputeSettingsLayout(model, Window(), 0.0f);
        for (std::size_t i = 0; i < layout.rows.size(); ++i) {
            const auto& row = model.Rows()[static_cast<std::size_t>(layout.rowIndices[i])];
            if (row.note.empty()) {
                continue;
            }
            const auto& play = tab == Tab::Demos ? layout.secondary[i] : layout.tertiary[i];
            const auto& use = layout.controls[i];
            CHECK(play.right < use.left);
            const auto press = di::ui::StepForClick(model, layout, {play.CenterX(), play.CenterY()});
            CHECK(press.preview);
            CHECK_FALSE(press.activate);
            CHECK_FALSE(press.reset);
            const auto choice = di::ui::StepForClick(model, layout, {use.CenterX(), use.CenterY()});
            CHECK(choice.activate);
            CHECK_FALSE(choice.preview);
        }
    }
    CHECK(model.Settings() == Defaults());
}
