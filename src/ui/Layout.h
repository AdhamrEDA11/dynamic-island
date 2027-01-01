#pragma once

#include "config/Settings.h"
#include "ui/Geometry.h"

namespace di::ui {

// A 32-bit layered window uses four bytes per pixel. Leave room within the
// private working set for text, media, maps and the rest of the application.
inline constexpr int kSurfacePixels = 512 * 1024;

// Every measurement the island draws with, in DIPs (96-DPI logical units).
//
// The sizes are authored once at 96 DPI and scaled by the monitor's DPI, so the
// pill is the same physical size on a 100% and a 150% display.
struct Metrics {
    // The sizes come from the settings defaults, so there is one place to change
    // the island's size and the tests cannot drift from the program.
    float collapsedWidth = static_cast<float>(config::Settings{}.window.collapsedWidth);
    float collapsedHeight = static_cast<float>(config::Settings{}.window.collapsedHeight);
    float expandedWidth = static_cast<float>(config::Settings{}.window.expandedWidth);
    float expandedHeight = static_cast<float>(config::Settings{}.window.expandedHeight);
    float expandedRadius = 22.0f;
    float shadowPadding = 22.0f;  // transparent room around the shape for the shadow
    float topMargin = 10.0f;      // default distance from the top of the work area
};

// Takes the sizes from the settings file, ignoring values that would make the
// island invisible.
Metrics MetricsFromSettings(const config::Settings& settings);

// What one frame of the island looks like at a given point of the open/close
// animation. `progress` is 0 when collapsed and 1 when fully open.
struct IslandLayout {
    Rect shape;              // the island body, offset by the shadow padding
    float cornerRadius = 0.0f;
    float expandedContent = 0.0f;   // 0..1 opacity of the panel content
    float collapsedContent = 0.0f;  // 0..1 opacity of the pill content
    float progress = 0.0f;
};

IslandLayout ComputeIslandLayout(const Metrics& metrics, float progress);

// The full window size in DIPs, the island body plus the room the shadow needs.
float WindowDipWidth(const Metrics& metrics, float progress);
float WindowDipHeight(const Metrics& metrics, float progress);

// Keep controls reachable on small, highly scaled displays. The transparent
// shadow can extend outside the work area. Placement stays in monitor DIPs.
unsigned FitDpi(unsigned dpi, float width, float height, int workWidth, int workHeight);

// Apply the monitor and bitmap limits together. The bitmap includes the halo.
unsigned FitWindowDpi(unsigned dpi, float width, float height, float padding,
                      int workWidth, int workHeight);

// Where the island sits inside a monitor's work area, in DIPs.
struct Placement {
    int centerX = 0;  // from the work area's left edge to the centre of the pill
    int top = 0;      // from the work area's top edge to the top of the island

    bool operator==(const Placement&) const = default;
};

// Centred horizontally, one top margin below the work area's top edge.
Placement DefaultPlacement(const Metrics& metrics, int workWidth, int workHeight);

// Keeps the island where the user put it but inside the monitor: the expanded
// panel has to fit, so the pill never ends up with its panel off the screen.
Placement ClampPlacement(const Placement& placement, const Metrics& metrics, int workWidth,
                         int workHeight);

}  // namespace di::ui
