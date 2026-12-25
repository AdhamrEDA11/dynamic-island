#include "ui/IconArt.h"

#include <algorithm>
#include <cmath>

namespace di::ui {
namespace {

// Distance from a point to a capsule (a stadium shape); negative inside.
float DistanceToCapsule(float x, float y, float left, float top, float right, float bottom) {
    const float radius = (bottom - top) * 0.5f;
    const float centerY = (top + bottom) * 0.5f;
    const float segmentLeft = left + radius;
    const float segmentRight = right - radius;
    const float nearestX = std::clamp(x, segmentLeft, segmentRight);
    const float dx = x - nearestX;
    const float dy = y - centerY;
    return std::sqrt(dx * dx + dy * dy) - radius;
}

std::uint32_t Pack(std::uint8_t r, std::uint8_t g, std::uint8_t b, std::uint8_t a) {
    return (static_cast<std::uint32_t>(a) << 24) | (static_cast<std::uint32_t>(r) << 16) |
           (static_cast<std::uint32_t>(g) << 8) | static_cast<std::uint32_t>(b);
}

}  // namespace

std::uint8_t IconImage::AlphaAt(int x, int y) const {
    if (x < 0 || y < 0 || x >= width || y >= height) {
        return 0;
    }
    const std::size_t index = static_cast<std::size_t>(y) * static_cast<std::size_t>(width) +
                              static_cast<std::size_t>(x);
    if (index >= pixels.size()) {
        return 0;
    }
    return static_cast<std::uint8_t>((pixels[index] >> 24) & 0xFFu);
}

IconImage RenderIslandIcon(int extent) {
    IconImage image;
    image.width = std::max(extent, 8);
    image.height = image.width;
    image.pixels.assign(static_cast<std::size_t>(image.width) * static_cast<std::size_t>(image.height),
                        0);

    const float size = static_cast<float>(image.width);

    // The pill's silhouette, at the same proportion the window paints: wide, short
    // and fully rounded at the ends.
    const float left = size * 0.07f;
    const float right = size * 0.93f;
    const float top = size * 0.25f;
    const float bottom = size * 0.75f;

    // A light body with a dark rim: a plain white pill vanishes on a light
    // taskbar, and a plain dark one vanishes on a dark taskbar.
    constexpr float kBodyR = 246.0f;
    constexpr float kBodyG = 247.0f;
    constexpr float kBodyB = 251.0f;
    constexpr float kRimR = 38.0f;
    constexpr float kRimG = 41.0f;
    constexpr float kRimB = 50.0f;

    for (int y = 0; y < image.height; ++y) {
        for (int x = 0; x < image.width; ++x) {
            const float distance =
                DistanceToCapsule(static_cast<float>(x) + 0.5f, static_cast<float>(y) + 0.5f, left,
                                  top, right, bottom);

            // One pixel of antialiasing at the outline.
            const float coverage = std::clamp(0.5f - distance, 0.0f, 1.0f);
            if (coverage <= 0.0f) {
                continue;  // fully transparent, and stays that way
            }

            // How far inside the shape this pixel is. The rim is under a pixel
            // wide, so a 16-pixel icon keeps a body instead of being all outline.
            const float inner = std::clamp((-distance - 0.35f) / 0.7f, 0.0f, 1.0f);
            const float r = kRimR + (kBodyR - kRimR) * inner;
            const float g = kRimG + (kBodyG - kRimG) * inner;
            const float b = kRimB + (kBodyB - kRimB) * inner;

            const auto channel = [](float value) {
                return static_cast<std::uint8_t>(std::lround(std::clamp(value, 0.0f, 255.0f)));
            };
            const auto alpha = static_cast<std::uint8_t>(std::lround(coverage * 255.0f));

            const std::size_t index = static_cast<std::size_t>(y) *
                                          static_cast<std::size_t>(image.width) +
                                      static_cast<std::size_t>(x);
            image.pixels[index] = Pack(channel(r), channel(g), channel(b), alpha);
        }
    }

    return image;
}

}  // namespace di::ui
