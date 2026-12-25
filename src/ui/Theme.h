#pragma once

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

// The look the island ships with: a dark, slightly translucent glass surface
// that reads as native next to Windows 11 surfaces.
Theme DarkTheme();

// The user's Windows accent colour, or `fallback` when it cannot be read.
Color SystemAccent(const Color& fallback);

// DarkTheme() with the accent taken from the system.
Theme ThemeForSystem();

}  // namespace di::ui
