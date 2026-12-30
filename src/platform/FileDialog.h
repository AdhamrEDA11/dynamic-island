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

enum class SaveResult { Saved, Cancelled, Failed };
SaveResult SaveCalendar(HWND owner, const std::string& calendar);
bool CopyText(HWND owner, const std::wstring& text);
std::wstring PasteLine(HWND owner, std::size_t limit);

}  // namespace di::platform
