#pragma once

namespace di::ui {

// A single animated 0..1 value, advanced from the clock rather than from a
// frame count so a dropped frame never changes how long the motion takes.
//
// The motion is a spring, not an ease: mass, stiffness and damping decide how
// fast it leaves and how gently it lands, which is what makes the island feel
// like a physical object. It is slightly underdamped, so it settles with a
// barely visible overshoot instead of stopping dead.
//
// Time is passed in as seconds on a monotonic clock (QueryPerformanceCounter in
// the application, plain numbers in the tests), which keeps the class free of
// any Windows dependency.
class Progress {
public:
    // How long the motion takes to settle, in seconds. Opening is the motion the
    // user watches, so it is a little slower than closing.
    static constexpr double kOpenDuration = 0.32;
    static constexpr double kCloseDuration = 0.26;

    // The spring. Stiffness pulls the value towards its target, damping holds it
    // back; a damping ratio just under 1 is what gives the small overshoot.
    static constexpr float kStiffness = 380.0f;
    static constexpr float kDamping = 34.0f;
    static constexpr float kMass = 1.0f;

    Progress() = default;
    explicit Progress(float value);

    // Starts moving towards `target` at `nowSeconds`. A target equal to the
    // current value settles immediately, so repeated calls are cheap. Changing
    // the target mid-flight keeps the current speed, so a reversal reads as one
    // motion rather than two.
    void SetTarget(float target, double nowSeconds);

    // The value the animation has at `nowSeconds`. Does not change any state, so
    // it can be called for several frames from one sample.
    float ValueAt(double nowSeconds) const;

    // Stores the value for `nowSeconds` in Value()/IsSettled().
    void Advance(double nowSeconds);

    float Value() const { return value_; }
    float Target() const { return target_; }
    bool IsSettled() const { return settled_; }

private:
    // Integrates the spring from its starting state for `elapsed` seconds. Fixed
    // sub-steps keep the result the same whatever the frame rate is.
    void Integrate(double elapsed, float* value, float* velocity) const;
    double SettleTime() const;

    float value_ = 0.0f;
    float target_ = 0.0f;
    float from_ = 0.0f;
    float velocity_ = 0.0f;       // current speed, in value per second
    float fromVelocity_ = 0.0f;   // the speed the current motion started with
    double startTime_ = 0.0;
    double duration_ = 0.0;
    bool settled_ = true;
};

}  // namespace di::ui
