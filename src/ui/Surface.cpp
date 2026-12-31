#include "ui/Surface.h"

#include <limits>

namespace di::ui {

LayeredSurface::~LayeredSurface() { Release(); }

bool LayeredSurface::Initialize(ID2D1Factory* factory) {
    Release();

    if (factory == nullptr) {
        return false;
    }

    factory_ = factory;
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
    factory_ = nullptr;
}

bool LayeredSurface::Resize(int pixelWidth, int pixelHeight, unsigned int dpi) {
    if (factory_ == nullptr) {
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

    // WIC and GDI map the same anonymous section. With a top-down DIB the
    // two views have identical stride, BGRA byte order and premultiplied alpha.
    // EndDraw completes before UpdateLayeredWindow reads the pixels.
    const auto bytes = static_cast<unsigned long long>(pixelWidth) * pixelHeight * 4u;
    if (bytes > std::numeric_limits<DWORD>::max()) return false;
    HANDLE section = CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE,
                                        0, static_cast<DWORD>(bytes), nullptr);
    if (!section) return false;

    BITMAPINFO info{};
    info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    info.bmiHeader.biWidth = pixelWidth;
    info.bmiHeader.biHeight = -pixelHeight;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    info.bmiHeader.biCompression = BI_RGB;

    dib_ = CreateDIBSection(nullptr, &info, DIB_RGB_COLORS, &dibBits_, section, 0);
    const HRESULT result = WICCreateBitmapFromSectionEx(
        static_cast<UINT>(pixelWidth), static_cast<UINT>(pixelHeight),
        GUID_WICPixelFormat32bppPBGRA, section, static_cast<UINT>(pixelWidth) * 4u, 0,
        WICSectionAccessLevelReadWrite, bitmap_.Put());
    CloseHandle(section); // Both views keep the backing store alive.
    if (FAILED(result) || !dib_ || !dibBits_) {
        ReleaseSurface();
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

    memoryDC_ = CreateCompatibleDC(nullptr);
    if (!memoryDC_ || !SelectObject(memoryDC_, dib_)) {
        ReleaseSurface();
        return false;
    }

    width_ = pixelWidth;
    height_ = pixelHeight;
    dpi_ = dpi;
    return true;
}

bool LayeredSurface::Present(void* window, int x, int y, int visibleWidth, int visibleHeight) {
    if (!window || !bitmap_ || !memoryDC_ || !dibBits_ || visibleWidth < 1 || visibleHeight < 1 ||
        visibleWidth > width_ || visibleHeight > height_) {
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
    SIZE size{visibleWidth, visibleHeight};

    const BOOL presented =
        UpdateLayeredWindow(static_cast<HWND>(window), screen, &destinationPoint, &size, memoryDC_,
                            &sourcePoint, 0, &blend, ULW_ALPHA);

    ReleaseDC(nullptr, screen);
    return presented != FALSE;
}

}  // namespace di::ui
