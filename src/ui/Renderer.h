#pragma once

#include <d2d1.h>
#include <dwrite.h>
#include <wincodec.h>

#include <cstdint>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "core/Com.h"
#include "ui/Layout.h"
#include "ui/MediaView.h"
#include "ui/PanelLayout.h"
#include "ui/Theme.h"

namespace di::ui {

// Everything one frame needs to know besides the animation position.
struct Frame {
    IslandLayout layout;
    Theme theme;
    bool hovered = false;

    // The collapsed pill, laid out the way the owner's reference does it: icon,
    // divider, prayer name, countdown, divider, clock, with a progress line
    // underneath.
    //
    // Written as escapes so the sources stay plain ASCII; the comment names what
    // each one is. The prayer fields are placeholders until the prayer engine
    // lands in Phase 3; the clock is the real local time.
    std::wstring prayerName = L"\u0627\u0644\u0638\u0647\u0631";  // al-zuhr, the Dhuhr prayer
    std::wstring prayerCountdown = L"1:13 \u0633";                    // 1:13 and the Arabic hour marker
    std::wstring clock = L"10:42";
    float prayerProgress = 0.62f;  // how far through the span between prayers

    // The media half of the panel: real sessions in the application, sample
    // sessions in the preview tool.
    MediaView media;

    // The prayer half, still a placeholder until Phase 3.
    std::wstring prayerLabel = L"NEXT PRAYER";
    std::wstring prayerValue = L"--:--";
    std::wstring prayerCaption = L"Prayer times arrive in Phase 3";
};

// One measured line of text, ready to draw.
struct TextRun {
    Com<IDWriteTextLayout> layout;
    float width = 0.0f;
};

// Draws the island with Direct2D and DirectWrite.
//
// The renderer knows nothing about windows: it draws into any Direct2D render
// target it is handed. The application passes the layered window's target and
// the preview tool passes an off-screen bitmap target, so both run this exact
// code and a preview is the renderer's real output rather than a mock-up.
class Renderer {
public:
    Renderer() = default;
    ~Renderer();

    Renderer(const Renderer&) = delete;
    Renderer& operator=(const Renderer&) = delete;

    bool Initialize();
    void Release();

    ID2D1Factory* Factory() const { return factory_.Get(); }
    IDWriteFactory* TextFactory() const { return textFactory_.Get(); }

    // The font family actually used, for the log.
    const std::wstring& FontFamily() const { return fontFamily_; }

    // Told when artwork bytes would not decode, so the caller can stop asking for
    // that picture again. The renderer also remembers it itself; the hook lets
    // the artwork cache learn the same thing.
    using ArtworkFailureHandler = std::function<void(const std::string& key)>;
    void SetArtworkFailureHandler(ArtworkFailureHandler handler);

    bool Draw(ID2D1RenderTarget* target, const Frame& frame);

private:
    bool CreateTextFormats();
    bool CreateGlyphs();
    Com<ID2D1PathGeometry> CreateTriangle(float ax, float ay, float bx, float by, float cx, float cy);

    // Shapes a line with the right reading direction and measures it, so mixed
    // Arabic and Latin content keeps its intended order.
    TextRun BuildRun(const std::wstring& text, IDWriteTextFormat* format,
                     DWRITE_READING_DIRECTION direction) const;

    void DrawSurface(ID2D1RenderTarget* target, ID2D1SolidColorBrush* brush, const Frame& frame);
    void DrawPillContent(ID2D1RenderTarget* target, ID2D1SolidColorBrush* brush, const Frame& frame);
    void DrawPanelContent(ID2D1RenderTarget* target, ID2D1SolidColorBrush* brush, const Frame& frame);
    void DrawMediaBlock(ID2D1RenderTarget* target, ID2D1SolidColorBrush* brush, const Frame& frame,
                        const PanelLayout& layout);
    void DrawArtwork(ID2D1RenderTarget* target, ID2D1SolidColorBrush* brush, const Frame& frame,
                     const Rect& area);
    void DrawTransportGlyph(ID2D1RenderTarget* target, ID2D1SolidColorBrush* brush, const Rect& circle,
                            bool playing);

    // The decoded artwork for `key`, or nullptr. Decoding happens once per key and
    // render target; bytes that will not decode are remembered so the island does
    // not try them again on every frame.
    ID2D1Bitmap* ArtworkBitmap(ID2D1RenderTarget* target, const std::string& key,
                               const std::vector<std::uint8_t>* bytes);

    Com<ID2D1Factory> factory_;
    Com<IDWriteFactory> textFactory_;
    Com<IWICImagingFactory> imaging_;

    Com<IDWriteTextFormat> pillFormat_;
    Com<IDWriteTextFormat> titleFormat_;
    Com<IDWriteTextFormat> subtitleFormat_;
    Com<IDWriteTextFormat> labelFormat_;
    Com<IDWriteTextFormat> valueFormat_;
    Com<IDWriteTextFormat> captionFormat_;
    Com<IDWriteTextFormat> captionRightFormat_;
    Com<IDWriteTextFormat> chipFormat_;

    Com<ID2D1PathGeometry> moonGlyph_;
    Com<ID2D1PathGeometry> playGlyph_;
    Com<ID2D1PathGeometry> previousGlyph_;
    Com<ID2D1PathGeometry> nextGlyph_;

    // A decoded cover, tied to the render target it was made for. The target is
    // held by reference on purpose: comparing bare pointers would match a target
    // that had been destroyed and reallocated at the same address, and the bitmap
    // would then be drawn into a target it does not belong to.
    struct CachedArtwork {
        Com<ID2D1RenderTarget> target;
        Com<ID2D1Bitmap> bitmap;
    };
    std::map<std::string, CachedArtwork> artwork_;
    std::set<std::string> undecodable_;
    ArtworkFailureHandler artworkFailure_;

    std::wstring fontFamily_ = L"Segoe UI";
};

}  // namespace di::ui
