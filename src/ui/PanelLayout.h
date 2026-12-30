#pragma once

#include <cstddef>
#include <vector>

#include "ui/Geometry.h"
#include "ui/Layout.h"
#include "ui/MediaView.h"

namespace di::ui {

// Where everything inside the open panel sits, in the same DIP space as the
// island's own shape.
//
// One place decides this, and both the renderer and the click handling read it:
// a control is drawn where it is hit, by construction, and the tests can check
// the geometry without a window, a display or a media app.
struct PanelLayout {
    bool hasSession = false;

    // Now playing.
    Rect artwork;
    Rect appName;
    Rect title;
    Rect subtitle;

    // Transport. Each rect is the circle's bounding box.
    Rect previous;
    Rect play;
    Rect next;

    // The scrub bar, present only when the session reports a timeline.
    bool hasSeekBar = false;
    Rect seekTrack;
    Rect elapsed;
    Rect duration;

    // Session switcher, empty for a single session.
    std::vector<Rect> chips;
    Rect moreChip;  // "+2" when more sessions are open than the row can show

    // Everything below belongs to the prayer half of the panel, which Phase 3
    // fills in. It is laid out here so the two halves stay in proportion.
    // Appearance strip along the bottom: one swatch per skin, a light/dark
    // switch, and one dot per accent. The panel carries its own picker so the
    // tray icon is not the only way in.
    std::vector<Rect> skinSwatches;
    Rect swatchDivider;  // the hairline between the surfaces and the accents
    Rect lightToggle;
    std::vector<Rect> accentSwatches;

    Rect divider;
    Rect prayerLabel;
    Rect prayerValue;
    Rect prayerCaption;
    Rect remaining;
    Rect settingsButton;
    Rect demosButton;  // takes the place of the timeline when no player is open
    std::vector<Rect> prayerRows;
};

// The panel's own spacing, in DIPs. Exposed so the tests and the preview tool
// talk about the same numbers the renderer draws with.
namespace panel {
constexpr float kPadding = 16.0f;
constexpr float kArtworkSize = 48.0f;
constexpr float kArtworkTop = 15.0f;
constexpr float kArtworkRadius = 12.0f;
constexpr float kControlRadius = 13.0f;
constexpr float kControlStep = 34.0f;
constexpr float kTextGap = 14.0f;
constexpr float kSeekHeight = 3.5f;
constexpr float kChipHeight = 20.0f;
constexpr float kChipGap = 8.0f;
constexpr float kChipMaxWidth = 132.0f;
constexpr float kDividerY = 120.0f;
// Where the prayer block starts, and how the day's six rows are stepped.
constexpr float kPrayerTop = 128.0f;
constexpr float kPrayerGap = 8.0f;
constexpr float kSwatchSize = 16.0f;
constexpr float kSwatchStep = 24.0f;
constexpr float kAccentSize = 12.0f;
constexpr float kAccentStep = 20.0f;
constexpr float kStripHeight = 34.0f;
constexpr float kSwatchGap = 10.0f;
constexpr float kPrayerRowStep = 28.0f;
constexpr float kPrayerRowHeight = 24.0f;

// The height the panel needs for everything it draws. The default shape is at
// least this tall, and the test that checks the content fits reads this rather
// than repeating the numbers.
constexpr float kContentBottom = kPrayerTop + 6.0f * kPrayerRowStep;
constexpr float kRequiredHeight = kContentBottom + kStripHeight + 6.0f;
}  // namespace panel

Rect SettingsButton(const IslandLayout& island);
Rect DemosButton(const IslandLayout& island);
PanelLayout ComputePanelLayout(const IslandLayout& island, const MediaView& media);

// What a click inside the panel landed on.
enum class PanelTarget {
    None,
    Previous,
    PlayPause,
    Next,
    Seek,
    Chip,
    MoreSessions,
    SkinSwatch,
    LightToggle,
    AccentSwatch,
    Settings,
    Demos,
};

struct PanelHit {
    PanelTarget target = PanelTarget::None;
    // For Chip, SkinSwatch and AccentSwatch: which one.
    std::size_t chipIndex = 0;
    // For Seek: 0..1 across the bar, ready to hand to the controller.
    float seekFraction = 0.0f;
};

PanelHit HitTestPanel(const PanelLayout& layout, Point point);

}  // namespace di::ui
