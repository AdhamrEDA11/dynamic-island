#include <catch2/catch.hpp>

#include <cmath>

#include "config/Settings.h"
#include "ui/Layout.h"

namespace {

di::ui::Metrics DefaultMetrics() { return di::ui::MetricsFromSettings(di::config::Defaults()); }

}  // namespace

TEST_CASE("large dashboards fit very short or narrow work areas at high DPI", "[layout]") {
    CHECK(di::ui::FitDpi(192, 404, 488, 1920, 1040) == 192);
    CHECK(di::ui::FitDpi(192, 404, 488, 1366, 720) == 141);
    CHECK(di::ui::FitDpi(192, 384, 310, 640, 900) == 160);
    CHECK(di::ui::FitDpi(144, 224, 40, 640, 320) == 144);
}

TEST_CASE("scaled frames fit one two-MiB bitmap including the shadow", "[layout][memory]") {
    using namespace di::ui;
    CHECK(FitWindowDpi(192, 268, 84, 22, 3840, 2160) == 192);
    CHECK(FitWindowDpi(168, 448, 362, 22, 3840, 2160) == 168);
    CHECK(FitWindowDpi(144, 448, 362, 22, 404, 318) == 96);
    auto metrics = DefaultMetrics();
    for (const float height : {318.f, 364.f, 382.f, 488.f, 534.f, 1600.f}) {
        metrics.expandedHeight = height;
        if (height == 1600.f) metrics.expandedWidth = 2048;
        for (unsigned requested : {96u, 120u, 144u, 168u, 192u, 240u, 384u}) {
            for (int tick = 0; tick <= 20; ++tick) {
                const float progress = static_cast<float>(tick) / 20;
                const auto w = WindowDipWidth(metrics, progress);
                const auto h = WindowDipHeight(metrics, progress);
                const auto dpi = FitWindowDpi(requested, w, h, metrics.shadowPadding, 7680, 4320);
                const auto pixels = [w, h](unsigned d) {
                    const float scale = static_cast<float>(d) / 96;
                    return std::lround(w * scale) * std::lround(h * scale);
                };
                CAPTURE(requested, w, h, dpi);
                CHECK(dpi > 0);
                CHECK(dpi <= requested);
                CHECK(pixels(dpi) <= kSurfacePixels);
                if (dpi < requested) CHECK(pixels(dpi + 1) > kSurfacePixels);
            }
        }
    }
}

TEST_CASE("the collapsed island is the pill from the reference design", "[layout]") {
    const di::ui::Metrics metrics = DefaultMetrics();
    const di::ui::IslandLayout layout = di::ui::ComputeIslandLayout(metrics, 0.0f);

    CHECK(layout.shape.Width() == Approx(metrics.collapsedWidth));
    CHECK(layout.shape.Height() == Approx(metrics.collapsedHeight));
    // A capsule: the corner radius is half the height, so the ends are round.
    CHECK(layout.cornerRadius == Approx(metrics.collapsedHeight * 0.5f));
    // Wide relative to its height, the way the reference pill is.
    CHECK(layout.shape.Width() / layout.shape.Height() > 5.0f);

    CHECK(layout.collapsedContent == Approx(1.0f));
    CHECK(layout.expandedContent == Approx(0.0f));
}

TEST_CASE("the expanded island is the rounded panel", "[layout]") {
    const di::ui::Metrics metrics = DefaultMetrics();
    const di::ui::IslandLayout layout = di::ui::ComputeIslandLayout(metrics, 1.0f);

    CHECK(layout.shape.Width() == Approx(metrics.expandedWidth));
    CHECK(layout.shape.Height() == Approx(metrics.expandedHeight));
    CHECK(layout.cornerRadius == Approx(metrics.expandedRadius));

    CHECK(layout.expandedContent == Approx(1.0f));
    CHECK(layout.collapsedContent == Approx(0.0f));
}

TEST_CASE("the shape grows steadily through the animation", "[layout]") {
    const di::ui::Metrics metrics = DefaultMetrics();

    const di::ui::IslandLayout start = di::ui::ComputeIslandLayout(metrics, 0.0f);
    const di::ui::IslandLayout quarter = di::ui::ComputeIslandLayout(metrics, 0.25f);
    const di::ui::IslandLayout half = di::ui::ComputeIslandLayout(metrics, 0.5f);
    const di::ui::IslandLayout end = di::ui::ComputeIslandLayout(metrics, 1.0f);

    CHECK(quarter.shape.Width() > start.shape.Width());
    CHECK(half.shape.Width() > quarter.shape.Width());
    CHECK(end.shape.Width() > half.shape.Width());

    CHECK(quarter.shape.Height() > start.shape.Height());
    CHECK(half.shape.Height() > quarter.shape.Height());
    CHECK(end.shape.Height() > half.shape.Height());

    // The radius travels from the capsule to the panel's rounding, never past
    // either end.
    CHECK(half.cornerRadius > start.cornerRadius);
    CHECK(half.cornerRadius < end.cornerRadius);
}

TEST_CASE("content fades instead of popping", "[layout]") {
    const di::ui::Metrics metrics = DefaultMetrics();

    // The panel's content is invisible while the island is still pill-sized.
    CHECK(di::ui::ComputeIslandLayout(metrics, 0.2f).expandedContent == Approx(0.0f));
    // And the pill's own content is gone once the panel has taken over.
    CHECK(di::ui::ComputeIslandLayout(metrics, 0.9f).collapsedContent == Approx(0.0f));

    const di::ui::IslandLayout halfway = di::ui::ComputeIslandLayout(metrics, 0.7f);
    CHECK(halfway.expandedContent > 0.0f);
    CHECK(halfway.expandedContent < 1.0f);
}

TEST_CASE("the island is never empty in the middle of the animation", "[layout]") {
    const di::ui::Metrics metrics = DefaultMetrics();

    // One set of content hands over to the other, so no frame of the animation
    // shows a blank surface.
    for (int step = 0; step <= 100; ++step) {
        const float progress = static_cast<float>(step) / 100.0f;
        const di::ui::IslandLayout layout = di::ui::ComputeIslandLayout(metrics, progress);
        CHECK(layout.collapsedContent + layout.expandedContent > 0.0f);
    }
}

TEST_CASE("the animation is clamped to its two ends", "[layout]") {
    const di::ui::Metrics metrics = DefaultMetrics();

    const di::ui::IslandLayout below = di::ui::ComputeIslandLayout(metrics, -3.0f);
    const di::ui::IslandLayout above = di::ui::ComputeIslandLayout(metrics, 4.0f);

    CHECK(below.progress == Approx(0.0f));
    CHECK(below.shape.Width() == Approx(metrics.collapsedWidth));
    CHECK(above.progress == Approx(1.0f));
    CHECK(above.shape.Width() == Approx(metrics.expandedWidth));
}

TEST_CASE("the window is larger than the shape to leave room for the shadow", "[layout]") {
    const di::ui::Metrics metrics = DefaultMetrics();

    for (const float progress : {0.0f, 0.4f, 1.0f}) {
        const di::ui::IslandLayout layout = di::ui::ComputeIslandLayout(metrics, progress);
        const float windowWidth = di::ui::WindowDipWidth(metrics, progress);
        const float windowHeight = di::ui::WindowDipHeight(metrics, progress);

        CHECK(windowWidth == Approx(layout.shape.Width() + 2.0f * metrics.shadowPadding));
        CHECK(windowHeight == Approx(layout.shape.Height() + 2.0f * metrics.shadowPadding));
        // The shape sits inside the window, not at its edge.
        CHECK(layout.shape.left == Approx(metrics.shadowPadding));
        CHECK(layout.shape.top == Approx(metrics.shadowPadding));
        CHECK(windowWidth - layout.shape.right == Approx(metrics.shadowPadding));
        CHECK(windowHeight - layout.shape.bottom == Approx(metrics.shadowPadding));
    }
}

TEST_CASE("nonsense sizes in the settings file fall back to the defaults", "[layout]") {
    di::config::Settings settings = di::config::Defaults();
    settings.window.collapsedWidth = 0;
    settings.window.collapsedHeight = -20;
    settings.window.expandedWidth = 10;
    settings.window.expandedHeight = 10;

    const di::ui::Metrics metrics = di::ui::MetricsFromSettings(settings);
    const di::ui::Metrics defaults = DefaultMetrics();

    CHECK(metrics.collapsedWidth == Approx(defaults.collapsedWidth));
    CHECK(metrics.collapsedHeight == Approx(defaults.collapsedHeight));
    // A panel smaller than the pill would make the animation run backwards.
    CHECK(metrics.expandedWidth >= metrics.collapsedWidth);
    CHECK(metrics.expandedHeight >= metrics.collapsedHeight);
}

TEST_CASE("sensible sizes in the settings file are used as written", "[layout]") {
    di::config::Settings settings = di::config::Defaults();
    settings.window.collapsedWidth = 260;
    settings.window.collapsedHeight = 44;
    settings.window.expandedWidth = 420;
    settings.window.expandedHeight = 260;

    const di::ui::Metrics metrics = di::ui::MetricsFromSettings(settings);

    CHECK(metrics.collapsedWidth == Approx(260.0f));
    CHECK(metrics.collapsedHeight == Approx(44.0f));
    CHECK(metrics.expandedWidth == Approx(420.0f));
    CHECK(metrics.expandedHeight == Approx(260.0f));
}

TEST_CASE("a fresh island starts centred at the top of the work area", "[placement]") {
    const di::ui::Metrics metrics = DefaultMetrics();

    const di::ui::Placement placement = di::ui::DefaultPlacement(metrics, 1920, 1040);

    CHECK(placement.centerX == 960);
    CHECK(placement.top == static_cast<int>(metrics.topMargin));
}

TEST_CASE("the placement keeps the expanded panel on the monitor", "[placement]") {
    const di::ui::Metrics metrics = DefaultMetrics();
    const int workWidth = 1920;
    const int workHeight = 1040;

    SECTION("dragged hard to the left") {
        const di::ui::Placement clamped =
            di::ui::ClampPlacement(di::ui::Placement{0, 300}, metrics, workWidth, workHeight);
        CHECK(clamped.centerX == static_cast<int>(metrics.expandedWidth * 0.5f));
    }

    SECTION("dragged hard to the right") {
        const di::ui::Placement clamped =
            di::ui::ClampPlacement(di::ui::Placement{5000, 0}, metrics, workWidth, workHeight);
        CHECK(clamped.centerX == workWidth - static_cast<int>(metrics.expandedWidth * 0.5f));
    }

    SECTION("dragged off the bottom") {
        const di::ui::Placement clamped =
            di::ui::ClampPlacement(di::ui::Placement{960, 5000}, metrics, workWidth, workHeight);
        CHECK(clamped.top == workHeight - static_cast<int>(metrics.expandedHeight));
    }

    SECTION("dragged above the top") {
        const di::ui::Placement clamped =
            di::ui::ClampPlacement(di::ui::Placement{960, -200}, metrics, workWidth, workHeight);
        CHECK(clamped.top == 0);
    }

    SECTION("a position that already fits is left alone") {
        const di::ui::Placement asked{700, 40};
        CHECK(di::ui::ClampPlacement(asked, metrics, workWidth, workHeight) == asked);
    }
}

TEST_CASE("a work area narrower than the panel still places the island", "[placement]") {
    const di::ui::Metrics metrics = DefaultMetrics();
    const int workWidth = static_cast<int>(metrics.expandedWidth) - 40;

    const di::ui::Placement clamped =
        di::ui::ClampPlacement(di::ui::Placement{10, 0}, metrics, workWidth, 200);

    CHECK(clamped.centerX == workWidth / 2);
    CHECK(clamped.top == 0);
}
