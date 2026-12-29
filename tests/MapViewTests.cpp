// Tests for the place picker's map: the arithmetic that turns a click into
// latitude and longitude, and the buttons around it.
//
// The map is an equirectangular projection drawn from coastlines in the
// executable, so the whole thing is testable without a window: a point on the
// map is a pair of numbers, and so is the place it stands for.

#include <catch2/catch.hpp>

#include <cmath>
#include <string>

#include "ui/MapView.h"

using di::ui::ComputeMapLayout;
using di::ui::CoordinatesFor;
using di::ui::FormatCoordinates;
using di::ui::HitTestMap;
using di::ui::MapLayout;
using di::ui::MapPointFor;
using di::ui::MapView;
using di::ui::Point;
using di::ui::Rect;
using di::ui::ViewFor;
using di::ui::WorldView;
using di::ui::Zoomed;
namespace map = di::ui::map;

namespace {

Rect Screen() { return Rect{0.0f, 0.0f, 384.0f, map::kTotalHeight}; }

}  // namespace

TEST_CASE("the map is twice as wide as it is tall, and centred on the place", "[map]") {
    const Rect screen = Screen();
    const MapLayout layout = ComputeMapLayout(screen);

    CHECK(layout.area.Width() == Approx(map::kWidth));
    CHECK(layout.area.Height() == Approx(map::kHeight));
    // The world is drawn undistorted: the latitude span is half the longitude span.
    CHECK(di::ui::SpanLat(WorldView()) == Approx(180.0));

    // A place sits under the middle of the map when the view is centred on it.
    const MapView view = ViewFor(30.0, 31.0, 90.0);
    const Point at = MapPointFor(view, layout.area, 30.0, 31.0);
    CHECK(at.x == Approx(layout.area.CenterX()));
    CHECK(at.y == Approx(layout.area.CenterY()));
}

TEST_CASE("a click reads back as the place it landed on", "[map]") {
    const Rect screen = Screen();
    const MapLayout layout = ComputeMapLayout(screen);

    const MapView view = ViewFor(30.0, 31.0, 90.0);
    for (const Point point : {Point{layout.area.left + 30.0f, layout.area.top + 20.0f},
                              Point{layout.area.CenterX(), layout.area.CenterY()},
                              Point{layout.area.right - 5.0f, layout.area.bottom - 5.0f}}) {
        double lat = 0.0;
        double lon = 0.0;
        REQUIRE(CoordinatesFor(view, layout.area, point, lat, lon));

        // The same place maps back to the pixel the click came from.
        const Point round = MapPointFor(view, layout.area, lat, lon);
        CHECK(round.x == Approx(point.x).margin(0.01));
        CHECK(round.y == Approx(point.y).margin(0.01));
    }

    // East is to the right and north is up, which is the whole point of a map.
    double lat = 0.0;
    double lon = 0.0;
    REQUIRE(CoordinatesFor(view, layout.area, Point{layout.area.CenterX() + 10.0f,
                                                    layout.area.CenterY() - 10.0f},
                           lat, lon));
    CHECK(lon > 31.0);
    CHECK(lat > 30.0);
}

TEST_CASE("the whole world is drawn centred, so it has no seam", "[map]") {
    const Rect screen = Screen();
    const MapLayout layout = ComputeMapLayout(screen);

    double lat = 0.0;
    double lon = 0.0;
    REQUIRE(CoordinatesFor(WorldView(), layout.area,
                           Point{layout.area.CenterX(), layout.area.CenterY()}, lat, lon));
    CHECK(lon == Approx(0.0).margin(0.01));
    CHECK(lat == Approx(0.0).margin(0.01));

    // The edges are the date line and the poles.
    REQUIRE(CoordinatesFor(WorldView(), layout.area,
                           Point{layout.area.left + 1.0f, layout.area.CenterY()}, lat, lon));
    CHECK(lon < -178.0);
    REQUIRE(CoordinatesFor(WorldView(), layout.area,
                           Point{layout.area.CenterX(), layout.area.top + 1.0f}, lat, lon));
    CHECK(lat > 88.0);
}

TEST_CASE("zooming halves the span and keeps the centre", "[map]") {
    MapView view = ViewFor(30.0, 31.0, map::kMaxSpanLon);

    view = Zoomed(view, 1);
    CHECK(view.spanLon == Approx(180.0));
    CHECK(view.centerLat == Approx(30.0));
    CHECK(view.centerLon == Approx(31.0));

    view = Zoomed(view, 1);
    CHECK(view.spanLon == Approx(90.0));

    // Never closer than the smallest span, and never wider than the world.
    for (int step = 0; step < 20; ++step) {
        view = Zoomed(view, 1);
    }
    CHECK(view.spanLon == Approx(map::kMinSpanLon));
    for (int step = 0; step < 20; ++step) {
        view = Zoomed(view, -1);
    }
    CHECK(view.spanLon == Approx(map::kMaxSpanLon));
    // Back at the world, the view is centred again: an off-centre world would
    // show the date line through the middle.
    CHECK(view.centerLon == Approx(0.0));
}

TEST_CASE("a view never shows past the poles", "[map]") {
    const Rect screen = Screen();
    const MapLayout layout = ComputeMapLayout(screen);

    // Centred near the north pole at a wide span, the map is pulled back so the
    // window stays on the globe.
    const MapView view = ViewFor(85.0, 10.0, 180.0);
    const Point at = MapPointFor(view, layout.area, 90.0, 10.0);
    CHECK(at.y >= layout.area.top - 0.01f);

    double lat = 0.0;
    double lon = 0.0;
    // A point above the map is past the north pole, not a place.
    CHECK_FALSE(CoordinatesFor(view, layout.area,
                               Point{layout.area.CenterX(), layout.area.top - 1.0f}, lat, lon));
}

TEST_CASE("the coordinates read the way a person says them", "[map]") {
    CHECK(FormatCoordinates(30.04, 31.24) == L"30.04 N  31.24 E");
    CHECK(FormatCoordinates(-33.87, -70.66) == L"33.87 S  70.66 W");
    CHECK(FormatCoordinates(0.0, 0.0) == L"0.00 N  0.00 E");
}

TEST_CASE("the buttons and the map are separate targets", "[map]") {
    const Rect screen = Screen();
    const MapLayout layout = ComputeMapLayout(screen);
    const MapView view = ViewFor(30.0, 31.0, 90.0);

    const di::ui::MapHit inMap = HitTestMap(layout, view,
                                            Point{layout.area.CenterX(), layout.area.CenterY()});
    CHECK(inMap.onMap);
    CHECK(inMap.lat == Approx(30.0).margin(0.01));
    CHECK_FALSE(inMap.back);

    const di::ui::MapHit back =
        HitTestMap(layout, view, Point{layout.back.CenterX(), layout.back.CenterY()});
    CHECK(back.back);
    CHECK_FALSE(back.onMap);

    const di::ui::MapHit zoomIn =
        HitTestMap(layout, view, Point{layout.zoomIn.CenterX(), layout.zoomIn.CenterY()});
    CHECK(zoomIn.zoomIn);
    const di::ui::MapHit zoomOut =
        HitTestMap(layout, view, Point{layout.zoomOut.CenterX(), layout.zoomOut.CenterY()});
    CHECK(zoomOut.zoomOut);

    const di::ui::MapHit close =
        HitTestMap(layout, view, Point{layout.close.CenterX(), layout.close.CenterY()});
    CHECK(close.close);

    // The readout between the map and the buttons is not a control.
    const di::ui::MapHit readout =
        HitTestMap(layout, view, Point{layout.readout.CenterX(), layout.readout.CenterY()});
    CHECK_FALSE(readout.onMap);
    CHECK_FALSE(readout.back);
}
