#include <catch2/catch.hpp>

#include "ui/Animation.h"

namespace {

constexpr double kStep = 0.016;  // one frame at 60 Hz

}  // namespace

TEST_CASE("a settled value stays where it is", "[animation]") {
    di::ui::Progress progress;

    CHECK(progress.Value() == Approx(0.0f));
    CHECK(progress.IsSettled());

    progress.SetTarget(0.0f, 0.0);
    CHECK(progress.IsSettled());
    CHECK(progress.ValueAt(10.0) == Approx(0.0f));
}

TEST_CASE("opening takes the documented time and ends exactly on target", "[animation]") {
    di::ui::Progress progress;
    progress.SetTarget(1.0f, 100.0);

    CHECK_FALSE(progress.IsSettled());
    CHECK(progress.ValueAt(100.0) == Approx(0.0f));

    const float halfway = progress.ValueAt(100.0 + di::ui::Progress::kOpenDuration * 0.5);
    CHECK(halfway > 0.0f);
    CHECK(halfway < 1.0f);

    // A spring arrives with a hair of overshoot rather than stopping dead, so at
    // the settle time it is at the target within a rounding of it.
    CHECK(progress.ValueAt(100.0 + di::ui::Progress::kOpenDuration) == Approx(1.0f).margin(0.01f));
    CHECK(progress.ValueAt(100.0 + di::ui::Progress::kOpenDuration + 5.0) == Approx(1.0f));

    progress.Advance(100.0 + di::ui::Progress::kOpenDuration);
    CHECK(progress.IsSettled());
    CHECK(progress.Value() == Approx(1.0f));
}

TEST_CASE("the value rises without ever going backwards", "[animation]") {
    di::ui::Progress progress;
    progress.SetTarget(1.0f, 0.0);

    float previous = 0.0f;
    for (double time = 0.0; time <= di::ui::Progress::kOpenDuration; time += kStep) {
        const float value = progress.ValueAt(time);
        CHECK(value >= previous - 1e-4f);
        // A spring may pass its target by a hair, but it stays drawable.
        CHECK(value <= 1.04f);
        previous = value;
    }
}

TEST_CASE("closing is quicker than opening", "[animation]") {
    CHECK(di::ui::Progress::kCloseDuration < di::ui::Progress::kOpenDuration);

    di::ui::Progress progress(1.0f);
    progress.SetTarget(0.0f, 0.0);
    progress.Advance(di::ui::Progress::kCloseDuration);

    CHECK(progress.IsSettled());
    CHECK(progress.Value() == Approx(0.0f));
}

TEST_CASE("reversing mid-flight turns around from where it is", "[animation]") {
    di::ui::Progress progress;
    progress.SetTarget(1.0f, 0.0);

    // A third of the way open, the pointer leaves and the island closes again.
    const double reversalTime = di::ui::Progress::kOpenDuration * 0.33;
    progress.Advance(reversalTime);
    const float partway = progress.Value();
    REQUIRE(partway > 0.05f);

    progress.SetTarget(0.0f, reversalTime);
    CHECK_FALSE(progress.IsSettled());

    // It carries its momentum for a moment before turning, which is what makes a
    // reversal read as one motion, but it never runs on to the far end.
    CHECK(progress.ValueAt(reversalTime) == Approx(partway));
    for (double time = reversalTime; time < reversalTime + di::ui::Progress::kCloseDuration; time += kStep) {
        const float value = progress.ValueAt(time);
        CHECK(value >= 0.0f);
        CHECK(value <= partway + 0.06f);
    }

    progress.Advance(reversalTime + di::ui::Progress::kCloseDuration);
    CHECK(progress.IsSettled());
    CHECK(progress.Value() == Approx(0.0f));
}

TEST_CASE("asking for the target it is already heading to changes nothing", "[animation]") {
    di::ui::Progress progress;
    progress.SetTarget(1.0f, 0.0);
    progress.Advance(di::ui::Progress::kOpenDuration * 0.5);

    const float before = progress.Value();
    progress.SetTarget(1.0f, di::ui::Progress::kOpenDuration * 0.5);

    CHECK(progress.ValueAt(di::ui::Progress::kOpenDuration * 0.5) == Approx(before));
    CHECK(progress.Target() == Approx(1.0f));
}

TEST_CASE("targets outside 0..1 are clamped", "[animation]") {
    di::ui::Progress progress;

    progress.SetTarget(5.0f, 0.0);
    CHECK(progress.Target() == Approx(1.0f));
    progress.Advance(di::ui::Progress::kOpenDuration);
    CHECK(progress.Value() == Approx(1.0f));

    progress.SetTarget(-2.0f, 10.0);
    CHECK(progress.Target() == Approx(0.0f));
    progress.Advance(10.0 + di::ui::Progress::kCloseDuration);
    CHECK(progress.Value() == Approx(0.0f));
}

TEST_CASE("the motion is a spring, not an ease", "[animation]") {
    di::ui::Progress progress;
    progress.SetTarget(1.0f, 0.0);

    // It passes the target, by a little: an ease-out cubic would stop exactly on
    // it and never cross.
    float highest = 0.0f;
    bool crossed = false;
    for (double time = 0.0; time < di::ui::Progress::kOpenDuration; time += kStep) {
        const float value = progress.ValueAt(time);
        highest = std::max(highest, value);
        if (value > 1.0f) {
            crossed = true;
        }
    }
    CHECK(crossed);
    CHECK(highest > 1.0f);
    CHECK(highest < 1.04f);  // a hint of overshoot, not a bounce

    // And it is moving fastest at the start, the way a spring leaves.
    const float early = progress.ValueAt(di::ui::Progress::kOpenDuration * 0.15f);
    const float late = progress.ValueAt(di::ui::Progress::kOpenDuration * 0.85f) -
                       progress.ValueAt(di::ui::Progress::kOpenDuration * 0.75f);
    CHECK(early > 0.1f);
    CHECK(early > late);

    // The documented durations are the ones the island uses.
    CHECK(di::ui::Progress::kOpenDuration >= 0.26);
    CHECK(di::ui::Progress::kOpenDuration <= 0.32);
    CHECK(di::ui::Progress::kCloseDuration <= di::ui::Progress::kOpenDuration);
}

TEST_CASE("an animation is already settled when the computer wakes", "[animation]") {
    di::ui::Progress progress;
    progress.SetTarget(1.0f, 0.0);
    constexpr double overnight = 8 * 3600.0;
    CHECK(progress.ValueAt(overnight) == Approx(1.0f));
    progress.SetTarget(0.0f, overnight);
    CHECK(progress.Value() == Approx(1.0f));
    progress.Advance(overnight * 2.0);
    CHECK(progress.IsSettled());
    CHECK(progress.Value() == Approx(0.0f));
}
