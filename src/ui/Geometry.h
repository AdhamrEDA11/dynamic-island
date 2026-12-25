#pragma once

#include <algorithm>

namespace di::ui {

// A point in DIPs (96-DPI logical units).
struct Point {
    float x = 0.0f;
    float y = 0.0f;

    bool operator==(const Point&) const = default;
};

// A rectangle in DIPs. Layout math uses this instead of RECT so it can be
// exercised by the unit tests without a window or a display.
struct Rect {
    float left = 0.0f;
    float top = 0.0f;
    float right = 0.0f;
    float bottom = 0.0f;

    float Width() const { return right - left; }
    float Height() const { return bottom - top; }
    float CenterX() const { return (left + right) * 0.5f; }
    float CenterY() const { return (top + bottom) * 0.5f; }

    // Shrinks every side by `amount`; negative values grow the rectangle.
    Rect Inset(float amount) const {
        return Rect{left + amount, top + amount, right - amount, bottom - amount};
    }

    Rect Offset(float dx, float dy) const {
        return Rect{left + dx, top + dy, right + dx, bottom + dy};
    }

    // Grows every side by `amount`; negative values shrink the rectangle.
    Rect Expanded(float amount) const { return Inset(-amount); }

    bool operator==(const Rect&) const = default;
};

inline float Clamp01(float value) { return std::clamp(value, 0.0f, 1.0f); }

inline float Lerp(float from, float to, float t) { return from + (to - from) * t; }

inline Rect Lerp(const Rect& from, const Rect& to, float t) {
    return Rect{Lerp(from.left, to.left, t), Lerp(from.top, to.top, t),
                Lerp(from.right, to.right, t), Lerp(from.bottom, to.bottom, t)};
}

// Hermite smoothstep: 0 below `edge0`, 1 above `edge1`, an eased ramp between.
inline float SmoothStep(float edge0, float edge1, float x) {
    if (edge1 <= edge0) {
        return x < edge0 ? 0.0f : 1.0f;
    }
    const float t = Clamp01((x - edge0) / (edge1 - edge0));
    return t * t * (3.0f - 2.0f * t);
}

}  // namespace di::ui
