#pragma once

#include <string>
#include <vector>

namespace di::ui {

// A straight (not premultiplied) colour. The renderer hands it to Direct2D,
// which premultiplies for the layered window, so the theme is written the way
// it reads on screen.
struct Color {
    float r = 0.0f;
    float g = 0.0f;
    float b = 0.0f;
    float a = 1.0f;
};

// Every colour the island draws with. One place to change the look.
struct Theme {
    Color surfaceTop;      // gradient start of the island body
    Color surfaceBottom;   // gradient end
    Color border;          // 1px outline around the shape
    Color rimLight;        // brighter line along the top edge
    Color shadow;          // soft drop shadow under the shape
    Color textPrimary;
    Color textSecondary;
    Color divider;         // separators between the pill's groups
    Color icon;            // the prayer icon
    Color placeholder;     // content blocks that stand in for real data
    Color placeholderStrong;
    Color track;           // unfilled progress
    Color controlFill;     // circular control backgrounds
    Color accent;          // the one coloured element: progress and status
};

// A named surface palette. The skins differ in hue and in how much of it they
// keep, so the island can be glass-dark, paper-light or anything between.
struct Skin {
    const char* key;      // stable name for the settings file
    const wchar_t* name;  // what the tray menu shows
    float hue;            // 0..360
    float saturation;     // 0..1, how much of that hue the surface keeps
};

// The skins the island ships with, in the order the menu lists them.
const std::vector<Skin>& AllSkins();

// The skin for a key, or the first one when the key is unknown.
const Skin& SkinForKey(const std::string& key);

// The accent colours offered in the panel and the menu. The first one follows
// Windows; the rest are fixed hues.
struct AccentChoice {
    const wchar_t* name;
    double hue;  // negative means the Windows accent
};

const std::vector<AccentChoice>& AllAccents();

// What the user asked for.
struct ThemeRequest {
    std::string skin = "midnight";
    bool light = false;
    // The accent, as a hue in degrees. A negative value means "use the colour
    // Windows is set to".
    double accentHue = -1.0;
};

// The theme for a request. Falls back to the system accent when the request does
// not name a hue.
Theme ThemeFor(const ThemeRequest& request);

// The look the island shipped with before themes existed.
Theme DarkTheme();

}  // namespace di::ui
