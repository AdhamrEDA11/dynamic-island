#include "ui/Raster.h"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstring>
#include <vector>

namespace di::ui {
namespace {

using Pixel = std::uint32_t;

int Floor(float value) {
    return static_cast<int>(std::floor(value));
}
int Ceil(float value) {
    return static_cast<int>(std::ceil(value));
}
unsigned Byte(float value) {
    return static_cast<unsigned>(Clamp01(value) * 255 + 0.5f);
}

Pixel Pack(Color c) {
    const auto a = Byte(c.a);
    return (a << 24) | ((Byte(c.r) * a / 255) << 16) | ((Byte(c.g) * a / 255) << 8) |
           (Byte(c.b) * a / 255);
}

// Scale two independent byte pairs in parallel. Full coverage is 256.
Pixel ScalePixel(Pixel p, unsigned factor) {
    constexpr unsigned mask = 0x00ff00ff;
    return (((p & mask) * factor >> 8) & mask) | (((p >> 8 & mask) * factor) & ~mask);
}

Pixel Over(Pixel dst, Pixel src) {
    const unsigned a = src >> 24;
    return src + ScalePixel(dst, 256 - a - (a >> 7));
}

Pixel Fade(Pixel p, float coverage) {
    return ScalePixel(p, static_cast<unsigned>(Clamp01(coverage) * 256 + 0.5f));
}

Color Mix(Color a, Color b, float f) {
    return {Lerp(a.r, b.r, f), Lerp(a.g, b.g, f), Lerp(a.b, b.b, f), Lerp(a.a, b.a, f)};
}

// Distance from the side to the start of this scan line in the curved corner.
float Inset(Rect r, float rx, float ry, float y) {
    if (rx <= 0 || ry <= 0)
        return 0;
    const float d = std::min(y - r.top, r.bottom - y);
    if (d >= ry)
        return 0;
    const float t = Clamp01(1 - d / ry);
    return rx * (1 - std::sqrt(1 - t * t));
}

} // namespace

Raster::Raster(Pixel* pixels, int width, int height, int stride, float scale)
    : data_(pixels), width_(width), height_(height), stride_(stride), scale_(scale) {
    assert(data_ && width > 0 && height > 0 && stride >= width && scale > 0);
}

void Raster::Clear() {
    assert(!depth_);
    for (int y = 0; y < height_; ++y)
        std::fill_n(data_ + y * stride_, width_, 0u);
}

Rect Raster::Physical(Rect r) const {
    return {r.left * scale_, r.top * scale_, r.right * scale_, r.bottom * scale_};
}

void Raster::PushClip(Rect r, float radius) {
    assert(depth_ < clips_.size());
    clips_[depth_++] = {Physical(r), radius * scale_};
}

void Raster::PopClip() {
    assert(depth_ > 0);
    --depth_;
}

Raster::Span Raster::Clip(int y) const {
    if (y < 0 || y >= height_)
        return {};
    Span span{0, static_cast<float>(width_)};
    const float cy = static_cast<float>(y) + .5f;
    for (unsigned i = 0; i < depth_; ++i) {
        const auto& [r, radius] = clips_[i];
        if (cy < r.top || cy >= r.bottom)
            return {};
        const float dx = Inset(r, radius, radius, cy);
        span.left = std::max(span.left, r.left + dx);
        span.right = std::min(span.right, r.right - dx);
    }
    return span;
}

void Raster::Paint(int y, float left, float right, Pixel ink) {
    const Span clip = Clip(y);
    left = std::max(left, clip.left);
    right = std::min(right, clip.right);
    if (left >= right || !ink)
        return;
    Pixel* row = data_ + y * stride_;
    int x = Floor(left);
    const int end = Ceil(right);
    if (x == end - 1) {
        row[x] = Over(row[x], Fade(ink, right - left));
        return;
    }
    row[x] = Over(row[x], Fade(ink, static_cast<float>(x + 1) - left));
    ++x;
    if ((ink >> 24) == 255)
        std::fill(row + x, row + end - 1, ink);
    else
        for (; x < end - 1; ++x)
            row[x] = Over(row[x], ink);
    row[end - 1] = Over(row[end - 1], Fade(ink, right - static_cast<float>(end - 1)));
}

void Raster::Shape(Rect rect, float rx, float ry, Color first, Color last, float stroke,
                   bool horizontal) {
    if (rect.Width() <= 0 || rect.Height() <= 0)
        return;
    const float half = stroke * scale_ / 2;
    const Rect r = Physical(rect).Expanded(half);
    const Rect inner = r.Inset(2 * half);
    rx = std::min(rx * scale_ + half, r.Width() * .5f);
    ry = std::min(ry * scale_ + half, r.Height() * .5f);
    const int bottom = std::min(height_, Ceil(r.bottom));
    const int start = std::max(0, Floor(r.top));
    if (horizontal) {
        // The dashboard fades span many rows. Compute each column once in
        // small stack blocks, independent of monitor resolution.
        constexpr int block = 256;
        Pixel colors[block];
        const int end = std::min(width_, Floor(r.right));
        for (int base = std::max(0, Ceil(r.left)); base < end; base += block) {
            const int limit = std::min(end, base + block);
            for (int x = base; x < limit; ++x) {
                const float f = (static_cast<float>(x) + .5f - r.left) / r.Width();
                colors[x - base] = Pack(Mix(first, last, f));
            }
            for (int y = start; y < bottom; ++y) {
                const auto clip = Clip(y);
                const float dx = Inset(r, rx, ry, static_cast<float>(y) + .5f);
                const int left = std::max(base, Ceil(std::max(r.left + dx, clip.left)));
                const int right = std::min(limit, Floor(std::min(r.right - dx, clip.right)));
                auto* row = data_ + y * stride_;
                for (int x = left; x < right; ++x)
                    row[x] = Over(row[x], colors[x - base]);
            }
        }
        return;
    }
    for (int y = start; y < bottom; ++y) {
        const float top = static_cast<float>(y), cy = top + .5f;
        const float dx = Inset(r, rx, ry, cy);
        const float left = r.left + dx, right = r.right - dx;
        const float coverage = std::min(top + 1, r.bottom) - std::max(top, r.top);
        const Pixel ink = Fade(Pack(Mix(first, last, Clamp01((cy - r.top) / r.Height()))), coverage);
        if (half <= 0 || inner.Width() <= 0 || cy < inner.top || cy >= inner.bottom) {
            Paint(y, left, right, ink);
        } else {
            const float gap = Inset(inner, rx - 2 * half, ry - 2 * half, cy);
            Paint(y, left, inner.left + gap, ink);
            Paint(y, inner.right - gap, right, ink);
        }
    }
}

void Raster::Gradient(RoundBox box, Color a, Color b, bool horizontal) {
    Shape(box.rect, box.radius, box.radius, a, b, 0, horizontal);
}
void Raster::FillRoundedRectangle(RoundBox box, const Brush* b) {
    Gradient(box, b->color, b->color);
}
void Raster::DrawRoundedRectangle(RoundBox box, const Brush* b, float stroke) {
    Shape(box.rect, box.radius, box.radius, b->color, b->color, stroke, false);
}
void Raster::DrawEllipse(Oval oval, const Brush* b, float stroke) {
    const auto [p, rx, ry] = oval;
    Shape({p.x - rx, p.y - ry, p.x + rx, p.y + ry}, rx, ry, b->color, b->color, stroke, false);
}
void Raster::FillEllipse(Oval oval, const Brush* b) {
    DrawEllipse(oval, b, 0);
}

void Raster::DrawLine(Point from, Point to, const Brush* b, float stroke) {
    const float ax = from.x * scale_, ay = from.y * scale_, bx = to.x * scale_, by = to.y * scale_;
    const float dx = bx - ax, dy = by - ay, radius = stroke * scale_ * .5f + .5f;
    const float norm = 1 / std::max(.00001f, dx * dx + dy * dy);
    const int bottom = std::min(height_, Ceil(std::max(ay, by) + radius));
    const Pixel ink = Pack(b->color);
    for (int y = std::max(0, Floor(std::min(ay, by) - radius)); y < bottom; ++y) {
        const auto clip = Clip(y);
        const float v = static_cast<float>(y) + .5f - ay;
        const int end = Ceil(std::min(clip.right, std::max(ax, bx) + radius));
        for (int x = Floor(std::max(clip.left, std::min(ax, bx) - radius)); x < end; ++x) {
            const float u = static_cast<float>(x) + .5f - ax;
            const float k = Clamp01((u * dx + v * dy) * norm);
            const float ex = u - k * dx, ey = v - k * dy;
            const float c = radius - std::sqrt(ex * ex + ey * ey);
            if (c <= 0)
                continue;
            Pixel& dst = data_[y * stride_ + x];
            dst = Over(dst, Fade(ink, c));
        }
    }
}

void Raster::Surface(Rect rect, float radius, const Theme& theme, bool hovered) {
    // Shade only the halo, rather than overdrawing the entire interior
    // fourteen times underneath the opaque body.
    const Rect r = Physical(rect);
    const float rad = radius * scale_, spread = 16 * scale_;
    const int bottom = std::min(height_, Ceil(r.bottom + spread + 4 * scale_));
    for (int y = std::max(0, Floor(r.top - spread)); y < bottom; ++y) {
        const float v =
            std::abs(static_cast<float>(y) + .5f - r.CenterY() - 3 * scale_) - r.Height() * .5f + rad;
        const int end = std::min(width_, Ceil(r.right + spread));
        for (int x = std::max(0, Floor(r.left - spread)); x < end; ++x) {
            if (v < rad - 4 * scale_ && x > Floor(r.left + rad) && x < Ceil(r.right - rad)) {
                x = Floor(r.right - rad);
                continue;
            }
            const float u =
                std::abs(static_cast<float>(x) + .5f - r.CenterX()) - r.Width() * .5f + rad;
            const float dist =
                std::sqrt(std::max(0.f, u) * std::max(0.f, u) + std::max(0.f, v) * std::max(0.f, v)) -
                rad;
            const float f = Clamp01(1 - dist / spread);
            auto shade = theme.shadow;
            shade.a *= .26f * f * f;
            data_[y * stride_ + x] = Pack(shade);
        }
    }
    Gradient({rect, radius}, theme.surfaceTop, theme.surfaceBottom);
    Color border = theme.border;
    if (hovered)
        border.a = Clamp01(border.a * 1.6f);
    Shape(rect.Inset(.5f), radius - .5f, radius - .5f, border, border, 1, false);
    Color clear = theme.rimLight;
    clear.a = 0;
    Shape(rect.Inset(.5f), radius - .5f, radius - .5f, theme.rimLight, clear, 1, false);
}

void Raster::Moon(Point center, const Brush* b) {
    const float cx = center.x * scale_, cy = center.y * scale_, r = 7.5f * scale_;
    const Pixel ink = Pack(b->color);
    for (int y = Floor(cy - r); y < Ceil(cy + r); ++y) {
        const float dy = static_cast<float>(y) + .5f - cy, dy2 = dy + 2 * scale_;
        const float outer = std::sqrt(std::max(0.f, r * r - dy * dy));
        const float bite = 6.6f * scale_, offset = 3.5f * scale_;
        if (std::abs(dy2) >= bite)
            Paint(y, cx - outer, cx + outer, ink);
        else {
            const float inner = std::sqrt(std::max(0.f, bite * bite - dy2 * dy2));
            Paint(y, cx - outer, cx + std::min(outer, offset - inner), ink);
            Paint(y, cx + offset + inner, cx + outer, ink);
        }
    }
}

void Raster::Arrow(Point center, bool right, const Brush* b) {
    const float cx = center.x * scale_, cy = center.y * scale_, half = 5 * scale_;
    for (int y = Floor(cy - half); y < Ceil(cy + half); ++y) {
        const float dx = 4 * scale_ * (1 - 2 * std::abs(static_cast<float>(y) + .5f - cy) / half);
        if (right)
            Paint(y, cx - 4 * scale_, cx + dx, Pack(b->color));
        else
            Paint(y, cx - dx, cx + 4 * scale_, Pack(b->color));
    }
}

void Raster::Bitmap(int x, int y, int width, int height, const Pixel* pixels) {
    for (int j = 0; j < height; ++j) {
        const auto clip = Clip(y + j);
        const int end = std::min(x + width, Floor(clip.right));
        for (int i = std::max(x, Ceil(clip.left)); i < end; ++i) {
            const Pixel src = pixels[j * width + i - x];
            if (src) {
                Pixel& dst = data_[(y + j) * stride_ + i];
                dst = Over(dst, src);
            }
        }
    }
}

void Raster::Cover(Rect area, float radius, const std::uint8_t* pixels, int edge, float opacity) {
    const auto r = Physical(area);
    if (r.Width() <= 0 || r.Height() <= 0 || !pixels || edge <= 0)
        return;
    PushClip(area, radius);
    for (int y = std::max(0, Floor(r.top)); y < std::min(height_, Ceil(r.bottom)); ++y) {
        const auto clip = Clip(y);
        const int sy =
            std::clamp(Floor((static_cast<float>(y) + .5f - r.top) * static_cast<float>(edge) / r.Height()), 0, edge - 1);
        for (int x = Ceil(clip.left); x < Floor(clip.right); ++x) {
            const int sx = std::clamp(
                Floor((static_cast<float>(x) + .5f - r.left) * static_cast<float>(edge) / r.Width()), 0, edge - 1);
            Pixel src;
            std::memcpy(&src, pixels + (sy * edge + sx) * 4, 4);
            Pixel& dst = data_[y * stride_ + x];
            dst = Over(dst, Fade(src, opacity));
        }
    }
    PopClip();
}

void Raster::Coastlines(const MapPoint* points, const LandRing* rings, int count, Point origin,
                        float zoom, Color fill, Color outline) {
    // Intersections belong only to rows on this display. A winding count
    // keeps lakes open, even when viewing a small part of a large ring.
    struct Crossing {
        float x;
        int direction;
    };
    std::vector<std::vector<Crossing>> rows(height_);
    const auto project = [&](int n) {
        return Point{origin.x + points[n].lon * zoom, origin.y - points[n].lat * zoom};
    };
    const Brush pen{outline};
    for (int pass = 0; pass < 2; ++pass) {
        for (int k = 0; k < count; ++k) {
            const auto& ring = rings[k];
            if (ring.count < 3)
                continue;
            Point a = project(ring.first + ring.count - 1);
            for (int i = 0; i < ring.count; ++i) {
                const Point b = project(ring.first + i);
                if (pass == 0) {
                    const float ay = a.y * scale_, by = b.y * scale_;
                    const int from = std::max(0, Ceil(std::min(ay, by) - .5f));
                    const int end = std::min(height_, Ceil(std::max(ay, by) - .5f));
                    for (int y = from; y < end; ++y) {
                        const float t = (static_cast<float>(y) + .5f - ay) / (by - ay);
                        rows[y].push_back({Lerp(a.x, b.x, t) * scale_, ay < by ? 1 : -1});
                    }
                } else
                    DrawLine(a, b, &pen, 1.2f);
                a = b;
            }
        }
        if (pass != 0)
            break;
        for (int y = 0; y < height_; ++y) {
            auto& line = rows[y];
            std::sort(line.begin(), line.end(), [](Crossing a, Crossing b) { return a.x < b.x; });
            int winding = 0;
            float start = 0;
            for (const auto& hit : line) {
                if (!winding)
                    start = hit.x;
                winding += hit.direction;
                if (!winding)
                    Paint(y, start, hit.x, Pack(fill));
            }
        }
    }
}

} // namespace di::ui
