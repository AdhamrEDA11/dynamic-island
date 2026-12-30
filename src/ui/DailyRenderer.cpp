#include "ui/Renderer.h"

#include <algorithm>
#include <cmath>
#include <cwchar>
#include <numbers>

namespace di::ui {
namespace {

using D2D1::Point2F;
using D2D1::RectF;
constexpr float pi = std::numbers::pi_v<float>;

Color Ink(unsigned rgb, float alpha = 1) {
    return {float((rgb >> 16) & 255) / 255, float((rgb >> 8) & 255) / 255,
            float(rgb & 255) / 255, alpha};
}

D2D1_RECT_F Box(Rect r) { return RectF(r.left, r.top, r.right, r.bottom); }

// Primitives share one solid brush and the renderer's immutable type formats.
struct Canvas {
    ID2D1RenderTarget* target;
    ID2D1SolidColorBrush* brush;
    float alpha;

    void Tint(Color c, float opacity = 1) const {
        brush->SetColor(D2D1::ColorF(c.r, c.g, c.b, alpha * c.a * opacity));
    }
    void Text(Rect r, const std::wstring& text, IDWriteTextFormat* font, Color c) const {
        Tint(c);
        target->DrawTextW(text.c_str(), static_cast<UINT32>(text.size()), font, Box(r), brush,
                          D2D1_DRAW_TEXT_OPTIONS_CLIP);
    }
    void Fill(Rect r, float radius, Color c, float opacity = 1) const {
        Tint(c, opacity);
        target->FillRoundedRectangle(D2D1::RoundedRect(Box(r), radius, radius), brush);
    }
    void Edge(Rect r, float radius, Color c, float opacity = 1) const {
        Tint(c, opacity);
        target->DrawRoundedRectangle(D2D1::RoundedRect(Box(r), radius, radius), brush, 1);
    }
    void Dot(float x, float y, float radius, Color c) const {
        Tint(c);
        target->FillEllipse(D2D1::Ellipse(Point2F(x, y), radius, radius), brush);
    }
    void Ring(float x, float y, float radius, Color c, float width = 1.3f) const {
        Tint(c);
        target->DrawEllipse(D2D1::Ellipse(Point2F(x, y), radius, radius), brush, width);
    }
    void Line(float x1, float y1, float x2, float y2, Color c, float weight = 1.4f) const {
        Tint(c);
        target->DrawLine(Point2F(x1, y1), Point2F(x2, y2), brush, weight);
    }
    void Chevron(float x, float y, Color c, float dx = 3.5f) const {
        for (const float dy : {-4.0f, 4.0f}) Line(x - dx / 2, y + dy, x + dx / 2, y, c);
    }
    void Fade(Rect r, Color a, Color b, bool horizontal = false) const {
        const D2D1_GRADIENT_STOP stops[] = {
            {0, D2D1::ColorF(a.r, a.g, a.b, a.a * alpha)},
            {1, D2D1::ColorF(b.r, b.g, b.b, b.a * alpha)}};
        Com<ID2D1GradientStopCollection> collection;
        Com<ID2D1LinearGradientBrush> gradient;
        const auto vector = D2D1::LinearGradientBrushProperties(
            Point2F(r.left, r.top), horizontal ? Point2F(r.right, r.top) : Point2F(r.left, r.bottom));
        if (SUCCEEDED(target->CreateGradientStopCollection(stops, 2, collection.Put())) &&
            SUCCEEDED(target->CreateLinearGradientBrush(vector, collection.Get(), gradient.Put()))) {
            target->FillRectangle(Box(r), gradient.Get());
        } else {
            Fill(r, 0, a);
        }
    }
};

struct Skyline {
    unsigned top, horizon, distant, middle, foreground, sun;
};

Skyline Palette(Sky sky) {
    switch (sky) {
        case Sky::Day: return {0x164961, 0x93deca, 0x4e9f9f, 0x236478, 0x0e334b, 0xffebad};
        case Sky::Dawn: return {0x4b467f, 0xffbd95, 0xbd818d, 0x79567b, 0x372f56, 0xffefce};
        case Sky::Sunset: return {0x543862, 0xff9c56, 0xd87561, 0x924559, 0x411f3d, 0xffdb87};
        default: return {0x121733, 0x395b97, 0x344c83, 0x1f3365, 0x111c3d, 0xfff2c4};
    }
}

void DrawSky(const Canvas& c, Rect sky, Sky phase) {
    const auto colors = Palette(phase);
    const bool night = phase == Sky::Night;
    const float right = sky.right, ground = sky.bottom;
    c.target->PushAxisAlignedClip(Box(sky), D2D1_ANTIALIAS_MODE_ALIASED);
    c.Fade(sky, Ink(colors.top), Ink(colors.horizon));
    // A few cloud streaks or stars. No continuously running animation.
    for (int i = 0; i < 32; ++i) {
        const float x = right - 6 - static_cast<float>((i * 67) % 293);
        const float y = sky.top + 9 + static_cast<float>((i * i * 23 + 17 * i) % 104);
        if (night) c.Dot(x, y, i % 5 == 0 ? 1.05f : 0.55f, Ink(0xffffff, 0.74f));
        else if (i % 4 == 0) c.Fill({x - 17, y, x + 17, y + 1.5f}, 1, Ink(0xffffff, 0.18f));
    }
    const float sunX = right - 148;
    const float sunY = sky.top + (night || phase == Sky::Day ? 77.0f : 97.0f);
    for (float radius : {48.0f, 36.0f, 25.0f}) c.Dot(sunX, sunY, radius, Ink(colors.sun, 0.08f));
    c.Dot(sunX, sunY, 16, Ink(colors.sun));
    if (night) {
        c.Dot(sunX + 6, sunY - 5, 14, Ink(0x2e4374));
    } else {
        for (const float shift : {0.0f, 14.0f, 26.0f}) {
            const float x = right - 86 + shift;
            const float y = sky.top + (shift == 14 ? 53.0f : 60.0f);
            c.Line(x - 3, y - 2, x, y, Ink(colors.middle), 1);
            c.Line(x, y, x + 3, y - 2, Ink(colors.middle), 1);
        }
    }
    // Layers of rooftops, with the towers at the front anchored to the right.
    for (int i = 0; i < 32; ++i) {
        const float x = right - static_cast<float>(i) * 10;
        const float y = ground - 24 - static_cast<float>((i * 7) % 18);
        c.Fill({x - 10.5f, y, x, ground}, 1, Ink(colors.distant));
        if (i % 3 == 0) c.Dot(x - 5, y, 5, Ink(colors.distant));
    }
    const auto tower = [&](float x, float height, float width, Color shade) {
        const float y = ground - height;
        c.Fill({x - width, y + 13, x + width, ground}, 0, shade);
        c.Dot(x, y + 13, width, shade);
        c.Line(x, y, x, y + 14, shade, 1.1f);
        c.Dot(x, y + 5, 1.6f, shade);
        for (float dy : {21.0f, 35.0f}) {
            c.Fill({x - width - 1.8f, y + dy, x + width + 1.8f, y + dy + 2.2f}, 1, shade);
            c.Line(x, y + dy - 4.5f, x, y + dy - 1, Ink(colors.sun, 0.86f), 1.2f);
        }
    };
    const auto dome = [&](float x, float y, float radius, Color shade) {
        c.Dot(x, y, radius, shade);
        c.Fill({x - radius - 1, y, x + radius + 1, ground}, 0, shade);
        c.Line(x, y - radius - 10, x, y - radius + 1, shade, 1.1f);
        c.Dot(x, y - radius - 4, 1.7f, shade);
        c.Fill({x - radius - 2, y, x + radius + 2, y + 3}, 1, shade);
    };
    const auto mid = Ink(colors.middle), front = Ink(colors.foreground);
    tower(right - 184, 75, 2.4f, mid);
    dome(right - 159, ground - 21, 15, mid);
    tower(right - 9, 61, 2.3f, mid);
    for (int i = 0; i < 28; ++i) {
        const float x = right - static_cast<float>(i) * 12;
        const float y = ground - 10 - static_cast<float>((i * 5) % 16);
        c.Fill({x - 13, y, x, ground}, 1, mid);
    }
    tower(right - 119, 92, 3.1f, front);
    tower(right - 29, 98, 3.1f, front);
    dome(right - 74, ground - 39, 23, front);
    dome(right - 101, ground - 27, 14, front);
    dome(right - 47, ground - 27, 14, front);
    c.Fill({right - 138, ground - 20, right - 15, ground}, 1, front);
    c.Fill({right - 96, ground - 30, right - 52, ground}, 1, front);
    for (int i = 0; i < 13; ++i) {
        const float x = right - 134 + static_cast<float>(i) * 10;
        c.Fill({x - 1.6f, ground - 14, x + 1.6f, ground - 7}, 1.6f,
               Ink(colors.sun, i % 3 == 0 ? 0.85f : 0.45f));
    }
    c.Fade({sky.left, sky.top, right - 94, ground}, Ink(0x071725, 0.98f), Ink(0x111a33, 0), true);
    c.Fade({sky.left, sky.top, right - 171, ground}, Ink(0x081729, 0.65f), Ink(0x081729, 0), true);
    c.target->PopAxisAlignedClip();
}

void TimeIcon(const Canvas& c, float x, float y, int index, Color ink) {
    if (index == 0 || index == 5) {
        for (int i = 0; i < 17; ++i) {
            const float a = (0.01f + static_cast<float>(i) * 0.09f) * pi;
            const float b = a + pi * 0.09f;
            c.Line(x + 6 * std::cos(a), y + 6 * std::sin(a),
                   x + 6 * std::cos(b), y + 6 * std::sin(b), ink, 1.6f);
        }
        c.Line(x + 4, y - 5, x + 4, y - 1, ink);
        c.Line(x + 2, y - 3, x + 6, y - 3, ink);
        if (index == 0) c.Line(x - 8, y + 8, x + 8, y + 8, ink);
        return;
    }
    const bool horizon = index == 1 || index == 4;
    const float cy = y + (horizon ? 3.0f : 0.0f);
    if (horizon) c.target->PushAxisAlignedClip(RectF(x - 12, y - 11, x + 12, cy),
                                                D2D1_ANTIALIAS_MODE_ALIASED);
    c.Ring(x, cy, 4.3f, ink);
    for (int i = 0; i < 8; ++i) {
        const float a = static_cast<float>(i) * pi * 0.25f;
        const float dx = std::cos(a), dy = std::sin(a);
        c.Line(x + 6.4f * dx, cy + 6.4f * dy, x + 8.4f * dx, cy + 8.4f * dy, ink);
    }
    if (horizon) {
        c.target->PopAxisAlignedClip();
        c.Line(x - 9, cy, x + 9, cy, ink);
        if (index == 4) c.Line(x - 5, cy + 3, x + 5, cy + 3, ink);
    }
    if (index == 3) c.Dot(x, y, 2.4f, ink);
}

}  // namespace

void Renderer::DrawDashboard(ID2D1RenderTarget* target, ID2D1SolidColorBrush* brush,
                             const Frame& frame) {
    if (frame.layout.expandedContent <= 0.01f) return;
    const Canvas c{target, brush, frame.layout.expandedContent};
    const auto& t = frame.theme;
    const auto& state = frame.daily;
    const auto h = HomePositions(frame.layout, frame.media, state.showFast);
    const float left = h.scene.left + 20, top = h.scene.top;
    const auto white = Ink(0xffffff);
    DrawSky(c, h.scene, state.sky);
    const auto hot = [&](Action a) { return state.hover.action == a; };
    const auto glass = [&](Rect r, Action a) {
        c.Fill(r, 12, Ink(0x08172c), hot(a) ? 0.82f : 0.49f);
        c.Edge(r.Inset(0.5f), 12, white, hot(a) ? 0.6f : 0.19f);
    };
    if (hot(Action::Location)) c.Fill(h.location, 10, white, 0.12f);
    const float cy = h.location.CenterY();
    c.Ring(left + 5, cy - 2, 5.0f, white);
    c.Dot(left + 5, cy - 2, 1.4f, white);
    for (float dx : {-4.f, 4.f}) c.Line(left + 5 + dx, cy + 1, left + 5, cy + 7, white);
    auto name = BuildRun(state.place, pillFormat_.Get(), DWRITE_READING_DIRECTION_LEFT_TO_RIGHT);
    if (name.width > h.location.Width() - 48)
        name = BuildTrimmedRun(state.place, pillFormat_.Get(), h.location.Width() - 48);
    if (name.layout) {
        c.Tint(white);
        target->DrawTextLayout(Point2F(left + 20, cy - 28), name.layout.Get(), brush);
        const float endX = left + 29 + name.width;
        c.Line(endX - 3, cy - 1, endX, cy + 2, white);
        c.Line(endX, cy + 2, endX + 3, cy - 1, white);
    }

    glass(h.settings, Action::Settings);
    glass(h.quiet, Action::Quiet);
    if (state.calling || state.muted)
        c.Fill(h.quiet, 12, Ink(state.calling ? 0xa03237 : 0x845113), 0.9f);
    c.Text(h.quiet, state.audio, actionFormat_.Get(), white);
    const float gear = h.settings.left + 17;
    c.Ring(gear, cy, 5, white, 1.5f);
    c.Dot(gear, cy, 1.6f, white);
    for (int i = 0; i < 8; ++i) {
        const float a = static_cast<float>(i) * pi * 0.25f;
        c.Line(gear + std::cos(a) * 5, cy + std::sin(a) * 5,
               gear + std::cos(a) * 7, cy + std::sin(a) * 7, white, 2);
    }
    c.Text({gear + 13, top + 12, h.settings.right - 3, top + 44}, L"Settings", pillFormat_.Get(), white);
    const auto& prayer = *frame.prayer;
    c.Text({left, top + 48, left + 205, top + 68},
           (prayer.tomorrow ? L"Tomorrow  ·  " : L"Next  ·  ") + prayer.nextName, pillFormat_.Get(),
           Ink(0xf2f8ff));
    c.Text({left - 2, top + 63, left + 177, top + 115}, prayer.nextTime, heroFormat_.Get(), white);
    c.Text({left, top + 115, left + 190, top + 137}, prayer.remaining, pillFormat_.Get(), white);

    c.Text(h.date.Offset(3, 0), state.date, pillFormat_.Get(), t.textPrimary);
    if (hot(Action::Week)) c.Fill(h.week, 9, t.accent, 0.12f);
    c.Text(h.week.Offset(-4, 0), L"View week", actionFormat_.Get(), t.textPrimary);
    c.Chevron(h.week.right - 12, h.week.CenterY(), t.textSecondary);

    for (std::size_t i = 0; i < h.times.size() && i < prayer.rows.size(); ++i) {
        const auto r = h.times[i];
        const auto& item = prayer.rows[i];
        const bool over = hot(Action::Prayer) && state.hover.index == static_cast<int>(i);
        if (item.isNext || over) {
            c.Fill(r, 12, t.accent, over ? 0.27f : 0.17f);
            c.Edge(r.Inset(0.5f), 11, t.accent, over ? 0.88f : 0.53f);
        }
        TimeIcon(c, r.CenterX(), r.top + 15, static_cast<int>(i), item.isNext ? t.accent : t.textSecondary);
        c.Text({r.left, r.top + 25, r.right, r.top + 41}, item.name, smallCenter_.Get(),
               item.isNext ? t.textPrimary : t.textSecondary);
        c.Text({r.left, r.top + 40, r.right, r.bottom - 4}, item.time, actionFormat_.Get(),
               item.isPast ? t.textSecondary : t.textPrimary);
    }
    if (state.showFast && state.fast) {
        const auto& span = *state.fast;
        const Rect area = h.fasting;
        const float cyText = area.top + 16;
        const auto mins = static_cast<int>(std::ceil(span.remainingMinutes));
        const auto wait = (mins >= 60 ? std::to_wstring(mins / 60) + L"h " : L"") +
            std::to_wstring(mins % 60) + L"m";
        c.Text({area.left, cyText - 10, area.left + 99, cyText + 10},
               (span.daylight ? L"Fajr  " : L"Maghrib  ") + prayer::FormatTime(span.start),
               chipFormat_.Get(), t.textSecondary);
        c.Text({area.left + 90, cyText - 11, area.right - 90, cyText + 11},
               (span.daylight ? L"Iftar in " : L"Fajr in ") + wait, actionFormat_.Get(), t.textPrimary);
        c.Text({area.right - 99, cyText - 7, area.right, cyText + 10},
               (span.daylight ? L"Maghrib  " : L"Fajr  ") + prayer::FormatTime(span.end),
               captionRightFormat_.Get(), t.textSecondary);
        const float tip = area.left + area.Width() * span.progress;
        c.Fill({area.left, cyText + 13, area.right, cyText + 17}, 2, t.track);
        c.Fill({area.left, cyText + 13, tip, cyText + 17}, 2, t.accent);
        c.Dot(tip, cyText + 15, 3.5f, t.accent);
    } else if (state.showFast) {
        c.Text(h.fasting, L"Fasting times unavailable for this location", actionFormat_.Get(),
               t.textSecondary);
    }
    const auto button = [&](Rect r, Action a, const wchar_t* text, bool active = false) {
        c.Fill(r, 11, active || hot(a) ? t.accent : t.controlFill, active ? 0.25f : hot(a) ? 0.18f : 0.86f);
        c.Text(r.Offset(10, 0), text, actionFormat_.Get(), t.textPrimary);
    };
    button(h.demos, Action::Demos, L"Adhan demos");
    button(h.pin, Action::Pin, state.pinned ? L"Pinned" : L"Pin", state.pinned);
    button(h.qibla, Action::Qibla, L"Qibla");
    const float y = h.qibla.CenterY();
    const float compass = h.qibla.left + 19;
    c.Ring(compass, y, 7, t.accent);
    c.Line(compass - 3, y + 3, compass + 3, y - 3, t.accent, 2);
    c.Dot(compass + 2, y - 2, 1.6f, t.accent);
    float wave = h.demos.CenterX() - 48;
    for (float dy : {2.5f, 5.f, 8.f, 4.f, 2.f}) {
        c.Fill({wave, y - dy, wave + 1.8f, y + dy}, 0.9f, t.accent);
        wave += 3.4f;
    }
    const float pin = h.pin.left + (state.pinned ? 14.f : 21.f);
    c.Line(pin - 4, y - 6, pin + 4, y - 6, t.textPrimary);
    c.Line(pin - 5, y + 2, pin + 5, y + 2, t.textPrimary);
    c.Line(pin, y + 2, pin, y + 7, t.textPrimary);
    for (float dx : {-1.f, 1.f}) c.Line(pin + 2 * dx, y - 6, pin + 3.5f * dx, y + 2, t.textPrimary);
    c.Fill(h.palette, 11, hot(Action::Palette) ? t.accent : t.controlFill, hot(Action::Palette) ? 0.22f : 0.86f);
    c.Dot(h.palette.CenterX() - 4, y + 2, 5.7f, t.accent);
    c.Dot(h.palette.CenterX() + 4, y + 2, 5.7f, Ink(0xec956f, 0.94f));
    c.Dot(h.palette.CenterX(), y - 4, 5.7f, Ink(0x9391ff, 0.93f));
    if (frame.media.hasSession) {
        c.Fill(h.media.divider, 0, t.track, 0.55f);
        DrawMediaBlock(target, brush, frame, h.media);
    }
}

void Renderer::DrawTool(ID2D1RenderTarget* target, ID2D1SolidColorBrush* brush, const Frame& frame) {
    const auto& view = *frame.tool;
    const auto& t = frame.theme;
    const Canvas c{target, brush, 1};
    const Rect r = frame.layout.shape;
    const auto g = ToolPositions(r, view.page);
    const auto button = [&](Rect rect, const std::wstring& text, bool strong = false) {
        c.Fill(rect, 10, strong ? t.accent : t.controlFill, strong ? 0.2f : 1);
        if (strong) c.Edge(rect.Inset(0.5f), 10, t.accent, 0.48f);
        c.Text(rect, text, actionFormat_.Get(), t.textPrimary);
    };
    button(g.back, L"Back");
    const auto title = [&](const std::wstring& heading, const std::wstring& subheading) {
        c.Text(g.title.Offset(0, 6), heading, titleFormat_.Get(), t.textPrimary);
        c.Text(g.subheading, view.status.empty() ? subheading : view.status, subtitleFormat_.Get(),
               view.status.empty() ? t.textSecondary : t.textPrimary);
    };
    if (view.page == Tool::Shortcuts) {
        title(L"Keyboard shortcuts", L"With the island focused  ·  F1 opens this guide");
        struct Entry { const wchar_t* what; const wchar_t* keys; };
        static constexpr Entry rows[]{
            {L"Show and pin  ·  enable in App", L"Ctrl + Alt + I"},
            {L"Open Settings", L"Ctrl + ,"},
            {L"City, week or Qibla", L"Ctrl + L / W / Q"},
            {L"Mute or resume adhan audio", L"M"},
            {L"Play or pause media", L"Space"},
            {L"Seek ten seconds", L"← / →"},
            {L"Switch player or Settings tab", L"Tab / Shift + Tab"},
            {L"Copy or save the week", L"Ctrl + C / S"},
            {L"Preview a voice in Settings", L"P"},
            {L"Stop adhan, go back or unpin", L"Esc"}
        };
        const float step = (r.Height() - 85) / static_cast<float>(std::size(rows));
        float y = r.top + 69;
        for (const auto& entry : rows) {
            const auto left = r.left + 18, right = r.right - 18;
            const auto cy = y + step / 2;
            c.Text({left, y, right - 129, y + step}, entry.what, pillFormat_.Get(), t.textPrimary);
            const Rect key{right - 122, cy - 10, right, cy + 10};
            c.Fill(key, 6, t.accent, 0.14f);
            c.Text(key, entry.keys, actionFormat_.Get(), t.textPrimary);
            y += step;
        }
        return;
    }
    const auto arrows = [&](bool vertical) {
        for (const auto& rect : {g.previous, g.next}) {
            c.Fill(rect, 10, t.controlFill);
            const float side = rect == g.next ? 1.0f : -1.0f;
            if (vertical) {
                for (const float dx : {-4.f, 4.f})
                    c.Line(rect.CenterX() + dx, rect.CenterY() - 2 * side, rect.CenterX(),
                           rect.CenterY() + 2 * side, t.textPrimary);
            } else c.Chevron(rect.CenterX(), rect.CenterY(), t.textPrimary, side * 4);
        }
    };
    if (view.page == Tool::Cities) {
        title(L"Find a city", L"Offline search   ·   Prayer times use your PC’s clock");
        c.Fill(g.search, 11, t.controlFill);
        c.Edge(g.search.Inset(0.5f), 11, t.accent, 0.74f);
        const float x = g.search.left + 17, y = g.search.CenterY();
        c.Ring(x, y - 1, 5, t.textSecondary);
        c.Line(x + 4, y + 3, x + 8, y + 7, t.textSecondary);
        c.Text({x + 17, g.search.top, g.clear.left, g.search.bottom},
               view.query.empty() ? L"Type a city or country" : view.query,
               pillFormat_.Get(), view.query.empty() ? t.textSecondary : t.textPrimary);
        if (!view.query.empty()) c.Text(g.clear, L"×", actionFormat_.Get(), t.textSecondary);
        const int count = static_cast<int>(view.cities.size());
        if (count == 0) {
            c.Text(g.list, L"No match. Try another name or use the map.", actionFormat_.Get(), t.textSecondary);
        }
        for (int i = 0; i < g.count && view.scroll + i < count; ++i) {
            const auto* city = view.cities[static_cast<std::size_t>(view.scroll + i)];
            const Rect row = g.Row(i).Inset(1);
            if (view.scroll + i == view.selected) c.Fill(row, 10, t.accent, 0.17f);
            if (city->point == view.place) c.Dot(row.left + 9, row.CenterY(), 2.6f, t.accent);
            c.Text({row.left + 17, row.top, row.CenterX(), row.bottom}, city->Name(),
                   pillFormat_.Get(), t.textPrimary);
            c.Text({row.CenterX(), row.CenterY() - 8, row.right - 28, row.bottom},
                   city->country, captionRightFormat_.Get(), t.textSecondary);
            c.Chevron(row.right - 13, row.CenterY(), t.textSecondary);
        }
        arrows(true);
        c.Text(g.centre, std::to_wstring(count == 0 ? 0 : view.selected + 1) + L" / " +
               std::to_wstring(count), smallCenter_.Get(), t.textSecondary);
        button(g.primary, L"Pick on map", true);
        return;
    }
    if (view.page == Tool::Week) {
        title(L"Prayer timetable", PlaceName(view.place) + L"   ·   " + view.method + L"   ·   PC time");
        arrows(false);
        button(g.centre, prayer::DateLabel(view.week.first) +
               (view.weekOffset == 0 ? L"   ·   Today" : L"   ·   Reset"));
        const float start = g.list.left + 57, step = (g.list.right - start - 2) / 6;
        const auto column = [&](Rect row, int index) {
            const float x = start + step * static_cast<float>(index);
            return Rect{x, row.top, x + step, row.bottom};
        };
        const Rect header{g.list.left, g.centre.bottom + 3, g.list.right, g.list.top};
        for (int i = 0; i < 6; ++i)
            c.Text(column(header, i), prayer::Name(static_cast<prayer::Prayer>(i)),
                   smallCenter_.Get(), t.textSecondary);
        for (int i = 0; i < 7; ++i) {
            const Rect row = g.Row(i);
            const bool today = view.weekOffset == 0 && i == 0;
            if (today || i % 2 == 0) c.Fill(row.Inset(1), 9, today ? t.accent : t.controlFill, today ? 0.16f : 0.48f);
            c.Text({row.left + 2, row.top, start, row.bottom},
                   prayer::DateLabel(view.week.first + std::chrono::days{i}, true),
                   actionFormat_.Get(), t.textPrimary);
            for (int j = 0; j < 6; ++j) {
                const double time = prayer::TimeOf(view.week.days[static_cast<std::size_t>(i)],
                                                   static_cast<prayer::Prayer>(j));
                c.Text(column(row, j), prayer::FormatTime(time), today ? actionFormat_.Get() : smallCenter_.Get(),
                       t.textPrimary);
            }
        }
        button(g.secondary, L"Copy week");
        button(g.primary, L"Save calendar (.ics)", true);
        return;
    }
    const auto direction = prayer::Qibla(view.place);
    title(L"Qibla direction", PlaceName(view.place) + L"   ·   " +
          FormatCoordinates(view.place.latitude, view.place.longitude));
    const float x = r.CenterX();
    const float radius = std::min(90.f, (g.primary.top - r.top - 154) / 2);
    const float y = r.top + 71 + radius;
    c.Dot(x, y, radius, t.controlFill);
    c.Ring(x, y, radius, t.track, 1);
    for (int i = 0; i < 72; ++i) {
        const float angle = static_cast<float>(i) * pi / 36;
        const float dx = std::sin(angle), dy = -std::cos(angle);
        const float len = i % 9 == 0 ? 9.f : i % 3 == 0 ? 5.f : 2.f;
        c.Line(x + dx * (radius - len - 4), y + dy * (radius - len - 4),
               x + dx * (radius - 4), y + dy * (radius - 4),
               i % 9 == 0 ? t.textSecondary : t.track, 1);
        if (i % 18 == 0) {
            const float cx = x + dx * (radius - 22), cy = y + dy * (radius - 22);
            c.Text({cx - 10, cy - 10, cx + 10, cy + 10}, std::wstring(1, L"NESW"[i / 18]),
                   smallCenter_.Get(), i == 0 ? t.accent : t.textSecondary);
        }
    }
    if (direction.degrees) {
        const float angle = static_cast<float>(*direction.degrees) * pi / 180;
        const float dx = std::sin(angle), dy = -std::cos(angle);
        const float distance = radius - 32;
        c.Line(x - dx * distance, y - dy * distance, x, y, t.textSecondary, 2);
        c.Line(x, y, x + dx * distance, y + dy * distance, t.accent, 3);
        for (float side : {-7.f, 7.f})
            c.Line(x + dx * (distance - 12) + side * dy, y + dy * (distance - 12) - side * dx,
                   x + dx * distance, y + dy * distance, t.accent, 3);
        c.Dot(x, y, 5, t.accent);
        c.Dot(x, y, 2, t.surfaceBottom);
    }
    const float below = y + radius;
    const auto degrees = direction.degrees ? std::to_wstring(std::lround(*direction.degrees) % 360) +
        L"° from true north" : std::wstring(L"Bearing unavailable");
    c.Text({r.left, below + 4, r.right, below + 30}, degrees + L"   ·   " +
           std::to_wstring(std::lround(direction.kilometres)) + L" km to Kaaba", actionFormat_.Get(), t.textPrimary);
    c.Text({r.left, below + 28, r.right, below + 48}, L"Align N with true north. This guide is static.",
           smallCenter_.Get(), t.textSecondary);
    button(g.secondary, L"View week");
    button(g.primary, L"Change location", true);
}

}  // namespace di::ui
