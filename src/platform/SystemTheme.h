#pragma once

#include "ui/Theme.h"

namespace di::platform {

// The user's Windows accent colour, or `fallback` when it cannot be read.
ui::Color SystemAccent(const ui::Color& fallback);

// The theme for a request, taking the accent from Windows when the request does
// not name a hue. This is the only place the island reads a colour from the
// system, which keeps the theme maths free of Windows and testable.
ui::Theme ThemeForSystem(const ui::ThemeRequest& request);

}  // namespace di::platform
