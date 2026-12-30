#include "ui/PanelLayout.h"

#include "ui/Theme.h"

#include <algorithm>

namespace di::ui {
namespace {

bool Contains(const Rect& rect, Point point) {
    return point.x >= rect.left && point.x <= rect.right && point.y >= rect.top &&
           point.y <= rect.bottom;
}

bool IsEmpty(const Rect& rect) { return rect.Width() <= 0.0f || rect.Height() <= 0.0f; }

Rect Circle(const Point& center, float radius) {
    return Rect{center.x - radius, center.y - radius, center.x + radius, center.y + radius};
}

}  // namespace

Rect SettingsButton(const IslandLayout& island) {
    // Keep the action anchored below the next prayer, even when there is no media.
    const float left = island.shape.left + panel::kPadding;
    const float bottom = island.shape.top + panel::kPrayerTop + 6 * panel::kPrayerRowStep - 6.0f;
    return Rect{left, bottom - 34.0f, left + 120.0f, bottom};
}

Rect DemosButton(const IslandLayout& island) {
    return Rect{island.shape.left + panel::kPadding, island.shape.top + 75.0f,
                island.shape.right - panel::kPadding, island.shape.top + 109.0f};
}

PanelLayout ComputePanelLayout(const IslandLayout& island, const MediaView& media) {
    PanelLayout layout;
    layout.hasSession = media.hasSession;

    const Rect& shape = island.shape;
    const float left = shape.left + panel::kPadding;
    const float right = shape.right - panel::kPadding;
    const float top = shape.top;
    const float contentWidth = right - left;

    // --- now playing -------------------------------------------------------
    layout.artwork =
        Rect{left, top + panel::kArtworkTop, left + panel::kArtworkSize,
             top + panel::kArtworkTop + panel::kArtworkSize};

    // The transport sits at the right edge, on the artwork's centre line, so the
    // three controls and the cover read as one row.
    const float controlCenterY = layout.artwork.CenterY();
    const float nextCenter = right - panel::kControlRadius;
    const float playCenter = nextCenter - panel::kControlStep;
    const float previousCenter = playCenter - panel::kControlStep;

    layout.next = Circle(Point{nextCenter, controlCenterY}, panel::kControlRadius);
    layout.play = Circle(Point{playCenter, controlCenterY}, panel::kControlRadius);
    layout.previous = Circle(Point{previousCenter, controlCenterY}, panel::kControlRadius);

    const float textLeft = layout.artwork.right + panel::kTextGap;
    const float textRight = media.hasSession ? layout.previous.left - panel::kTextGap : right;

    layout.appName = Rect{textLeft, top + 12.0f, textRight, top + 24.0f};
    layout.title = Rect{textLeft, top + 25.0f, textRight, top + 43.0f};
    layout.subtitle = Rect{textLeft, top + 44.0f, textRight, top + 60.0f};

    // --- scrub bar ---------------------------------------------------------
    layout.hasSeekBar = media.hasSession && media.canSeek;
    if (layout.hasSeekBar) {
        const float trackTop = top + 68.0f;
        layout.seekTrack = Rect{left, trackTop, right, trackTop + panel::kSeekHeight};
        layout.elapsed = Rect{left, trackTop + 5.0f, left + 70.0f, trackTop + 17.0f};
        layout.duration = Rect{right - 70.0f, trackTop + 5.0f, right, trackTop + 17.0f};
    }

    // --- switcher ----------------------------------------------------------
    //
    // With one session there is nothing to switch between, and the block is a
    // single now-playing card. From two on, a row of chips names every app, so
    // the panel always says which of them the controls belong to.
    if (media.chips.size() > 1) {
        const float rowTop = top + (layout.hasSeekBar ? 92.0f : 74.0f);
        const float rowBottom = rowTop + panel::kChipHeight;

        const std::size_t shown = media.chips.size();
        constexpr float moreWidth = 40.0f;
        const float gaps = static_cast<float>(shown - 1) * panel::kChipGap;
        const float extra = media.hiddenSessions > 0 ? moreWidth + panel::kChipGap : 0.0f;
        const float chipWidth =
            std::min(panel::kChipMaxWidth, (contentWidth - gaps - extra) / static_cast<float>(shown));

        float x = left;
        for (std::size_t i = 0; i < shown; ++i) {
            layout.chips.push_back(Rect{x, rowTop, x + chipWidth, rowBottom});
            x += chipWidth + panel::kChipGap;
        }
        if (media.hiddenSessions > 0) {
            layout.moreChip = Rect{x, rowTop, x + moreWidth, rowBottom};
        }
    }

    // --- prayer half -------------------------------------------------------
    layout.divider = Rect{left, top + panel::kDividerY, right, top + panel::kDividerY + 1.0f};
    layout.prayerLabel = Rect{left, top + panel::kPrayerTop, left + 150.0f,
                              top + panel::kPrayerTop + 14.0f};
    layout.prayerValue = Rect{left, top + panel::kPrayerTop + 14.0f, left + 160.0f,
                              top + panel::kPrayerTop + 58.0f};
    layout.prayerCaption = Rect{left, top + panel::kPrayerTop + 60.0f, left + 160.0f,
                                top + panel::kPrayerTop + 76.0f};

    layout.remaining = layout.prayerCaption.Offset(0.0f, 25.0f);
    layout.settingsButton = SettingsButton(island);
    if (!media.hasSession) {
        layout.demosButton = DemosButton(island);
    }

    // The day's six times, one row each: Fajr through Isha.
    const float prayerRowWidth = 184.0f;
    const float prayerRowLeft = right - prayerRowWidth;
    for (int row = 0; row < 6; ++row) {
        const float rowTop = top + panel::kPrayerTop + static_cast<float>(row) * panel::kPrayerRowStep;
        layout.prayerRows.push_back(
            Rect{prayerRowLeft, rowTop, right, rowTop + panel::kPrayerRowHeight});
    }

    // --- appearance strip --------------------------------------------------
    //
    // Below the day's times, along the bottom edge: the skins on the left, the
    // light switch in the middle, the accents on the right.
    const float stripTop = shape.bottom - panel::kStripHeight;
    const float swatchY = stripTop + (panel::kStripHeight - panel::kSwatchSize) * 0.5f;

    float x = left;
    for (std::size_t i = 0; i < AllSkins().size(); ++i) {
        layout.skinSwatches.push_back(
            Rect{x, swatchY, x + panel::kSwatchSize, swatchY + panel::kSwatchSize});
        x += panel::kSwatchSize + panel::kSwatchGap;
    }

    // The hairline that separates the surfaces from the accents.
    const float dividerLeft = x + 2.0f;
    layout.swatchDivider =
        Rect{dividerLeft, swatchY + 1.0f, dividerLeft + 1.0f, swatchY + panel::kSwatchSize - 1.0f};
    x = dividerLeft + 12.0f;

    for (std::size_t i = 0; i < AllAccents().size(); ++i) {
        layout.accentSwatches.push_back(
            Rect{x, swatchY, x + panel::kSwatchSize, swatchY + panel::kSwatchSize});
        x += panel::kSwatchSize + panel::kSwatchGap;
    }

    // The light switch closes the row at the far end.
    layout.lightToggle =
        Rect{right - 32.0f, swatchY - 2.0f, right, swatchY + panel::kSwatchSize + 2.0f};

    return layout;
}

PanelHit HitTestPanel(const PanelLayout& layout, Point point) {
    PanelHit hit;
    if (!IsEmpty(layout.settingsButton) && Contains(layout.settingsButton, point)) {
        hit.target = PanelTarget::Settings;
        return hit;
    }

    if (!IsEmpty(layout.demosButton) && Contains(layout.demosButton, point)) {
        hit.target = PanelTarget::Demos;
        return hit;
    }

    if (layout.hasSession) {
        if (Contains(layout.play, point)) {
            hit.target = PanelTarget::PlayPause;
            return hit;
        }
        if (Contains(layout.previous, point)) {
            hit.target = PanelTarget::Previous;
            return hit;
        }
        if (Contains(layout.next, point)) {
            hit.target = PanelTarget::Next;
            return hit;
        }
    }

    if (layout.hasSeekBar && !IsEmpty(layout.seekTrack)) {
        // A three-pixel bar is hard to hit; the target is the height of the row
        // around it.
        const Rect target = layout.seekTrack.Expanded(7.0f);
        if (Contains(target, point)) {
            hit.target = PanelTarget::Seek;
            const float width = std::max(1.0f, layout.seekTrack.Width());
            hit.seekFraction =
                std::clamp((point.x - layout.seekTrack.left) / width, 0.0f, 1.0f);
            return hit;
        }
    }

    for (std::size_t i = 0; i < layout.chips.size(); ++i) {
        if (Contains(layout.chips[i], point)) {
            hit.target = PanelTarget::Chip;
            hit.chipIndex = i;
            return hit;
        }
    }

    if (!IsEmpty(layout.moreChip) && Contains(layout.moreChip, point)) {
        hit.target = PanelTarget::MoreSessions;
        return hit;
    }

    for (std::size_t i = 0; i < layout.skinSwatches.size(); ++i) {
        if (Contains(layout.skinSwatches[i].Expanded(3.0f), point)) {
            hit.target = PanelTarget::SkinSwatch;
            hit.chipIndex = i;
            return hit;
        }
    }

    if (!IsEmpty(layout.lightToggle) && Contains(layout.lightToggle, point)) {
        hit.target = PanelTarget::LightToggle;
        return hit;
    }

    for (std::size_t i = 0; i < layout.accentSwatches.size(); ++i) {
        if (Contains(layout.accentSwatches[i].Expanded(3.0f), point)) {
            hit.target = PanelTarget::AccentSwatch;
            hit.chipIndex = i;
            return hit;
        }
    }

    return hit;
}

}  // namespace di::ui
