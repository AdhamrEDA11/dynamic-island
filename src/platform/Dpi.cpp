#include "platform/Dpi.h"

#include <windows.h>

// Older SDK headers do not declare the v2 context even though Windows 10 1703
// and newer understand it, so fall back to its documented handle value.
#ifndef DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2
#define DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2 ((DPI_AWARENESS_CONTEXT)-4)
#endif

namespace di::platform {
namespace {

constexpr unsigned int kBaselineDpi = 96;

}  // namespace

bool EnablePerMonitorDpiAwareness() {
    // Present since Windows 10 1607; the project targets 2004 or newer.
    if (SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2) != FALSE) {
        return true;
    }

    // Older builds only understand the system-wide flag.
    return SetProcessDPIAware() != FALSE;
}

unsigned int DpiForWindow(void* windowHandle) {
    if (windowHandle == nullptr) {
        return kBaselineDpi;
    }

    const UINT dpi = GetDpiForWindow(static_cast<HWND>(windowHandle));
    return dpi == 0 ? kBaselineDpi : dpi;
}

int ScaleForDpi(int value, unsigned int dpi) {
    if (dpi == 0) {
        dpi = kBaselineDpi;
    }
    return static_cast<int>(static_cast<long long>(value) * dpi / kBaselineDpi);
}

}  // namespace di::platform
