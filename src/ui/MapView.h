#pragma once

#include <string>

#include "ui/Geometry.h"

namespace di::ui {

// The place picker's view of the world.
//
// An equirectangular map drawn from the coastlines in LandOutline.h: no tiles,
// no network, nothing to download, which is what a laptop with no internet
// needs. The view is centred on the place being set and zoomed to a span of
// longitude; the latitude span follows from the map's own shape, so nothing is
// stretched.
struct MapView {
    double centerLat = 0.0;
    double centerLon = 0.0;
    double spanLon = 360.0;  // degrees of longitude across the map's width

    bool operator==(const MapView&) const = default;
};

namespace map {
constexpr float kWidth = 344.0f;   // the map's own width, inside the screen's padding
constexpr float kHeight = 172.0f;  // twice as wide as tall: the world, undistorted
constexpr float kButton = 26.0f;
constexpr float kGap = 10.0f;
constexpr double kMaxSpanLon = 360.0;
constexpr double kMinSpanLon = 4.0;
// The whole place picker's height, header and buttons included.
constexpr float kTotalHeight = 52.0f + 20.0f + kHeight + kGap + 18.0f + 12.0f + kButton + 20.0f;
}  // namespace map

struct MapLayout {
    Rect close;
    Rect area;     // the map itself
    Rect zoomOut;
    Rect zoomIn;
    Rect back;
    Rect readout;  // where the coordinates are written
};

MapLayout ComputeMapLayout(Rect window);

// The latitude span the map shows, from its own aspect ratio.
double SpanLat(const MapView& view);

// Effective projection centre shared by the coastline, marker and hit tests.
double CenterLat(const MapView& view);
double CenterLon(const MapView& view);

// A view showing the whole world.
MapView WorldView();

// A view centred on a place, keeping the span it is given.
MapView ViewFor(double lat, double lon, double spanLon);

// Where a coordinate sits on the map, and the other way round. Coordinates are
// clamped to the globe, so a click past the edge cannot invent a place.
Point MapPointFor(const MapView& view, const Rect& area, double lat, double lon);
bool CoordinatesFor(const MapView& view, const Rect& area, Point point, double& lat, double& lon);

// Zooming keeps the centre, so the place being looked at stays where it is.
MapView Zoomed(const MapView& view, int steps);

// The coordinates as a person reads them: 30.04 N, 31.24 E.
std::wstring FormatCoordinates(double lat, double lon);

// What a click landed on.
struct MapHit {
    bool close = false;
    bool back = false;
    bool zoomIn = false;
    bool zoomOut = false;
    bool onMap = false;
    double lat = 0.0;
    double lon = 0.0;
};

MapHit HitTestMap(const MapLayout& layout, const MapView& view, Point point);

}  // namespace di::ui
