#pragma once

#include <windows.h>
#include <optional>

#include "ui/Raster.h"

namespace di::ui {

// The drawing surface of the island's layered window.
//
// Draw directly into the 32-bit DIB presented by UpdateLayeredWindow.
class LayeredSurface {
public:
    LayeredSurface() = default;
    ~LayeredSurface();

    LayeredSurface(const LayeredSurface&) = delete;
    LayeredSurface& operator=(const LayeredSurface&) = delete;

    // Rebuilds the bitmap when the pixel size or the DPI changed. Cheap and
    // idempotent when nothing changed, so it can be called every frame.
    bool Resize(int pixelWidth, int pixelHeight, unsigned int dpi);

    // Only clear and shade the visible portion of a larger animation buffer.
    Raster* Target(int visibleWidth, int visibleHeight);

    // Present the completed pixels and move and resize the window.
    bool Present(void* window, int x, int y);

    void Release();

    // Reads one pixel of the last drawn frame as 0xAARRGGBB. Used by the self
    // test to prove that a change of theme actually reaches the pixels.
    bool ReadPixel(int x, int y, unsigned long* argb) const;

    int Width() const { return width_; }
    int Height() const { return height_; }

private:
    std::optional<Raster> target_;

    HBITMAP dib_ = nullptr;
    HDC memoryDC_ = nullptr;
    void* dibBits_ = nullptr;

    int width_ = 0;
    int height_ = 0;
    unsigned int dpi_ = 0;
};

}  // namespace di::ui
