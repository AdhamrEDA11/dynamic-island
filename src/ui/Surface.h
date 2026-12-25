#pragma once

#include <windows.h>
#include <d2d1.h>
#include <wincodec.h>

#include "core/Com.h"

namespace di::ui {

// The drawing surface of the island's layered window.
//
// Direct2D renders into a WIC bitmap, which is copied into a 32-bit DIB and
// handed to UpdateLayeredWindow. A WIC bitmap target is the same kind of target
// the preview tool uses, so the application and the preview images run
// identical drawing code.
class LayeredSurface {
public:
    LayeredSurface() = default;
    ~LayeredSurface();

    LayeredSurface(const LayeredSurface&) = delete;
    LayeredSurface& operator=(const LayeredSurface&) = delete;

    bool Initialize(ID2D1Factory* factory, IWICImagingFactory* imaging);

    // Rebuilds the bitmap when the pixel size or the DPI changed. Cheap and
    // idempotent when nothing changed, so it can be called every frame.
    bool Resize(int pixelWidth, int pixelHeight, unsigned int dpi);

    ID2D1RenderTarget* Target() const { return target_.Get(); }

    // Copies the drawn pixels into the window's buffer and moves and resizes the
    // window to match.
    bool Present(void* window, int x, int y);

    void Release();

    // Reads one pixel of the last drawn frame as 0xAARRGGBB. Used by the self
    // test to prove that a change of theme actually reaches the pixels.
    bool ReadPixel(int x, int y, unsigned long* argb) const;

    int Width() const { return width_; }
    int Height() const { return height_; }

private:
    void ReleaseSurface();

    IWICImagingFactory* imaging_ = nullptr;
    ID2D1Factory* factory_ = nullptr;

    Com<IWICBitmap> bitmap_;
    Com<ID2D1RenderTarget> target_;

    HBITMAP dib_ = nullptr;
    HDC memoryDC_ = nullptr;
    void* dibBits_ = nullptr;

    int width_ = 0;
    int height_ = 0;
    unsigned int dpi_ = 0;
};

}  // namespace di::ui
