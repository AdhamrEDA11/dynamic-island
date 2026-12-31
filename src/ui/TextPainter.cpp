#include "ui/TextPainter.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "core/Com.h"

namespace di::ui {
namespace {
// Resolve half-DIP type sizes without ClearType colour fringes on translucent
// surfaces. We turn four coverage samples into one premultiplied output pixel.
constexpr int kSamples = 2;
constexpr UINT kFlags = DT_SINGLELINE | DT_NOPREFIX;
}

TextPainter::~TextPainter() { Reset(); }

void TextPainter::Reset() {
    if (dc_) DeleteDC(dc_);
    if (mask_) DeleteObject(mask_);
    for (const Font& font : fonts_) {
        if (font.handle) DeleteObject(font.handle);
    }
    dc_ = nullptr;
    mask_ = nullptr;
    pixels_ = nullptr;
    stride_ = rows_ = 0;
    fonts_ = {};
}

bool TextPainter::Prepare(ID2D1RenderTarget* target) {
    float dpi = 0, vertical = 0;
    target->GetDpi(&dpi, &vertical);
    if (dc_ && scale_ == dpi / 96) return true;
    Reset();
    scale_ = dpi / 96;
    dc_ = CreateCompatibleDC(nullptr);
    if (!dc_ || scale_ <= 0) return false;
    SetBkMode(dc_, TRANSPARENT);
    SetTextColor(dc_, RGB(255, 255, 255));
    return true;
}

bool TextPainter::SetFont(TextStyle style) {
    const int size = std::max(1, static_cast<int>(std::lround(style.size * scale_ * kSamples)));
    for (auto& font : fonts_) {
        if (!font.handle) {
            font = {size, style.weight, CreateFontW(-size, 0, 0, 0, style.weight, FALSE, FALSE,
                FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                ANTIALIASED_QUALITY, DEFAULT_PITCH, L"Segoe UI")};
            if (!font.handle) return false;
        }
        if (font.size == size && font.weight == style.weight)
            return SelectObject(dc_, font.handle) != nullptr;
    }
    return false;
}

float TextPainter::Width(std::wstring_view text, TextStyle style, bool rtl) {
    if (text.empty() || !SetFont(style)) return 0;
    RECT rect{};
    DrawTextW(dc_, text.data(), static_cast<int>(text.size()), &rect,
              kFlags | DT_CALCRECT | (rtl ? DT_RTLREADING : 0));
    return static_cast<float>(rect.right - rect.left) / (scale_ * kSamples) + 1;
}

bool TextPainter::EnsureMask(int width, int height) {
    if (width <= stride_ && height <= rows_) return true;
    BITMAPINFO info{};
    auto& header = info.bmiHeader;
    header.biSize = sizeof(header);
    header.biWidth = std::max(stride_, (width + 63) & ~63);
    header.biHeight = -std::max(rows_, height);
    header.biPlanes = 1;
    header.biBitCount = 32;
    header.biCompression = BI_RGB;
    void* bits = nullptr;
    HBITMAP next = CreateDIBSection(nullptr, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (!next) return false;
    if (!SelectObject(dc_, next)) {
        DeleteObject(next);
        return false;
    }
    if (mask_) DeleteObject(mask_);
    mask_ = next;
    pixels_ = static_cast<DWORD*>(bits);
    stride_ = header.biWidth;
    rows_ = -header.biHeight;
    return true;
}

void TextPainter::Draw(ID2D1RenderTarget* target, std::wstring_view text, TextStyle style,
                       D2D1_RECT_F area, ID2D1SolidColorBrush* brush, bool rtl) {
    if (text.empty() || area.right <= area.left || area.bottom <= area.top || !SetFont(style)) return;
    const auto px = [this](float v) { return static_cast<int>(std::lround(v * scale_)); };
    const auto tint = brush->GetColor();
    const int width = px(area.right) - px(area.left);
    const int height = std::min(px(area.bottom)-px(area.top), px(style.size * 1.65f));
    if (width < 1 || height < 1 || width > 4096 || height > 512 || tint.a <= 0 ||
        !EnsureMask(width * kSamples, height * kSamples)) return;
    const int top = (style.alignment & DT_VCENTER)
        ? (px(area.top) + px(area.bottom) - height) / 2 : px(area.top);
    RECT rect{0, 0, width * kSamples, height * kSamples};
    for (int y = 0; y < rect.bottom; ++y) {
        std::memset(pixels_ + y * stride_, 0, rect.right * sizeof(DWORD));
    }
    DrawTextW(dc_, text.data(), static_cast<int>(text.size()), &rect,
              kFlags | style.alignment | DT_END_ELLIPSIS | (rtl ? DT_RTLREADING : 0));
    GdiFlush();

    // Downsample in place. Every output row precedes the next pair of input
    // rows. The mask has equal colour channels, so one byte is enough.
    const auto byte = [](float c) { return static_cast<unsigned>(std::clamp(c, 0.f, 1.f) * 255 + .5f); };
    const unsigned r = byte(tint.r), g = byte(tint.g), b = byte(tint.b), opacity = byte(tint.a);
    for (int y = 0; y < height; ++y) {
        const auto* row = pixels_ + y * kSamples * stride_;
        for (int x = 0; x < width; ++x) {
            const auto* p = row + x * kSamples;
            const auto sum = (p[0] & 255) + (p[1] & 255) + (p[stride_] & 255) + (p[stride_+1] & 255);
            const auto a = (sum * opacity + 510) / 1020;
            pixels_[y * width + x] = (a << 24) | ((a * r / 255) << 16) |
                                     ((a * g / 255) << 8) | (a * b / 255);
        }
    }
    Com<ID2D1Bitmap> bitmap;
    const auto properties = D2D1::BitmapProperties(
        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED));
    if (SUCCEEDED(target->CreateBitmap(D2D1::SizeU(width, height), pixels_, width * 4u,
                                       properties, bitmap.Put()))) {
        const int left = px(area.left);
        const auto dip = [this](int v) { return static_cast<float>(v) / scale_; };
        target->DrawBitmap(bitmap.Get(), D2D1::RectF(dip(left), dip(top), dip(left + width),
            dip(top + height)), 1, D2D1_BITMAP_INTERPOLATION_MODE_NEAREST_NEIGHBOR);
    }
}

}  // namespace di::ui
