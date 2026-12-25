#pragma once

#include <string>
#include <vector>

#include "prayer/PrayerSchedule.h"

namespace di::notify {

// True for the file types Windows can decode for the adhan: the ones Media
// Foundation handles without anything installed.
bool IsSupportedSoundFile(const std::wstring& path);

// Picks the file to play for a prayer out of the candidates found in the sounds
// folder.
//
// The rule, in order: a file named after the prayer ("fajr.mp3", "adhan-fajr.wav"
// or "Fajr.m4a"), then any single file if the folder holds exactly one, then
// nothing. An empty result means the reminder shows without sound.
std::wstring ChooseSoundFile(const std::vector<std::wstring>& files, prayer::Prayer prayer);

}  // namespace di::notify
