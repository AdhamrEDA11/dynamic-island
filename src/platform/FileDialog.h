#pragma once

#include <string>

#include <windows.h>

namespace di::platform {

// Asks the user for an audio file with the Windows file dialog, filtered to the
// types the adhan can actually play.
//
// Returns the chosen file's full path, or an empty string when the dialog was
// cancelled or could not be shown. `owner` keeps the dialog in front of the
// island rather than behind it.
std::wstring PickSoundFile(HWND owner);

}  // namespace di::platform
