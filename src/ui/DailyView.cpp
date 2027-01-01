#include "ui/DailyView.h"

#include <algorithm>
#include <cmath>

namespace di::ui {
namespace {
constexpr float kFastHeight = 44;
constexpr float kSkyHeight = 151;
bool Inside(Rect area, Point p) {
    return p.x >= area.left && p.x < area.right && p.y >= area.top && p.y < area.bottom;
}
}  // namespace

Sky SkyFor(const prayer::Day& day, double now) {
    const auto near = [now](double time) { return std::fmod(now - time + 24.0, 24.0); };
    if (!std::isfinite(day.sunrise) || !std::isfinite(day.maghrib))
        return now >= 6 && now < 18 ? Sky::Day : Sky::Night;
    if (near(day.sunrise - 0.8) < 1.45) return Sky::Dawn;
    if (near(day.maghrib - 0.9) < 1.55) return Sky::Sunset;
    return near(day.sunrise) < std::fmod(day.maghrib - day.sunrise + 24.0, 24.0)
        ? Sky::Day : Sky::Night;
}

std::wstring PlaceName(prayer::Coordinates place) {
    if (const auto* city = prayer::CityAt(place)) return city->Name();
    return L"Custom location";
}

Rect DhikrArea(const IslandLayout& island, bool dashboard) {
    const auto& r = island.shape;
    const float top = r.top + (dashboard ? kSkyHeight + 6 : panel::kContentBottom + 4);
    return {r.left + 14, top, r.right - 14, top + kDhikrHeight - 4};
}

float HomeHeight(bool hasSession, bool timeline, bool multiple, bool fasting, bool adhkar) {
    return 318.0f + (adhkar ? kDhikrHeight : 0) + (fasting ? kFastHeight : 0) +
        (hasSession ? 80.0f + (timeline ? 22.0f : 0.0f) +
        (multiple ? 24.0f : 0.0f) : 0.0f);
}

HomeLayout HomePositions(const IslandLayout& island, const MediaView& media, bool fasting, bool adhkar) {
    HomeLayout h;
    const auto& r = island.shape;
    const float x = r.left, end = r.right;
    h.scene = {x, r.top, end, r.top + kSkyHeight};
    h.settings = {end - 108, r.top + 12, end - 14, r.top + 44};
    h.quiet = {end - 204, r.top + 12, end - 114, r.top + 44};
    h.location = {x + 12, r.top + 12, h.quiet.left - 6, r.top + 44};
    if (adhkar) h.dhikr = DhikrArea(island, true);
    const float y = r.top + (adhkar ? kDhikrHeight : 0);
    h.date = {x + 16, y + 155, end - 128, y + 187};
    h.week = {end - 126, y + 155, end - 13, y + 187};
    const float step = (r.Width() - 24) / 6;
    for (int i = 0; i < prayer::kPrayerCount; ++i) {
        const float left = x + 12 + step * static_cast<float>(i);
        h.times[static_cast<std::size_t>(i)] = {left + 1, y + 190, left + step - 1, y + 256};
    }
    const float footer = y + (fasting ? kFastHeight : 0);
    if (fasting) h.fasting = {x + 19, y + 260, end - 19, footer + 260};
    h.qibla = {x + 14, footer + 269, x + 103, footer + 305};
    h.pin = {end - 92, h.qibla.top, end - 14, h.qibla.bottom};
    h.palette = {h.pin.left - 52, h.pin.top, h.pin.left - 7, h.pin.bottom};
    h.demos = {h.qibla.right + 7, h.pin.top, h.palette.left - 7, h.pin.bottom};
    if (media.hasSession) {
        IslandLayout player = island;
        player.shape.top = footer + 318;
        h.media = ComputePanelLayout(player, media);
        h.media.settingsButton = {};
        h.media.skinSwatches.clear();
        h.media.accentSwatches.clear();
        h.media.lightToggle = {};
        h.media.divider = {x + 16, footer + 317, end - 16, footer + 318};
    }
    return h;
}

Target HomeHit(const HomeLayout& h, Point p) {
    if (Inside(h.settings, p)) return {Action::Settings};
    if (Inside(h.quiet, p)) return {Action::Quiet};
    if (Inside(h.location, p)) return {Action::Location};
    if (Inside(h.week, p) || Inside(h.date, p) || Inside(h.fasting, p)) return {Action::Week};
    if (Inside(h.qibla, p)) return {Action::Qibla};
    if (Inside(h.demos, p)) return {Action::Demos};
    if (Inside(h.pin, p)) return {Action::Pin};
    if (Inside(h.palette, p)) return {Action::Palette};
    for (int i = 0; i < prayer::kPrayerCount; ++i)
        if (Inside(h.times[static_cast<std::size_t>(i)], p)) return {Action::Prayer, i};
    return {};
}

Rect ToolLayout::Row(int i) const {
    const float y = list.top + rowHeight * static_cast<float>(i);
    return {list.left, y, list.right, y + rowHeight};
}

ToolLayout ToolPositions(Rect r, Tool page) {
    const float l = r.left + 16, end = r.right - 16, y = r.top;
    ToolLayout t;
    t.back = {end - 52, y + 12, end, y + 42};
    t.title = {l + 3, y + 11, t.back.left - 4, y + 41};
    t.subheading = {l + 3, y + 44, end, y + 63};
    t.primary = {r.CenterX() + 4, r.bottom - 49, end, r.bottom - 14};
    t.secondary = {l, t.primary.top, r.CenterX() - 4, t.primary.bottom};
    t.previous = {l, y + 71, l + 40, y + 104};
    t.next = {end - 40, y + 71, end, y + 104};
    t.centre = {l + 47, y + 71, end - 47, y + 104};
    t.search = {l, y + 69, end, y + 105};
    t.clear = {end - 38, y + 69, end, y + 105};
    t.list = {l, y + (page == Tool::Week ? 132.0f : 112.0f), end, t.primary.top - 9};
    t.count = page == Tool::Week ? 7 : std::clamp(static_cast<int>(t.list.Height() / 34), 1, 7);
    t.rowHeight = t.list.Height() / static_cast<float>(t.count);
    if (page == Tool::Cities) {
        t.previous = {l, t.primary.top, l + 42, t.primary.bottom};
        t.next = {t.secondary.right - 42, t.primary.top, t.secondary.right, t.primary.bottom};
        t.centre = {t.previous.right, t.primary.top, t.next.left, t.primary.bottom};
    }
    return t;
}

Target ToolHit(const ToolLayout& t, const ToolView& tool, Point p) {
    if (Inside(t.back, p)) return {Action::Back};
    if (tool.page == Tool::Week) {
        if (Inside(t.previous, p)) return {Action::Earlier};
        if (Inside(t.next, p)) return {Action::Later};
        if (Inside(t.centre, p)) return {Action::Today};
        if (Inside(t.primary, p)) return {Action::Export};
        if (Inside(t.secondary, p)) return {Action::Copy};
    } else if (tool.page == Tool::Qibla) {
        if (Inside(t.primary, p)) return {Action::Location};
        if (Inside(t.secondary, p)) return {Action::Week};
    } else if (tool.page == Tool::Cities) {
        if (Inside(t.clear, p)) return {Action::Clear};
        if (Inside(t.primary, p)) return {Action::Map};
        if (Inside(t.previous, p)) return {Action::Up};
        if (Inside(t.next, p)) return {Action::Down};
        for (int i = 0; i < t.count && tool.scroll + i < static_cast<int>(tool.cities.size()); ++i)
            if (Inside(t.Row(i), p)) return {Action::City, tool.scroll + i};
    }
    return {};
}

void MoveCity(ToolView& view, int delta, int pageSize) {
    const int count = static_cast<int>(view.cities.size());
    if (pageSize > 1 && std::abs(delta) == pageSize) {
        // Page arrows advance the entire viewport, even with the first row selected.
        view.scroll = std::clamp(view.scroll + delta, 0, std::max(0, count - pageSize));
    }
    view.selected = std::clamp(view.selected + delta, 0, std::max(0, count - 1));
    view.scroll = std::clamp(view.scroll, std::max(0, view.selected - pageSize + 1),
                             std::min(view.selected, std::max(0, count - pageSize)));
}

}  // namespace di::ui
