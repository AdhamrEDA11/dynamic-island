#pragma once

namespace di::ui {

// A single animated 0..1 value, advanced from the clock rather than from a
// frame count so a dropped frame never changes how long the motion takes.
//
// Time is passed in as seconds on a monotonic clock (QueryPerformanceCounter in
// the application, plain numbers in the tests), which keeps the class free of
// any Windows dependency.
class Progress {
public:
    // How long a full open or close takes, in seconds. The panel opens a little
    // more slowly than it closes: opening is the motion the user watches.
    static constexpr double kOpenDuration = 0.22;
    static constexpr double kCloseDuration = 0.17;

    Progress() = default;
    explicit Progress(float value);

    // Starts moving towards `target` at `nowSeconds`. A target equal to the
    // current value settles immediately, so repeated calls are cheap.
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
    static float Ease(float t);

    float value_ = 0.0f;
    float target_ = 0.0f;
    float from_ = 0.0f;
    double startTime_ = 0.0;
    double duration_ = 0.0;
    bool settled_ = true;
};

}  // namespace di::ui
