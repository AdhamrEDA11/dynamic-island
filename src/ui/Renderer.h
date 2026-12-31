#pragma once

#include <d2d1.h>
#include "ui/TextPainter.h"
#include <wincodec.h>

#include <cstdint>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "core/Com.h"
#include "ui/LandData.h"
#include "ui/Layout.h"
#include "ui/DailyView.h"
#include "ui/MapView.h"
#include "ui/MediaView.h"
#include "ui/PrayerView.h"
#include "ui/PanelLayout.h"
#include "ui/SettingsView.h"
#include "ui/Theme.h"

namespace di::ui {

// Everything one frame needs to know besides the animation position.
struct Frame {
    IslandLayout layout;
    Theme theme;
    bool dashboard = false;
    DailyView daily;
    const ToolView* tool = nullptr;
    bool hovered = false;
    bool settingsHot = false;

    // The collapsed pill, laid out the way the owner's reference does it: icon,
    // divider, prayer name, countdown, divider, clock, with a progress line
    // underneath. The clock is the real local time.
    std::wstring clock = L"10:42";

    // The media half of the panel: real sessions in the application, sample
    // sessions in the preview tool.
    MediaView media;

    // The prayer half: the next prayer, the day's six times and the countdown the
    // pill shows.
    // The application or preview owns this snapshot for the duration of Draw.
    const PrayerView* prayer = nullptr;

    // What the appearance strip shows as chosen.
    std::string skinKey = "midnight";
    bool lightSurface = false;
    double accentHue = -1.0;

    // The settings screen, when it is open, takes the place of the pill and the
    // panel: same window, same shape, one thing to draw.
    bool settingsOpen = false;
    const SettingsModel* settings = nullptr;
    SettingsLayout settingsLayout;
    int settingsFocus = -1;
    std::string previewId;
    unsigned previewSeconds = 0;
    std::wstring settingsStatus;
    int settingsHover = -1;    // the row under the pointer
    int settingsPressed = -1;  // the row being pressed

    // The place picker: the settings screen's map, which replaces the rows while
    // it is open. The location is where the crosshair sits.
    bool mapOpen = false;
    MapView map{};
    double mapLatitude = 0.0;
    double mapLongitude = 0.0;
};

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
    // The font family actually used, for the log.
    const std::wstring& FontFamily() const { return fontFamily_; }

    // Told when artwork bytes would not decode, so the caller can stop asking for
    // that picture again. The renderer also remembers it itself; the hook lets
    // the artwork cache learn the same thing.
    using ArtworkFailureHandler = std::function<void(const std::string& key)>;
    void SetArtworkFailureHandler(ArtworkFailureHandler handler);

    bool Draw(ID2D1RenderTarget* target, const Frame& frame);

private:
    bool CreateGlyphs();
    Com<ID2D1PathGeometry> CreateTriangle(float ax, float ay, float bx, float by, float cx, float cy);

    void DrawDashboard(ID2D1RenderTarget* target, ID2D1SolidColorBrush* brush, const Frame& frame);
    void DrawTool(ID2D1RenderTarget* target, ID2D1SolidColorBrush* brush, const Frame& frame);
    void DrawSurface(ID2D1RenderTarget* target, ID2D1SolidColorBrush* brush, const Frame& frame);
    void DrawPillContent(ID2D1RenderTarget* target, ID2D1SolidColorBrush* brush, const Frame& frame);
    void DrawPanelContent(ID2D1RenderTarget* target, ID2D1SolidColorBrush* brush, const Frame& frame);
    void DrawMediaBlock(ID2D1RenderTarget* target, ID2D1SolidColorBrush* brush, const Frame& frame,
                        const PanelLayout& layout);
    void DrawArtwork(ID2D1RenderTarget* target, ID2D1SolidColorBrush* brush, const Frame& frame,
                     const Rect& area);
    void DrawSettings(ID2D1RenderTarget* target, ID2D1SolidColorBrush* brush, const Frame& frame);
    void DrawMap(ID2D1RenderTarget* target, ID2D1SolidColorBrush* brush, const Frame& frame);

    // The world's coastlines, built once from LandOutline.h and LandOutlineFine.h
    // and then drawn with a transform, so zooming costs nothing but a matrix. The
    // coarse layer is for a whole-world view; the fine one is for a country.
    bool BuildLandGeometry(Com<ID2D1PathGeometry>& target, const MapPoint* points,
                           const LandRing* rings, int ringCount);

    void DrawAppearanceStrip(ID2D1RenderTarget* target, ID2D1SolidColorBrush* brush,
                             const Frame& frame, const PanelLayout& layout);
    void DrawTransportGlyph(ID2D1RenderTarget* target, ID2D1SolidColorBrush* brush, const Rect& circle,
                            bool playing);

    // The decoded artwork for `key`, or nullptr. Decoding happens once per key and
    // render target; bytes that will not decode are remembered so the island does
    // not try them again on every frame.
    ID2D1Bitmap* ArtworkBitmap(ID2D1RenderTarget* target, const std::string& key,
                               const std::vector<std::uint8_t>* bytes, bool thumbnailPixels);

    Com<ID2D1Factory> factory_;
    Com<IWICImagingFactory> imaging_;

    TextPainter labels_;
    static constexpr TextStyle heroFormat_{39, 600, DT_VCENTER};
    static constexpr TextStyle smallCenter_{10.5f, 400, DT_CENTER | DT_VCENTER};
    static constexpr TextStyle pillFormat_{12.5f, 600, DT_VCENTER};
    static constexpr TextStyle titleFormat_{14, 600, DT_TOP};
    static constexpr TextStyle subtitleFormat_{11.5f, 400, DT_TOP};
    static constexpr TextStyle labelFormat_{10, 600, DT_TOP};
    static constexpr TextStyle valueFormat_{30, 300, DT_TOP};
    static constexpr TextStyle captionFormat_{11, 400, DT_TOP};
    static constexpr TextStyle captionRightFormat_{11, 400, DT_RIGHT};
    static constexpr TextStyle chipFormat_{10.5f, 400, DT_VCENTER};
    static constexpr TextStyle actionFormat_{12, 600, DT_CENTER | DT_VCENTER};
    static constexpr TextStyle countdownFormat_{30, 600, DT_TOP};

    Com<ID2D1PathGeometry> land_;
    Com<ID2D1PathGeometry> landFine_;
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
