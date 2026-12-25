#include "ui/Animation.h"

#include <cmath>

#include "ui/Geometry.h"

namespace di::ui {
namespace {

// Timestamps arrive as doubles, so "has the duration elapsed" has to tolerate the
// rounding in now - start, or an animation can sit a hair short of its target.
constexpr double kElapsedTolerance = 1e-9;

}  // namespace

Progress::Progress(float value) : value_(Clamp01(value)), target_(Clamp01(value)) {}

float Progress::Ease(float t) {
    // Ease-out cubic: quick to leave the pill, gentle as it settles, which is
    // what makes the growth read as physical rather than mechanical.
    const float inverse = 1.0f - Clamp01(t);
    return 1.0f - inverse * inverse * inverse;
}

void Progress::SetTarget(float target, double nowSeconds) {
    const float clamped = Clamp01(target);
    if (std::abs(clamped - target_) < 1e-4f && !settled_) {
        return;  // Already heading there.
    }

    target_ = clamped;
    from_ = value_;
    startTime_ = nowSeconds;

    if (std::abs(target_ - value_) < 1e-4f) {
        value_ = target_;
        settled_ = true;
        duration_ = 0.0;
        return;
    }

    duration_ = target_ > value_ ? kOpenDuration : kCloseDuration;
    settled_ = false;
}

float Progress::ValueAt(double nowSeconds) const {
    if (settled_) {
        return target_;
    }

    const double elapsed = nowSeconds - startTime_;
    if (elapsed <= 0.0) {
        return from_;
    }
    if (elapsed + kElapsedTolerance >= duration_) {
        return target_;
    }

    const float t = static_cast<float>(elapsed / duration_);
    return Clamp01(Lerp(from_, target_, Ease(t)));
}

void Progress::Advance(double nowSeconds) {
    if (settled_) {
        value_ = target_;
        return;
    }

    value_ = ValueAt(nowSeconds);
    if (nowSeconds - startTime_ + kElapsedTolerance >= duration_) {
        value_ = target_;
        settled_ = true;
    }
}

}  // namespace di::ui
