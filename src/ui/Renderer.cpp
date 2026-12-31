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
// Direct2D keeps this small gear crisp without relying on a symbol font.
void DrawGear(ID2D1RenderTarget* target, ID2D1SolidColorBrush* brush, float x, float y) {
    const auto center = D2D1::Point2F(x, y);
    target->DrawEllipse(D2D1::Ellipse(center, 5.7f, 5.7f), brush, 1.8f);
    target->DrawEllipse(D2D1::Ellipse(center, 2.0f, 2.0f), brush, 1.4f);
    for (int tooth = 0; tooth < 8; ++tooth) {
        const float angle = tooth * 0.78539816f;
        const float dx = std::cos(angle);
        const float dy = std::sin(angle);
        target->DrawLine(D2D1::Point2F(x + 5.6f * dx, y + 5.6f * dy),
                         D2D1::Point2F(x + 8.0f * dx, y + 8.0f * dy), brush, 2.4f);
    }
}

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

    if (FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_ISOLATED, kDWriteFactoryIid,
                                   reinterpret_cast<IUnknown**>(textFactory_.Put())))) {
        return false;
    }

    fontFamily_ = PickFontFamily(textFactory_.Get());

    // Artwork arrives as encoded bytes; the Windows Imaging Component turns them
    // into something Direct2D can draw.
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                                IID_IWICImagingFactory,
                                reinterpret_cast<void**>(imaging_.Put())))) {
        return false;
    }

    return CreateTextFormats() && CreateGlyphs();
}

void Renderer::Release() {
    artwork_.clear();
    undecodable_.clear();
    imaging_.Reset();
    land_.Reset();
    landFine_.Reset();

    nextGlyph_.Reset();
    previousGlyph_.Reset();
    playGlyph_.Reset();
    moonGlyph_.Reset();

    chipFormat_.Reset();
    actionFormat_.Reset();
    countdownFormat_.Reset();
    captionRightFormat_.Reset();
    captionFormat_.Reset();
    valueFormat_.Reset();
    labelFormat_.Reset();
    subtitleFormat_.Reset();
    titleFormat_.Reset();
    pillName_ = {};
    pillCountdown_ = {};
    pillClock_ = {};
    heroFormat_.Reset();
    smallCenter_.Reset();
    pillFormat_.Reset();

    textFactory_.Reset();
    factory_.Reset();
}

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

        // A long track title ends in an ellipsis instead of being cut off mid
        // letter, which is what makes the block look finished rather than clipped.
        Com<IDWriteInlineObject> ellipsis;
        if (SUCCEEDED(textFactory_->CreateEllipsisTrimmingSign(format.Get(), ellipsis.Put()))) {
            const DWRITE_TRIMMING trimming{DWRITE_TRIMMING_GRANULARITY_CHARACTER, 0, 0};
            format->SetTrimming(&trimming, ellipsis.Get());
        }
        return true;
    };

    return create(39.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD, DWRITE_TEXT_ALIGNMENT_LEADING,
                  DWRITE_PARAGRAPH_ALIGNMENT_CENTER, heroFormat_) &&
           create(10.5f, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_TEXT_ALIGNMENT_CENTER,
                  DWRITE_PARAGRAPH_ALIGNMENT_CENTER, smallCenter_) &&
           create(12.5f, DWRITE_FONT_WEIGHT_SEMI_BOLD, DWRITE_TEXT_ALIGNMENT_LEADING,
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
                  DWRITE_PARAGRAPH_ALIGNMENT_NEAR, captionFormat_) &&
           create(11.0f, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_TEXT_ALIGNMENT_TRAILING,
                  DWRITE_PARAGRAPH_ALIGNMENT_NEAR, captionRightFormat_) &&
           create(10.5f, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_TEXT_ALIGNMENT_LEADING,
                  DWRITE_PARAGRAPH_ALIGNMENT_CENTER, chipFormat_) &&
           create(12.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD, DWRITE_TEXT_ALIGNMENT_CENTER,
                  DWRITE_PARAGRAPH_ALIGNMENT_CENTER, actionFormat_) &&
           create(30.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD, DWRITE_TEXT_ALIGNMENT_LEADING,
                  DWRITE_PARAGRAPH_ALIGNMENT_NEAR, countdownFormat_);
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

TextRun Renderer::BuildTrimmedRun(const std::wstring& text, IDWriteTextFormat* format,
                                  float maxWidth) const {
    TextRun run;
    if (text.empty() || format == nullptr || !textFactory_ || maxWidth <= 0.0f) {
        return run;
    }

    const UINT32 length = static_cast<UINT32>(text.size());
    if (FAILED(textFactory_->CreateTextLayout(text.c_str(), length, format, maxWidth, kTextBoxHeight,
                                              run.layout.Put()))) {
        return run;
    }
    run.layout->SetReadingDirection(DWRITE_READING_DIRECTION_LEFT_TO_RIGHT);

    // Character trimming puts the ellipsis exactly where the column ends, so the
    // visible text always stops short of the next control by the same gap.
    DWRITE_TRIMMING trimming{DWRITE_TRIMMING_GRANULARITY_CHARACTER, 0, 0};
    Com<IDWriteInlineObject> ellipsis;
    if (SUCCEEDED(textFactory_->CreateEllipsisTrimmingSign(format, ellipsis.Put()))) {
        run.layout->SetTrimming(&trimming, ellipsis.Get());
    }
    run.width = maxWidth;
    return run;
}

TextRun Renderer::BuildTabularRun(const std::wstring& text, IDWriteTextFormat* format) const {
    TextRun run;
    if (text.empty() || format == nullptr || !textFactory_) {
        return run;
    }

    const UINT32 length = static_cast<UINT32>(text.size());
    Com<IDWriteTypography> typography;
    if (FAILED(textFactory_->CreateTypography(typography.Put()))) {
        return BuildRun(text, format, DWRITE_READING_DIRECTION_LEFT_TO_RIGHT);
    }

    DWRITE_FONT_FEATURE feature{DWRITE_FONT_FEATURE_TAG_TABULAR_FIGURES, 1};
    if (FAILED(typography->AddFontFeature(feature))) {
        return BuildRun(text, format, DWRITE_READING_DIRECTION_LEFT_TO_RIGHT);
    }

    // Measure first, then lay the text out at its own width: the value formats
    // are right aligned, and a layout wider than the text would put the words
    // outside the box it is drawn into.
    Com<IDWriteTextLayout> probe;
    if (FAILED(textFactory_->CreateTextLayout(text.c_str(), length, format, 1024.0f,
                                              kTextBoxHeight, probe.Put()))) {
        return run;
    }
    probe->SetTypography(typography.Get(), DWRITE_TEXT_RANGE{0, length});

    DWRITE_TEXT_METRICS metrics{};
    if (FAILED(probe->GetMetrics(&metrics))) {
        return run;
    }

    const float width = metrics.widthIncludingTrailingWhitespace + 1.0f;
    if (FAILED(textFactory_->CreateTextLayout(text.c_str(), length, format, width, kTextBoxHeight,
                                              run.layout.Put()))) {
        return run;
    }
    run.layout->SetTypography(typography.Get(), DWRITE_TEXT_RANGE{0, length});
    run.layout->SetReadingDirection(DWRITE_READING_DIRECTION_LEFT_TO_RIGHT);
    run.width = width;
    return run;
}

void Renderer::DrawRightAligned(ID2D1RenderTarget* target, const TextRun& run,
                                ID2D1SolidColorBrush* brush, const Rect& area) {
    if (!run.layout) {
        return;
    }
    DWRITE_TEXT_METRICS metrics{};
    if (FAILED(run.layout->GetMetrics(&metrics))) {
        return;
    }
    const float x = area.right - metrics.widthIncludingTrailingWhitespace;
    const float y = area.CenterY() - metrics.height * 0.5f;
    target->DrawTextLayout(D2D1::Point2F(x, y), run.layout.Get(), brush,
                           D2D1_DRAW_TEXT_OPTIONS_NONE);
}

bool Renderer::Draw(ID2D1RenderTarget* target, const Frame& frame) {
    if (target == nullptr || !pillFormat_) {
        return false;
    }

    // A cached cover holds a reference to its render target. Release the old
    // surface even if the next frame has no player or shows Settings.
    if (!artwork_.empty() && (artwork_.begin()->second.target.Get() != target ||
                             artwork_.begin()->first != frame.media.artworkKey)) {
        artwork_.clear();
    }
    if (!frame.mapOpen) {
        land_.Reset();
        landFine_.Reset();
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
    // Settings and tools are inset and clip their scrolling rows themselves.
    // Avoid allocating another window-sized pixel buffer for these tall pages.
    if (!frame.settingsOpen && SUCCEEDED(target->CreateLayer(layer.Put())) &&
        SUCCEEDED(factory_->CreateRoundedRectangleGeometry(
            Rounded(frame.layout.shape, frame.layout.cornerRadius), mask.Put()))) {
        target->PushLayer(D2D1::LayerParameters(ToD2D(frame.layout.shape.Expanded(2.0f)),
                                                mask.Get()),
                          layer.Get());
        clipped = true;
    }

    if (frame.tool) {
        DrawTool(target, brush.Get(), frame);
    } else if (frame.mapOpen) {
        DrawMap(target, brush.Get(), frame);
    } else if (frame.settingsOpen) {
        DrawSettings(target, brush.Get(), frame);
    } else if (frame.prayer) {
        DrawPillContent(target, brush.Get(), frame);
        if (frame.dashboard) {
            DrawDashboard(target, brush.Get(), frame);
        } else {
            DrawPanelContent(target, brush.Get(), frame);
        }
    }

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
        // Many fainter layers with the alpha falling off as the distance grows:
        // the edge fades out instead of ending on a visible ring, which is what
        // made the bottom of the panel look hard.
        constexpr int kSteps = 14;
        constexpr float kSpread = 16.0f;
        constexpr float kDrop = 4.0f;
        for (int i = kSteps; i >= 1; --i) {
            const float t = static_cast<float>(i) / static_cast<float>(kSteps);
            const float grow = kSpread * t;
            const Rect ring = shape.Expanded(grow).Offset(0.0f, kDrop * (0.25f + 0.75f * t));
            brush->SetColor(ToD2D(theme.shadow, 0.028f * (1.0f - t) + 0.008f));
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

    // DirectWrite layouts are independent of render targets. Keep only the
    // three current strings, even while the layered window changes size.
    const auto line = [this](CachedLine& cache, const std::wstring& text,
                             DWRITE_READING_DIRECTION direction) -> const TextRun& {
        if (cache.text != text || !cache.run.layout) {
            cache.run = BuildRun(text, pillFormat_.Get(), direction);
            cache.text = text;
        }
        return cache.run;
    };
    const auto& wait = frame.prayer->countdown;
    // Once a call starts, the timetable has usually moved on to the next
    // prayer. Keep the audible call's own name beside the Adhan indicator.
    const auto& name = frame.daily.calling
        ? line(pillName_, prayer::ArabicName(*frame.daily.calling), DWRITE_READING_DIRECTION_RIGHT_TO_LEFT)
        : line(pillName_, frame.prayer->arabicName, DWRITE_READING_DIRECTION_RIGHT_TO_LEFT);
    const auto& countdown = line(pillCountdown_, frame.daily.calling ? std::wstring(L"Adhan")
        : wait + (wait.find(L':') == std::wstring::npos ? L" د" : L" س"),
        DWRITE_READING_DIRECTION_LEFT_TO_RIGHT);
    const auto& clock = line(pillClock_, frame.clock, DWRITE_READING_DIRECTION_LEFT_TO_RIGHT);

    const float total = kPillIconSize + kPillGap + kPillDividerWidth + kPillGap + name.width +
                        kPillGap + countdown.width + kPillGap + kPillDividerWidth + kPillGap +
                        clock.width;

    float x = shape.CenterX() - total * 0.5f;
    const float textTop = centerY - kTextBoxHeight * 0.5f;

    // Prayer icon.
    target->SetTransform(D2D1::Matrix3x2F::Translation(x + kPillIconSize * 0.5f, centerY));
    brush->SetColor(ToD2D(frame.daily.calling ? theme.accent : theme.icon, opacity));
    target->FillGeometry(moonGlyph_.Get(), brush);
    if (frame.daily.muted) {
        brush->SetColor(ToD2D(theme.accent, opacity));
        target->DrawLine(D2D1::Point2F(-7, -7), D2D1::Point2F(7, 7), brush, 1.8f);
    }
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

    const float filled = track.Width() * Clamp01(frame.prayer->progress);
    if (filled > kPillProgressHeight) {
        const Rect fill{track.left, track.top, track.left + filled, track.bottom};
        brush->SetColor(ToD2D(theme.accent, opacity));
        target->FillRoundedRectangle(Rounded(fill, kPillProgressHeight * 0.5f), brush);
    }
}

void Renderer::SetArtworkFailureHandler(ArtworkFailureHandler handler) {
    artworkFailure_ = std::move(handler);
}

ID2D1Bitmap* Renderer::ArtworkBitmap(ID2D1RenderTarget* target, const std::string& key,
                                     const std::vector<std::uint8_t>* bytes, bool thumbnailPixels) {
    if (target == nullptr || key.empty() || bytes == nullptr || bytes->empty()) {
        return nullptr;
    }
    if (undecodable_.find(key) != undecodable_.end()) {
        return nullptr;
    }

    const auto cached = artwork_.find(key);
    if (cached != artwork_.end() && cached->second.target.Get() == target) {
        return cached->second.bitmap.Get();
    }

    // A picture that will not decode is remembered. Retrying it on every frame
    // would cost real CPU for a cover that is never going to appear.
    const auto fail = [this, &key]() -> ID2D1Bitmap* {
        if (undecodable_.size() >= media::ArtworkCache::kMaxEntries) {
            undecodable_.clear();
        }
        undecodable_.insert(key);
        if (artworkFailure_) {
            artworkFailure_(key);
        }
        return nullptr;
    };

    Com<ID2D1Bitmap> bitmap;
    if (thumbnailPixels) {
        constexpr UINT edge = media::ArtworkCache::kThumbnailEdge;
        constexpr UINT stride = edge * 4u;
        const auto properties = D2D1::BitmapProperties(
            D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED));
        if (bytes->size() != edge * stride ||
            FAILED(target->CreateBitmap(D2D1::SizeU(edge, edge), bytes->data(), stride,
                                        properties, bitmap.Put()))) return fail();
    } else {
        if (!imaging_) {
            return nullptr;
        }

        Com<IWICStream> stream;
        if (FAILED(imaging_->CreateStream(stream.Put())) ||
            FAILED(stream->InitializeFromMemory(const_cast<BYTE*>(bytes->data()),
                                               static_cast<DWORD>(bytes->size())))) {
            return fail();
        }

        Com<IWICBitmapDecoder> decoder;
        if (FAILED(imaging_->CreateDecoderFromStream(stream.Get(), nullptr,
                                                    WICDecodeMetadataCacheOnDemand, decoder.Put()))) {
            return fail();
        }

        Com<IWICBitmapFrameDecode> frame;
        if (FAILED(decoder->GetFrame(0, frame.Put()))) {
            return fail();
        }

        Com<IWICFormatConverter> converter;
        if (FAILED(imaging_->CreateFormatConverter(converter.Put())) ||
            FAILED(converter->Initialize(frame.Get(), GUID_WICPixelFormat32bppPBGRA,
                                         WICBitmapDitherTypeNone, nullptr, 0.0,
                                         WICBitmapPaletteTypeCustom))) {
            return fail();
        }

        if (FAILED(target->CreateBitmapFromWicBitmap(converter.Get(), bitmap.Put()))) {
            return fail();
        }
    }

    CachedArtwork entry;
    // AddRef the target so the pointer cannot be recycled under this entry.
    target->AddRef();
    entry.target.Attach(target);
    ID2D1Bitmap* result = bitmap.Get();
    entry.bitmap = std::move(bitmap);
    // Only the selected session is drawn. Old bitmaps also own their render
    // targets, so retaining one per track would retain previous window surfaces.
    artwork_.clear();
    artwork_[key] = std::move(entry);
    return result;
}

void Renderer::DrawArtwork(ID2D1RenderTarget* target, ID2D1SolidColorBrush* brush,
                           const Frame& frame, const Rect& area) {
    const float opacity = frame.layout.expandedContent;
    ID2D1Bitmap* bitmap = ArtworkBitmap(target, frame.media.artworkKey,
                                         frame.media.artworkBytes, frame.media.thumbnailPixels);
    if (bitmap != nullptr) {
        // The cover is clipped to the artwork's rounded corner, so it sits in the
        // panel the same way an album cover sits in a player.
        Com<ID2D1Layer> layer;
        Com<ID2D1RoundedRectangleGeometry> mask;
        bool clipped = false;
        if (SUCCEEDED(target->CreateLayer(layer.Put())) &&
            SUCCEEDED(factory_->CreateRoundedRectangleGeometry(
                Rounded(area, panel::kArtworkRadius), mask.Put()))) {
            target->PushLayer(D2D1::LayerParameters(ToD2D(area), mask.Get()), layer.Get());
            clipped = true;
        }

        // Cover fit: the picture fills the square and its centre is kept, whatever
        // shape the app published.
        const D2D1_SIZE_F size = bitmap->GetSize();
        const float scale = std::max(area.Width() / std::max(1.0f, size.width),
                                     area.Height() / std::max(1.0f, size.height));
        const float sourceWidth = area.Width() / scale;
        const float sourceHeight = area.Height() / scale;
        const D2D1_RECT_F source = D2D1::RectF(
            (size.width - sourceWidth) * 0.5f, (size.height - sourceHeight) * 0.5f,
            (size.width + sourceWidth) * 0.5f, (size.height + sourceHeight) * 0.5f);
        const D2D1_RECT_F destination = ToD2D(area);

        target->DrawBitmap(bitmap, &destination, opacity, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR,
                           &source);

        if (clipped) {
            target->PopLayer();
        }
        return;
    }

    // No artwork, or artwork that would not decode: a quiet placeholder that still
    // holds the layout, with a note drawn in it so the empty state reads as
    // deliberate rather than as a missing picture.
    brush->SetColor(ToD2D(frame.theme.placeholderStrong, opacity));
    target->FillRoundedRectangle(Rounded(area, panel::kArtworkRadius), brush);
    brush->SetColor(ToD2D(frame.theme.placeholder, opacity));
    target->DrawRoundedRectangle(Rounded(area.Inset(0.75f), panel::kArtworkRadius - 0.75f), brush,
                                 1.0f);

    const float centerX = area.CenterX();
    const float centerY = area.CenterY();
    brush->SetColor(ToD2D(frame.theme.textSecondary, opacity * 0.45f));
    target->FillEllipse(D2D1::Ellipse(D2D1::Point2F(centerX - 4.0f, centerY + 4.0f), 4.0f, 3.2f),
                        brush);
    target->FillRectangle(D2D1::RectF(centerX, centerY + 4.0f - 14.0f, centerX + 2.0f,
                                      centerY + 4.0f),
                          brush);
    target->FillRectangle(D2D1::RectF(centerX + 1.0f, centerY - 10.0f, centerX + 9.0f,
                                      centerY - 7.0f),
                          brush);
}

void Renderer::DrawTransportGlyph(ID2D1RenderTarget* target, ID2D1SolidColorBrush* brush,
                                 const Rect& circle, bool playing) {
    const float centerX = circle.CenterX();
    const float centerY = circle.CenterY();

    if (!playing) {
        target->SetTransform(D2D1::Matrix3x2F::Translation(centerX - 0.5f, centerY));
        target->FillGeometry(playGlyph_.Get(), brush);
        target->SetTransform(D2D1::Matrix3x2F::Identity());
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

void Renderer::DrawMediaBlock(ID2D1RenderTarget* target, ID2D1SolidColorBrush* brush,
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
        brush->SetColor(ToD2D(theme.textSecondary, opacity * 0.85f));
        target->DrawTextW(appName.c_str(), static_cast<UINT32>(appName.size()), labelFormat_.Get(),
                          ToD2D(layout.appName), brush);
    }

    brush->SetColor(ToD2D(theme.textPrimary, opacity));
    target->DrawTextW(media.title.c_str(), static_cast<UINT32>(media.title.size()),
                      titleFormat_.Get(), ToD2D(layout.title), brush);

    brush->SetColor(ToD2D(theme.textSecondary, opacity * (media.unresponsive ? 0.55f : 0.9f)));
    target->DrawTextW(media.subtitle.c_str(), static_cast<UINT32>(media.subtitle.size()),
                      subtitleFormat_.Get(), ToD2D(layout.subtitle), brush);

    if (!media.hasSession) {
        const auto& button = layout.demosButton;
        const float mid = button.CenterY();
        brush->SetColor(ToD2D(theme.controlFill, opacity));
        target->FillRoundedRectangle(Rounded(button, 10.0f), brush);
        brush->SetColor(ToD2D(theme.accent, opacity));
        float x = button.left + 15.0f;
        for (float half : {2.0f, 5.0f, 8.0f, 4.0f, 2.0f}) {
            target->FillRoundedRectangle(Rounded(Rect{x, mid - half, x + 2.0f, mid + half}, 1.0f), brush);
            x += 4.0f;
        }
        brush->SetColor(ToD2D(theme.textPrimary, opacity));
        const Rect title{button.left + 43.0f, button.top, button.right - 100.0f, button.bottom};
        target->DrawTextW(L"Adhan demos", 11, pillFormat_.Get(), ToD2D(title), brush);
        brush->SetColor(ToD2D(theme.textSecondary, opacity));
        const auto voices = std::to_wstring(notify::kDemoSounds.size()) + L" voices";
        const Rect count{button.right - 95.0f, mid - 7.0f, button.right - 30.0f, mid + 7.0f};
        target->DrawTextW(voices.c_str(), static_cast<UINT32>(voices.size()),
                          captionRightFormat_.Get(), ToD2D(count), brush);
        const float tip = button.right - 14.0f;
        for (float offset : {-4.0f, 4.0f}) {
            target->DrawLine(D2D1::Point2F(tip - 4.0f, mid + offset),
                             D2D1::Point2F(tip, mid), brush, 1.5f);
        }
        return;
    }

    // Transport: three circles on the artwork's centre line.
    for (const Rect* circle : {&layout.previous, &layout.play, &layout.next}) {
        brush->SetColor(ToD2D(theme.controlFill, opacity));
        target->FillEllipse(D2D1::Ellipse(D2D1::Point2F(circle->CenterX(), circle->CenterY()),
                                          panel::kControlRadius, panel::kControlRadius),
                            brush);
    }

    brush->SetColor(ToD2D(theme.textSecondary, opacity * 0.9f));
    target->SetTransform(D2D1::Matrix3x2F::Translation(layout.previous.CenterX() + 5.0f,
                                                       layout.previous.CenterY()));
    target->FillGeometry(previousGlyph_.Get(), brush);
    target->SetTransform(D2D1::Matrix3x2F::Identity());
    target->FillRectangle(D2D1::RectF(layout.previous.CenterX() - 5.0f,
                                      layout.previous.CenterY() - 5.0f,
                                      layout.previous.CenterX() - 3.0f,
                                      layout.previous.CenterY() + 5.0f),
                          brush);

    brush->SetColor(ToD2D(theme.textPrimary, opacity * 0.95f));
    DrawTransportGlyph(target, brush, layout.play, media.playing);

    brush->SetColor(ToD2D(theme.textSecondary, opacity * 0.9f));
    target->SetTransform(D2D1::Matrix3x2F::Translation(layout.next.CenterX() - 5.0f,
                                                       layout.next.CenterY()));
    target->FillGeometry(nextGlyph_.Get(), brush);
    target->SetTransform(D2D1::Matrix3x2F::Identity());
    target->FillRectangle(D2D1::RectF(layout.next.CenterX() + 3.0f,
                                      layout.next.CenterY() - 5.0f,
                                      layout.next.CenterX() + 5.0f,
                                      layout.next.CenterY() + 5.0f),
                          brush);

    // Scrub bar, only when the app reports a timeline. A live stream has nothing
    // to scrub, and showing an empty bar there would be a lie.
    if (layout.hasSeekBar) {
        const float radius = layout.seekTrack.Height() * 0.5f;
        brush->SetColor(ToD2D(theme.track, opacity));
        target->FillRoundedRectangle(Rounded(layout.seekTrack, radius), brush);

        const float filled = layout.seekTrack.Width() * Clamp01(media.progress);
        if (filled > 0.5f) {
            Rect fill = layout.seekTrack;
            fill.right = fill.left + filled;
            brush->SetColor(ToD2D(theme.accent, opacity));
            target->FillRoundedRectangle(Rounded(fill, radius), brush);

            brush->SetColor(ToD2D(theme.textPrimary, opacity));
            target->FillEllipse(D2D1::Ellipse(D2D1::Point2F(fill.right, layout.seekTrack.CenterY()),
                                              3.5f, 3.5f),
                                brush);
        }

        brush->SetColor(ToD2D(theme.textSecondary, opacity * 0.85f));
        target->DrawTextW(media.elapsedText.c_str(), static_cast<UINT32>(media.elapsedText.size()),
                          captionFormat_.Get(), ToD2D(layout.elapsed), brush);
        target->DrawTextW(media.durationText.c_str(), static_cast<UINT32>(media.durationText.size()),
                          captionRightFormat_.Get(), ToD2D(layout.duration), brush);
    }

    // Switcher: one chip per app, the selected one lit. This is what makes three
    // apps at once readable instead of a jumble.
    for (std::size_t i = 0; i < layout.chips.size() && i < media.chips.size(); ++i) {
        const Rect& chip = layout.chips[i];
        const SessionChip& info = media.chips[i];
        const float radius = chip.Height() * 0.5f;

        brush->SetColor(ToD2D(theme.controlFill, opacity * (info.selected ? 1.7f : 0.7f)));
        target->FillRoundedRectangle(Rounded(chip, radius), brush);

        if (info.selected) {
            brush->SetColor(ToD2D(theme.border, opacity * 1.9f));
            target->DrawRoundedRectangle(Rounded(chip.Inset(0.5f), radius - 0.5f), brush, 1.0f);
        }

        brush->SetColor(ToD2D(info.playing ? theme.accent : theme.textSecondary,
                              opacity * (info.playing ? 1.0f : 0.55f)));
        target->FillEllipse(
            D2D1::Ellipse(D2D1::Point2F(chip.left + 11.0f, chip.CenterY()), 2.5f, 2.5f), brush);

        brush->SetColor(ToD2D(info.selected ? theme.textPrimary : theme.textSecondary, opacity));
        const Rect text{chip.left + 18.0f, chip.top + 3.0f, chip.right - 8.0f, chip.bottom - 3.0f};
        target->DrawTextW(info.appName.c_str(), static_cast<UINT32>(info.appName.size()),
                          chipFormat_.Get(), ToD2D(text), brush);
    }

    if (layout.moreChip.Width() > 0.0f && media.hiddenSessions > 0) {
        const float radius = layout.moreChip.Height() * 0.5f;
        brush->SetColor(ToD2D(theme.controlFill, opacity * 0.7f));
        target->FillRoundedRectangle(Rounded(layout.moreChip, radius), brush);

        const std::wstring more = L"+" + std::to_wstring(media.hiddenSessions);
        brush->SetColor(ToD2D(theme.textSecondary, opacity));
        target->DrawTextW(more.c_str(), static_cast<UINT32>(more.size()), actionFormat_.Get(),
                          ToD2D(layout.moreChip), brush);
    }
}

void Renderer::DrawPanelContent(ID2D1RenderTarget* target, ID2D1SolidColorBrush* brush,
                                const Frame& frame) {
    const float opacity = frame.layout.expandedContent;
    if (opacity <= 0.01f) {
        return;
    }

    const Theme& theme = frame.theme;
    const PanelLayout layout = ComputePanelLayout(frame.layout, frame.media);

    DrawMediaBlock(target, brush, frame, layout);

    // --- Divider -----------------------------------------------------------
    brush->SetColor(ToD2D(theme.track, opacity * 0.75f));
    target->FillRectangle(ToD2D(layout.divider), brush);

    // --- Prayer ------------------------------------------------------------
    const PrayerView& prayer = *frame.prayer;

    brush->SetColor(ToD2D(theme.textSecondary, opacity));
    const std::wstring heading = (prayer.tomorrow ? L"Tomorrow  ·  " : L"Next  ·  ") + prayer.nextName;
    target->DrawTextW(heading.c_str(), static_cast<UINT32>(heading.size()), pillFormat_.Get(),
                      ToD2D(layout.prayerLabel), brush);

    // The next prayer's time, in the size a clock would use.
    brush->SetColor(ToD2D(theme.textPrimary, opacity));
    target->DrawTextW(prayer.nextTime.c_str(), static_cast<UINT32>(prayer.nextTime.size()),
                      countdownFormat_.Get(), ToD2D(layout.prayerValue), brush);

    // What produced the times, so a number can be traced to a method.
    brush->SetColor(ToD2D(theme.textSecondary, opacity * 0.85f));
    target->DrawTextW(prayer.caption.c_str(), static_cast<UINT32>(prayer.caption.size()),
                      captionFormat_.Get(), ToD2D(layout.prayerCaption), brush);

    const std::wstring& remaining = prayer.remaining;
    brush->SetColor(ToD2D(theme.textPrimary, opacity));
    target->DrawTextW(remaining.c_str(), static_cast<UINT32>(remaining.size()), pillFormat_.Get(),
                      ToD2D(layout.remaining), brush);

    const Rect& button = layout.settingsButton;
    brush->SetColor(ToD2D(theme.accent, opacity * (frame.settingsHot ? 0.28f : 0.13f)));
    target->FillRoundedRectangle(Rounded(button, 11.0f), brush);
    brush->SetColor(ToD2D(theme.accent, opacity * (frame.settingsHot ? 0.90f : 0.45f)));
    target->DrawRoundedRectangle(Rounded(button.Inset(0.5f), 10.5f), brush, 1.0f);
    brush->SetColor(ToD2D(theme.textPrimary, opacity));
    DrawGear(target, brush, button.left + 24.0f, button.CenterY());
    const Rect label{button.left + 41.0f, button.top, button.right, button.bottom};
    target->DrawTextW(L"Settings", 8, pillFormat_.Get(), ToD2D(label), brush);

    for (std::size_t i = 0; i < layout.prayerRows.size() && i < prayer.rows.size(); ++i) {
        const Rect& row = layout.prayerRows[i];
        const PrayerRow& entry = prayer.rows[i];

        // The next prayer is lit; the others are only a hint of a row, so the
        // panel does not read as a stack of grey blocks.
        brush->SetColor(ToD2D(entry.isNext ? theme.accent : theme.placeholder,
                              opacity * (entry.isNext ? 0.18f : 0.16f)));
        target->FillRoundedRectangle(Rounded(row, 5.0f), brush);

        const float textAlpha = entry.isNext ? 1.0f : (entry.isPast ? 0.74f : 1.0f);
        const Rect textArea{row.left + 9.0f, row.top + 4.0f, row.right - 9.0f, row.bottom};

        brush->SetColor(ToD2D(entry.isNext ? theme.textPrimary : theme.textSecondary,
                              opacity * textAlpha));
        target->DrawTextW(entry.name.c_str(), static_cast<UINT32>(entry.name.size()),
                          captionFormat_.Get(), ToD2D(textArea), brush);

        brush->SetColor(ToD2D(entry.isNext ? theme.textPrimary : theme.textSecondary,
                              opacity * (entry.isNext ? 1.0f : 0.7f * textAlpha + 0.2f)));
        target->DrawTextW(entry.time.c_str(), static_cast<UINT32>(entry.time.size()),
                          captionRightFormat_.Get(), ToD2D(textArea), brush);
    }

    DrawAppearanceStrip(target, brush, frame, layout);
}

void Renderer::DrawSettings(ID2D1RenderTarget* target, ID2D1SolidColorBrush* brush,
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
    brush->SetColor(ToD2D(theme.textPrimary));
    DrawGear(target, brush, header.left + 10.0f, header.CenterY());
    target->DrawTextW(L"Settings", 8, pillFormat_.Get(), ToD2D(header.Offset(27.0f, 0.0f)), brush);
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
    brush->SetColor(ToD2D(theme.textSecondary));
    target->DrawTextW(status, static_cast<UINT32>(std::wcslen(status)), captionRightFormat_.Get(),
                      ToD2D(hint), brush);
    const Rect& close = layout.close;
    brush->SetColor(ToD2D(theme.controlFill));
    target->FillRoundedRectangle(Rounded(close, 14.0f), brush);
    const Rect cross = close.Inset(9.0f);
    brush->SetColor(ToD2D(theme.textPrimary));
    target->DrawLine(D2D1::Point2F(cross.left, cross.top),
                     D2D1::Point2F(cross.right, cross.bottom), brush, 1.6f);
    target->DrawLine(D2D1::Point2F(cross.right, cross.top),
                     D2D1::Point2F(cross.left, cross.bottom), brush, 1.6f);

    const Rect tabs{layout.viewport.left, header.bottom, layout.viewport.right,
                    header.bottom + settings::kTabHeight};
    brush->SetColor(ToD2D(theme.controlFill));
    target->FillRoundedRectangle(Rounded(tabs, 10.0f), brush);
    for (std::size_t index = 0; index < layout.tabs.size(); ++index) {
        const Rect& tab = layout.tabs[index];
        const bool selected = index == static_cast<std::size_t>(model->CurrentTab());
        if (selected) {
            brush->SetColor(ToD2D(theme.accent, 0.22f));
            target->FillRoundedRectangle(Rounded(tab.Inset(3.0f), 8.0f), brush);
        }
        const wchar_t* title = TabTitle(static_cast<Tab>(index));
        brush->SetColor(ToD2D(selected ? theme.textPrimary : theme.textSecondary));
        target->DrawTextW(title, static_cast<UINT32>(std::wcslen(title)), actionFormat_.Get(),
                          ToD2D(tab), brush);
    }

    const auto button = [&](const Rect& rect, const std::wstring& text, bool active) {
        brush->SetColor(active ? ToD2D(theme.accent, 0.22f) : ToD2D(theme.controlFill));
        target->FillRoundedRectangle(Rounded(rect, 8.0f), brush);
        brush->SetColor(ToD2D(theme.textPrimary));
        target->DrawTextW(text.c_str(), static_cast<UINT32>(text.size()), actionFormat_.Get(),
                          ToD2D(rect), brush);
    };
    target->PushAxisAlignedClip(ToD2D(layout.viewport), D2D1_ANTIALIAS_MODE_ALIASED);
    const std::vector<Row>& rows = model->Rows();
    for (std::size_t position = 0; position < layout.rows.size(); ++position) {
        const Rect& line = layout.rows[position];
        const Row& row = rows[static_cast<std::size_t>(layout.rowIndices[position])];
        const int rowIndex = layout.rowIndices[position];

        // The focused row gets a plate, the way a list does when the keyboard is
        // somewhere: a fill and a line, so it reads at a glance.
        // Hover is a quiet wash, pressed is the same wash deeper: the row reacts
        // under the pointer before anything is committed.
        if (rowIndex != frame.settingsFocus && row.enabled) {
            if (rowIndex == frame.settingsPressed) {
                brush->SetColor(ToD2D(theme.controlFill, 0.55f));
                target->FillRoundedRectangle(Rounded(line, 7.0f), brush);
            } else if (rowIndex == frame.settingsHover) {
                brush->SetColor(ToD2D(theme.controlFill, 1.0f));
                target->FillRoundedRectangle(Rounded(line, 7.0f), brush);
            }
        }

        if (rowIndex == frame.settingsFocus) {
            brush->SetColor(ToD2D(theme.accent, 0.12f));
            target->FillRoundedRectangle(Rounded(line, 7.0f), brush);
            brush->SetColor(ToD2D(theme.accent, 0.55f));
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
        brush->SetColor(ToD2D(theme.textPrimary, 0.92f * rowAlpha));
        const wchar_t* label = RowLabel(row.id);
        target->DrawTextW(label, static_cast<UINT32>(std::wcslen(label)), pillFormat_.Get(),
                          ToD2D(labelArea), brush);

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
                    brush->SetColor(ToD2D(theme.textPrimary, 0.95f * rowAlpha));
                    DrawRightAligned(target, BuildTabularRun(value, captionRightFormat_.Get()),
                                     brush, number);

                    const Rect& minus = layout.secondary[position];
                    const Rect& plus = layout.tertiary[position];
                    brush->SetColor(ToD2D(theme.textSecondary, 0.8f * controlAlpha));
                    target->DrawLine(D2D1::Point2F(minus.left + 7.0f, minus.CenterY()),
                                     D2D1::Point2F(minus.right - 7.0f, minus.CenterY()), brush,
                                     1.3f);
                    target->DrawLine(D2D1::Point2F(plus.left + 7.0f, plus.CenterY()),
                                     D2D1::Point2F(plus.right - 7.0f, plus.CenterY()), brush, 1.3f);
                    target->DrawLine(D2D1::Point2F(plus.CenterX(), plus.top + 7.0f),
                                     D2D1::Point2F(plus.CenterX(), plus.bottom - 7.0f), brush,
                                     1.3f);
                }

                const bool on = row.value == "on" || row.value == "light";
                brush->SetColor(ToD2D(on ? theme.accent : theme.controlFill,
                                      (on ? 1.0f : 0.9f) * controlAlpha));
                target->FillRoundedRectangle(Rounded(control, control.Height() * 0.5f), brush);
                const float knobX = on ? control.right - control.Height() * 0.5f
                                       : control.left + control.Height() * 0.5f;
                brush->SetColor(ToD2D(on ? theme.surfaceBottom : theme.textSecondary, controlAlpha));
                target->FillEllipse(
                    D2D1::Ellipse(D2D1::Point2F(knobX, control.CenterY()),
                                  control.Height() * 0.5f - 3.0f, control.Height() * 0.5f - 3.0f),
                    brush);
                break;
            }
            case RowKind::Number:
            case RowKind::Time: {
                const Rect& minus = layout.secondary[position];
                brush->SetColor(ToD2D(theme.textSecondary, 0.85f * rowAlpha));
                target->DrawLine(D2D1::Point2F(minus.left + 7.0f, minus.CenterY()),
                                 D2D1::Point2F(minus.right - 7.0f, minus.CenterY()), brush, 1.4f);
                target->DrawLine(D2D1::Point2F(control.left + 7.0f, control.CenterY()),
                                 D2D1::Point2F(control.right - 7.0f, control.CenterY()), brush,
                                 1.4f);
                target->DrawLine(D2D1::Point2F(control.CenterX(), control.top + 7.0f),
                                 D2D1::Point2F(control.CenterX(), control.bottom - 7.0f), brush,
                                 1.4f);

                const Rect number{valueArea.left, line.CenterY() - kTextHeight * 0.5f,
                                  minus.left - 6.0f, line.CenterY() + kTextHeight * 0.5f};
                brush->SetColor(ToD2D(theme.textPrimary, 0.95f * rowAlpha));
                DrawRightAligned(target, BuildTabularRun(value, captionRightFormat_.Get()), brush,
                                 number);
                break;
            }
            case RowKind::Hue: {
                constexpr int kSegments = 36;
                const float segment = control.Width() / static_cast<float>(kSegments);
                for (int segmentIndex = 0; segmentIndex < kSegments; ++segmentIndex) {
                    const float hue =
                        360.0f * static_cast<float>(segmentIndex) / static_cast<float>(kSegments);
                    brush->SetColor(ToD2D(HueColor(hue), 1.0f));
                    const Rect piece{control.left + segment * static_cast<float>(segmentIndex),
                                     control.top,
                                     control.left + segment * (segmentIndex + 1) + 0.5f,
                                     control.bottom};
                    target->FillRectangle(ToD2D(piece), brush);
                }

                const float huePosition = frame.accentHue < 0.0
                                           ? 1.0f
                                           : static_cast<float>(frame.accentHue) / 360.0f;
                const float knobX = control.left + control.Width() * huePosition;
                brush->SetColor(ToD2D(theme.textPrimary, 1.0f));
                target->DrawEllipse(
                    D2D1::Ellipse(D2D1::Point2F(knobX, control.CenterY()), 5.0f, 5.0f), brush,
                    2.0f);
                break;
            }
            case RowKind::Choice: {
                brush->SetColor(ToD2D(theme.textPrimary, 0.95f * rowAlpha));
                const Rect text{valueArea.left, line.CenterY() - kTextHeight * 0.5f,
                                control.left - 6.0f, line.CenterY() + kTextHeight * 0.5f};
                DrawRightAligned(target, BuildTabularRun(value, captionRightFormat_.Get()), brush,
                                 text);

                // A chevron, two strokes, pointing the way the list moves.
                brush->SetColor(ToD2D(theme.textSecondary, 0.7f));
                target->DrawLine(D2D1::Point2F(control.left + 6.0f, control.CenterY() - 4.0f),
                                 D2D1::Point2F(control.left + 11.0f, control.CenterY()), brush,
                                 1.4f);
                target->DrawLine(D2D1::Point2F(control.left + 11.0f, control.CenterY()),
                                 D2D1::Point2F(control.left + 6.0f, control.CenterY() + 4.0f),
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
                        brush->SetColor(ToD2D(theme.track));
                        target->FillRoundedRectangle(Rounded(bar, 1.5f), brush);
                        if (seconds > 0) {
                            Rect fill = bar;
                            fill.right = fill.left + bar.Width() * static_cast<float>(seconds) /
                                static_cast<float>(demo->seconds);
                            brush->SetColor(ToD2D(theme.accent));
                            target->FillRoundedRectangle(Rounded(fill, 1.5f), brush);
                        }
                    }
                    const TextRun name = BuildTrimmedRun(elapsed.empty() ? row.note : elapsed,
                                                         captionFormat_.Get(), area.Width());
                    if (name.layout) {
                        DWRITE_TEXT_METRICS metrics{};
                        name.layout->GetMetrics(&metrics);
                        brush->SetColor(ToD2D(theme.textSecondary, 0.85f * rowAlpha));
                        target->DrawTextLayout(
                            D2D1::Point2F(area.left, area.CenterY() - metrics.height * 0.5f),
                            name.layout.Get(), brush);
                    }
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

    target->PopAxisAlignedClip();
    if (layout.showScrollbar) {
        brush->SetColor(ToD2D(theme.track, 0.7f));
        target->FillRoundedRectangle(Rounded(layout.scrollTrack, 1.5f), brush);
        brush->SetColor(ToD2D(theme.textSecondary, 0.55f));
        target->FillRoundedRectangle(Rounded(layout.scrollThumb, 1.5f), brush);
    }
}

void Renderer::DrawAppearanceStrip(ID2D1RenderTarget* target, ID2D1SolidColorBrush* brush,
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

        brush->SetColor(ToD2D(preview.surfaceTop, opacity));
        target->FillEllipse(
            D2D1::Ellipse(D2D1::Point2F(swatch.CenterX(), swatch.CenterY()),
                          swatch.Width() * 0.5f, swatch.Height() * 0.5f),
            brush);

        const bool chosen = frame.skinKey == skins[i].key;
        brush->SetColor(ToD2D(chosen ? theme.accent : theme.border, opacity * (chosen ? 1.0f : 1.3f)));
        target->DrawEllipse(
            D2D1::Ellipse(D2D1::Point2F(swatch.CenterX(), swatch.CenterY()),
                          swatch.Width() * 0.5f - 0.5f, swatch.Height() * 0.5f - 0.5f),
            brush, chosen ? 1.6f : 1.0f);
    }

    // The hairline between the surfaces and the accents.
    if (layout.swatchDivider.Width() > 0.0f) {
        brush->SetColor(ToD2D(theme.divider, opacity * 0.9f));
        target->FillRectangle(ToD2D(layout.swatchDivider), brush);
    }

    // The light switch: a track with a knob, the same shape the settings screen
    // uses, so the control reads as a switch rather than an empty pill.
    if (layout.lightToggle.Width() > 0.0f) {
        const Rect& toggle = layout.lightToggle;
        brush->SetColor(
            ToD2D(frame.lightSurface ? theme.accent : theme.controlFill, opacity * 0.95f));
        target->FillRoundedRectangle(Rounded(toggle, toggle.Height() * 0.5f), brush);

        const float radius = toggle.Height() * 0.5f - 3.0f;
        const float knobX = frame.lightSurface ? toggle.right - radius - 3.0f
                                               : toggle.left + radius + 3.0f;
        brush->SetColor(
            ToD2D(frame.lightSurface ? theme.surfaceBottom : theme.textSecondary, opacity));
        target->FillEllipse(D2D1::Ellipse(D2D1::Point2F(knobX, toggle.CenterY()), radius, radius),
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

        brush->SetColor(ToD2D(colour, opacity));
        target->FillEllipse(
            D2D1::Ellipse(D2D1::Point2F(dot.CenterX(), dot.CenterY()), dot.Width() * 0.5f,
                          dot.Height() * 0.5f),
            brush);

        const bool chosen = (frame.accentHue < 0.0) == (accents[i].hue < 0.0) &&
                            (accents[i].hue < 0.0 ||
                             std::abs(frame.accentHue - accents[i].hue) < 1.0);
        if (chosen) {
            brush->SetColor(ToD2D(theme.textPrimary, opacity * 0.9f));
            target->DrawEllipse(
                D2D1::Ellipse(D2D1::Point2F(dot.CenterX(), dot.CenterY()),
                              dot.Width() * 0.5f + 2.0f, dot.Height() * 0.5f + 2.0f),
                brush, 1.2f);
        }
    }
}

bool Renderer::BuildLandGeometry(Com<ID2D1PathGeometry>& target, const MapPoint* points,
                                 const LandRing* rings, int ringCount) {
    if (target) {
        return true;
    }

    Com<ID2D1PathGeometry> geometry;
    if (FAILED(factory_->CreatePathGeometry(geometry.Put()))) {
        return false;
    }

    Com<ID2D1GeometrySink> sink;
    if (FAILED(geometry->Open(sink.Put()))) {
        return false;
    }
    // Winding, not the default alternate rule: the layer gives each coastline its
    // own direction, so a sea inside a land mass stays a hole instead of filling
    // over.
    sink->SetFillMode(D2D1_FILL_MODE_WINDING);

    std::vector<D2D1_POINT_2F> line;
    for (int ring = 0; ring < ringCount; ++ring) {
        const LandRing& entry = rings[ring];
        if (entry.count < 3) {
            continue;
        }

        line.clear();
        line.reserve(static_cast<std::size_t>(entry.count));
        for (int index = 0; index < entry.count; ++index) {
            const MapPoint& point = points[entry.first + index];
            // Longitude along x, latitude upwards along y: the map's own
            // coordinates, which the transform then places on the screen.
            line.push_back(D2D1::Point2F(point.lon, -point.lat));
        }

        sink->BeginFigure(line.front(), D2D1_FIGURE_BEGIN_FILLED);
        if (line.size() > 1) {
            sink->AddLines(line.data() + 1, static_cast<UINT32>(line.size() - 1));
        }
        sink->EndFigure(D2D1_FIGURE_END_CLOSED);
    }

    if (FAILED(sink->Close())) {
        return false;
    }

    target = std::move(geometry);
    return true;
}

void Renderer::DrawMap(ID2D1RenderTarget* target, ID2D1SolidColorBrush* brush,
                       const Frame& frame) {
    const Theme& theme = frame.theme;
    const Rect& shape = frame.layout.shape;
    const MapLayout layout = ComputeMapLayout(shape);

    // The same header the settings screen wears, with the page's own name.
    const Rect header{shape.left + 20.0f, shape.top + 4.0f, shape.right - 60.0f,
                      shape.top + 46.0f};
    brush->SetColor(ToD2D(theme.textPrimary, 1.0f));
    target->DrawTextW(L"PICK THE PLACE", 14, titleFormat_.Get(), ToD2D(header), brush);

    {
        const Rect& close = layout.close;
        const float inset = close.Width() * 0.28f;
        brush->SetColor(ToD2D(theme.textSecondary, 0.95f));
        target->DrawLine(D2D1::Point2F(close.left + inset, close.top + inset),
                         D2D1::Point2F(close.right - inset, close.bottom - inset), brush, 1.8f);
        target->DrawLine(D2D1::Point2F(close.right - inset, close.top + inset),
                         D2D1::Point2F(close.left + inset, close.bottom - inset), brush, 1.8f);
    }

    // One rule holds at every zoom: water is the darker ground, land a clear step
    // lighter, the coastline brighter than both, and the graticule a hint under
    // all of it. The water is opaque so the surface gradient behind it cannot
    // change the contrast between the two views.
    brush->SetColor(ToD2D(theme.surfaceBottom, 1.0f));
    target->FillRoundedRectangle(Rounded(layout.area, 10.0f), brush);

    const double spanLat = SpanLat(frame.map);
    const double centerLon = CenterLon(frame.map);
    const double centerLat = CenterLat(frame.map);
    const float scale = layout.area.Width() / static_cast<float>(frame.map.spanLon);

    Com<ID2D1Layer> layer;
    Com<ID2D1RoundedRectangleGeometry> mask;
    bool masked = false;
    if (SUCCEEDED(target->CreateLayer(layer.Put())) &&
        SUCCEEDED(factory_->CreateRoundedRectangleGeometry(Rounded(layout.area, 10.0f),
                                                          mask.Put()))) {
        target->PushLayer(D2D1::LayerParameters(ToD2D(layout.area), mask.Get()), layer.Get());
        masked = true;
    }

    // The graticule first, under the land, so it reads as a grid on the water.
    {
        const double step = frame.map.spanLon > 180.0 ? 30.0 : frame.map.spanLon > 90.0 ? 15.0
                            : frame.map.spanLon > 30.0 ? 5.0 : 1.0;
        brush->SetColor(ToD2D(theme.textSecondary, 0.12f));

        const double leftLon = centerLon - frame.map.spanLon * 0.5;
        const double rightLon = centerLon + frame.map.spanLon * 0.5;
        const double topLat = std::clamp(centerLat + spanLat * 0.5, -90.0, 90.0);
        const double bottomLat = std::clamp(centerLat - spanLat * 0.5, -90.0, 90.0);

        for (double lon = std::ceil(leftLon / step) * step; lon <= rightLon; lon += step) {
            const float x = layout.area.CenterX() +
                            static_cast<float>((lon - centerLon) * scale);
            target->DrawLine(D2D1::Point2F(x, layout.area.top),
                             D2D1::Point2F(x, layout.area.bottom), brush, 0.6f);
        }
        for (double lat = std::ceil(bottomLat / step) * step; lat <= topLat; lat += step) {
            const float y = layout.area.CenterY() + static_cast<float>((centerLat - lat) * scale);
            target->DrawLine(D2D1::Point2F(layout.area.left, y),
                             D2D1::Point2F(layout.area.right, y), brush, 0.6f);
        }
    }

    // A country is a handful of dots on the coarse layer, so anything closer than
    // a continent is drawn from the fine one.
    const bool fine = frame.map.spanLon <= 60.0;
    ID2D1PathGeometry* land = nullptr;
    if (fine && BuildLandGeometry(landFine_, kLandOutlineFinePoints, kLandOutlineFineRings,
                                  kLandOutlineFineRingCount)) {
        land = landFine_.Get();
    } else if (BuildLandGeometry(land_, kLandOutlinePoints, kLandOutlineRings,
                                 kLandOutlineRingCount)) {
        land = land_.Get();
    }

    if (land != nullptr) {
        const D2D1::Matrix3x2F transform = D2D1::Matrix3x2F::Scale(scale, scale) *
                                          D2D1::Matrix3x2F::Translation(
                                              layout.area.CenterX() - static_cast<float>(centerLon) * scale,
                                              layout.area.CenterY() + static_cast<float>(centerLat) * scale);
        target->SetTransform(transform);
        // Land is lighter than water, and the rings are wound so a lake stays a
        // hole rather than filling in. The fill is the same colour at both zooms,
        // so the same ground reads the same way whether the view is a continent
        // or a country.
        brush->SetColor(ToD2D(theme.track, 1.0f));
        target->FillGeometry(land, brush);
        brush->SetColor(ToD2D(theme.textPrimary, 0.55f));
        target->DrawGeometry(land, brush, 1.2f / scale);
        target->SetTransform(D2D1::Matrix3x2F::Identity());
    }

    // The place itself: a ring and a cross, where the coordinates say it is.
    {
        const Point at = MapPointFor(frame.map, layout.area, frame.mapLatitude, frame.mapLongitude);
        brush->SetColor(ToD2D(theme.accent, 0.95f));
        target->DrawEllipse(
            D2D1::Ellipse(D2D1::Point2F(at.x, at.y), 7.0f, 7.0f), brush, 1.6f);
        target->DrawLine(D2D1::Point2F(at.x - 12.0f, at.y), D2D1::Point2F(at.x - 3.0f, at.y),
                         brush, 1.4f);
        target->DrawLine(D2D1::Point2F(at.x + 3.0f, at.y), D2D1::Point2F(at.x + 12.0f, at.y),
                         brush, 1.4f);
        target->DrawLine(D2D1::Point2F(at.x, at.y - 12.0f), D2D1::Point2F(at.x, at.y - 3.0f),
                         brush, 1.4f);
        target->DrawLine(D2D1::Point2F(at.x, at.y + 3.0f), D2D1::Point2F(at.x, at.y + 12.0f),
                         brush, 1.4f);
    }

    if (masked) {
        target->PopLayer();
    }

    brush->SetColor(ToD2D(theme.divider, 0.6f));
    target->DrawRoundedRectangle(Rounded(layout.area, 10.0f), brush, 1.0f);

    // The coordinates the crosshair stands on, and the buttons that move the map.
    {
        const std::wstring text = FormatCoordinates(frame.mapLatitude, frame.mapLongitude);
        brush->SetColor(ToD2D(theme.textPrimary, 0.9f));
        target->DrawTextW(text.c_str(), static_cast<UINT32>(text.size()), captionFormat_.Get(),
                          ToD2D(layout.readout), brush);
    }

    const auto button = [&](const Rect& area, const wchar_t* word) {
        brush->SetColor(ToD2D(theme.controlFill, 0.9f));
        target->FillRoundedRectangle(Rounded(area, 7.0f), brush);
        brush->SetColor(ToD2D(theme.textPrimary, 0.95f));
        target->DrawTextW(word, static_cast<UINT32>(std::wcslen(word)), actionFormat_.Get(),
                          ToD2D(area), brush);
    };
    button(layout.zoomOut, L"\u2212");
    button(layout.zoomIn, L"+");
    button(layout.back, L"Done");
}

}  // namespace di::ui
