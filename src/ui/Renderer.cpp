#include "ui/Renderer.h"

#include <algorithm>
#include <cmath>
#include <string>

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

// Tall enough that an Arabic line's taller metrics are never clipped; the
// paragraph is centred inside it.
constexpr float kTextBoxHeight = 56.0f;

// dwrite.h exposes IDWriteFactory's interface id only through __uuidof, which is
// a compiler extension, so the documented value is spelled out here instead.
constexpr IID kDWriteFactoryIid = {0xb859ee5a,
                                   0xd838,
                                   0x4b5b,
                                   {0xa2, 0xe8, 0x1a, 0xdc, 0x7d, 0x93, 0xdb, 0x48}};

D2D1_COLOR_F ToD2D(const Color& color, float alphaScale = 1.0f) {
    return D2D1::ColorF(color.r, color.g, color.b, Clamp01(color.a * alphaScale));
}

D2D1_RECT_F ToD2D(const Rect& rect) {
    return D2D1::RectF(rect.left, rect.top, rect.right, rect.bottom);
}

D2D1_ROUNDED_RECT Rounded(const Rect& rect, float radius) {
    const float clamped = std::max(0.0f, std::min(radius, std::min(rect.Width(), rect.Height()) * 0.5f));
    return D2D1::RoundedRect(ToD2D(rect), clamped, clamped);
}

// Picks the first font family the system actually has, so the island looks the
// same on Windows 10 (no Segoe UI Variable) as on Windows 11.
std::wstring PickFontFamily(IDWriteFactory* factory) {
    IDWriteFontCollection* collection = nullptr;
    if (FAILED(factory->GetSystemFontCollection(&collection, FALSE)) || collection == nullptr) {
        return L"Segoe UI";
    }

    std::wstring family = L"Segoe UI";
    const wchar_t* candidates[] = {L"Segoe UI Variable Display", L"Segoe UI"};

    for (const wchar_t* candidate : candidates) {
        UINT32 index = 0;
        BOOL exists = FALSE;
        if (SUCCEEDED(collection->FindFamilyName(candidate, &index, &exists)) && exists != FALSE) {
            family = candidate;
            break;
        }
    }

    collection->Release();
    return family;
}

}  // namespace

Renderer::~Renderer() { Release(); }

bool Renderer::Initialize() {
    Release();

    D2D1_FACTORY_OPTIONS options{};
    if (FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, IID_ID2D1Factory, &options,
                                 reinterpret_cast<void**>(factory_.Put())))) {
        return false;
    }

    if (FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, kDWriteFactoryIid,
                                   reinterpret_cast<IUnknown**>(textFactory_.Put())))) {
        return false;
    }

    fontFamily_ = PickFontFamily(textFactory_.Get());

    return CreateTextFormats() && CreateGlyphs();
}

void Renderer::Release() {
    nextGlyph_.Reset();
    previousGlyph_.Reset();
    playGlyph_.Reset();
    moonGlyph_.Reset();

    captionFormat_.Reset();
    valueFormat_.Reset();
    labelFormat_.Reset();
    subtitleFormat_.Reset();
    titleFormat_.Reset();
    pillFormat_.Reset();

    textFactory_.Reset();
    factory_.Reset();
}

bool Renderer::CreateTextFormats() {
    const auto create = [this](float size, DWRITE_FONT_WEIGHT weight, DWRITE_TEXT_ALIGNMENT alignment,
                               DWRITE_PARAGRAPH_ALIGNMENT paragraph, Com<IDWriteTextFormat>& format) {
        if (FAILED(textFactory_->CreateTextFormat(fontFamily_.c_str(), nullptr, weight,
                                                  DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL,
                                                  size, L"", format.Put()))) {
            return false;
        }
        format->SetTextAlignment(alignment);
        format->SetParagraphAlignment(paragraph);
        format->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
        return true;
    };

    return create(12.5f, DWRITE_FONT_WEIGHT_SEMI_BOLD, DWRITE_TEXT_ALIGNMENT_LEADING,
                  DWRITE_PARAGRAPH_ALIGNMENT_CENTER, pillFormat_) &&
           create(14.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD, DWRITE_TEXT_ALIGNMENT_LEADING,
                  DWRITE_PARAGRAPH_ALIGNMENT_NEAR, titleFormat_) &&
           create(11.5f, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_TEXT_ALIGNMENT_LEADING,
                  DWRITE_PARAGRAPH_ALIGNMENT_NEAR, subtitleFormat_) &&
           create(10.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD, DWRITE_TEXT_ALIGNMENT_LEADING,
                  DWRITE_PARAGRAPH_ALIGNMENT_NEAR, labelFormat_) &&
           create(30.0f, DWRITE_FONT_WEIGHT_SEMI_LIGHT, DWRITE_TEXT_ALIGNMENT_LEADING,
                  DWRITE_PARAGRAPH_ALIGNMENT_NEAR, valueFormat_) &&
           create(11.0f, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_TEXT_ALIGNMENT_LEADING,
                  DWRITE_PARAGRAPH_ALIGNMENT_NEAR, captionFormat_);
}

Com<ID2D1PathGeometry> Renderer::CreateTriangle(float ax, float ay, float bx, float by, float cx,
                                               float cy) {
    Com<ID2D1PathGeometry> geometry;
    if (FAILED(factory_->CreatePathGeometry(geometry.Put()))) {
        return {};
    }

    Com<ID2D1GeometrySink> sink;
    if (FAILED(geometry->Open(sink.Put()))) {
        return {};
    }

    sink->BeginFigure(D2D1::Point2F(ax, ay), D2D1_FIGURE_BEGIN_FILLED);
    const D2D1_POINT_2F points[2] = {D2D1::Point2F(bx, by), D2D1::Point2F(cx, cy)};
    sink->AddLines(points, 2);
    sink->EndFigure(D2D1_FIGURE_END_CLOSED);

    if (FAILED(sink->Close())) {
        return {};
    }
    return geometry;
}

bool Renderer::CreateGlyphs() {
    // The prayer icon: a crescent, drawn as a disc with an offset disc removed.
    // Geometry, not a font glyph, so it looks the same whatever font Windows
    // picked and stays sharp at every DPI.
    Com<ID2D1EllipseGeometry> disc;
    Com<ID2D1EllipseGeometry> bite;
    if (FAILED(factory_->CreateEllipseGeometry(D2D1::Ellipse(D2D1::Point2F(0.0f, 0.0f), 7.5f, 7.5f),
                                               disc.Put()))) {
        return false;
    }
    if (FAILED(factory_->CreateEllipseGeometry(
            D2D1::Ellipse(D2D1::Point2F(3.5f, -2.0f), 6.6f, 6.6f), bite.Put()))) {
        return false;
    }
    if (FAILED(factory_->CreatePathGeometry(moonGlyph_.Put()))) {
        return false;
    }
    {
        Com<ID2D1GeometrySink> sink;
        if (FAILED(moonGlyph_->Open(sink.Put()))) {
            return false;
        }
        if (FAILED(disc->CombineWithGeometry(bite.Get(), D2D1_COMBINE_MODE_EXCLUDE, nullptr,
                                             sink.Get()))) {
            return false;
        }
        if (FAILED(sink->Close())) {
            return false;
        }
    }

    // Transport controls for the panel's placeholder row.
    playGlyph_ = CreateTriangle(-4.0f, -5.5f, 5.0f, 0.0f, -4.0f, 5.5f);
    previousGlyph_ = CreateTriangle(0.0f, -5.0f, -8.0f, 0.0f, 0.0f, 5.0f);
    nextGlyph_ = CreateTriangle(0.0f, -5.0f, 8.0f, 0.0f, 0.0f, 5.0f);

    return static_cast<bool>(playGlyph_) && static_cast<bool>(previousGlyph_) &&
           static_cast<bool>(nextGlyph_);
}

TextRun Renderer::BuildRun(const std::wstring& text, IDWriteTextFormat* format,
                           DWRITE_READING_DIRECTION direction) const {
    TextRun run;
    if (text.empty() || format == nullptr) {
        return run;
    }

    const UINT32 length = static_cast<UINT32>(text.size());

    // Measure first with room to spare, then rebuild the layout at the measured
    // width so the run can be positioned like a box of a known size.
    Com<IDWriteTextLayout> probe;
    if (FAILED(textFactory_->CreateTextLayout(text.c_str(), length, format, 1024.0f, kTextBoxHeight,
                                              probe.Put()))) {
        return run;
    }
    probe->SetReadingDirection(direction);

    DWRITE_TEXT_METRICS metrics{};
    if (FAILED(probe->GetMetrics(&metrics))) {
        return run;
    }

    const float width = metrics.widthIncludingTrailingWhitespace + 1.0f;
    if (FAILED(textFactory_->CreateTextLayout(text.c_str(), length, format, width, kTextBoxHeight,
                                              run.layout.Put()))) {
        return run;
    }
    run.layout->SetReadingDirection(direction);
    run.width = width;
    return run;
}

bool Renderer::Draw(ID2D1RenderTarget* target, const Frame& frame) {
    if (target == nullptr || !pillFormat_) {
        return false;
    }

    // Grayscale antialiasing: ClearType assumes an opaque background, and every
    // pixel here is composited over whatever the user has on their desktop.
    target->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
    target->SetTransform(D2D1::Matrix3x2F::Identity());
    target->Clear(D2D1::ColorF(0.0f, 0.0f, 0.0f, 0.0f));

    Com<ID2D1SolidColorBrush> brush;
    if (FAILED(target->CreateSolidColorBrush(D2D1::ColorF(1.0f, 1.0f, 1.0f, 1.0f), brush.Put()))) {
        return false;
    }

    DrawSurface(target, brush.Get(), frame);

    // Everything inside the surface is clipped to the shape, so the panel's
    // content cannot spill past the rounded edge while the panel is still
    // growing out of the pill.
    Com<ID2D1Layer> layer;
    Com<ID2D1RoundedRectangleGeometry> mask;
    bool clipped = false;
    if (SUCCEEDED(target->CreateLayer(layer.Put())) &&
        SUCCEEDED(factory_->CreateRoundedRectangleGeometry(
            Rounded(frame.layout.shape, frame.layout.cornerRadius), mask.Put()))) {
        target->PushLayer(D2D1::LayerParameters(ToD2D(frame.layout.shape.Expanded(2.0f)),
                                                mask.Get()),
                          layer.Get());
        clipped = true;
    }

    DrawPillContent(target, brush.Get(), frame);
    DrawPanelContent(target, brush.Get(), frame);

    if (clipped) {
        target->PopLayer();
    }

    return true;
}

void Renderer::DrawSurface(ID2D1RenderTarget* target, ID2D1SolidColorBrush* brush,
                           const Frame& frame) {
    const Theme& theme = frame.theme;
    const Rect& shape = frame.layout.shape;
    const float radius = frame.layout.cornerRadius;

    // A layered window gets no shadow from the desktop compositor, so the island
    // draws its own: a short stack of rounded rectangles with falling alpha. At
    // this size it reads as a soft blur and costs nothing to draw.
    {
        constexpr int kSteps = 8;
        constexpr float kSpread = 13.0f;
        constexpr float kDrop = 5.0f;
        for (int i = kSteps; i >= 1; --i) {
            const float t = static_cast<float>(i) / static_cast<float>(kSteps);
            const float grow = kSpread * t;
            const Rect ring = shape.Expanded(grow).Offset(0.0f, kDrop * (0.35f + 0.65f * t));
            brush->SetColor(ToD2D(theme.shadow, 0.045f));
            target->FillRoundedRectangle(Rounded(ring, radius + grow), brush);
        }
    }

    // The body: a vertical gradient so the surface catches light from above the
    // way Windows' own acrylic surfaces do.
    {
        const D2D1_GRADIENT_STOP stops[2] = {{0.0f, ToD2D(theme.surfaceTop)},
                                             {1.0f, ToD2D(theme.surfaceBottom)}};
        Com<ID2D1GradientStopCollection> collection;
        Com<ID2D1LinearGradientBrush> gradient;
        if (SUCCEEDED(target->CreateGradientStopCollection(stops, 2, D2D1_GAMMA_2_2,
                                                          D2D1_EXTEND_MODE_CLAMP, collection.Put())) &&
            SUCCEEDED(target->CreateLinearGradientBrush(
                D2D1::LinearGradientBrushProperties(D2D1::Point2F(shape.left, shape.top),
                                                    D2D1::Point2F(shape.left, shape.bottom)),
                collection.Get(), gradient.Put()))) {
            target->FillRoundedRectangle(Rounded(shape, radius), gradient.Get());
        } else {
            brush->SetColor(ToD2D(theme.surfaceBottom));
            target->FillRoundedRectangle(Rounded(shape, radius), brush);
        }
    }

    // Outline, brighter when the pointer is on the island so it answers the
    // cursor the way a native surface does.
    brush->SetColor(ToD2D(theme.border, frame.hovered ? 1.6f : 1.0f));
    target->DrawRoundedRectangle(Rounded(shape.Inset(0.5f), radius - 0.5f), brush, 1.0f);

    // Rim light: a one-pixel highlight that fades out towards the middle.
    {
        const D2D1_GRADIENT_STOP stops[2] = {{0.0f, ToD2D(theme.rimLight)},
                                             {1.0f, ToD2D(theme.rimLight, 0.0f)}};
        Com<ID2D1GradientStopCollection> collection;
        Com<ID2D1LinearGradientBrush> gradient;
        if (SUCCEEDED(target->CreateGradientStopCollection(stops, 2, D2D1_GAMMA_2_2,
                                                          D2D1_EXTEND_MODE_CLAMP, collection.Put())) &&
            SUCCEEDED(target->CreateLinearGradientBrush(
                D2D1::LinearGradientBrushProperties(
                    D2D1::Point2F(shape.left, shape.top),
                    D2D1::Point2F(shape.left, shape.top + shape.Height() * 0.55f)),
                collection.Get(), gradient.Put()))) {
            target->DrawRoundedRectangle(Rounded(shape.Inset(0.5f), radius - 0.5f), gradient.Get(),
                                         1.0f);
        }
    }
}

void Renderer::DrawPillContent(ID2D1RenderTarget* target, ID2D1SolidColorBrush* brush,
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

    const TextRun name = BuildRun(frame.prayerName, pillFormat_.Get(),
                                 DWRITE_READING_DIRECTION_RIGHT_TO_LEFT);
    const TextRun countdown = BuildRun(frame.prayerCountdown, pillFormat_.Get(),
                                       DWRITE_READING_DIRECTION_LEFT_TO_RIGHT);
    const TextRun clock = BuildRun(frame.clock, pillFormat_.Get(),
                                   DWRITE_READING_DIRECTION_LEFT_TO_RIGHT);

    const float total = kPillIconSize + kPillGap + kPillDividerWidth + kPillGap + name.width +
                        kPillGap + countdown.width + kPillGap + kPillDividerWidth + kPillGap +
                        clock.width;

    float x = shape.CenterX() - total * 0.5f;
    const float textTop = centerY - kTextBoxHeight * 0.5f;

    // Prayer icon.
    target->SetTransform(D2D1::Matrix3x2F::Translation(x + kPillIconSize * 0.5f, centerY));
    brush->SetColor(ToD2D(theme.icon, opacity));
    target->FillGeometry(moonGlyph_.Get(), brush);
    target->SetTransform(D2D1::Matrix3x2F::Identity());
    x += kPillIconSize + kPillGap;

    // Divider.
    brush->SetColor(ToD2D(theme.divider, opacity));
    target->FillRoundedRectangle(
        Rounded(Rect{x, centerY - kPillDividerHeight * 0.5f, x + kPillDividerWidth,
                     centerY + kPillDividerHeight * 0.5f},
                0.5f),
        brush);
    x += kPillDividerWidth + kPillGap;

    // Prayer name, then the countdown to it.
    brush->SetColor(ToD2D(theme.textPrimary, opacity));
    if (name.layout) {
        target->DrawTextLayout(D2D1::Point2F(x, textTop), name.layout.Get(), brush);
    }
    x += name.width + kPillGap;

    // The countdown sits next to the prayer name, bright enough to read at a
    // glance the way the reference does.
    brush->SetColor(ToD2D(theme.textPrimary, opacity * 0.88f));
    if (countdown.layout) {
        target->DrawTextLayout(D2D1::Point2F(x, textTop), countdown.layout.Get(), brush);
    }
    x += countdown.width + kPillGap;

    // Second divider, then the clock.
    brush->SetColor(ToD2D(theme.divider, opacity));
    target->FillRoundedRectangle(
        Rounded(Rect{x, centerY - kPillDividerHeight * 0.5f, x + kPillDividerWidth,
                     centerY + kPillDividerHeight * 0.5f},
                0.5f),
        brush);
    x += kPillDividerWidth + kPillGap;

    brush->SetColor(ToD2D(theme.textPrimary, opacity));
    if (clock.layout) {
        target->DrawTextLayout(D2D1::Point2F(x, textTop), clock.layout.Get(), brush);
    }

    // Progress along the bottom: the track, then the filled part of it.
    const Rect track{shape.left + kPillPadding, shape.bottom - kPillProgressInset,
                     shape.right - kPillPadding, shape.bottom - kPillProgressInset + kPillProgressHeight};
    brush->SetColor(ToD2D(theme.track, opacity));
    target->FillRoundedRectangle(Rounded(track, kPillProgressHeight * 0.5f), brush);

    const float filled = track.Width() * Clamp01(frame.prayerProgress);
    if (filled > kPillProgressHeight) {
        const Rect fill{track.left, track.top, track.left + filled, track.bottom};
        brush->SetColor(ToD2D(theme.accent, opacity));
        target->FillRoundedRectangle(Rounded(fill, kPillProgressHeight * 0.5f), brush);
    }
}

void Renderer::DrawPanelContent(ID2D1RenderTarget* target, ID2D1SolidColorBrush* brush,
                                const Frame& frame) {
    const float opacity = frame.layout.expandedContent;
    if (opacity <= 0.01f) {
        return;
    }

    const Rect& shape = frame.layout.shape;
    const Theme& theme = frame.theme;

    const float left = shape.left + kPanelPadding;
    const float right = shape.right - kPanelPadding;
    const float top = shape.top;

    // --- Now playing -------------------------------------------------------
    const Rect art{left, top + 18.0f, left + kPanelArtSize, top + 18.0f + kPanelArtSize};
    brush->SetColor(ToD2D(theme.placeholderStrong, opacity));
    target->FillRoundedRectangle(Rounded(art, 12.0f), brush);

    brush->SetColor(ToD2D(theme.placeholder, opacity));
    target->DrawRoundedRectangle(
        Rounded(Rect{art.CenterX() - 8.0f, art.CenterY() - 8.0f, art.CenterX() + 8.0f,
                     art.CenterY() + 8.0f},
                4.0f),
        brush, 1.5f);

    const float controlsRight = right;
    const float controlY = top + 42.0f;
    const float nextCenter = controlsRight - kPanelControlRadius;
    const float playCenter = nextCenter - 34.0f;
    const float previousCenter = playCenter - 34.0f;

    for (const float centerX : {previousCenter, playCenter, nextCenter}) {
        brush->SetColor(ToD2D(theme.controlFill, opacity));
        target->FillEllipse(
            D2D1::Ellipse(D2D1::Point2F(centerX, controlY), kPanelControlRadius, kPanelControlRadius),
            brush);
    }

    // Transport glyphs, each a triangle and a bar centred in its circle.
    {
        brush->SetColor(ToD2D(theme.textSecondary, opacity * 0.85f));
        target->SetTransform(D2D1::Matrix3x2F::Translation(previousCenter + 5.0f, controlY));
        target->FillGeometry(previousGlyph_.Get(), brush);
        target->SetTransform(D2D1::Matrix3x2F::Identity());
        target->FillRectangle(D2D1::RectF(previousCenter - 5.0f, controlY - 5.0f,
                                          previousCenter - 3.0f, controlY + 5.0f),
                              brush);

        brush->SetColor(ToD2D(theme.textPrimary, opacity * 0.9f));
        target->SetTransform(D2D1::Matrix3x2F::Translation(playCenter - 0.5f, controlY));
        target->FillGeometry(playGlyph_.Get(), brush);
        target->SetTransform(D2D1::Matrix3x2F::Identity());

        brush->SetColor(ToD2D(theme.textSecondary, opacity * 0.85f));
        target->SetTransform(D2D1::Matrix3x2F::Translation(nextCenter - 5.0f, controlY));
        target->FillGeometry(nextGlyph_.Get(), brush);
        target->SetTransform(D2D1::Matrix3x2F::Identity());
        target->FillRectangle(D2D1::RectF(nextCenter + 3.0f, controlY - 5.0f, nextCenter + 5.0f,
                                          controlY + 5.0f),
                              brush);
    }

    const float textLeft = art.right + 14.0f;
    const float textRight = controlsRight - 2.0f * kPanelControlRadius - 34.0f - 18.0f;

    brush->SetColor(ToD2D(theme.textPrimary, opacity));
    target->DrawTextW(frame.mediaTitle.c_str(), static_cast<UINT32>(frame.mediaTitle.size()),
                      titleFormat_.Get(),
                      D2D1::RectF(textLeft, top + 22.0f, textRight, top + 42.0f), brush);

    brush->SetColor(ToD2D(theme.textSecondary, opacity));
    target->DrawTextW(frame.mediaSubtitle.c_str(), static_cast<UINT32>(frame.mediaSubtitle.size()),
                      subtitleFormat_.Get(),
                      D2D1::RectF(textLeft, top + 43.0f, textRight, top + 60.0f), brush);

    // Progress track: empty until Phase 2 supplies a real timeline.
    const Rect track{textLeft, top + 72.0f, right, top + 75.5f};
    brush->SetColor(ToD2D(theme.track, opacity));
    target->FillRoundedRectangle(Rounded(track, 1.75f), brush);

    // --- Divider -----------------------------------------------------------
    brush->SetColor(ToD2D(theme.track, opacity * 0.75f));
    target->FillRectangle(D2D1::RectF(left, top + 96.0f, right, top + 97.0f), brush);

    // --- Prayer ------------------------------------------------------------
    brush->SetColor(ToD2D(theme.textSecondary, opacity));
    target->DrawTextW(frame.prayerLabel.c_str(), static_cast<UINT32>(frame.prayerLabel.size()),
                      labelFormat_.Get(), D2D1::RectF(left, top + 110.0f, left + 170.0f, top + 124.0f),
                      brush);

    brush->SetColor(ToD2D(theme.textPrimary, opacity));
    target->DrawTextW(frame.prayerValue.c_str(), static_cast<UINT32>(frame.prayerValue.size()),
                      valueFormat_.Get(), D2D1::RectF(left, top + 124.0f, left + 170.0f, top + 166.0f),
                      brush);

    brush->SetColor(ToD2D(theme.textSecondary, opacity * 0.9f));
    target->DrawTextW(frame.prayerCaption.c_str(), static_cast<UINT32>(frame.prayerCaption.size()),
                      captionFormat_.Get(),
                      D2D1::RectF(left, top + 172.0f, left + 176.0f, top + 192.0f), brush);

    // The day's prayers as neutral rows: a name block and a time block each,
    // ready for real times in Phase 3.
    const float chipLeft = right - kPanelChipWidth;
    for (int i = 0; i < 5; ++i) {
        const float chipTop = top + 110.0f + static_cast<float>(i) * kPanelChipStep;
        const Rect chip{chipLeft, chipTop, right, chipTop + kPanelChipHeight};

        brush->SetColor(ToD2D(theme.placeholder, opacity * 0.55f));
        target->FillRoundedRectangle(Rounded(chip, 6.0f), brush);

        brush->SetColor(ToD2D(theme.placeholderStrong, opacity * 0.75f));
        target->FillRoundedRectangle(
            Rounded(Rect{chip.left + 10.0f, chipTop + 6.0f, chip.left + 56.0f, chipTop + 11.0f}, 2.5f),
            brush);
        target->FillRoundedRectangle(
            Rounded(Rect{chip.right - 38.0f, chipTop + 6.0f, chip.right - 10.0f, chipTop + 11.0f},
                    2.5f),
            brush);
    }
}

}  // namespace di::ui
