#pragma once

#include <string>
#include <vector>

#include "config/Settings.h"

namespace di::ui {

// One line in the settings screen.
enum class RowKind {
    Section,  // a heading; never focusable
    Choice,   // a value picked from a short list
    Toggle,   // on or off
    Number,   // a value nudged up and down
    Hue,      // the accent, as a position on a colour wheel
    Time,     // hours and minutes
    Action,   // a button that does something once
};

struct Row {
    std::string id;      // stable name; the renderer owns the words it shows
    RowKind kind = RowKind::Section;
    bool focusable = true;
    std::string value;   // the stable value, as the settings file holds it
    std::wstring display;  // the same value in words a person reads
    std::vector<std::string> options;  // Choice rows only, in order
    int option = 0;      // Choice rows only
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

    // The row the keyboard is on, or -1 when nothing is focusable.
    int Focus() const { return focus_; }
    bool MoveFocus(int delta);  // down is +1, up is -1; skips headings
    void FocusFirst();

    // Left is -1, right is +1. Returns true when the value changed.
    bool Adjust(int delta);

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
    bool changed_ = false;
};

}  // namespace di::ui
