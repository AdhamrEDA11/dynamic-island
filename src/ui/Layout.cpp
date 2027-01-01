#include "ui/Layout.h"

#include <algorithm>
#include <cmath>

namespace di::ui {
namespace {

float Sanitize(float value, float fallback, float minimum, float maximum) {
    if (!std::isfinite(value) || value < minimum || value > maximum) {
        return fallback;
    }
    return value;
}

int RoundToInt(float value) { return static_cast<int>(std::lround(value)); }

}  // namespace

Metrics MetricsFromSettings(const config::Settings& settings) {
    Metrics metrics;
    const config::WindowSettings& window = settings.window;

    metrics.collapsedWidth = Sanitize(static_cast<float>(window.collapsedWidth), metrics.collapsedWidth, 64.0f, 1024.0f);
    metrics.collapsedHeight = Sanitize(static_cast<float>(window.collapsedHeight), metrics.collapsedHeight, 16.0f, 256.0f);
    metrics.expandedWidth = Sanitize(static_cast<float>(window.expandedWidth), metrics.expandedWidth, 200.0f, 2048.0f);
    metrics.expandedHeight = Sanitize(static_cast<float>(window.expandedHeight), metrics.expandedHeight, 80.0f, 1600.0f);

    // The panel always opens wider and taller than the pill it grows out of.
    metrics.expandedWidth = std::max(metrics.expandedWidth, metrics.collapsedWidth);
    metrics.expandedHeight = std::max(metrics.expandedHeight, metrics.collapsedHeight);

    return metrics;
}

IslandLayout ComputeIslandLayout(const Metrics& metrics, float progress) {
    const float p = Clamp01(progress);
    const float width = Lerp(metrics.collapsedWidth, metrics.expandedWidth, p);
    const float height = Lerp(metrics.collapsedHeight, metrics.expandedHeight, p);
    const float padding = metrics.shadowPadding;

    IslandLayout layout;
    layout.progress = p;
    layout.shape = Rect{padding, padding, padding + width, padding + height};
    // The pill is a capsule (radius half its height); the panel uses the
    // configured radius. Interpolating between them keeps the corners round
    // through the whole animation instead of snapping at the end.
    const float pillRadius = metrics.collapsedHeight * 0.5f;
    const float panelRadius = std::min(metrics.expandedRadius, metrics.expandedHeight * 0.5f);
    layout.cornerRadius = Lerp(pillRadius, panelRadius, p);
    layout.expandedContent = SmoothStep(0.30f, 0.85f, p);
    layout.collapsedContent = 1.0f - SmoothStep(0.05f, 0.40f, p);
    return layout;
}

float WindowDipWidth(const Metrics& metrics, float progress) {
    const float p = Clamp01(progress);
    return Lerp(metrics.collapsedWidth, metrics.expandedWidth, p) + 2.0f * metrics.shadowPadding;
}

float WindowDipHeight(const Metrics& metrics, float progress) {
    const float p = Clamp01(progress);
    return Lerp(metrics.collapsedHeight, metrics.expandedHeight, p) + 2.0f * metrics.shadowPadding;
}

unsigned FitDpi(unsigned dpi, float width, float height, int workWidth, int workHeight) {
    if (workWidth <= 0 || workHeight <= 0 || width <= 0 || height <= 0) return dpi;
    const double fit = std::min(workWidth * 96.0 / width, workHeight * 96.0 / height);
    return static_cast<unsigned>(std::max(1.0, std::min(fit, static_cast<double>(dpi))));
}

unsigned FitWindowDpi(unsigned dpi, float width, float height, float padding,
                      int workWidth, int workHeight) {
    const unsigned fit = FitDpi(dpi, width - 2 * padding, height - 2 * padding,
                                workWidth, workHeight);
    // Match the exact rounding used by RenderFrame, including fractional
    // spring sizes. A DIP area check can be a row over budget after rounding.
    const auto fits = [width, height](unsigned value) {
        const float scale = static_cast<float>(value) / 96;
        const int w = std::max(1, RoundToInt(width * scale));
        const int h = std::max(1, RoundToInt(height * scale));
        return h <= kSurfacePixels / w;
    };
    if (fits(fit)) return fit;
    unsigned low = 1, high = fit;
    while (high - low > 1) {
        const unsigned mid = low + (high - low) / 2;
        if (fits(mid)) low = mid;
        else high = mid;
    }
    return low;
}

Placement DefaultPlacement(const Metrics& metrics, int workWidth, int workHeight) {
    Placement placement;
    placement.centerX = workWidth / 2;
    placement.top = RoundToInt(metrics.topMargin);
    return ClampPlacement(placement, metrics, workWidth, workHeight);
}

Placement ClampPlacement(const Placement& placement, const Metrics& metrics, int workWidth,
                         int workHeight) {
    Placement clamped = placement;

    const int maxTop = std::max(0, workHeight - RoundToInt(metrics.expandedHeight));
    clamped.top = std::clamp(clamped.top, 0, maxTop);

    const int halfPanel = RoundToInt(metrics.expandedWidth * 0.5f);
    if (workWidth <= halfPanel * 2) {
        clamped.centerX = workWidth / 2;
    } else {
        clamped.centerX = std::clamp(clamped.centerX, halfPanel, workWidth - halfPanel);
    }

    return clamped;
}

}  // namespace di::ui
