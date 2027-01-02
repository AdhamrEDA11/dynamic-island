#include "ui/SettingsView.h"

#include "notify/DemoSounds.h"
#include "ui/Layout.h"

#include <algorithm>
#include <cmath>

namespace di::ui {
namespace {

bool Contains(const Rect& rect, Point point) {
    return point.x >= rect.left && point.x < rect.right && point.y >= rect.top &&
           point.y < rect.bottom;
}

}  // namespace

float RowHeightFor(const Row& row) {
    return row.note.empty() ? settings::kRowHeight : settings::kNoteRowHeight;
}

float SettingsHeightFor(const SettingsModel& model) {
    float height =
        settings::kHeaderHeight + settings::kTabHeight + 2.0f * settings::kPadding;
    for (const int index : model.TabRows()) {
        height += RowHeightFor(model.Rows()[static_cast<std::size_t>(index)]);
    }
    return height;
}

float SettingsViewportHeight(float desired, float minimum, float padding,
                             unsigned dpi, int workHeight) {
    const float scale = static_cast<float>(dpi ? dpi : 96) / 96.0f;
    const float available = static_cast<float>(workHeight) / scale - 12.0f;
    const int pixelWidth = std::max(1, static_cast<int>(
        std::lround((settings::kWidth + 2 * padding) * scale)));
    const int pixelHeight = kSurfacePixels / pixelWidth;
    const float budget = std::floor(static_cast<float>(pixelHeight) / scale - 2 * padding);
    return std::min(desired, std::max(minimum, std::min(available, budget)));
}

SettingsLayout ComputeSettingsLayout(const SettingsModel& model, Rect window, float scroll) {
    SettingsLayout layout;

    layout.close = Rect{window.right - settings::kPadding - settings::kCloseSize,
                        window.top + (settings::kHeaderHeight - settings::kCloseSize) * 0.5f,
                        window.right - settings::kPadding,
                        window.top + (settings::kHeaderHeight + settings::kCloseSize) * 0.5f};

    // The pages, evenly spread across the width, with a bar under the one
    // that is showing.
    const float tabWidth = (window.Width() - 2.0f * settings::kPadding) / kTabCount;
    const float tabTop = window.top + settings::kHeaderHeight;
    for (int index = 0; index < kTabCount; ++index) {
        layout.tabs.push_back(Rect{window.left + settings::kPadding + tabWidth * index, tabTop,
                                   window.left + settings::kPadding + tabWidth * (index + 1),
                                   tabTop + settings::kTabHeight});
    }
    const int currentTab = static_cast<int>(model.CurrentTab());
    if (currentTab >= 0 && currentTab < static_cast<int>(layout.tabs.size())) {
        const Rect& tab = layout.tabs[static_cast<std::size_t>(currentTab)];
        layout.tabIndicator = Rect{tab.left + 6.0f, tab.bottom - 2.0f, tab.right - 6.0f,
                                   tab.bottom};
    }

    layout.viewport = Rect{window.left + settings::kPadding,
                           tabTop + settings::kTabHeight + 10.0f,
                           window.right - settings::kPadding,
                           window.bottom - settings::kPadding};

    layout.rowIndices = model.TabRows();
    layout.contentHeight = 0.0f;
    for (const int index : layout.rowIndices) {
        layout.contentHeight += RowHeightFor(model.Rows()[static_cast<std::size_t>(index)]);
    }
    layout.maxScroll = std::max(0.0f, layout.contentHeight - layout.viewport.Height());

    const float offset = std::clamp(scroll, 0.0f, layout.maxScroll);

    layout.rows.reserve(layout.rowIndices.size());
    layout.values.resize(layout.rowIndices.size());
    layout.controls.resize(layout.rowIndices.size());
    layout.secondary.resize(layout.rowIndices.size());
    layout.tertiary.resize(layout.rowIndices.size());
    layout.notes.resize(layout.rowIndices.size());

    float y = layout.viewport.top - offset;
    for (std::size_t position = 0; position < layout.rowIndices.size(); ++position) {
        const Row& row = model.Rows()[static_cast<std::size_t>(layout.rowIndices[position])];
        const float height = RowHeightFor(row);
        const Rect line{layout.viewport.left, y, layout.viewport.right, y + height};
        layout.rows.push_back(line);
        y += height;

        const float middle = line.CenterY();
        layout.values[position] = Rect{line.right - settings::kValueWidth, line.top,
                                       line.right - settings::kPadding, line.bottom};

        switch (row.kind) {
            case RowKind::Toggle:
                layout.controls[position] = Rect{
                    line.right - settings::kSwitchWidth, middle - settings::kSwitchHeight * 0.5f,
                    line.right, middle + settings::kSwitchHeight * 0.5f};
                break;
            case RowKind::Prayer:
                // The switch at the end, then the lead time and its two buttons
                // before it, so the row reads left to right as name, time, on.
                layout.controls[position] = Rect{
                    line.right - settings::kSwitchWidth, middle - settings::kSwitchHeight * 0.5f,
                    line.right, middle + settings::kSwitchHeight * 0.5f};
                layout.tertiary[position] = Rect{
                    layout.controls[position].left - 6.0f - settings::kStepButton,
                    middle - settings::kStepButton * 0.5f,
                    layout.controls[position].left - 6.0f,
                    middle + settings::kStepButton * 0.5f};
                layout.secondary[position] = Rect{
                    layout.tertiary[position].left - 6.0f - settings::kStepButton,
                    middle - settings::kStepButton * 0.5f, layout.tertiary[position].left - 6.0f,
                    middle + settings::kStepButton * 0.5f};
                break;
            case RowKind::Number:
            case RowKind::Time:
                layout.controls[position] = Rect{line.right - settings::kStepButton,
                                                 middle - settings::kStepButton * 0.5f, line.right,
                                                 middle + settings::kStepButton * 0.5f};
                layout.secondary[position] =
                    Rect{line.right - settings::kStepButton * 2.0f - 6.0f,
                         middle - settings::kStepButton * 0.5f,
                         line.right - settings::kStepButton - 6.0f,
                         middle + settings::kStepButton * 0.5f};
                break;
            case RowKind::Hue:
                layout.controls[position] = Rect{
                    line.right - settings::kSliderWidth, middle - settings::kSliderHeight * 0.5f,
                    line.right, middle + settings::kSliderHeight * 0.5f};
                break;
            case RowKind::Choice:
                layout.controls[position] =
                    Rect{line.right - 20.0f, middle - 10.0f, line.right, middle + 10.0f};
                break;
            case RowKind::Demo: {
                const float right = line.right - 4.0f;
                layout.controls[position] = Rect{right - 72.0f, middle - 15.0f, right, middle + 15.0f};
                layout.secondary[position] = layout.controls[position].Offset(-80.0f, 0.0f);
                layout.notes[position] = Rect{line.left + settings::kNoteInset, middle,
                                               line.right - 166.0f, line.bottom - 5.0f};
                break;
            }
            case RowKind::Action: {
                // A row that names a file puts its label and buttons on the first
                // line and gives the name the whole width of the second, so the
                // name never has to share a line with the buttons beside it.
                const float centerY =
                    row.note.empty() ? middle : line.top + settings::kNoteTopLine;
                layout.controls[position] = Rect{line.right - settings::kActionWidth,
                                                 centerY - settings::kActionHeight * 0.5f,
                                                 line.right,
                                                 centerY + settings::kActionHeight * 0.5f};
                // The way back to automatic sits beside the button. The slot is
                // reserved on the rows set to automatic too, so the button is in
                // the same place on every row of the page.
                if (!row.note.empty() || row.value == "chosen") {
                    layout.secondary[position] = Rect{
                        layout.controls[position].left - 8.0f - settings::kResetWidth,
                        layout.controls[position].top,
                        layout.controls[position].left - 8.0f,
                        layout.controls[position].bottom};
                }
                if (!row.note.empty()) {
                    const Rect& reset = layout.secondary[position];
                    layout.tertiary[position] = Rect{reset.left - 58.0f, reset.top,
                                                      reset.left - 8.0f, reset.bottom};
                    // One column for the name, the same on every row: from the
                    // row's own inset to its right edge, on the line below the
                    // buttons.
                    layout.notes[position] = Rect{
                        line.left + settings::kNoteInset,
                        line.bottom - 22.0f,
                        line.right - 4.0f,
                        line.bottom - 4.0f};
                }
                break;
            }
            case RowKind::Section:
                break;
        }
    }

    // A thumb that shows how much of the page is on screen, and where.
    layout.showScrollbar = layout.maxScroll > 0.0f;
    if (layout.showScrollbar) {
        layout.scrollTrack = Rect{window.right - settings::kScrollInset, layout.viewport.top,
                                  window.right - settings::kScrollInset + settings::kScrollWidth,
                                  layout.viewport.bottom};
        const float visible = layout.viewport.Height();
        const float thumbHeight =
            std::max(28.0f, visible * (visible / std::max(visible, layout.contentHeight)));
        const float travel = layout.scrollTrack.Height() - thumbHeight;
        const float position = layout.maxScroll > 0.0f ? offset / layout.maxScroll : 0.0f;
        const float top = layout.scrollTrack.top + travel * position;
        layout.scrollThumb =
            Rect{layout.scrollTrack.left, top, layout.scrollTrack.right, top + thumbHeight};
    }

    return layout;
}

float ClampScroll(float scroll, const SettingsLayout& layout) {
    return std::clamp(scroll, 0.0f, layout.maxScroll);
}

float RevealRow(float scroll, const SettingsLayout& layout, int modelRow) {
    const auto it = std::find(layout.rowIndices.begin(), layout.rowIndices.end(), modelRow);
    const float offset = ClampScroll(scroll, layout);
    if (it == layout.rowIndices.end()) {
        return offset;
    }
    const Rect& line = layout.rows[static_cast<std::size_t>(it - layout.rowIndices.begin())];
    const float delta = std::min(0.0f, line.top - layout.viewport.top) +
                        std::max(0.0f, line.bottom - layout.viewport.bottom);
    // Fractional DPI can leave a sub-pixel difference at the viewport edge.
    return std::abs(delta) < 0.001f ? offset : ClampScroll(offset + delta, layout);
}

void FocusAfterScroll(SettingsModel& model, const SettingsLayout& layout) {
    const int previous = model.Focus();
    int nearest = static_cast<int>(model.Rows().size()) + 1;
    for (std::size_t i = 0; i < layout.rows.size(); ++i) {
        const Rect& row = layout.rows[i];
        if (row.top < layout.viewport.top || row.bottom > layout.viewport.bottom) {
            continue;
        }
        const int index = layout.rowIndices[i];
        const int distance = std::abs(index - previous);
        if (distance < nearest && model.FocusRow(index)) {
            nearest = distance;
        }
    }
}

SettingsHit HitTestSettings(const SettingsLayout& layout, Point point) {
    SettingsHit hit;
    if (Contains(layout.close, point)) {
        hit.close = true;
        return hit;
    }

    for (std::size_t index = 0; index < layout.tabs.size(); ++index) {
        if (Contains(layout.tabs[index], point)) {
            hit.tab = static_cast<int>(index);
            return hit;
        }
    }

    // Rows are clipped to the viewport: a row scrolled past the edge is not there
    // to click, even though its rectangle still exists.
    if (!Contains(layout.viewport, point)) {
        return hit;
    }

    for (std::size_t position = 0; position < layout.rows.size(); ++position) {
        if (!Contains(layout.rows[position], point)) {
            continue;
        }
        hit.row = layout.rowIndices[position];
        const Rect& control = layout.controls[position];
        const bool slider = control.Width() >= settings::kSliderWidth - 0.5f;
        hit.onControl = slider ? Contains(control.Expanded(8.0f), point) : Contains(control, point);
        hit.onSecondary =
            position < layout.secondary.size() && Contains(layout.secondary[position], point);
        hit.onTertiary =
            position < layout.tertiary.size() && Contains(layout.tertiary[position], point);
        if (hit.onControl && position < layout.controls.size() &&
            layout.controls[position].Width() > settings::kSliderWidth - 0.5f) {
            const Rect& track = layout.controls[position];
            hit.fraction =
                std::clamp((point.x - track.left) / std::max(1.0f, track.Width()), 0.0f, 1.0f);
        }
        return hit;
    }
    return hit;
}

const wchar_t* RowLabel(const std::string& id) {
    if (const auto* demo = notify::FindDemo(id)) {
        return demo->title;
    }
    struct LabelEntry {
        const char* id;
        const wchar_t* label;
    };
    static constexpr LabelEntry kLabels[] = {
        {"skin", L"Surface"},
        {"surface", L"Light surface"},
        {"accent", L"Accent"},
        {"method", L"Calculation"},
        {"asr", L"Asr school"},
        {"highLatitude", L"High latitude"},
        {"latitude", L"Latitude"},
        {"longitude", L"Longitude"},
        {"cities", L"Find a city"},
        {"week", L"Weekly timetable"},
        {"qibla", L"Qibla direction"},
        {"adjust0", L"Fajr adjustment"},
        {"adjust1", L"Sunrise adjustment"},
        {"adjust2", L"Dhuhr adjustment"},
        {"adjust3", L"Asr adjustment"},
        {"adjust4", L"Maghrib adjustment"},
        {"adjust5", L"Isha adjustment"},
        {"resetOffsets", L"Time adjustments"},
        {"classicPanel", L"Classic panel"},
        {"fastingCountdown", L"Fasting countdown"},
        {"adhkar", L"Hover adhkar"},
        {"reduceMotion", L"Reduce motion"},
        {"globalShortcut", L"Show island · Ctrl + Alt + I"},
        {"shortcuts", L"Keyboard shortcuts"},
        {"clearCities", L"Recent cities"},
        {"pickOnMap", L"Pick on map"},
        {"adhanEnabled", L"Reminders"},
        {"prayer0", L"Fajr"},
        {"prayer1", L"Sunrise"},
        {"prayer2", L"Dhuhr"},
        {"prayer3", L"Asr"},
        {"prayer4", L"Maghrib"},
        {"prayer5", L"Isha"},
        {"volume", L"Volume"},
        {"playSound", L"Adhan audio"},
        {"silentMode", L"Silent mode"},
        {"demoVolume", L"Adhan volume"},
        {"demoTarget", L"Apply to"},
        {"quietHours", L"Quiet hours"},
        {"quietStart", L"Quiet from"},
        {"quietEnd", L"Quiet until"},
        {"adhanSound", L"Shared voice"},
        {"sound0", L"Fajr"},
        {"sound1", L"Sunrise"},
        {"sound2", L"Dhuhr"},
        {"sound3", L"Asr"},
        {"sound4", L"Maghrib"},
        {"sound5", L"Isha"},
        {"testSound", L"Test Fajr sound"},
        {"startWithWindows", L"Start with Windows"},
        {"alwaysOnTop", L"Always on top"},
        {"resetPosition", L"Reset position"},
    };
    for (const LabelEntry& entry : kLabels) {
        if (id == entry.id) {
            return entry.label;
        }
    }
    return L"";
}

const wchar_t* TabTitle(Tab tab) {
    switch (tab) {
        case Tab::Appearance:
            return L"Look";
        case Tab::Prayer:
            return L"Prayer";
        case Tab::Adhan:
            return L"Adhan";
        case Tab::Sound:
            return L"Sound";
        case Tab::Demos:
            return L"Demos";
        case Tab::App:
            return L"App";
    }
    return L"";
}

SettingsStep StepForKey(SettingsKey key) {
    SettingsStep step;
    step.handled = true;
    switch (key) {
        case SettingsKey::Up:
            step.moveFocus = -1;
            break;
        case SettingsKey::Down:
            step.moveFocus = 1;
            break;
        case SettingsKey::Left:
            step.adjust = -1;
            break;
        case SettingsKey::Right:
            step.adjust = 1;
            break;
        case SettingsKey::PageUp:
            step.scrollBy = -settings::kWheelStep * 3.0f;
            break;
        case SettingsKey::PageDown:
            step.scrollBy = settings::kWheelStep * 3.0f;
            break;
        case SettingsKey::Home:
            step.moveFocus = -1000;  // clamped by the model to the first row
            break;
        case SettingsKey::End:
            step.moveFocus = 1000;
            break;
        case SettingsKey::Activate:
            step.activate = true;
            break;
        case SettingsKey::Close:
            step.close = true;
            break;
        case SettingsKey::Unknown:
            step.handled = false;
            break;
    }
    return step;
}

SettingsClickStep StepForClick(const SettingsModel& model, const SettingsLayout& layout,
                               Point point) {
    SettingsClickStep step;
    const SettingsHit hit = HitTestSettings(layout, point);
    if (hit.close) {
        step.close = true;
        step.handled = true;
        return step;
    }
    if (hit.tab >= 0) {
        step.tab = hit.tab;
        step.handled = true;
        return step;
    }
    if (hit.row < 0) {
        return step;
    }

    step.focus = hit.row;
    step.handled = true;

    const Row& row = model.Rows()[static_cast<std::size_t>(hit.row)];
    if (!row.enabled) {
        return {};
    }
    switch (row.kind) {
        case RowKind::Toggle:
            step.adjust = 1;
            break;
        case RowKind::Prayer:
            if (hit.onControl) {
                step.togglePrayer = true;
            } else if (hit.onSecondary) {
                step.adjust = -1;
            } else if (hit.onTertiary) {
                step.adjust = 1;
            }
            break;
        case RowKind::Number:
        case RowKind::Time:
            step.adjust = hit.onSecondary ? -1 : (hit.onControl ? 1 : 0);
            break;
        case RowKind::Choice:
            // The whole row cycles; the chevron just says it can.
            step.adjust = 1;
            break;
        case RowKind::Hue:
            step.hue = hit.onControl ? hit.fraction : -1.0f;
            break;
        case RowKind::Demo:
            step.activate = hit.onControl;
            step.preview = hit.onSecondary;
            break;
        case RowKind::Action:
            step.activate = hit.onControl;
            step.preview = hit.onTertiary;
            // The reserved slot beside the button only clears a choice that is
            // actually set; on an automatic row it is empty and does nothing.
            step.reset = hit.onSecondary && row.value == "chosen";
            break;
        case RowKind::Section:
            step.handled = false;
            break;
    }
    return step;
}

}  // namespace di::ui
