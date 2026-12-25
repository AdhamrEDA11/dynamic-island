#include <catch2/catch.hpp>

#include <string>
#include <vector>

#include "platform/Monitors.h"

namespace {

di::platform::MonitorInfo MakeMonitor(std::string name, int left, int top, int right, int bottom,
                                      unsigned int dpi, bool primary) {
    di::platform::MonitorInfo monitor;
    monitor.deviceName = std::move(name);
    monitor.workLeft = left;
    monitor.workTop = top;
    monitor.workRight = right;
    monitor.workBottom = bottom;
    monitor.dpi = dpi;
    monitor.primary = primary;
    return monitor;
}

}  // namespace

TEST_CASE("a saved monitor is found again by its device name", "[monitors]") {
    const std::vector<di::platform::MonitorInfo> monitors = {
        MakeMonitor("\\\\.\\DISPLAY1", 0, 0, 1920, 1040, 96, true),
        MakeMonitor("\\\\.\\DISPLAY2", 1920, 0, 4480, 1440, 144, false),
    };

    CHECK(di::platform::SelectMonitorIndex(monitors, "\\\\.\\DISPLAY2") == 1);
    CHECK(di::platform::SelectMonitorIndex(monitors, "\\\\.\\DISPLAY1") == 0);
}

TEST_CASE("a monitor that is no longer attached falls back to the primary", "[monitors]") {
    const std::vector<di::platform::MonitorInfo> monitors = {
        MakeMonitor("\\\\.\\DISPLAY1", 0, 0, 1920, 1040, 96, false),
        MakeMonitor("\\\\.\\DISPLAY3", 1920, 0, 4480, 1440, 144, true),
    };

    CHECK(di::platform::SelectMonitorIndex(monitors, "\\\\.\\DISPLAY9") == 1);
    // Nothing saved at all: still the primary.
    CHECK(di::platform::SelectMonitorIndex(monitors, "") == 1);
}

TEST_CASE("with no primary flagged the first monitor is used", "[monitors]") {
    const std::vector<di::platform::MonitorInfo> monitors = {
        MakeMonitor("\\\\.\\DISPLAY1", 0, 0, 1920, 1040, 96, false),
        MakeMonitor("\\\\.\\DISPLAY2", 1920, 0, 4480, 1440, 144, false),
    };

    CHECK(di::platform::SelectMonitorIndex(monitors, "") == 0);
}

TEST_CASE("an empty monitor list reports that there is nowhere to sit", "[monitors]") {
    const std::vector<di::platform::MonitorInfo> monitors;

    CHECK(di::platform::SelectMonitorIndex(monitors, "\\\\.\\DISPLAY1") == -1);
}

TEST_CASE("monitor work areas report their size", "[monitors]") {
    const di::platform::MonitorInfo monitor =
        MakeMonitor("\\\\.\\DISPLAY2", 1920, 0, 4480, 1440, 144, false);

    CHECK(monitor.WorkWidth() == 2560);
    CHECK(monitor.WorkHeight() == 1440);
}
