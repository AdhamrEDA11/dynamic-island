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

// The All prayers preview may only play a file shared across prayers.
std::wstring ChooseSharedSound(const std::vector<std::wstring>& files, const std::wstring& shared,
                               const std::filesystem::path& demos = {});

// Picks the file to play for a prayer out of the candidates found in the sounds
// folder, or one of the files the user chose in the settings screen.
//
// The rule, in order: the file chosen for this prayer, then the file chosen for
// every prayer, each while it is still there, then a file named after the prayer
// ("fajr.mp3", "adhan-fajr.wav" or "Fajr.m4a"), then any single file if the
// folder holds exactly one, then the packaged default in demos. An empty result
// means no recording was available.
std::wstring ChooseSoundFile(const std::vector<std::wstring>& files, prayer::Prayer prayer,
                             const std::wstring& chosen = {},
                             const std::wstring& shared = {},
                             const std::filesystem::path& demos = {});

}  // namespace di::notify
