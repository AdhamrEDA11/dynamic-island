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
constexpr float kHeaderHeight = 56.0f;
constexpr float kSectionHeight = 32.0f;
constexpr float kRowHeight = 44.0f;
constexpr float kSwitchWidth = 40.0f;
constexpr float kSwitchHeight = 22.0f;
constexpr float kStepButton = 26.0f;
constexpr float kActionWidth = 108.0f;
constexpr float kActionHeight = 28.0f;
constexpr float kSliderWidth = 140.0f;
constexpr float kSliderHeight = 6.0f;
constexpr float kCloseSize = 28.0f;
constexpr float kScrollWidth = 3.0f;
constexpr float kScrollInset = 8.0f;  // room from the shape's edge to the track
constexpr float kValueWidth = 184.0f;
}  // namespace settings

// Where every line of the settings screen sits for one scroll position.
//
// The screen scrolls inside the island's own shape rather than opening a second
// window: one window means one place that handles input, one animation and no
// focus games between two windows.
struct SettingsLayout {
    Rect close;

    // The part of the screen the rows live in, and the strip they scroll within.
    Rect viewport;

    bool showScrollbar = false;
    Rect scrollTrack;
    Rect scrollThumb;

    // One entry per model row, in the same order, in window coordinates.
    std::vector<Rect> rows;
    std::vector<Rect> values;     // the value column
    std::vector<Rect> controls;   // the switch, the slider, the plus, the button
    std::vector<Rect> secondary;  // the minus side of a number row

    float contentHeight = 0.0f;
    float maxScroll = 0.0f;
};

// `window` is the whole settings shape, `scroll` the distance the rows are
// pushed up. The result is clamped, so the caller can keep a scroll position
// across resizes without checking it.
SettingsLayout ComputeSettingsLayout(const SettingsModel& model, Rect window, float scroll);

// The furthest the rows can scroll for this layout; 0 when they all fit.
float ClampScroll(float scroll, const SettingsLayout& layout);

// What a click landed on.
struct SettingsHit {
    bool close = false;
    int row = -1;          // index into the model's rows, -1 for nothing
    bool onControl = false;  // the switch, the slider, the plus, the button
    bool onSecondary = false;  // the minus side of a number row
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

// A click inside the screen: focuses the row under the pointer, and presses the
// control it landed on. Clicking a switch or the plus or minus of a number
// adjusts it; clicking a button asks the caller to run it.
struct SettingsClickStep {
    bool close = false;
    bool handled = false;
    int focus = -1;      // row to focus, -1 to leave the focus alone
    int adjust = 0;
    bool activate = false;
    float hue = -1.0f;   // 0..1 when the accent slider was clicked
};

SettingsClickStep StepForClick(const SettingsModel& model, const SettingsLayout& layout,
                               Point point);

// The words each row shows. Kept next to the layout so the drawing has no text
// of its own and the tests can check that every row has one.
const wchar_t* RowLabel(const std::string& id);
const wchar_t* SectionTitle(const std::string& id);

// How far one wheel notch scrolls the list.
constexpr float kWheelStep = 48.0f;

}  // namespace di::ui
