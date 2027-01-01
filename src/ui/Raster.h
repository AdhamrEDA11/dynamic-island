#pragma once

#include <array>
#include <cstdint>

#include "ui/Geometry.h"
#include "ui/LandData.h"
#include "ui/Theme.h"

namespace di::ui {

struct Brush {
    Color color{};
    void SetColor(Color value) { color = value; }
};

struct RoundBox {
    Rect rect;
    float radius;
};
struct Oval {
    Point center;
    float rx, ry;
};

// A non-owning view of a premultiplied BGRA DIB. All scene coordinates are
// DIPs. Rasterization and nested clips use physical pixel centres.
class Raster {
  public:
    Raster(std::uint32_t* pixels, int width, int height, int stride, float scale);
    int Width() const { return width_; }
    int Height() const { return height_; }
    float Scale() const { return scale_; }
    void Clear();
    void PushClip(Rect r, float radius = 0);
    void PopClip();

    void FillRectangle(Rect r, const Brush* b) { FillRoundedRectangle({r, 0}, b); }
    void FillRoundedRectangle(RoundBox box, const Brush* b);
    void DrawRoundedRectangle(RoundBox box, const Brush* b, float stroke);
    void FillEllipse(Oval oval, const Brush* b);
    void DrawEllipse(Oval oval, const Brush* b, float stroke);
    void DrawLine(Point from, Point to, const Brush* b, float stroke);
    void Gradient(RoundBox box, Color first, Color last, bool horizontal = false);
    void Surface(Rect rect, float radius, const Theme& theme, bool hovered);
    void Moon(Point center, const Brush* b);
    void Arrow(Point center, bool right, const Brush* b);
    void Bitmap(int x, int y, int width, int height, const std::uint32_t* pixels);
    void Cover(Rect area, float radius, const std::uint8_t* pixels, int edge, float opacity);
    void Coastlines(const MapPoint* points, const LandRing* rings, int count, Point origin,
                    float zoom, Color fill, Color outline);

  private:
    using Pixel = std::uint32_t;
    struct Span {
        float left = 0, right = 0;
    };
    Rect Physical(Rect r) const;
    Span Clip(int y) const;
    void Paint(int y, float left, float right, Pixel ink);
    void Shape(Rect rect, float rx, float ry, Color first, Color last, float stroke, bool horizontal);
    Pixel* data_;
    int width_, height_, stride_;
    float scale_;
    std::array<RoundBox, 4> clips_{};
    unsigned depth_ = 0;
};

} // namespace di::ui
