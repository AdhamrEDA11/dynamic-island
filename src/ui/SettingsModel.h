#pragma once

#include <string>
#include <vector>

#include "config/Settings.h"

namespace di::ui {

// The screen's pages. Each one is short enough to read without scrolling, which
// is the point: a settings screen is browsed, not paged through. Sound sits next
// to Adhan because that is where it belongs, and it is a page of its own so the
// Adhan page does not grow six rows taller.
enum class Tab {
    Appearance = 0,
    Prayer = 1,
    Adhan = 2,
    Sound = 3,
    Demos = 4,
    App = 5,
};

constexpr int kTabCount = 6;

// One line in the settings screen.
enum class RowKind {
    Section,  // a heading; never focusable
    Choice,   // a value picked from a short list
    Toggle,   // on or off
    Number,   // a value nudged up and down
    Hue,      // the accent, as a position on a colour wheel
    Time,     // hours and minutes
    Action,   // a button that does something once
    Demo,     // preview a recording or assign it to the selected prayer
    Prayer,   // a prayer: a switch for the reminder and its lead time
};

struct Row {
    std::string id;      // stable name; the renderer owns the words it shows
    RowKind kind = RowKind::Section;
    bool focusable = true;
    std::string value;   // the stable value, as the settings file holds it
    std::wstring display;  // the same value in words a person reads
    // Text for the value column when the control carries its own word: the
    // chosen adhan sound sits beside its Choose button this way, so the button
    // says what it does and the row still says what is chosen.
    std::wstring note;
    std::vector<std::string> options;  // Choice rows only, in order
    int soundSlot = -2;  // -1 for all prayers, otherwise a prayer index
    int option = 0;      // Choice rows only
    int number = 0;      // Prayer rows: the minutes before the prayer
    bool enabled = true;  // false when the row is shown but cannot be changed
    int tab = 0;         // which page the row belongs to
};

// The settings screen as data: every row, its current value, and the keyboard.
//
// The window draws and clicks it, but nothing about the choices lives there:
// adjusting a row edits a config::Settings, so what the screen shows and what
// the file gets are the same object. No restart: every change is live.
class SettingsModel {
public:
    explicit SettingsModel(config::Settings settings);

    const config::Settings& Settings() const { return settings_; }
    const std::vector<Row>& Rows() const { return rows_; }

    // The page on screen, and the rows that belong to it, in order.
    Tab CurrentTab() const { return tab_; }
    bool SetTab(Tab tab);
    std::vector<int> TabRows() const;

    // The row the keyboard is on, or -1 when nothing is focusable.
    bool FocusRow(int index);
    bool UseDemo(const std::string& key);
    int Focus() const { return focus_; }
    bool MoveFocus(int delta);  // down is +1, up is -1; skips headings
    void FocusFirst();

    // Left is -1, right is +1. Returns true when the value changed.
    bool Adjust(int delta);

    // Flips the switch of a prayer row, which is a separate target from the
    // row's lead time.
    bool TogglePrayer(int rowIndex);

    // Puts the accent at a point on the wheel, 0 at the first hue and 1 at the
    // Windows accent. Used by the slider, where the click decides the place.
    bool SetAccentFraction(float fraction);

    // True when anything changed since the model was built.
    bool Changed() const { return changed_; }

    // The row with this id, or nullptr.
    const Row* Find(const std::string& id) const;

    // Reads the settings back into the rows. Called after a change made outside
    // the screen, such as the accent picked from the panel.
    void Refresh(const config::Settings& settings);

private:
    void BuildRows();
    void SyncValues();
    std::wstring DisplayFor(const Row& row) const;
    bool AdjustRow(Row& row, int delta);
    static bool Focusable(const Row& row) { return row.kind != RowKind::Section && row.focusable; }

    config::Settings settings_;
    std::vector<Row> rows_;
    int focus_ = -1;
    Tab tab_ = Tab::Appearance;
    bool changed_ = false;
    int demoTarget_ = 0;  // temporary selection, 0 for all, 1..6 for a specific prayer
};

}  // namespace di::ui
