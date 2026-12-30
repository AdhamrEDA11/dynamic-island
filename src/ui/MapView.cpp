#include "ui/MapView.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace di::ui {
namespace {

// The whole world is drawn centred on the meridian and the equator: an
// off-centre world map would show a seam at the date line.
bool ShowsWholeWorld(const MapView& view) {
    return view.spanLon >= map::kMaxSpanLon - 0.5;
}

}  // namespace

double CenterLon(const MapView& view) {
    return ShowsWholeWorld(view) ? 0.0 : view.centerLon;
}

double CenterLat(const MapView& view) {
    if (ShowsWholeWorld(view)) {
        return 0.0;
    }
    const double half = SpanLat(view) * 0.5;
    // Keep the window on the globe rather than over the poles.
    if (half >= 90.0) {
        return 0.0;
    }
    return std::clamp(view.centerLat, -90.0 + half, 90.0 - half);
}

namespace {

bool Contains(const Rect& rect, Point point) {
    return point.x >= rect.left && point.x < rect.right && point.y >= rect.top &&
           point.y < rect.bottom;
}

}  // namespace

MapLayout ComputeMapLayout(Rect window) {
    MapLayout layout;

    layout.close = Rect{window.right - 20.0f - 28.0f, window.top + 12.0f, window.right - 20.0f,
                        window.top + 40.0f};

    const float left = window.left + 20.0f;
    const float top = window.top + 52.0f + 20.0f;
    layout.area = Rect{left, top, left + map::kWidth, top + map::kHeight};

    const float buttonsTop = layout.area.bottom + map::kGap + 18.0f + 12.0f;
    layout.readout = Rect{left, layout.area.bottom + map::kGap, layout.area.right,
                          layout.area.bottom + map::kGap + 18.0f};
    layout.zoomOut = Rect{left, buttonsTop, left + map::kButton, buttonsTop + map::kButton};
    layout.zoomIn = Rect{layout.zoomOut.right + 8.0f, buttonsTop,
                         layout.zoomOut.right + 8.0f + map::kButton, buttonsTop + map::kButton};
    layout.back = Rect{layout.area.right - 96.0f, buttonsTop, layout.area.right,
                       buttonsTop + map::kButton};
    return layout;
}

double SpanLat(const MapView& view) {
    return view.spanLon * (static_cast<double>(map::kHeight) / static_cast<double>(map::kWidth));
}

MapView WorldView() {
    MapView view;
    view.centerLat = 0.0;
    view.centerLon = 0.0;
    view.spanLon = map::kMaxSpanLon;
    return view;
}

MapView ViewFor(double lat, double lon, double spanLon) {
    MapView view;
    view.centerLat = std::clamp(lat, -90.0, 90.0);
    view.centerLon = std::clamp(lon, -180.0, 180.0);
    view.spanLon = std::clamp(spanLon, map::kMinSpanLon, map::kMaxSpanLon);
    return view;
}

Point MapPointFor(const MapView& view, const Rect& area, double lat, double lon) {
    const double degreesPerDip = view.spanLon / static_cast<double>(area.Width());
    return Point{area.CenterX() + static_cast<float>((lon - CenterLon(view)) / degreesPerDip),
                 area.CenterY() - static_cast<float>((lat - CenterLat(view)) / degreesPerDip)};
}

bool CoordinatesFor(const MapView& view, const Rect& area, Point point, double& lat,
                    double& lon) {
    const double degreesPerDip = view.spanLon / static_cast<double>(area.Width());
    lon = CenterLon(view) + (point.x - area.CenterX()) * degreesPerDip;
    lat = CenterLat(view) - (point.y - area.CenterY()) * degreesPerDip;
    if (lon < -180.0 || lon > 180.0 || lat < -90.0 || lat > 90.0) {
        return false;
    }
    return true;
}

MapView Zoomed(const MapView& view, int steps) {
    MapView zoomed = view;
    for (int step = 0; step < std::abs(steps); ++step) {
        zoomed.spanLon = steps > 0 ? zoomed.spanLon * 0.5 : zoomed.spanLon * 2.0;
    }
    zoomed.spanLon = std::clamp(zoomed.spanLon, map::kMinSpanLon, map::kMaxSpanLon);
    if (zoomed.spanLon >= map::kMaxSpanLon - 0.5) {
        return WorldView();
    }
    return zoomed;
}

std::wstring FormatCoordinates(double lat, double lon) {
    wchar_t buffer[48]{};
    std::swprintf(buffer, sizeof(buffer) / sizeof(buffer[0]), L"%.2f %ls  %.2f %ls",
                  std::abs(lat), lat < 0.0 ? L"S" : L"N", std::abs(lon), lon < 0.0 ? L"W" : L"E");
    return buffer;
}

MapHit HitTestMap(const MapLayout& layout, const MapView& view, Point point) {
    MapHit hit;
    if (Contains(layout.close, point)) {
        hit.close = true;
        return hit;
    }
    if (Contains(layout.back, point)) {
        hit.back = true;
        return hit;
    }
    if (Contains(layout.zoomOut, point)) {
        hit.zoomOut = true;
        return hit;
    }
    if (Contains(layout.zoomIn, point)) {
        hit.zoomIn = true;
        return hit;
    }
    if (Contains(layout.area, point)) {
        double lat = 0.0;
        double lon = 0.0;
        if (CoordinatesFor(view, layout.area, point, lat, lon)) {
            hit.onMap = true;
            hit.lat = lat;
            hit.lon = lon;
        }
    }
    return hit;
}

}  // namespace di::ui
