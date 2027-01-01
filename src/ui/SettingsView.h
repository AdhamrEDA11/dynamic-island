#pragma once

#include <vector>

#include "ui/Geometry.h"
#include "ui/SettingsModel.h"

namespace di::ui {

// The settings screen's spacing, in DIPs. One grid, used by the renderer, the
// click handling and the tests, so a control is drawn where it is hit.
namespace settings {
constexpr float kWidth = 384.0f;
constexpr float kHeight = 520.0f;
constexpr float kPadding = 20.0f;
constexpr float kHeaderHeight = 52.0f;
constexpr float kTabHeight = 36.0f;
constexpr float kRowHeight = 38.0f;
constexpr float kSwitchWidth = 38.0f;
constexpr float kSwitchHeight = 21.0f;
constexpr float kStepButton = 26.0f;
constexpr float kActionWidth = 76.0f;
constexpr float kResetWidth = 50.0f;
constexpr float kActionHeight = 28.0f;
constexpr float kSliderWidth = 140.0f;
constexpr float kSliderHeight = 6.0f;
constexpr float kCloseSize = 28.0f;
constexpr float kScrollWidth = 3.0f;
constexpr float kScrollInset = 8.0f;
constexpr float kValueWidth = 172.0f;
constexpr float kNoteRowHeight = 56.0f;  // a row that names a file under its label
constexpr float kNoteTopLine = 18.0f;    // where that row's label and buttons sit
constexpr float kNoteInset = 10.0f;      // the name's left edge from the row's edge
constexpr float kWheelStep = 48.0f;
}  // namespace settings

// Where everything on the settings screen sits for one page and one scroll
// position.
//
// The screen lives inside the island's own shape rather than in a second
// window: one window means one place that handles input and no focus games
// between two windows.
struct SettingsLayout {
    Rect close;

    // The page tabs, and the bar that marks the one on screen.
    std::vector<Rect> tabs;
    Rect tabIndicator;

    // The part of the screen the rows live in, and the strip they scroll within.
    Rect viewport;

    bool showScrollbar = false;
    Rect scrollTrack;
    Rect scrollThumb;

    // One entry per row of the page on screen, in the model's order.
    std::vector<int> rowIndices;
    std::vector<Rect> rows;
    std::vector<Rect> values;     // the value column
    std::vector<Rect> controls;   // the switch, the slider, the plus, the button
    std::vector<Rect> secondary;  // the minus side of a number, or of a prayer
    std::vector<Rect> tertiary;   // the plus side of a prayer, next to its switch
    std::vector<Rect> notes;      // the file name under a row's label, full width

    float contentHeight = 0.0f;
    float maxScroll = 0.0f;
};

// Preferred height before fitting the panel to the monitor's work area.
float SettingsHeightFor(const SettingsModel& model);

// Scroll long pages before lowering the scale of any text or controls.
float SettingsViewportHeight(float desired, float minimum, float padding,
                             unsigned dpi, int workHeight);

// How tall one row is: a row that names a file keeps a second line for it, so
// the name has the whole width of the row rather than the gap beside a button.
float RowHeightFor(const Row& row);

SettingsLayout ComputeSettingsLayout(const SettingsModel& model, Rect window, float scroll);

// The furthest the rows can scroll for this layout; 0 when they all fit.
float ClampScroll(float scroll, const SettingsLayout& layout);
float RevealRow(float scroll, const SettingsLayout& layout, int modelRow);
// Keep focus on the closest fully visible, enabled row after scrolling.
void FocusAfterScroll(SettingsModel& model, const SettingsLayout& layout);

// What a click landed on.
struct SettingsHit {
    bool close = false;
    int tab = -1;          // the page tab that was clicked
    int row = -1;          // index into the model's rows, -1 for nothing
    bool onControl = false;    // the switch, the slider, the plus, the button
    bool onSecondary = false;  // the minus side of a number
    bool onTertiary = false;   // the plus beside a prayer's switch
    float fraction = 0.0f;     // on a slider: 0 at the left end, 1 at the right
};

SettingsHit HitTestSettings(const SettingsLayout& layout, Point point);

// The keys the settings screen answers to, as data rather than as window
// messages, so the behaviour is testable without a window.
enum class SettingsKey {
    Up,
    Down,
    Left,
    Right,
    PageUp,
    PageDown,
    Home,
    End,
    Activate,  // Enter or Space
    Close,     // Escape
    Unknown,
};

// What the screen should do about one press. The caller performs it: the screen
// itself never touches the settings, the window or the file.
struct SettingsStep {
    bool close = false;
    bool handled = false;
    int moveFocus = 0;   // rows to move the keyboard
    int adjust = 0;      // steps to move the focused value
    float scrollBy = 0.0f;
    bool activate = false;  // a button was pressed, or a switch asked to change
};

SettingsStep StepForKey(SettingsKey key);

// A click inside the screen: focuses the row under the pointer, presses the
// control it landed on, or changes the page.
struct SettingsClickStep {
    bool close = false;
    bool handled = false;
    int tab = -1;        // the page to switch to
    int focus = -1;      // row to focus, -1 to leave the focus alone
    int adjust = 0;
    bool togglePrayer = false;
    bool activate = false;
    // A sound row's Auto button: put the row back to the sounds folder.
    bool reset = false;
    bool preview = false;
    float hue = -1.0f;   // 0..1 when the accent slider was clicked
};

SettingsClickStep StepForClick(const SettingsModel& model, const SettingsLayout& layout,
                               Point point);

// The words each row and each page shows. Kept next to the layout so the drawing
// has no text of its own and the tests can check that everything has a label.
const wchar_t* RowLabel(const std::string& id);
const wchar_t* TabTitle(Tab tab);

}  // namespace di::ui
