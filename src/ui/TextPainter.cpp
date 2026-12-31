#include "ui/TextPainter.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace di::ui {
namespace {
// Resolve half-DIP type sizes without ClearType colour fringes on translucent
// surfaces. At 192 DPI the native grayscale mask already has that precision.
constexpr UINT kFlags = DT_SINGLELINE | DT_NOPREFIX;
} // namespace

TextPainter::~TextPainter() {
    Reset();
}

void TextPainter::Reset() {
    if (dc_)
        DeleteDC(dc_);
    if (mask_)
        DeleteObject(mask_);
    for (const Font& font : fonts_) {
        if (font.handle)
            DeleteObject(font.handle);
    }
    dc_ = nullptr;
    mask_ = nullptr;
    pixels_ = nullptr;
    stride_ = rows_ = 0;
    fonts_ = {};
}

bool TextPainter::Prepare(Raster* target) {
    if (dc_ && scale_ == target->Scale())
        return true;
    Reset();
    scale_ = target->Scale();
    samples_ = scale_ >= 2 ? 1 : 2;
    dc_ = CreateCompatibleDC(nullptr);
    if (!dc_ || scale_ <= 0)
        return false;
    SetBkMode(dc_, TRANSPARENT);
    SetTextColor(dc_, RGB(255, 255, 255));
    return true;
}

bool TextPainter::SetFont(TextStyle style) {
    const int size = std::max(1, static_cast<int>(std::lround(style.size * scale_ * samples_)));
    for (auto& font : fonts_) {
        if (!font.handle) {
            font = {size, style.weight,
                    CreateFontW(-size, 0, 0, 0, style.weight, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                                OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY,
                                DEFAULT_PITCH, L"Segoe UI")};
            if (!font.handle)
                return false;
        }
        if (font.size == size && font.weight == style.weight)
            return SelectObject(dc_, font.handle) != nullptr;
    }
    return false;
}

float TextPainter::Width(std::wstring_view text, TextStyle style, bool rtl) {
    if (text.empty() || !SetFont(style))
        return 0;
    RECT rect{};
    DrawTextW(dc_, text.data(), static_cast<int>(text.size()), &rect,
              kFlags | DT_CALCRECT | (rtl ? DT_RTLREADING : 0));
    return static_cast<float>(rect.right - rect.left) / (scale_ * samples_) + 1;
}

bool TextPainter::EnsureMask(int width, int height) {
    if (width <= stride_ && height <= rows_)
        return true;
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
    if (!next)
        return false;
    if (!SelectObject(dc_, next)) {
        DeleteObject(next);
        return false;
    }
    if (mask_)
        DeleteObject(mask_);
    mask_ = next;
    pixels_ = static_cast<std::uint32_t*>(bits);
    stride_ = header.biWidth;
    rows_ = -header.biHeight;
    return true;
}

void TextPainter::Draw(Raster* target, std::wstring_view text, TextStyle style, Rect area,
                       Brush* brush, bool rtl) {
    if (text.empty() || area.right <= area.left || area.bottom <= area.top || !SetFont(style))
        return;
    const auto px = [this](float v) { return static_cast<int>(std::lround(v * scale_)); };
    const auto tint = brush->color;
    const int width = px(area.right) - px(area.left);
    const int height = std::min(px(area.bottom) - px(area.top), px(style.size * 1.65f));
    if (width < 1 || height < 1 || width > 4096 || height > 512 || tint.a <= 0 ||
        !EnsureMask(width * samples_, height * samples_))
        return;
    const int top =
        (style.alignment & DT_VCENTER) ? (px(area.top) + px(area.bottom) - height) / 2 : px(area.top);
    RECT rect{0, 0, width * samples_, height * samples_};
    for (int y = 0; y < rect.bottom; ++y) {
        std::memset(pixels_ + y * stride_, 0, rect.right * sizeof(DWORD));
    }
    DrawTextW(dc_, text.data(), static_cast<int>(text.size()), &rect,
              kFlags | style.alignment | DT_END_ELLIPSIS | (rtl ? DT_RTLREADING : 0));
    GdiFlush();

    // Downsample and tint in place. Output never overtakes unread input.
    // The mask has equal colour channels, so one byte is enough.
    const auto byte = [](float c) {
        return static_cast<unsigned>(std::clamp(c, 0.f, 1.f) * 255 + .5f);
    };
    const unsigned r = byte(tint.r), g = byte(tint.g), b = byte(tint.b), opacity = byte(tint.a);
    const unsigned divisor = samples_ == 2 ? 1020u : 255u;
    for (int y = 0; y < height; ++y) {
        const auto* row = pixels_ + y * samples_ * stride_;
        for (int x = 0; x < width; ++x) {
            const auto* p = row + x * samples_;
            auto sum = p[0] & 255u;
            if (samples_ == 2)
                sum += (p[1] & 255) + (p[stride_] & 255) + (p[stride_ + 1] & 255);
            const auto a = (sum * opacity + divisor / 2) / divisor;
            pixels_[y * width + x] =
                (a << 24) | ((a * r / 255) << 16) | ((a * g / 255) << 8) | (a * b / 255);
        }
    }
    target->Bitmap(px(area.left), top, width, height, pixels_);
}

} // namespace di::ui
