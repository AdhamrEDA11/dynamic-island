#include "platform/Monitors.h"

#include <windows.h>
#include <shellscalingapi.h>

#include <algorithm>
#include <vector>

namespace di::platform {
namespace {

std::string ToUtf8(const wchar_t* text) {
    if (text == nullptr || text[0] == L'\0') {
        return {};
    }

    const int length = WideCharToMultiByte(CP_UTF8, 0, text, -1, nullptr, 0, nullptr, nullptr);
    if (length <= 1) {
        return {};
    }

    std::string converted(static_cast<size_t>(length - 1), '\0');
    WideCharToMultiByte(CP_UTF8, 0, text, -1, converted.data(), length, nullptr, nullptr);
    return converted;
}

unsigned int EffectiveDpi(HMONITOR monitor) {
    // GetDpiForMonitor reports the effective DPI, which is what the island has to
    // draw at: it follows the scale the user picked for that display.
    UINT dpiX = 96;
    UINT dpiY = 96;
    if (SUCCEEDED(GetDpiForMonitor(monitor, MDT_EFFECTIVE_DPI, &dpiX, &dpiY)) && dpiX >= 48) {
        return dpiX;
    }
    return 96;
}

BOOL CALLBACK CollectMonitor(HMONITOR handle, HDC, LPRECT, LPARAM context) {
    auto* monitors = reinterpret_cast<std::vector<MonitorInfo>*>(context);
    if (monitors == nullptr) {
        return TRUE;
    }

    MONITORINFOEXW info{};
    info.cbSize = sizeof(info);
    if (GetMonitorInfoW(handle, reinterpret_cast<MONITORINFO*>(&info)) == FALSE) {
        return TRUE;
    }

    MonitorInfo monitor;
    monitor.deviceName = ToUtf8(info.szDevice);
    monitor.workLeft = info.rcWork.left;
    monitor.workTop = info.rcWork.top;
    monitor.workRight = info.rcWork.right;
    monitor.workBottom = info.rcWork.bottom;
    monitor.dpi = EffectiveDpi(handle);
    monitor.primary = (info.dwFlags & MONITORINFOF_PRIMARY) != 0;

    monitors->push_back(monitor);
    return TRUE;
}

}  // namespace

std::vector<MonitorInfo> EnumerateMonitors() {
    std::vector<MonitorInfo> monitors;
    EnumDisplayMonitors(nullptr, nullptr, &CollectMonitor, reinterpret_cast<LPARAM>(&monitors));

    // A stable order keeps the saved monitor name meaningful and makes the logs
    // comparable between runs.
    std::sort(monitors.begin(), monitors.end(),
              [](const MonitorInfo& a, const MonitorInfo& b) { return a.deviceName < b.deviceName; });

    return monitors;
}

int SelectMonitorIndex(const std::vector<MonitorInfo>& monitors, std::string_view savedDeviceName) {
    if (monitors.empty()) {
        return -1;
    }

    if (!savedDeviceName.empty()) {
        for (size_t i = 0; i < monitors.size(); ++i) {
            if (monitors[i].deviceName == savedDeviceName) {
                return static_cast<int>(i);
            }
        }
    }

    for (size_t i = 0; i < monitors.size(); ++i) {
        if (monitors[i].primary) {
            return static_cast<int>(i);
        }
    }

    return 0;
}

int MonitorIndexForWindow(void* windowHandle, const std::vector<MonitorInfo>& monitors) {
    if (windowHandle == nullptr || monitors.empty()) {
        return monitors.empty() ? -1 : 0;
    }

    const HMONITOR current =
        MonitorFromWindow(static_cast<HWND>(windowHandle), MONITOR_DEFAULTTONEAREST);
    if (current == nullptr) {
        return SelectMonitorIndex(monitors, std::string_view{});
    }

    // Match by device name: the handle itself is not part of MonitorInfo.
    MONITORINFOEXW info{};
    info.cbSize = sizeof(info);
    if (GetMonitorInfoW(current, reinterpret_cast<MONITORINFO*>(&info)) == FALSE) {
        return SelectMonitorIndex(monitors, std::string_view{});
    }

    const std::string name = ToUtf8(info.szDevice);
    for (size_t i = 0; i < monitors.size(); ++i) {
        if (monitors[i].deviceName == name) {
            return static_cast<int>(i);
        }
    }

    // A monitor Windows knows about but the cached list does not: fall back to
    // the primary rather than leaving the island without a home.
    return SelectMonitorIndex(monitors, std::string_view{});
}

}  // namespace di::platform
