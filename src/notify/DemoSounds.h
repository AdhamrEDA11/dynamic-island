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

// Auto keeps the dawn call separate from the shared voice.
inline constexpr DemoSound kDefaultAdhan{
    "demo:solo-adhan", L"solo-adhan.mp3", L"Solo Adhan", L"Default", 159};

inline constexpr DemoSound kDefaultFajr{
    "demo:madinah-fajr", L"madinah-fajr.mp3", L"Faisal Numan", L"Madinah  ·  Fajr default", 210};
inline constexpr DemoSound kAlternateFajr{
    "demo:malmo-fajr", L"malmo-fajr.mp3", L"Besim Azemi", L"Malmö  ·  Fajr", 231};

inline constexpr std::array<DemoSound, 6> kDemoSounds{{
    kDefaultAdhan,
    kDefaultFajr,
    {"demo:aaqib-azeez", L"aaqib-azeez.mp3", L"Aaqib Azeez", L"Solo voice", 87},
    {"demo:shalqar", L"shalqar.mp3", L"Shalqar", L"Kazakhstan", 131},
    {"demo:makkah-maghrib", L"makkah-maghrib.mp3", L"Makkah", L"Maghrib", 177},
    kAlternateFajr,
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
