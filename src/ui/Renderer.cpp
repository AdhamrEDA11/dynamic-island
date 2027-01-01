#include "ui/Renderer.h"

#include <algorithm>
#include <cwchar>
#include <cmath>
#include <cwctype>
#include <string>
#include <utility>
#include <vector>

#include "media/MediaTypes.h"
#include "notify/DemoSounds.h"
#include "ui/LandOutline.h"
#include "ui/LandOutlineFine.h"

namespace di::ui {
namespace {

// Layout constants for the collapsed pill, in DIPs. They mirror the spacing in
// the reference design: tight groups separated by short dividers.
constexpr float kPillPadding = 15.0f;
constexpr float kPillIconSize = 15.0f;
constexpr float kPillGap = 9.0f;
constexpr float kPillDividerWidth = 1.0f;
constexpr float kPillDividerHeight = 14.0f;
constexpr float kPillProgressInset = 7.0f;
constexpr float kPillProgressHeight = 2.5f;

// Layout constants for the expanded panel, in DIPs.
constexpr float kPanelPadding = 16.0f;
constexpr float kPanelArtSize = 48.0f;
constexpr float kPanelControlRadius = 13.0f;
constexpr float kPanelChipHeight = 17.0f;
constexpr float kPanelChipStep = 22.0f;
constexpr float kPanelChipWidth = 176.0f;

Color Tint(Color color, float alphaScale = 1.0f) {
    color.a = Clamp01(color.a * alphaScale);
    return color;
}

RoundBox Rounded(Rect rect, float radius) { return {rect, radius}; }

// Drawing the lines keeps this small gear crisp without relying on a symbol font.
void DrawGear(Raster* target, Brush* brush, float x, float y) {
    const auto center = Point(x, y);
    target->DrawEllipse(Oval(center, 5.7f, 5.7f), brush, 1.8f);
    target->DrawEllipse(Oval(center, 2.0f, 2.0f), brush, 1.4f);
    for (int tooth = 0; tooth < 8; ++tooth) {
        const float angle = tooth * 0.78539816f;
        const float dx = std::cos(angle);
        const float dy = std::sin(angle);
        target->DrawLine(Point(x + 5.6f * dx, y + 5.6f * dy),
                         Point(x + 8.0f * dx, y + 8.0f * dy), brush, 2.4f);
    }
}

}  // namespace

// A colour on the wheel, for the accent slider: fully saturated hues at a
// comfortable brightness, which is what a hue strip looks like on screen.
Color HueColor(float hue) {
    const float h = std::fmod(std::fmod(hue, 360.0f) + 360.0f, 360.0f) / 60.0f;
    const float x = 1.0f - std::abs(std::fmod(h, 2.0f) - 1.0f);
    Color colour;
    if (h < 1.0f) {
        colour = Color{1.0f, x, 0.0f, 1.0f};
    } else if (h < 2.0f) {
        colour = Color{x, 1.0f, 0.0f, 1.0f};
    } else if (h < 3.0f) {
        colour = Color{0.0f, 1.0f, x, 1.0f};
    } else if (h < 4.0f) {
        colour = Color{0.0f, x, 1.0f, 1.0f};
    } else if (h < 5.0f) {
        colour = Color{x, 0.0f, 1.0f, 1.0f};
    } else {
        colour = Color{1.0f, 0.0f, x, 1.0f};
    }
    colour.r = 0.35f + colour.r * 0.5f;
    colour.g = 0.35f + colour.g * 0.5f;
    colour.b = 0.35f + colour.b * 0.5f;
    return colour;
}

bool Renderer::Draw(Raster* target, const Frame& frame) {
    if (!target || !labels_.Prepare(target)) return false;
    target->Clear();
    Brush brush;
    target->Surface(frame.layout.shape, frame.layout.cornerRadius, frame.theme, frame.hovered);
    target->PushClip(frame.layout.shape, frame.layout.cornerRadius);
    if (frame.tool) {
        DrawTool(target, &brush, frame);
    } else if (frame.mapOpen) {
        DrawMap(target, &brush, frame);
    } else if (frame.settingsOpen) {
        DrawSettings(target, &brush, frame);
    } else if (frame.prayer) {
        DrawPillContent(target, &brush, frame);
        if (frame.dashboard) {
            DrawDashboard(target, &brush, frame);
        } else {
            DrawPanelContent(target, &brush, frame);
        }
    }

    target->PopClip();
    return true;
}

void Renderer::DrawPillContent(Raster* target, Brush* brush,
                               const Frame& frame) {
    const float opacity = frame.layout.collapsedContent;
    if (opacity <= 0.01f) {
        return;
    }

    const Rect& shape = frame.layout.shape;
    const Theme& theme = frame.theme;

    // The progress line hugs the bottom edge, so the text is centred in the
    // space above it rather than in the whole pill.
    const float centerY = shape.top + (shape.Height() - kPillProgressInset) * 0.5f;

    const auto& wait = frame.prayer->countdown;
    const auto name = frame.daily.calling ? prayer::ArabicName(*frame.daily.calling)
                                          : frame.prayer->arabicName;
    const auto countdown = frame.daily.calling ? std::wstring(L"Adhan")
        : wait + (wait.find(L':') == std::wstring::npos ? L" د" : L" س");
    const float nameWidth = labels_.Width(name, pillFormat_, true);
    const float countdownWidth = labels_.Width(countdown, pillFormat_);
    const float clockWidth = labels_.Width(frame.clock, pillFormat_);
    const float total = kPillIconSize + kPillGap + kPillDividerWidth + kPillGap + nameWidth +
                        kPillGap + countdownWidth + kPillGap + kPillDividerWidth + kPillGap +
                        clockWidth;

    float x = shape.CenterX() - total * 0.5f;
    const auto textBox = [centerY](float left, float width) {
        return Rect(left, centerY - 14, left + width, centerY + 14);
    };

    // Prayer icon.
    const Point icon{x + kPillIconSize * .5f, centerY};
    brush->SetColor(Tint(frame.daily.calling ? theme.accent : theme.icon, opacity));
    target->Moon(icon, brush);
    if (frame.daily.muted) {
        brush->SetColor(Tint(theme.accent, opacity));
        target->DrawLine({icon.x-7,icon.y-7}, {icon.x+7,icon.y+7}, brush, 1.8f);
    }
    x += kPillIconSize + kPillGap;

    // Divider.
    brush->SetColor(Tint(theme.divider, opacity));
    target->FillRoundedRectangle(
        Rounded(Rect{x, centerY - kPillDividerHeight * 0.5f, x + kPillDividerWidth,
                     centerY + kPillDividerHeight * 0.5f},
                0.5f),
        brush);
    x += kPillDividerWidth + kPillGap;

    // Prayer name, then the countdown to it.
    brush->SetColor(Tint(theme.textPrimary, opacity));
    labels_.Draw(target, name, pillFormat_, textBox(x, nameWidth), brush, true);
    x += nameWidth + kPillGap;

    // The countdown sits next to the prayer name, bright enough to read at a
    // glance the way the reference does.
    brush->SetColor(Tint(theme.textPrimary, opacity * 0.88f));
    labels_.Draw(target, countdown, pillFormat_, textBox(x, countdownWidth), brush);
    x += countdownWidth + kPillGap;

    // Second divider, then the clock.
    brush->SetColor(Tint(theme.divider, opacity));
    target->FillRoundedRectangle(
        Rounded(Rect{x, centerY - kPillDividerHeight * 0.5f, x + kPillDividerWidth,
                     centerY + kPillDividerHeight * 0.5f},
                0.5f),
        brush);
    x += kPillDividerWidth + kPillGap;

    brush->SetColor(Tint(theme.textPrimary, opacity));
    labels_.Draw(target, frame.clock, pillFormat_, textBox(x, clockWidth), brush);

    // Progress along the bottom: the track, then the filled part of it.
    const Rect track{shape.left + kPillPadding, shape.bottom - kPillProgressInset,
                     shape.right - kPillPadding, shape.bottom - kPillProgressInset + kPillProgressHeight};
    brush->SetColor(Tint(theme.track, opacity));
    target->FillRoundedRectangle(Rounded(track, kPillProgressHeight * 0.5f), brush);

    const float filled = track.Width() * Clamp01(frame.prayer->progress);
    if (filled > kPillProgressHeight) {
        const Rect fill{track.left, track.top, track.left + filled, track.bottom};
        brush->SetColor(Tint(theme.accent, opacity));
        target->FillRoundedRectangle(Rounded(fill, kPillProgressHeight * 0.5f), brush);
    }
}

void Renderer::SetArtworkFailureHandler(ArtworkFailureHandler handler) {
    artworkFailure_ = std::move(handler);
}

void Renderer::DrawArtwork(Raster* target, Brush* brush,
                           const Frame& frame, const Rect& area) {
    const float opacity = frame.layout.expandedContent;
    const auto* pixels = frame.media.artworkBytes;
    constexpr int edge = media::ArtworkCache::kThumbnailEdge;
    if (pixels && pixels->size() == edge * edge * 4u) {
        target->Cover(area, panel::kArtworkRadius, pixels->data(), edge, opacity);
        return;
    }
    if (pixels && artworkFailure_) artworkFailure_(frame.media.artworkKey);

    // No artwork, or artwork that would not decode: a quiet placeholder that still
    // holds the layout, with a note drawn in it so the empty state reads as
    // deliberate rather than as a missing picture.
    brush->SetColor(Tint(frame.theme.placeholderStrong, opacity));
    target->FillRoundedRectangle(Rounded(area, panel::kArtworkRadius), brush);
    brush->SetColor(Tint(frame.theme.placeholder, opacity));
    target->DrawRoundedRectangle(Rounded(area.Inset(0.75f), panel::kArtworkRadius - 0.75f), brush,
                                 1.0f);

    const float centerX = area.CenterX();
    const float centerY = area.CenterY();
    brush->SetColor(Tint(frame.theme.textSecondary, opacity * 0.45f));
    target->FillEllipse(Oval(Point(centerX - 4.0f, centerY + 4.0f), 4.0f, 3.2f),
                        brush);
    target->FillRectangle(Rect(centerX, centerY + 4.0f - 14.0f, centerX + 2.0f,
                                      centerY + 4.0f),
                          brush);
    target->FillRectangle(Rect(centerX + 1.0f, centerY - 10.0f, centerX + 9.0f,
                                      centerY - 7.0f),
                          brush);
}

void Renderer::DrawTransportGlyph(Raster* target, Brush* brush,
                                 const Rect& circle, bool playing) {
    const float centerX = circle.CenterX();
    const float centerY = circle.CenterY();

    if (!playing) {
        target->Arrow({centerX - .5f, centerY}, true, brush);
        return;
    }

    constexpr float kBarWidth = 3.0f;
    constexpr float kBarHeight = 11.0f;
    constexpr float kBarGap = 3.5f;
    target->FillRoundedRectangle(
        Rounded(Rect{centerX - kBarGap - kBarWidth, centerY - kBarHeight * 0.5f,
                     centerX - kBarGap, centerY + kBarHeight * 0.5f},
                1.2f),
        brush);
    target->FillRoundedRectangle(
        Rounded(Rect{centerX + kBarGap, centerY - kBarHeight * 0.5f, centerX + kBarGap + kBarWidth,
                     centerY + kBarHeight * 0.5f},
                1.2f),
        brush);
}

void Renderer::DrawMediaBlock(Raster* target, Brush* brush,
                              const Frame& frame, const PanelLayout& layout) {
    const float opacity = frame.layout.expandedContent;
    const Theme& theme = frame.theme;
    const MediaView& media = frame.media;

    DrawArtwork(target, brush, frame, layout.artwork);

    // The app's name sits above the track, small and in capitals, the way a
    // source label reads in a player.
    if (!media.appName.empty()) {
        std::wstring appName = media.appName;
        std::transform(appName.begin(), appName.end(), appName.begin(),
                       [](wchar_t character) { return static_cast<wchar_t>(std::towupper(character)); });
        brush->SetColor(Tint(theme.textSecondary, opacity * 0.85f));
        labels_.Draw(target, appName, labelFormat_,
                          layout.appName, brush);
    }

    brush->SetColor(Tint(theme.textPrimary, opacity));
    labels_.Draw(target, media.title, titleFormat_, layout.title, brush);

    brush->SetColor(Tint(theme.textSecondary, opacity * (media.unresponsive ? 0.55f : 0.9f)));
    labels_.Draw(target, media.subtitle, subtitleFormat_, layout.subtitle, brush);

    if (!media.hasSession) {
        const auto& button = layout.demosButton;
        const float mid = button.CenterY();
        brush->SetColor(Tint(theme.controlFill, opacity));
        target->FillRoundedRectangle(Rounded(button, 10.0f), brush);
        brush->SetColor(Tint(theme.accent, opacity));
        float x = button.left + 15.0f;
        for (float half : {2.0f, 5.0f, 8.0f, 4.0f, 2.0f}) {
            target->FillRoundedRectangle(Rounded(Rect{x, mid - half, x + 2.0f, mid + half}, 1.0f), brush);
            x += 4.0f;
        }
        brush->SetColor(Tint(theme.textPrimary, opacity));
        const Rect title{button.left + 43.0f, button.top, button.right - 100.0f, button.bottom};
        labels_.Draw(target, L"Adhan demos", pillFormat_, title, brush);
        brush->SetColor(Tint(theme.textSecondary, opacity));
        const auto voices = std::to_wstring(notify::kDemoSounds.size()) + L" voices";
        const Rect count{button.right - 95.0f, mid - 7.0f, button.right - 30.0f, mid + 7.0f};
        labels_.Draw(target, voices, captionRightFormat_, count, brush);
        const float tip = button.right - 14.0f;
        for (float offset : {-4.0f, 4.0f}) {
            target->DrawLine(Point(tip - 4.0f, mid + offset),
                             Point(tip, mid), brush, 1.5f);
        }
        return;
    }

    // Transport: three circles on the artwork's centre line.
    for (const Rect* circle : {&layout.previous, &layout.play, &layout.next}) {
        brush->SetColor(Tint(theme.controlFill, opacity));
        target->FillEllipse(Oval(Point(circle->CenterX(), circle->CenterY()),
                                          panel::kControlRadius, panel::kControlRadius),
                            brush);
    }

    brush->SetColor(Tint(theme.textSecondary, opacity * 0.9f));
    target->Arrow({layout.previous.CenterX() + 1, layout.previous.CenterY()}, false, brush);
    target->FillRectangle(Rect(layout.previous.CenterX() - 5.0f,
                                      layout.previous.CenterY() - 5.0f,
                                      layout.previous.CenterX() - 3.0f,
                                      layout.previous.CenterY() + 5.0f),
                          brush);

    brush->SetColor(Tint(theme.textPrimary, opacity * 0.95f));
    DrawTransportGlyph(target, brush, layout.play, media.playing);

    brush->SetColor(Tint(theme.textSecondary, opacity * 0.9f));
    target->Arrow({layout.next.CenterX() - 1, layout.next.CenterY()}, true, brush);
    target->FillRectangle(Rect(layout.next.CenterX() + 3.0f,
                                      layout.next.CenterY() - 5.0f,
                                      layout.next.CenterX() + 5.0f,
                                      layout.next.CenterY() + 5.0f),
                          brush);

    // Scrub bar, only when the app reports a timeline. A live stream has nothing
    // to scrub, and showing an empty bar there would be a lie.
    if (layout.hasSeekBar) {
        const float radius = layout.seekTrack.Height() * 0.5f;
        brush->SetColor(Tint(theme.track, opacity));
        target->FillRoundedRectangle(Rounded(layout.seekTrack, radius), brush);

        const float filled = layout.seekTrack.Width() * Clamp01(media.progress);
        if (filled > 0.5f) {
            Rect fill = layout.seekTrack;
            fill.right = fill.left + filled;
            brush->SetColor(Tint(theme.accent, opacity));
            target->FillRoundedRectangle(Rounded(fill, radius), brush);

            brush->SetColor(Tint(theme.textPrimary, opacity));
            target->FillEllipse(Oval(Point(fill.right, layout.seekTrack.CenterY()),
                                              3.5f, 3.5f),
                                brush);
        }

        brush->SetColor(Tint(theme.textSecondary, opacity * 0.85f));
        labels_.Draw(target, media.elapsedText, captionFormat_, layout.elapsed, brush);
        labels_.Draw(target, media.durationText, captionRightFormat_, layout.duration, brush);
    }

    // Switcher: one chip per app, the selected one lit. This is what makes three
    // apps at once readable instead of a jumble.
    for (std::size_t i = 0; i < layout.chips.size() && i < media.chips.size(); ++i) {
        const Rect& chip = layout.chips[i];
        const SessionChip& info = media.chips[i];
        const float radius = chip.Height() * 0.5f;

        brush->SetColor(Tint(theme.controlFill, opacity * (info.selected ? 1.7f : 0.7f)));
        target->FillRoundedRectangle(Rounded(chip, radius), brush);

        if (info.selected) {
            brush->SetColor(Tint(theme.border, opacity * 1.9f));
            target->DrawRoundedRectangle(Rounded(chip.Inset(0.5f), radius - 0.5f), brush, 1.0f);
        }

        brush->SetColor(Tint(info.playing ? theme.accent : theme.textSecondary,
                              opacity * (info.playing ? 1.0f : 0.55f)));
        target->FillEllipse(
            Oval(Point(chip.left + 11.0f, chip.CenterY()), 2.5f, 2.5f), brush);

        brush->SetColor(Tint(info.selected ? theme.textPrimary : theme.textSecondary, opacity));
        const Rect text{chip.left + 18.0f, chip.top + 3.0f, chip.right - 8.0f, chip.bottom - 3.0f};
        labels_.Draw(target, info.appName, chipFormat_, text, brush);
    }

    if (layout.moreChip.Width() > 0.0f && media.hiddenSessions > 0) {
        const float radius = layout.moreChip.Height() * 0.5f;
        brush->SetColor(Tint(theme.controlFill, opacity * 0.7f));
        target->FillRoundedRectangle(Rounded(layout.moreChip, radius), brush);

        const std::wstring more = L"+" + std::to_wstring(media.hiddenSessions);
        brush->SetColor(Tint(theme.textSecondary, opacity));
        labels_.Draw(target, more, actionFormat_,
                          layout.moreChip, brush);
    }
}

void Renderer::DrawPanelContent(Raster* target, Brush* brush,
                                const Frame& frame) {
    const float opacity = frame.layout.expandedContent;
    if (opacity <= 0.01f) {
        return;
    }

    const Theme& theme = frame.theme;
    const PanelLayout layout = ComputePanelLayout(frame.layout, frame.media);

    DrawMediaBlock(target, brush, frame, layout);

    // --- Divider -----------------------------------------------------------
    brush->SetColor(Tint(theme.track, opacity * 0.75f));
    target->FillRectangle(layout.divider, brush);

    // --- Prayer ------------------------------------------------------------
    const PrayerView& prayer = *frame.prayer;

    brush->SetColor(Tint(theme.textSecondary, opacity));
    const std::wstring heading = (prayer.tomorrow ? L"Tomorrow  ·  " : L"Next  ·  ") + prayer.nextName;
    labels_.Draw(target, heading, pillFormat_,
                      layout.prayerLabel, brush);

    // The next prayer's time, in the size a clock would use.
    brush->SetColor(Tint(theme.textPrimary, opacity));
    labels_.Draw(target, prayer.nextTime, countdownFormat_, layout.prayerValue, brush);

    // What produced the times, so a number can be traced to a method.
    brush->SetColor(Tint(theme.textSecondary, opacity * 0.85f));
    labels_.Draw(target, prayer.caption, captionFormat_, layout.prayerCaption, brush);

    const std::wstring& remaining = prayer.remaining;
    brush->SetColor(Tint(theme.textPrimary, opacity));
    labels_.Draw(target, remaining, pillFormat_,
                      layout.remaining, brush);

    const Rect& button = layout.settingsButton;
    brush->SetColor(Tint(theme.accent, opacity * (frame.settingsHot ? 0.28f : 0.13f)));
    target->FillRoundedRectangle(Rounded(button, 11.0f), brush);
    brush->SetColor(Tint(theme.accent, opacity * (frame.settingsHot ? 0.90f : 0.45f)));
    target->DrawRoundedRectangle(Rounded(button.Inset(0.5f), 10.5f), brush, 1.0f);
    brush->SetColor(Tint(theme.textPrimary, opacity));
    DrawGear(target, brush, button.left + 24.0f, button.CenterY());
    const Rect label{button.left + 41.0f, button.top, button.right, button.bottom};
    labels_.Draw(target, L"Settings", pillFormat_, label, brush);

    for (std::size_t i = 0; i < layout.prayerRows.size() && i < prayer.rows.size(); ++i) {
        const Rect& row = layout.prayerRows[i];
        const PrayerRow& entry = prayer.rows[i];

        // The next prayer is lit; the others are only a hint of a row, so the
        // panel does not read as a stack of grey blocks.
        brush->SetColor(Tint(entry.isNext ? theme.accent : theme.placeholder,
                              opacity * (entry.isNext ? 0.18f : 0.16f)));
        target->FillRoundedRectangle(Rounded(row, 5.0f), brush);

        const float textAlpha = entry.isNext ? 1.0f : (entry.isPast ? 0.74f : 1.0f);
        const Rect textArea{row.left + 9.0f, row.top + 4.0f, row.right - 9.0f, row.bottom};

        brush->SetColor(Tint(entry.isNext ? theme.textPrimary : theme.textSecondary,
                              opacity * textAlpha));
        labels_.Draw(target, entry.name, captionFormat_, textArea, brush);

        brush->SetColor(Tint(entry.isNext ? theme.textPrimary : theme.textSecondary,
                              opacity * (entry.isNext ? 1.0f : 0.7f * textAlpha + 0.2f)));
        labels_.Draw(target, entry.time, captionRightFormat_, textArea, brush);
    }

    if (!frame.dhikr.text.empty()) {
        const auto area = DhikrArea(frame.layout, false);
        if (area.bottom <= frame.layout.shape.bottom - panel::kStripHeight)
            DrawDhikr(target, brush, frame, area);
    }
    DrawAppearanceStrip(target, brush, frame, layout);
}

void Renderer::DrawSettings(Raster* target, Brush* brush,
                            const Frame& frame) {
    const SettingsModel* model = frame.settings;
    if (model == nullptr) {
        return;
    }

    const Theme& theme = frame.theme;
    const SettingsLayout& layout = frame.settingsLayout;
    const Rect& shape = frame.layout.shape;

    // The title, and the page tabs under it.
    const Rect header{shape.left + settings::kPadding, shape.top, layout.close.left - 6.0f,
                      shape.top + settings::kHeaderHeight};
    brush->SetColor(Tint(theme.textPrimary));
    DrawGear(target, brush, header.left + 10.0f, header.CenterY());
    labels_.Draw(target, L"Settings", pillFormat_, header.Offset(27.0f, 0.0f), brush);
    const Rect hint{header.left + 90.0f, header.CenterY() - 8.0f,
                    header.right - 4.0f, header.CenterY() + 10.0f};
    const wchar_t* help = L"Tab to switch pages";
    switch (model->CurrentTab()) {
        case Tab::Sound: help = L"Try built-in voices in Demos"; break;
        case Tab::Demos: help = L"Play to listen, Use to save"; break;
        case Tab::Adhan: help = L"Minutes before each prayer"; break;
        case Tab::Prayer: help = L"Times use your PC’s time zone"; break;
        default: break;
    }
    const auto status = frame.settingsStatus.empty() ? help : frame.settingsStatus.c_str();
    brush->SetColor(Tint(theme.textSecondary));
    labels_.Draw(target, status, captionRightFormat_,
                      hint, brush);
    const Rect& close = layout.close;
    brush->SetColor(Tint(theme.controlFill));
    target->FillRoundedRectangle(Rounded(close, 14.0f), brush);
    const Rect cross = close.Inset(9.0f);
    brush->SetColor(Tint(theme.textPrimary));
    target->DrawLine(Point(cross.left, cross.top),
                     Point(cross.right, cross.bottom), brush, 1.6f);
    target->DrawLine(Point(cross.right, cross.top),
                     Point(cross.left, cross.bottom), brush, 1.6f);

    const Rect tabs{layout.viewport.left, header.bottom, layout.viewport.right,
                    header.bottom + settings::kTabHeight};
    brush->SetColor(Tint(theme.controlFill));
    target->FillRoundedRectangle(Rounded(tabs, 10.0f), brush);
    for (std::size_t index = 0; index < layout.tabs.size(); ++index) {
        const Rect& tab = layout.tabs[index];
        const bool selected = index == static_cast<std::size_t>(model->CurrentTab());
        if (selected) {
            brush->SetColor(Tint(theme.accent, 0.22f));
            target->FillRoundedRectangle(Rounded(tab.Inset(3.0f), 8.0f), brush);
        }
        const wchar_t* title = TabTitle(static_cast<Tab>(index));
        brush->SetColor(Tint(selected ? theme.textPrimary : theme.textSecondary));
        labels_.Draw(target, title, actionFormat_,
                          tab, brush);
    }

    const auto button = [&](const Rect& rect, const std::wstring& text, bool active) {
        brush->SetColor(active ? Tint(theme.accent, 0.22f) : Tint(theme.controlFill));
        target->FillRoundedRectangle(Rounded(rect, 8.0f), brush);
        brush->SetColor(Tint(theme.textPrimary));
        labels_.Draw(target, text, actionFormat_,
                          rect, brush);
    };
    target->PushClip(layout.viewport);
    const std::vector<Row>& rows = model->Rows();
    for (std::size_t position = 0; position < layout.rows.size(); ++position) {
        const Rect& line = layout.rows[position];
        // Clipping alone still shapes every off-screen label with GDI.
        if (line.bottom <= layout.viewport.top) continue;
        if (line.top >= layout.viewport.bottom) break;
        const Row& row = rows[static_cast<std::size_t>(layout.rowIndices[position])];
        const int rowIndex = layout.rowIndices[position];

        // The focused row gets a plate, the way a list does when the keyboard is
        // somewhere: a fill and a line, so it reads at a glance.
        // Hover is a quiet wash, pressed is the same wash deeper: the row reacts
        // under the pointer before anything is committed.
        if (rowIndex != frame.settingsFocus && row.enabled) {
            if (rowIndex == frame.settingsPressed) {
                brush->SetColor(Tint(theme.controlFill, 0.55f));
                target->FillRoundedRectangle(Rounded(line, 7.0f), brush);
            } else if (rowIndex == frame.settingsHover) {
                brush->SetColor(Tint(theme.controlFill, 1.0f));
                target->FillRoundedRectangle(Rounded(line, 7.0f), brush);
            }
        }

        if (rowIndex == frame.settingsFocus) {
            brush->SetColor(Tint(theme.accent, 0.12f));
            target->FillRoundedRectangle(Rounded(line, 7.0f), brush);
            brush->SetColor(Tint(theme.accent, 0.55f));
            target->DrawRoundedRectangle(Rounded(line.Inset(0.5f), 6.5f), brush, 1.0f);
        }

        constexpr float kTextHeight = 18.0f;
        // A row that has nothing to act on is dimmed: it is still readable, but
        // it does not invite a click.
        const float rowAlpha = row.enabled ? 1.0f : 0.38f;
        // A row that names a file keeps its label on the first line, level with
        // the buttons, so the name below has the width of the whole row.
        const float labelCenterY =
            row.note.empty() ? line.CenterY() : line.top + settings::kNoteTopLine;
        const Rect labelArea{line.left + 10.0f, labelCenterY - kTextHeight * 0.5f,
                             row.soundSlot >= -1 ? layout.tertiary[position].left - 6.0f
                                                  : layout.values[position].left, labelCenterY + kTextHeight * 0.5f};
        brush->SetColor(Tint(theme.textPrimary, 0.92f * rowAlpha));
        const wchar_t* label = RowLabel(row.id);
        labels_.Draw(target, label, pillFormat_,
                          labelArea, brush);

        const Rect& valueArea = layout.values[position];
        const Rect& control = layout.controls[position];
        const std::wstring& value = row.display;

        const float controlAlpha = row.enabled ? 1.0f : 0.38f;
        switch (row.kind) {
            case RowKind::Toggle:
            case RowKind::Prayer: {
                // The lead time first, then the two buttons, then the switch.
                if (row.kind == RowKind::Prayer) {
                    const Rect number{valueArea.left, line.CenterY() - kTextHeight * 0.5f,
                                      layout.secondary[position].left - 6.0f,
                                      line.CenterY() + kTextHeight * 0.5f};
                    brush->SetColor(Tint(theme.textPrimary, 0.95f * rowAlpha));
                    labels_.Draw(target, value, {11, 400, DT_RIGHT | DT_VCENTER}, number, brush);

                    const Rect& minus = layout.secondary[position];
                    const Rect& plus = layout.tertiary[position];
                    brush->SetColor(Tint(theme.textSecondary, 0.8f * controlAlpha));
                    target->DrawLine(Point(minus.left + 7.0f, minus.CenterY()),
                                     Point(minus.right - 7.0f, minus.CenterY()), brush,
                                     1.3f);
                    target->DrawLine(Point(plus.left + 7.0f, plus.CenterY()),
                                     Point(plus.right - 7.0f, plus.CenterY()), brush, 1.3f);
                    target->DrawLine(Point(plus.CenterX(), plus.top + 7.0f),
                                     Point(plus.CenterX(), plus.bottom - 7.0f), brush,
                                     1.3f);
                }

                const bool on = row.value == "on" || row.value == "light";
                brush->SetColor(Tint(on ? theme.accent : theme.controlFill,
                                      (on ? 1.0f : 0.9f) * controlAlpha));
                target->FillRoundedRectangle(Rounded(control, control.Height() * 0.5f), brush);
                const float knobX = on ? control.right - control.Height() * 0.5f
                                       : control.left + control.Height() * 0.5f;
                brush->SetColor(Tint(on ? theme.surfaceBottom : theme.textSecondary, controlAlpha));
                target->FillEllipse(
                    Oval(Point(knobX, control.CenterY()),
                                  control.Height() * 0.5f - 3.0f, control.Height() * 0.5f - 3.0f),
                    brush);
                break;
            }
            case RowKind::Number:
            case RowKind::Time: {
                const Rect& minus = layout.secondary[position];
                brush->SetColor(Tint(theme.textSecondary, 0.85f * rowAlpha));
                target->DrawLine(Point(minus.left + 7.0f, minus.CenterY()),
                                 Point(minus.right - 7.0f, minus.CenterY()), brush, 1.4f);
                target->DrawLine(Point(control.left + 7.0f, control.CenterY()),
                                 Point(control.right - 7.0f, control.CenterY()), brush,
                                 1.4f);
                target->DrawLine(Point(control.CenterX(), control.top + 7.0f),
                                 Point(control.CenterX(), control.bottom - 7.0f), brush,
                                 1.4f);

                const Rect number{valueArea.left, line.CenterY() - kTextHeight * 0.5f,
                                  minus.left - 6.0f, line.CenterY() + kTextHeight * 0.5f};
                brush->SetColor(Tint(theme.textPrimary, 0.95f * rowAlpha));
                labels_.Draw(target, value, {11, 400, DT_RIGHT | DT_VCENTER}, number, brush);
                break;
            }
            case RowKind::Hue: {
                constexpr int kSegments = 36;
                const float segment = control.Width() / static_cast<float>(kSegments);
                for (int segmentIndex = 0; segmentIndex < kSegments; ++segmentIndex) {
                    const float hue =
                        360.0f * static_cast<float>(segmentIndex) / static_cast<float>(kSegments);
                    brush->SetColor(Tint(HueColor(hue), 1.0f));
                    const Rect piece{control.left + segment * static_cast<float>(segmentIndex),
                                     control.top,
                                     control.left + segment * (segmentIndex + 1) + 0.5f,
                                     control.bottom};
                    target->FillRectangle(piece, brush);
                }

                const float huePosition = frame.accentHue < 0.0
                                           ? 1.0f
                                           : static_cast<float>(frame.accentHue) / 360.0f;
                const float knobX = control.left + control.Width() * huePosition;
                brush->SetColor(Tint(theme.textPrimary, 1.0f));
                target->DrawEllipse(
                    Oval(Point(knobX, control.CenterY()), 5.0f, 5.0f), brush,
                    2.0f);
                break;
            }
            case RowKind::Choice: {
                brush->SetColor(Tint(theme.textPrimary, 0.95f * rowAlpha));
                const Rect text{valueArea.left, line.CenterY() - kTextHeight * 0.5f,
                                control.left - 6.0f, line.CenterY() + kTextHeight * 0.5f};
                labels_.Draw(target, value, {11, 400, DT_RIGHT | DT_VCENTER}, text, brush);

                // A chevron, two strokes, pointing the way the list moves.
                brush->SetColor(Tint(theme.textSecondary, 0.7f));
                target->DrawLine(Point(control.left + 6.0f, control.CenterY() - 4.0f),
                                 Point(control.left + 11.0f, control.CenterY()), brush,
                                 1.4f);
                target->DrawLine(Point(control.left + 11.0f, control.CenterY()),
                                 Point(control.left + 6.0f, control.CenterY() + 4.0f),
                                 brush, 1.4f);
                break;
            }
            case RowKind::Demo:
            case RowKind::Action: {
                // A row whose button has its own word can still say what is
                // chosen, in a column of its own between the row's word and the
                // buttons: the adhan file's name, starting at the same x on every
                // row and cut with an ellipsis where the column ends, so it never
                // reaches the Auto button.
                const Rect& reset = layout.secondary[position];
                const bool playing = frame.previewId == row.id;
                if (!row.note.empty()) {
                    // The name has a column of its own on the line below the
                    // buttons, left-aligned so every row starts in the same place
                    // and cut with an ellipsis where that column ends.
                    const Rect& area = layout.notes[position];
                    const auto* demo = playing ? notify::FindDemo(row.id) : nullptr;
                    std::wstring elapsed;
                    if (demo && demo->seconds > 0) {
                        const unsigned seconds = std::min(frame.previewSeconds, demo->seconds);
                        elapsed = media::FormatDuration(seconds) + L" / " + media::FormatDuration(demo->seconds);
                        const Rect bar{reset.left, line.bottom - 9, control.right, line.bottom - 6};
                        brush->SetColor(Tint(theme.track));
                        target->FillRoundedRectangle(Rounded(bar, 1.5f), brush);
                        if (seconds > 0) {
                            Rect fill = bar;
                            fill.right = fill.left + bar.Width() * static_cast<float>(seconds) /
                                static_cast<float>(demo->seconds);
                            brush->SetColor(Tint(theme.accent));
                            target->FillRoundedRectangle(Rounded(fill, 1.5f), brush);
                        }
                    }
                    brush->SetColor(Tint(theme.textSecondary, 0.85f * rowAlpha));
                    labels_.Draw(target, elapsed.empty() ? row.note : elapsed, {11, 400, DT_VCENTER},
                                 area, brush);
                }
                if (row.kind == RowKind::Demo) {
                    button(reset, playing ? L"Stop" : L"Play", playing);
                } else if (row.soundSlot >= -1) {
                    button(layout.tertiary[position], playing ? L"Stop" : L"Play", playing);
                    if (row.value == "chosen") {
                        button(reset, L"Auto", false);
                    }
                }
                button(control, playing && row.id == "testSound" ? L"Stop" : value,
                       row.value == "selected" || (row.id == "testSound" && playing));
                break;
            }
            case RowKind::Section:
                break;
        }
    }

    target->PopClip();
    if (layout.showScrollbar) {
        brush->SetColor(Tint(theme.track, 0.7f));
        target->FillRoundedRectangle(Rounded(layout.scrollTrack, 1.5f), brush);
        brush->SetColor(Tint(theme.textSecondary, 0.55f));
        target->FillRoundedRectangle(Rounded(layout.scrollThumb, 1.5f), brush);
    }
}

void Renderer::DrawAppearanceStrip(Raster* target, Brush* brush,
                                   const Frame& frame, const PanelLayout& layout) {
    const float opacity = frame.layout.expandedContent;
    const Theme& theme = frame.theme;

    // One swatch per skin, filled with that skin's own surface so the choice is
    // visible before it is made.
    const std::vector<Skin>& skins = AllSkins();
    for (std::size_t i = 0; i < layout.skinSwatches.size() && i < skins.size(); ++i) {
        const Rect& swatch = layout.skinSwatches[i];
        ThemeRequest request;
        request.skin = skins[i].key;
        request.light = frame.lightSurface;
        request.accentHue = frame.accentHue;
        const Theme preview = ThemeFor(request);

        brush->SetColor(Tint(preview.surfaceTop, opacity));
        target->FillEllipse(
            Oval(Point(swatch.CenterX(), swatch.CenterY()),
                          swatch.Width() * 0.5f, swatch.Height() * 0.5f),
            brush);

        const bool chosen = frame.skinKey == skins[i].key;
        brush->SetColor(Tint(chosen ? theme.accent : theme.border, opacity * (chosen ? 1.0f : 1.3f)));
        target->DrawEllipse(
            Oval(Point(swatch.CenterX(), swatch.CenterY()),
                          swatch.Width() * 0.5f - 0.5f, swatch.Height() * 0.5f - 0.5f),
            brush, chosen ? 1.6f : 1.0f);
    }

    // The hairline between the surfaces and the accents.
    if (layout.swatchDivider.Width() > 0.0f) {
        brush->SetColor(Tint(theme.divider, opacity * 0.9f));
        target->FillRectangle(layout.swatchDivider, brush);
    }

    // The light switch: a track with a knob, the same shape the settings screen
    // uses, so the control reads as a switch rather than an empty pill.
    if (layout.lightToggle.Width() > 0.0f) {
        const Rect& toggle = layout.lightToggle;
        brush->SetColor(
            Tint(frame.lightSurface ? theme.accent : theme.controlFill, opacity * 0.95f));
        target->FillRoundedRectangle(Rounded(toggle, toggle.Height() * 0.5f), brush);

        const float radius = toggle.Height() * 0.5f - 3.0f;
        const float knobX = frame.lightSurface ? toggle.right - radius - 3.0f
                                               : toggle.left + radius + 3.0f;
        brush->SetColor(
            Tint(frame.lightSurface ? theme.surfaceBottom : theme.textSecondary, opacity));
        target->FillEllipse(Oval(Point(knobX, toggle.CenterY()), radius, radius),
                            brush);
    }

    // The accent dots, in the colours they would produce.
    const std::vector<AccentChoice>& accents = AllAccents();
    for (std::size_t i = 0; i < layout.accentSwatches.size() && i < accents.size(); ++i) {
        const Rect& dot = layout.accentSwatches[i];
        ThemeRequest request;
        request.skin = frame.skinKey;
        request.light = frame.lightSurface;
        request.accentHue = accents[i].hue;
        const Color colour = accents[i].hue < 0.0 ? theme.accent : ThemeFor(request).accent;

        brush->SetColor(Tint(colour, opacity));
        target->FillEllipse(
            Oval(Point(dot.CenterX(), dot.CenterY()), dot.Width() * 0.5f,
                          dot.Height() * 0.5f),
            brush);

        const bool chosen = (frame.accentHue < 0.0) == (accents[i].hue < 0.0) &&
                            (accents[i].hue < 0.0 ||
                             std::abs(frame.accentHue - accents[i].hue) < 1.0);
        if (chosen) {
            brush->SetColor(Tint(theme.textPrimary, opacity * 0.9f));
            target->DrawEllipse(
                Oval(Point(dot.CenterX(), dot.CenterY()),
                              dot.Width() * 0.5f + 2.0f, dot.Height() * 0.5f + 2.0f),
                brush, 1.2f);
        }
    }
}

void Renderer::DrawMap(Raster* target, Brush* brush,
                       const Frame& frame) {
    const Theme& theme = frame.theme;
    const Rect& shape = frame.layout.shape;
    const MapLayout layout = ComputeMapLayout(shape);

    // The same header the settings screen wears, with the page's own name.
    const Rect header{shape.left + 20.0f, shape.top + 4.0f, shape.right - 60.0f,
                      shape.top + 46.0f};
    brush->SetColor(Tint(theme.textPrimary, 1.0f));
    labels_.Draw(target, L"Pick a location", {14, 600, DT_VCENTER}, header, brush);

    {
        const Rect& close = layout.close;
        const float inset = close.Width() * 0.28f;
        brush->SetColor(Tint(theme.textSecondary, 0.95f));
        target->DrawLine(Point(close.left + inset, close.top + inset),
                         Point(close.right - inset, close.bottom - inset), brush, 1.8f);
        target->DrawLine(Point(close.right - inset, close.top + inset),
                         Point(close.left + inset, close.bottom - inset), brush, 1.8f);
    }

    // One rule holds at every zoom: water is the darker ground, land a clear step
    // lighter, the coastline brighter than both, and the graticule a hint under
    // all of it. The water is opaque so the surface gradient behind it cannot
    // change the contrast between the two views.
    brush->SetColor(Tint(theme.surfaceBottom, 1.0f));
    target->FillRoundedRectangle(Rounded(layout.area, 10.0f), brush);

    const double spanLat = SpanLat(frame.map);
    const double centerLon = CenterLon(frame.map);
    const double centerLat = CenterLat(frame.map);
    const float scale = layout.area.Width() / static_cast<float>(frame.map.spanLon);

    target->PushClip(layout.area, 10);
    // The graticule first, under the land, so it reads as a grid on the water.
    {
        const double step = frame.map.spanLon > 180.0 ? 30.0 : frame.map.spanLon > 90.0 ? 15.0
                            : frame.map.spanLon > 30.0 ? 5.0 : 1.0;
        brush->SetColor(Tint(theme.textSecondary, 0.12f));

        const double leftLon = centerLon - frame.map.spanLon * 0.5;
        const double rightLon = centerLon + frame.map.spanLon * 0.5;
        const double topLat = std::clamp(centerLat + spanLat * 0.5, -90.0, 90.0);
        const double bottomLat = std::clamp(centerLat - spanLat * 0.5, -90.0, 90.0);

        for (double lon = std::ceil(leftLon / step) * step; lon <= rightLon; lon += step) {
            const float x = layout.area.CenterX() +
                            static_cast<float>((lon - centerLon) * scale);
            target->DrawLine(Point(x, layout.area.top),
                             Point(x, layout.area.bottom), brush, 0.6f);
        }
        for (double lat = std::ceil(bottomLat / step) * step; lat <= topLat; lat += step) {
            const float y = layout.area.CenterY() + static_cast<float>((centerLat - lat) * scale);
            target->DrawLine(Point(layout.area.left, y),
                             Point(layout.area.right, y), brush, 0.6f);
        }
    }

    // A country is a handful of dots on the coarse layer, so anything closer than
    // a continent is drawn from the fine one.
    const bool fine = frame.map.spanLon <= 60.0;
    const Point origin{layout.area.CenterX() - static_cast<float>(centerLon) * scale,
                       layout.area.CenterY() + static_cast<float>(centerLat) * scale};
    target->Coastlines(fine ? kLandOutlineFinePoints : kLandOutlinePoints,
                       fine ? kLandOutlineFineRings : kLandOutlineRings,
                       fine ? kLandOutlineFineRingCount : kLandOutlineRingCount,
                       origin, scale, theme.track, Tint(theme.textPrimary, 0.55f));

    // The place itself: a ring and a cross, where the coordinates say it is.
    {
        const Point at = MapPointFor(frame.map, layout.area, frame.mapLatitude, frame.mapLongitude);
        brush->SetColor(Tint(theme.accent, 0.95f));
        target->DrawEllipse(
            Oval(Point(at.x, at.y), 7.0f, 7.0f), brush, 1.6f);
        target->DrawLine(Point(at.x - 12.0f, at.y), Point(at.x - 3.0f, at.y),
                         brush, 1.4f);
        target->DrawLine(Point(at.x + 3.0f, at.y), Point(at.x + 12.0f, at.y),
                         brush, 1.4f);
        target->DrawLine(Point(at.x, at.y - 12.0f), Point(at.x, at.y - 3.0f),
                         brush, 1.4f);
        target->DrawLine(Point(at.x, at.y + 3.0f), Point(at.x, at.y + 12.0f),
                         brush, 1.4f);
    }

    target->PopClip();

    brush->SetColor(Tint(theme.divider, 0.6f));
    target->DrawRoundedRectangle(Rounded(layout.area, 10.0f), brush, 1.0f);

    // The coordinates the crosshair stands on, and the buttons that move the map.
    {
        const std::wstring text = FormatCoordinates(frame.mapLatitude, frame.mapLongitude);
        brush->SetColor(Tint(theme.textPrimary, 0.9f));
        labels_.Draw(target, text, captionFormat_,
                          layout.readout, brush);
    }

    const auto button = [&](const Rect& area, const wchar_t* word) {
        brush->SetColor(Tint(theme.controlFill, 0.9f));
        target->FillRoundedRectangle(Rounded(area, 7.0f), brush);
        brush->SetColor(Tint(theme.textPrimary, 0.95f));
        labels_.Draw(target, word, actionFormat_,
                          area, brush);
    };
    button(layout.zoomOut, L"\u2212");
    button(layout.zoomIn, L"+");
    button(layout.back, L"Done");
}

}  // namespace di::ui
