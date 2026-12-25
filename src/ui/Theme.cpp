#include "ui/Theme.h"

#include <windows.h>

namespace di::ui {
namespace {

// The accent Windows itself falls back to when the user never picked one.
constexpr Color kDefaultAccent{0.31f, 0.55f, 1.0f, 1.0f};

}  // namespace

Theme DarkTheme() {
    Theme theme{};
    theme.surfaceTop = Color{0.098f, 0.110f, 0.141f, 0.95f};
    theme.surfaceBottom = Color{0.039f, 0.047f, 0.067f, 0.95f};
    theme.border = Color{1.0f, 1.0f, 1.0f, 0.085f};
    theme.rimLight = Color{1.0f, 1.0f, 1.0f, 0.14f};
    theme.shadow = Color{0.0f, 0.0f, 0.0f, 0.42f};
    theme.textPrimary = Color{0.960f, 0.969f, 0.980f, 0.95f};
    theme.textSecondary = Color{0.659f, 0.690f, 0.745f, 0.90f};
    theme.divider = Color{1.0f, 1.0f, 1.0f, 0.22f};
    theme.icon = Color{0.910f, 0.929f, 0.960f, 0.92f};
    theme.placeholder = Color{1.0f, 1.0f, 1.0f, 0.10f};
    theme.placeholderStrong = Color{1.0f, 1.0f, 1.0f, 0.17f};
    theme.track = Color{1.0f, 1.0f, 1.0f, 0.14f};
    theme.controlFill = Color{1.0f, 1.0f, 1.0f, 0.075f};
    theme.accent = kDefaultAccent;
    return theme;
}

Color SystemAccent(const Color& fallback) {
    DWORD raw = 0;
    DWORD size = sizeof(raw);
    // Stored as 0xAABBGGRR by the personalisation page.
    if (RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\DWM", L"AccentColor",
                     RRF_RT_REG_DWORD, nullptr, &raw, &size) != ERROR_SUCCESS) {
        return fallback;
    }

    const auto channel = [](DWORD value) { return static_cast<float>(value & 0xFFu) / 255.0f; };
    const Color accent{channel(raw), channel(raw >> 8), channel(raw >> 16), 1.0f};

    // A near-black or near-white accent would vanish against the surface.
    const float luminance = 0.2126f * accent.r + 0.7152f * accent.g + 0.0722f * accent.b;
    if (luminance < 0.12f || luminance > 0.94f) {
        return fallback;
    }
    return accent;
}

Theme ThemeForSystem() {
    Theme theme = DarkTheme();
    theme.accent = SystemAccent(theme.accent);
    return theme;
}

}  // namespace di::ui
