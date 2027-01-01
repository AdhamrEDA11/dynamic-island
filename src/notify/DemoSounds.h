#pragma once

#include <array>
#include <filesystem>
#include <string>

namespace di::notify {

// A stored demo key follows the executable when a portable installation moves.
// Only catalog entries can resolve inside the bundled directory.
struct DemoSound {
    const char* key;
    const wchar_t* file;
    const wchar_t* title;
    const wchar_t* detail;
    unsigned seconds;
};

// Auto uses this recording only after checking personal choices and sounds/.
inline constexpr DemoSound kDefaultAdhan{
    "demo:solo-adhan", L"solo-adhan.mp3", L"Solo Adhan", L"Default", 159};

inline constexpr std::array<DemoSound, 5> kDemoSounds{{
    kDefaultAdhan,
    {"demo:aaqib-azeez", L"aaqib-azeez.mp3", L"Aaqib Azeez", L"Solo voice", 87},
    {"demo:shalqar", L"shalqar.mp3", L"Shalqar", L"Kazakhstan", 131},
    {"demo:makkah-maghrib", L"makkah-maghrib.mp3", L"Makkah", L"Maghrib", 177},
    {"demo:malmo-fajr", L"malmo-fajr.mp3", L"Besim Azemi", L"Malmö  ·  Fajr", 231},
}};

inline const DemoSound* FindDemo(const std::string& key) {
    for (const auto& demo : kDemoSounds) {
        if (key == demo.key) {
            return &demo;
        }
    }
    return nullptr;
}

std::wstring ResolveSound(const std::string& choice, const std::filesystem::path& demos);

}  // namespace di::notify
