#include "ui/Theme.h"

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace di::ui {
namespace {

constexpr float kDefaultAccentHue = 218.0f;

float HueToChannel(float p, float q, float t) {
    if (t < 0.0f) {
        t += 1.0f;
    }
    if (t > 1.0f) {
        t -= 1.0f;
    }
    if (t < 1.0f / 6.0f) {
        return p + (q - p) * 6.0f * t;
    }
    if (t < 0.5f) {
        return q;
    }
    if (t < 2.0f / 3.0f) {
        return p + (q - p) * (2.0f / 3.0f - t) * 6.0f;
    }
    return p;
}

// Hue in degrees, saturation and lightness in 0..1.
Color FromHsl(float hue, float saturation, float lightness, float alpha = 1.0f) {
    const float h = std::fmod(std::fmod(hue, 360.0f) + 360.0f, 360.0f) / 360.0f;
    const float s = std::clamp(saturation, 0.0f, 1.0f);
    const float l = std::clamp(lightness, 0.0f, 1.0f);

    if (s <= 0.0f) {
        return Color{l, l, l, alpha};
    }

    const float q = l < 0.5f ? l * (1.0f + s) : l + s - l * s;
    const float p = 2.0f * l - q;
    return Color{HueToChannel(p, q, h + 1.0f / 3.0f), HueToChannel(p, q, h),
                 HueToChannel(p, q, h - 1.0f / 3.0f), alpha};
}

Color WithAlpha(Color color, float alpha) {
    color.a = alpha;
    return color;
}

}  // namespace

const std::vector<Skin>& AllSkins() {
    static const std::vector<Skin> skins{
        {"midnight", L"Midnight", 220.0f, 0.42f},
        {"graphite", L"Graphite", 220.0f, 0.05f},
        {"ocean", L"Ocean", 194.0f, 0.55f},
        {"plum", L"Plum", 285.0f, 0.40f},
        {"ember", L"Ember", 22.0f, 0.45f},
    };
    return skins;
}

const Skin& SkinForKey(const std::string& key) {
    for (const Skin& skin : AllSkins()) {
        if (key == skin.key) {
            return skin;
        }
    }
    return AllSkins().front();
}

const std::vector<AccentChoice>& AllAccents() {
    static const std::vector<AccentChoice> accents{
        {L"System accent", -1.0}, {L"Blue", 218.0}, {L"Teal", 185.0},
        {L"Green", 140.0},        {L"Amber", 40.0}, {L"Rose", 335.0},
    };
    return accents;
}

Theme ThemeFor(const ThemeRequest& request) {
    const Skin& skin = SkinForKey(request.skin);
    Theme theme{};

    if (request.light) {
        // Paper: a very light surface with the skin's hue still in it, dark text,
        // and a shadow heavy enough to lift the island off a bright wallpaper.
        theme.surfaceTop = WithAlpha(FromHsl(skin.hue, skin.saturation * 0.16f, 0.99f), 0.96f);
        theme.surfaceBottom = WithAlpha(FromHsl(skin.hue, skin.saturation * 0.22f, 0.93f), 0.96f);
        theme.border = Color{0.0f, 0.0f, 0.0f, 0.10f};
        theme.rimLight = Color{1.0f, 1.0f, 1.0f, 0.65f};
        theme.shadow = Color{0.0f, 0.0f, 0.0f, 0.28f};
        theme.textPrimary = FromHsl(skin.hue, 0.18f, 0.13f, 0.95f);
        theme.textSecondary = FromHsl(skin.hue, 0.14f, 0.42f, 0.92f);
        theme.divider = Color{0.0f, 0.0f, 0.0f, 0.12f};
        theme.icon = FromHsl(skin.hue, 0.18f, 0.22f, 0.92f);
        theme.placeholder = Color{0.0f, 0.0f, 0.0f, 0.07f};
        theme.placeholderStrong = Color{0.0f, 0.0f, 0.0f, 0.12f};
        theme.track = Color{0.0f, 0.0f, 0.0f, 0.10f};
        theme.controlFill = Color{0.0f, 0.0f, 0.0f, 0.05f};
    } else {
        // Glass: a dark surface that keeps the skin's hue in its highlights.
        theme.surfaceTop = WithAlpha(FromHsl(skin.hue, skin.saturation * 0.34f, 0.13f), 0.95f);
        theme.surfaceBottom = WithAlpha(FromHsl(skin.hue, skin.saturation * 0.34f, 0.055f), 0.95f);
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
    }

    // The accent is the one saturated colour on the island, so it is generated
    // from the hue the user picked rather than mixed into the surface.
    const float accentHue = request.accentHue < 0.0 ? kDefaultAccentHue
                                                    : static_cast<float>(request.accentHue);
    theme.accent = request.light ? FromHsl(accentHue, 0.76f, 0.45f)
                                 : FromHsl(accentHue, 0.72f, 0.60f);
    return theme;
}

Theme DarkTheme() { return ThemeFor(ThemeRequest{}); }

}  // namespace di::ui
