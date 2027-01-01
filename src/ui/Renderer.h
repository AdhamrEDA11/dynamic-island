#pragma once

#include "ui/TextPainter.h"

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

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
    prayer::Dhikr dhikr;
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

// Paint the same scene into a window DIB or an off-screen preview.
class Renderer {
public:
    // The font family actually used, for the log.
    const std::wstring& FontFamily() const { return fontFamily_; }

    using ArtworkFailureHandler = std::function<void(const std::string& key)>;
    void SetArtworkFailureHandler(ArtworkFailureHandler handler);

    bool Draw(Raster* target, const Frame& frame);
    void ReleaseIdleResources() { labels_.Reset(); }

private:
    void DrawDashboard(Raster* target, Brush* brush, const Frame& frame);
    void DrawDhikr(Raster* target, Brush* brush, const Frame& frame, Rect area);
    void DrawTool(Raster* target, Brush* brush, const Frame& frame);
    void DrawPillContent(Raster* target, Brush* brush, const Frame& frame);
    void DrawPanelContent(Raster* target, Brush* brush, const Frame& frame);
    void DrawMediaBlock(Raster* target, Brush* brush, const Frame& frame,
                        const PanelLayout& layout);
    void DrawArtwork(Raster* target, Brush* brush, const Frame& frame,
                     const Rect& area);
    void DrawSettings(Raster* target, Brush* brush, const Frame& frame);
    void DrawMap(Raster* target, Brush* brush, const Frame& frame);

    void DrawAppearanceStrip(Raster* target, Brush* brush,
                             const Frame& frame, const PanelLayout& layout);
    void DrawTransportGlyph(Raster* target, Brush* brush, const Rect& circle,
                            bool playing);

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

    ArtworkFailureHandler artworkFailure_;

    std::wstring fontFamily_ = L"Segoe UI";
};

}  // namespace di::ui
