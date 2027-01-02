#pragma once

#include <filesystem>
#include <string>
#include <vector>

#include "prayer/PrayerSchedule.h"

namespace di::notify {

// True for the file types Windows can decode for the adhan: the ones Media
// Foundation handles without anything installed.
bool IsSupportedSoundFile(const std::wstring& path);

// A path as the settings file holds it, widened for Windows. Empty stays empty.
// Text that is not valid UTF-8 falls back to the machine's own code page rather
// than being dropped, so a hand-edited file with an odd path still plays.
std::wstring FromUtf8(const std::string& text);

// The other direction, for storing a path the file dialog handed back.
std::string ToUtf8(const std::wstring& text);

// The shared voice preview may only play a file shared across prayers.
std::wstring ChooseSharedSound(const std::vector<std::wstring>& files, const std::wstring& shared,
                               const std::filesystem::path& demos = {});

// Picks the file to play for a prayer out of the candidates found in the sounds
// folder, or one of the files the user chose in the settings screen.
//
// Explicit per-prayer assignments win. Fajr then uses a named local file,
// the Madinah call or the Malmö call before falling back to shared audio.
// Other prayers use the shared selection before matching local names.
// The general fallback is one non-Fajr file or the bundled Solo Adhan.
std::wstring ChooseSoundFile(const std::vector<std::wstring>& files, prayer::Prayer prayer,
                             const std::wstring& chosen = {},
                             const std::wstring& shared = {},
                             const std::filesystem::path& demos = {});

}  // namespace di::notify
