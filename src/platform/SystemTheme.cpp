#include "platform/SystemTheme.h"

#include <windows.h>

namespace di::platform {
namespace {

// The accent Windows itself falls back to when the user never picked one.
constexpr ui::Color kDefaultAccent{0.31f, 0.55f, 1.0f, 1.0f};

}  // namespace

ui::Color SystemAccent(const ui::Color& fallback) {
    DWORD raw = 0;
    DWORD size = sizeof(raw);
    // Stored as 0xAABBGGRR by the personalisation page.
    if (RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\DWM", L"AccentColor",
                     RRF_RT_REG_DWORD, nullptr, &raw, &size) != ERROR_SUCCESS) {
        return fallback;
    }

    const auto channel = [](DWORD value) { return static_cast<float>(value & 0xFFu) / 255.0f; };
    const ui::Color accent{channel(raw), channel(raw >> 8), channel(raw >> 16), 1.0f};

    // A near-black or near-white accent would vanish against the surface.
    const float luminance = 0.2126f * accent.r + 0.7152f * accent.g + 0.0722f * accent.b;
    if (luminance < 0.12f || luminance > 0.94f) {
        return fallback;
    }
    return accent;
}

ui::Theme ThemeForSystem(const ui::ThemeRequest& request) {
    if (request.accentHue >= 0.0) {
        // The user picked a hue: the theme generates the accent itself.
        return ui::ThemeFor(request);
    }

    ui::Theme theme = ui::ThemeFor(request);
    const ui::Color fallback = theme.accent;
    theme.accent = di::platform::SystemAccent(fallback);
    return theme;
}

}  // namespace di::platform
