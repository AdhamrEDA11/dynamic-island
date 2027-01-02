#include "notify/SoundFiles.h"
#include "notify/DemoSounds.h"

#include <windows.h>

#include <algorithm>
#include <cwctype>
#include <filesystem>
#include <system_error>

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

namespace {

// A file the adhan can really open right now: the right type, and still on disk.
bool PlayableFile(const std::wstring& path) {
    if (path.empty() || !IsSupportedSoundFile(path)) {
        return false;
    }
    std::error_code error;
    return std::filesystem::is_regular_file(path, error) && !error;
}

std::wstring AutomaticSound(const std::vector<std::wstring>& files,
                            const std::filesystem::path& demos) {
    // A lone personal Fajr call should never become the automatic daytime voice.
    if (files.size() == 1 && Stem(files.front()).find(L"fajr") == std::wstring::npos) {
        return files.front();
    }
    if (demos.empty()) {
        return {};
    }
    const auto path = (demos / kDefaultAdhan.file).wstring();
    return PlayableFile(path) ? path : std::wstring{};
}

}  // namespace

std::wstring FromUtf8(const std::string& text) {
    if (text.empty()) {
        return {};
    }

    const int length = static_cast<int>(text.size());
    int size = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(), length, nullptr, 0);
    UINT codePage = CP_UTF8;
    if (size <= 0) {
        // Not UTF-8: a path written by an older tool, or edited by hand. The
        // machine's own code page is the next best guess, and an empty result
        // would silently drop the user's choice.
        codePage = CP_ACP;
        size = MultiByteToWideChar(codePage, 0, text.data(), length, nullptr, 0);
    }
    if (size <= 0) {
        return {};
    }

    std::wstring wide(static_cast<std::size_t>(size), L'\0');
    if (MultiByteToWideChar(codePage, 0, text.data(), length, wide.data(), size) <= 0) {
        return {};
    }
    return wide;
}

std::string ToUtf8(const std::wstring& text) {
    if (text.empty()) {
        return {};
    }

    const int length = static_cast<int>(text.size());
    const int size = WideCharToMultiByte(CP_UTF8, 0, text.data(), length, nullptr, 0, nullptr, nullptr);
    if (size <= 0) {
        return {};
    }

    std::string utf8(static_cast<std::size_t>(size), '\0');
    if (WideCharToMultiByte(CP_UTF8, 0, text.data(), length, utf8.data(), size, nullptr, nullptr) <=
        0) {
        return {};
    }
    return utf8;
}

std::wstring ResolveSound(const std::string& choice, const std::filesystem::path& demos) {
    if (const DemoSound* demo = FindDemo(choice)) {
        return demos.empty() ? std::wstring{} : (demos / demo->file).wstring();
    }
    return choice.starts_with("demo:") ? std::wstring{} : FromUtf8(choice);
}

std::wstring ChooseSharedSound(const std::vector<std::wstring>& files, const std::wstring& shared,
                               const std::filesystem::path& demos) {
    if (PlayableFile(shared)) {
        return shared;
    }
    return AutomaticSound(files, demos);
}

std::wstring ChooseSoundFile(const std::vector<std::wstring>& files, prayer::Prayer prayer,
                             const std::wstring& chosen, const std::wstring& shared,
                             const std::filesystem::path& demos) {
    if (PlayableFile(chosen)) {
        return chosen;
    }
    // Fajr has its own words. A shared selection should only change the
    // other prayers while a dedicated dawn recording is available.
    const bool dawn = prayer == prayer::Prayer::Fajr;
    if (!dawn && PlayableFile(shared)) {
        return shared;
    }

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

    if (dawn) {
        if (!demos.empty()) {
            for (const auto* voice : {&kDefaultFajr, &kAlternateFajr}) {
                const auto path = (demos / voice->file).wstring();
                if (PlayableFile(path)) {
                    return path;
                }
            }
        }
        if (PlayableFile(shared)) {
            return shared;
        }
    }
    return AutomaticSound(files, demos);
}

}  // namespace di::notify
