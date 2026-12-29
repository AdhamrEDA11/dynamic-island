#pragma once

namespace di::ui {

// One point of a coastline, in degrees: longitude along x, latitude along y.
struct MapPoint {
    float lon;
    float lat;
};

// One coastline: where its first point is in the point array, and how many points
// it has. The arrays themselves are generated into LandOutline.h and
// LandOutlineFine.h, which are 300 KB of numbers and belong in one translation
// unit.
struct LandRing {
    int first;
    int count;
};

}  // namespace di::ui
