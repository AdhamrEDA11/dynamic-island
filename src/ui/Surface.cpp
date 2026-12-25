#include "ui/Surface.h"

#include <cstring>

namespace di::ui {

LayeredSurface::~LayeredSurface() { Release(); }

bool LayeredSurface::Initialize(ID2D1Factory* factory, IWICImagingFactory* imaging) {
    Release();

    if (factory == nullptr || imaging == nullptr) {
        return false;
    }

    factory_ = factory;
    imaging_ = imaging;
    return true;
}

void LayeredSurface::ReleaseSurface() {
    target_.Reset();
    bitmap_.Reset();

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
    if (bitmap_.Get() == nullptr || argb == nullptr || x < 0 || y < 0 || x >= width_ || y >= height_) {
        return false;
    }

    WICRect area{x, y, 1, 1};
    Com<IWICBitmapLock> lock;
    if (FAILED(bitmap_->Lock(&area, WICBitmapLockRead, lock.Put()))) {
        return false;
    }

    UINT size = 0;
    BYTE* data = nullptr;
    if (FAILED(lock->GetDataPointer(&size, &data)) || data == nullptr || size < 4) {
        return false;
    }

    // WIC gives BGRA in memory; report it as ARGB.
    const auto blue = static_cast<unsigned long>(data[0]);
    const auto green = static_cast<unsigned long>(data[1]);
    const auto red = static_cast<unsigned long>(data[2]);
    const auto alpha = static_cast<unsigned long>(data[3]);
    *argb = (alpha << 24) | (red << 16) | (green << 8) | blue;
    return true;
}

void LayeredSurface::Release() {
    ReleaseSurface();
    imaging_ = nullptr;
    factory_ = nullptr;
}

bool LayeredSurface::Resize(int pixelWidth, int pixelHeight, unsigned int dpi) {
    if (imaging_ == nullptr || factory_ == nullptr) {
        return false;
    }
    if (pixelWidth < 1 || pixelHeight < 1) {
        return false;
    }
    if (dpi == 0) {
        dpi = 96;
    }

    if (target_ && pixelWidth == width_ && pixelHeight == height_ && dpi == dpi_) {
        return true;
    }

    ReleaseSurface();

    if (FAILED(imaging_->CreateBitmap(static_cast<UINT>(pixelWidth), static_cast<UINT>(pixelHeight),
                                      GUID_WICPixelFormat32bppPBGRA, WICBitmapCacheOnLoad,
                                      bitmap_.Put()))) {
        return false;
    }

    const D2D1_RENDER_TARGET_PROPERTIES properties = D2D1::RenderTargetProperties(
        D2D1_RENDER_TARGET_TYPE_DEFAULT,
        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED),
        static_cast<float>(dpi), static_cast<float>(dpi));

    if (FAILED(factory_->CreateWicBitmapRenderTarget(bitmap_.Get(), properties, target_.Put()))) {
        ReleaseSurface();
        return false;
    }

    BITMAPINFO info{};
    info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    info.bmiHeader.biWidth = pixelWidth;
    info.bmiHeader.biHeight = -pixelHeight;  // top-down, matching Direct2D's row order
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    info.bmiHeader.biCompression = BI_RGB;

    dib_ = CreateDIBSection(nullptr, &info, DIB_RGB_COLORS, &dibBits_, nullptr, 0);
    if (dib_ == nullptr || dibBits_ == nullptr) {
        ReleaseSurface();
        return false;
    }

    memoryDC_ = CreateCompatibleDC(nullptr);
    if (memoryDC_ == nullptr) {
        ReleaseSurface();
        return false;
    }
    SelectObject(memoryDC_, dib_);

    width_ = pixelWidth;
    height_ = pixelHeight;
    dpi_ = dpi;
    return true;
}

bool LayeredSurface::Present(void* window, int x, int y) {
    if (window == nullptr || !bitmap_ || memoryDC_ == nullptr || dibBits_ == nullptr) {
        return false;
    }

    // Copy the rendered pixels out of the WIC bitmap. Direct2D has finished
    // drawing by the time this runs, so the bitmap can be read.
    WICRect area{0, 0, width_, height_};
    Com<IWICBitmapLock> lock;
    if (FAILED(bitmap_->Lock(&area, WICBitmapLockRead, lock.Put()))) {
        return false;
    }

    UINT bufferSize = 0;
    BYTE* pixels = nullptr;
    UINT stride = 0;
    if (FAILED(lock->GetDataPointer(&bufferSize, &pixels)) || FAILED(lock->GetStride(&stride))) {
        return false;
    }

    const size_t rowBytes = static_cast<size_t>(width_) * 4u;
    auto* destination = static_cast<BYTE*>(dibBits_);
    if (stride == rowBytes) {
        std::memcpy(destination, pixels, rowBytes * static_cast<size_t>(height_));
    } else {
        for (int row = 0; row < height_; ++row) {
            std::memcpy(destination + static_cast<size_t>(row) * rowBytes,
                        pixels + static_cast<size_t>(row) * stride, rowBytes);
        }
    }
    lock.Reset();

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
    SIZE size{width_, height_};

    const BOOL presented =
        UpdateLayeredWindow(static_cast<HWND>(window), screen, &destinationPoint, &size, memoryDC_,
                            &sourcePoint, 0, &blend, ULW_ALPHA);

    ReleaseDC(nullptr, screen);
    return presented != FALSE;
}

}  // namespace di::ui
