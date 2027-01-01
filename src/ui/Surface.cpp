#include "ui/Surface.h"

#include <limits>

namespace di::ui {

LayeredSurface::~LayeredSurface() { Release(); }

void LayeredSurface::Release() {
    target_.reset();
    if (memoryDC_ != nullptr) {
        DeleteDC(memoryDC_);
        memoryDC_ = nullptr;
    }
    if (dib_ != nullptr) {
        DeleteObject(dib_);
        dib_ = nullptr;
    }
    dibBits_ = nullptr;

    width_ = 0;
    height_ = 0;
    dpi_ = 0;
}

bool LayeredSurface::ReadPixel(int x, int y, unsigned long* argb) const {
    if (!dibBits_ || !argb || x < 0 || y < 0 || x >= width_ || y >= height_) return false;
    *argb = static_cast<const std::uint32_t*>(dibBits_)[y * width_ + x];
    return true;
}

bool LayeredSurface::Resize(int pixelWidth, int pixelHeight, unsigned int dpi) {
    if (pixelWidth < 1 || pixelHeight < 1) {
        return false;
    }
    if (dpi == 0) {
        dpi = 96;
    }

    if (dibBits_ && pixelWidth == width_ && pixelHeight == height_ && dpi == dpi_) {
        return true;
    }

    const auto bytes = static_cast<unsigned long long>(pixelWidth) * pixelHeight * 4u;
    if (bytes > std::numeric_limits<DWORD>::max()) return false;
    Release();
    BITMAPINFO info{};
    info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    info.bmiHeader.biWidth = pixelWidth;
    info.bmiHeader.biHeight = -pixelHeight;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    info.bmiHeader.biCompression = BI_RGB;

    dib_ = CreateDIBSection(nullptr, &info, DIB_RGB_COLORS, &dibBits_, nullptr, 0);
    if (!dib_ || !dibBits_) {
        Release();
        return false;
    }
    memoryDC_ = CreateCompatibleDC(nullptr);
    if (!memoryDC_ || !SelectObject(memoryDC_, dib_)) {
        Release();
        return false;
    }

    width_ = pixelWidth;
    height_ = pixelHeight;
    dpi_ = dpi;
    return true;
}

Raster* LayeredSurface::Target(int visibleWidth, int visibleHeight) {
    if (!dibBits_ || visibleWidth < 1 || visibleHeight < 1 ||
        visibleWidth > width_ || visibleHeight > height_) {
        target_.reset();
        return nullptr;
    }
    return &target_.emplace(static_cast<std::uint32_t*>(dibBits_), visibleWidth,
                            visibleHeight, width_, static_cast<float>(dpi_) / 96);
}

bool LayeredSurface::Present(void* window, int x, int y) {
    if (!window || !target_ || !memoryDC_ || !dibBits_) {
        return false;
    }

    HDC screen = GetDC(nullptr);
    if (screen == nullptr) {
        return false;
    }

    BLENDFUNCTION blend{};
    blend.BlendOp = AC_SRC_OVER;
    blend.BlendFlags = 0;
    blend.SourceConstantAlpha = 255;
    blend.AlphaFormat = AC_SRC_ALPHA;  // per-pixel alpha from the bitmap

    POINT destinationPoint{x, y};
    POINT sourcePoint{0, 0};
    SIZE size{target_->Width(), target_->Height()};

    const BOOL presented =
        UpdateLayeredWindow(static_cast<HWND>(window), screen, &destinationPoint, &size, memoryDC_,
                            &sourcePoint, 0, &blend, ULW_ALPHA);

    ReleaseDC(nullptr, screen);
    return presented != FALSE;
}

}  // namespace di::ui
