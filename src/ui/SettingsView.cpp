#include "ui/SettingsView.h"

#include <algorithm>
#include <cmath>

namespace di::ui {
namespace {

bool Contains(const Rect& rect, Point point) {
    return point.x >= rect.left && point.x < rect.right && point.y >= rect.top &&
           point.y < rect.bottom;
}

float RowHeight(RowKind kind) {
    return kind == RowKind::Section ? settings::kSectionHeight : settings::kRowHeight;
}

}  // namespace

SettingsLayout ComputeSettingsLayout(const SettingsModel& model, Rect window, float scroll) {
    SettingsLayout layout;

    layout.close = Rect{window.right - settings::kPadding - settings::kCloseSize,
                        window.top + (settings::kHeaderHeight - settings::kCloseSize) * 0.5f,
                        window.right - settings::kPadding,
                        window.top + (settings::kHeaderHeight + settings::kCloseSize) * 0.5f};

    layout.viewport = Rect{window.left + settings::kPadding,
                           window.top + settings::kHeaderHeight,
                           window.right - settings::kPadding,
                           window.bottom - settings::kPadding};

    float content = 0.0f;
    for (const Row& row : model.Rows()) {
        content += RowHeight(row.kind);
    }
    layout.contentHeight = content;
    layout.maxScroll = std::max(0.0f, content - layout.viewport.Height());

    const float offset = std::clamp(scroll, 0.0f, layout.maxScroll);

    layout.rows.reserve(model.Rows().size());
    layout.values.resize(model.Rows().size());
    layout.controls.resize(model.Rows().size());
    layout.secondary.resize(model.Rows().size());

    float y = layout.viewport.top - offset;
    for (std::size_t index = 0; index < model.Rows().size(); ++index) {
        const Row& row = model.Rows()[index];
        const float height = RowHeight(row.kind);
        const Rect line{layout.viewport.left, y, layout.viewport.right, y + height};
        layout.rows.push_back(line);
        y += height;

        if (row.kind == RowKind::Section) {
            continue;
        }

        const float middle = line.CenterY();
        layout.values[index] = Rect{line.right - settings::kValueWidth, line.top,
                                    line.right - settings::kPadding, line.bottom};

        switch (row.kind) {
            case RowKind::Toggle: {
                layout.controls[index] = Rect{
                    line.right - settings::kSwitchWidth, middle - settings::kSwitchHeight * 0.5f,
                    line.right, middle + settings::kSwitchHeight * 0.5f};
                break;
            }
            case RowKind::Number: {
                layout.controls[index] = Rect{line.right - settings::kStepButton,
                                              middle - settings::kStepButton * 0.5f, line.right,
                                              middle + settings::kStepButton * 0.5f};
                layout.secondary[index] =
                    Rect{line.right - settings::kStepButton * 2.0f - 6.0f,
                         middle - settings::kStepButton * 0.5f,
                         line.right - settings::kStepButton - 6.0f,
                         middle + settings::kStepButton * 0.5f};
                break;
            }
            case RowKind::Hue: {
                layout.controls[index] = Rect{
                    line.right - settings::kSliderWidth, middle - settings::kSliderHeight * 0.5f,
                    line.right, middle + settings::kSliderHeight * 0.5f};
                break;
            }
            case RowKind::Choice: {
                layout.controls[index] = Rect{line.right - 24.0f, middle - 12.0f, line.right,
                                              middle + 12.0f};
                break;
            }
            case RowKind::Action: {
                layout.controls[index] = Rect{line.right - settings::kActionWidth,
                                              middle - settings::kActionHeight * 0.5f, line.right,
                                              middle + settings::kActionHeight * 0.5f};
                break;
            }
            case RowKind::Time: {
                layout.controls[index] = Rect{line.right - settings::kStepButton,
                                              middle - settings::kStepButton * 0.5f, line.right,
                                              middle + settings::kStepButton * 0.5f};
                layout.secondary[index] =
                    Rect{line.right - settings::kStepButton * 2.0f - 6.0f,
                         middle - settings::kStepButton * 0.5f,
                         line.right - settings::kStepButton - 6.0f,
                         middle + settings::kStepButton * 0.5f};
                break;
            }
            case RowKind::Section:
                break;
        }
    }

    // A thumb that shows how much of the list is on screen, and where.
    layout.showScrollbar = layout.maxScroll > 0.0f;
    if (layout.showScrollbar) {
        layout.scrollTrack = Rect{window.right - settings::kScrollInset,
                                  layout.viewport.top,
                                  window.right - settings::kScrollInset + settings::kScrollWidth,
                                  layout.viewport.bottom};
        const float visible = layout.viewport.Height();
        const float thumbHeight =
            std::max(28.0f, visible * (visible / std::max(visible, layout.contentHeight)));
        const float travel = layout.scrollTrack.Height() - thumbHeight;
        const float position = layout.maxScroll > 0.0f ? offset / layout.maxScroll : 0.0f;
        const float top = layout.scrollTrack.top + travel * position;
        layout.scrollThumb = Rect{layout.scrollTrack.left, top, layout.scrollTrack.right,
                                  top + thumbHeight};
    }

    return layout;
}

float ClampScroll(float scroll, const SettingsLayout& layout) {
    return std::clamp(scroll, 0.0f, layout.maxScroll);
}

SettingsHit HitTestSettings(const SettingsLayout& layout, Point point) {
    SettingsHit hit;
    if (Contains(layout.close, point)) {
        hit.close = true;
        return hit;
    }

    // Rows are clipped to the viewport: a row scrolled past the edge is not there
    // to click, even though its rectangle still exists.
    if (!Contains(layout.viewport, point)) {
        return hit;
    }

    for (std::size_t index = 0; index < layout.rows.size(); ++index) {
        if (!Contains(layout.rows[index], point)) {
            continue;
        }
        hit.row = static_cast<int>(index);
        hit.onControl = index < layout.controls.size() && Contains(layout.controls[index], point);
        hit.onSecondary =
            index < layout.secondary.size() && Contains(layout.secondary[index], point);
        if (hit.onControl && index < layout.controls.size() &&
            layout.controls[index].Width() > settings::kSliderWidth - 0.5f) {
            const Rect& track = layout.controls[index];
            hit.fraction = std::clamp((point.x - track.left) / std::max(1.0f, track.Width()), 0.0f,
                                      1.0f);
        }
        return hit;
    }
    return hit;
}

}  // namespace di::ui

namespace di::ui {
namespace {

// Every row's words, in the order the model builds them. The ids are stable so
// a settings file never depends on this table.
struct LabelEntry {
    const char* id;
    const wchar_t* label;
};

constexpr LabelEntry kLabels[] = {
    {"skin", L"SURFACE"},
    {"surface", L"LIGHT SURFACE"},
    {"accent", L"ACCENT"},
    {"method", L"CALCULATION"},
    {"asr", L"ASR SCHOOL"},
    {"highLatitude", L"HIGH LATITUDE"},
    {"latitude", L"LATITUDE"},
    {"longitude", L"LONGITUDE"},
    {"adhanEnabled", L"REMINDERS"},
    {"prayer0", L"FAJR"},
    {"prayer1", L"SUNRISE"},
    {"prayer2", L"DHUHR"},
    {"prayer3", L"ASR"},
    {"prayer4", L"MAGHRIB"},
    {"prayer5", L"ISHA"},
    {"before0", L"FAJR, MINUTES BEFORE"},
    {"before1", L"SUNRISE, MINUTES BEFORE"},
    {"before2", L"DHUHR, MINUTES BEFORE"},
    {"before3", L"ASR, MINUTES BEFORE"},
    {"before4", L"MAGHRIB, MINUTES BEFORE"},
    {"before5", L"ISHA, MINUTES BEFORE"},
    {"volume", L"VOLUME"},
    {"quietHours", L"QUIET HOURS"},
    {"quietStart", L"QUIET FROM"},
    {"quietEnd", L"QUIET UNTIL"},
    {"testSound", L"TEST THE ADHAN"},
    {"startWithWindows", L"START WITH WINDOWS"},
    {"alwaysOnTop", L"ALWAYS ON TOP"},
    {"resetPosition", L"RESET POSITION"},
};

struct SectionEntry {
    const char* id;
    const wchar_t* title;
};

constexpr SectionEntry kSections[] = {
    {"appearance", L"APPEARANCE"},
    {"prayer", L"PRAYER TIMES"},
    {"adhan", L"ADHAN"},
    {"app", L"THIS ISLAND"},
};

}  // namespace

const wchar_t* RowLabel(const std::string& id) {
    for (const LabelEntry& entry : kLabels) {
        if (id == entry.id) {
            return entry.label;
        }
    }
    return L"";
}

const wchar_t* SectionTitle(const std::string& id) {
    for (const SectionEntry& entry : kSections) {
        if (id == entry.id) {
            return entry.title;
        }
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
            step.scrollBy = -kWheelStep * 3.0f;
            break;
        case SettingsKey::PageDown:
            step.scrollBy = kWheelStep * 3.0f;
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
    if (hit.row < 0) {
        return step;
    }

    step.focus = hit.row;
    step.handled = true;

    const Row& row = model.Rows()[static_cast<std::size_t>(hit.row)];
    switch (row.kind) {
        case RowKind::Toggle:
            step.adjust = 1;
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
        case RowKind::Action:
            step.activate = hit.onControl;
            break;
        case RowKind::Section:
            step.handled = false;
            break;
    }
    return step;
}

}  // namespace di::ui
