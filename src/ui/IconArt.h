#pragma once

#include <cstdint>
#include <vector>

namespace di::ui {

// The tray icon, as pixels.
//
// Kept apart from the Windows code that turns it into an HICON so the drawing can
// be checked without a desktop: the tests assert that the icon is neither empty
// nor a solid square, which is exactly what a broken mask produces on screen.
struct IconImage {
    int width = 0;
    int height = 0;
    // Straight (not premultiplied) BGRA, one word per pixel, row by row.
    std::vector<std::uint32_t> pixels;

    // The alpha of one pixel, 0..255.
    std::uint8_t AlphaAt(int x, int y) const;
};

// Draws the island's pill: a light capsule with a dark edge so it reads on a
// light taskbar as well as a dark one.
IconImage RenderIslandIcon(int extent);

}  // namespace di::ui
