#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace di::platform {

// One display, as Windows reports it.
//
// Work areas are in virtual-screen pixels, which is what window placement uses;
// the island converts its own DIP-based position with this monitor's DPI.
struct MonitorInfo {
    std::string deviceName;  // e.g. "\\.\DISPLAY1"
    int workLeft = 0;
    int workTop = 0;
    int workRight = 0;
    int workBottom = 0;
    unsigned int dpi = 96;
    bool primary = false;

    int WorkWidth() const { return workRight - workLeft; }
    int WorkHeight() const { return workBottom - workTop; }
};

// Every monitor, sorted by device name so the order is stable between runs.
std::vector<MonitorInfo> EnumerateMonitors();

// The monitor a saved position belongs to: by device name when it is still
// attached, otherwise the primary monitor. Returns -1 only when there is no
// monitor at all.
int SelectMonitorIndex(const std::vector<MonitorInfo>& monitors, std::string_view savedDeviceName);

// The monitor a window is on right now, as an index into `monitors`.
int MonitorIndexForWindow(void* windowHandle, const std::vector<MonitorInfo>& monitors);

}  // namespace di::platform
