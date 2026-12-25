#pragma once

namespace di::platform {

// Switches the process to per-monitor DPI awareness v2, falling back to system
// DPI awareness on Windows versions that predate it. Must run before any window
// is created, and before the first log line, so a failure is reported by the
// caller.
bool EnablePerMonitorDpiAwareness();

// Effective DPI of the monitor the window is on; 96 when the window is unknown.
unsigned int DpiForWindow(void* windowHandle);

// Scales a value authored at 96 DPI (the baseline) to the given DPI.
int ScaleForDpi(int value, unsigned int dpi);

}  // namespace di::platform
