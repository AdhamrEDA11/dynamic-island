#include "notify/SoundFiles.h"

#include <algorithm>
#include <cwctype>

namespace di::notify {
namespace {

std::wstring Lower(std::wstring text) {
    for (wchar_t& character : text) {
        character = static_cast<wchar_t>(std::towlower(character));
    }
    return text;
}

// The file name without its folder and without its extension, lowercased.
std::wstring Stem(const std::wstring& path) {
    std::size_t start = path.find_last_of(L"\\/");
    start = (start == std::wstring::npos) ? 0 : start + 1;

    std::wstring name = path.substr(start);
    const std::size_t dot = name.find_last_of(L'.');
    if (dot != std::wstring::npos) {
        name.resize(dot);
    }
    return Lower(name);
}

std::wstring Extension(const std::wstring& path) {
    const std::size_t dot = path.find_last_of(L'.');
    if (dot == std::wstring::npos) {
        return {};
    }
    return Lower(path.substr(dot));
}

const wchar_t* PrayerWord(prayer::Prayer prayer) {
    switch (prayer) {
        case prayer::Prayer::Fajr:
            return L"fajr";
        case prayer::Prayer::Sunrise:
            return L"sunrise";
        case prayer::Prayer::Dhuhr:
            return L"dhuhr";
        case prayer::Prayer::Asr:
            return L"asr";
        case prayer::Prayer::Maghrib:
            return L"maghrib";
        case prayer::Prayer::Isha:
            return L"isha";
    }
    return L"";
}

}  // namespace

bool IsSupportedSoundFile(const std::wstring& path) {
    const std::wstring extension = Extension(path);
    return extension == L".mp3" || extension == L".wav" || extension == L".m4a" ||
           extension == L".wma" || extension == L".flac" || extension == L".aac";
}

std::wstring ChooseSoundFile(const std::vector<std::wstring>& files, prayer::Prayer prayer) {
    const std::wstring word = PrayerWord(prayer);
    if (word.empty()) {
        return {};
    }

    // A file named after the prayer exactly: fajr.mp3.
    for (const std::wstring& file : files) {
        if (Stem(file) == word) {
            return file;
        }
    }

    // A file that carries the prayer's name inside a longer one: adhan-fajr.mp3.
    for (const std::wstring& file : files) {
        if (Stem(file).find(word) != std::wstring::npos) {
            return file;
        }
    }

    // One sound for every prayer is a perfectly ordinary way to set this up.
    if (files.size() == 1) {
        return files.front();
    }

    return {};
}

}  // namespace di::notify
