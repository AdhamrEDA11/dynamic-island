#pragma once

#include <string>

namespace di::platform {

// Full module path, including portable builds unpacked into a deep directory.
std::wstring ExecutablePath();

// Start with Windows, through the per-user Run key.
//
// This is the one piece of the application that touches the registry, because it
// is the only documented way for a normal (non-elevated) program to ask Windows
// to start it at sign-in. Everything the island itself remembers stays in the
// JSON settings file.
bool IsStartWithWindowsEnabled();

// Adds or removes the Run entry, pointing at the running executable. Returns
// false and fills `error` when the registry refuses the change.
bool SetStartWithWindowsEnabled(bool enabled, std::string* error = nullptr);

}  // namespace di::platform
