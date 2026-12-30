#include "ui/Animation.h"

#include <cmath>

#include "ui/Geometry.h"

namespace di::ui {
namespace {

// A step small enough that the spring's shape does not depend on the frame rate,
// and that no integration error builds up over a few hundred milliseconds.
constexpr double kSubStep = 1.0 / 480.0;

// Timestamps arrive as doubles, so "has it settled" has to tolerate rounding in
// now - start.
constexpr double kElapsedTolerance = 1e-9;

// A value this close to its target, moving this slowly, is home.
constexpr float kPositionEpsilon = 0.0015f;
constexpr float kVelocityEpsilon = 0.02f;

}  // namespace

Progress::Progress(float value)
    : value_(Clamp01(value)), target_(Clamp01(value)), from_(Clamp01(value)) {}

void Progress::Integrate(double elapsed, float* value, float* velocity) const {
    // A resume or blocked message pump can be hours late. The animation
    // finishes at its deadline regardless of how many frames were missed.
    if (elapsed + kElapsedTolerance >= duration_) {
        *value = target_;
        *velocity = 0.0f;
        return;
    }
    float position = from_;
    float speed = fromVelocity_;

    // Semi-implicit Euler at a fixed step: stable for these stiffnesses and the
    // same on every machine.
    double remaining = elapsed;
    while (remaining > 0.0) {
        const double step = remaining > kSubStep ? kSubStep : remaining;
        const float dt = static_cast<float>(step);
        const float force = kStiffness * (target_ - position) - kDamping * speed;
        speed += (force / kMass) * dt;
        position += speed * dt;
        remaining -= step;
    }

    *value = position;
    *velocity = speed;
}

double Progress::SettleTime() const {
    return target_ > from_ ? kOpenDuration : kCloseDuration;
}

void Progress::SetTarget(float target, double nowSeconds) {
    const float clamped = Clamp01(target);
    if (std::abs(clamped - target_) < 1e-4f && !settled_) {
        return;  // Already heading there.
    }

    // Take the value and the speed as they are now, so a change of mind halfway
    // through carries its momentum instead of restarting from a standstill.
    if (!settled_) {
        Integrate(nowSeconds - startTime_, &value_, &velocity_);
    }

    target_ = clamped;
    from_ = value_;
    fromVelocity_ = velocity_;
    startTime_ = nowSeconds;
    duration_ = SettleTime();

    if (std::abs(target_ - value_) < 1e-4f && std::abs(velocity_) < kVelocityEpsilon) {
        value_ = target_;
        velocity_ = 0.0f;
        settled_ = true;
        duration_ = 0.0;
        return;
    }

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

    float value = from_;
    float velocity = fromVelocity_;
    Integrate(elapsed, &value, &velocity);

    if (std::abs(value - target_) < kPositionEpsilon &&
        std::abs(velocity) < kVelocityEpsilon) {
        return target_;
    }

    // A spring may swing a hair past its target; it never leaves the range the
    // layout can draw, and it never goes below a closed island.
    return std::clamp(value, 0.0f, 1.04f);
}

void Progress::Advance(double nowSeconds) {
    if (settled_) {
        value_ = target_;
        return;
    }

    const double elapsed = nowSeconds - startTime_;
    float value = from_;
    float velocity = fromVelocity_;
    Integrate(elapsed, &value, &velocity);

    const bool home = std::abs(value - target_) < kPositionEpsilon &&
                      std::abs(velocity) < kVelocityEpsilon;
    if (home || elapsed + kElapsedTolerance >= duration_) {
        value_ = target_;
        velocity_ = 0.0f;
        settled_ = true;
        return;
    }

    value_ = std::clamp(value, 0.0f, 1.04f);
    velocity_ = velocity;
}

}  // namespace di::ui
