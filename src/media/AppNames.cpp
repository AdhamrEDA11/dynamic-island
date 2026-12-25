#include "media/AppNames.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstddef>
#include <cwctype>
#include <utility>

namespace di::media {
namespace {

struct KnownApp {
    const char* needle;  // matched anywhere in the lowercased id
    const wchar_t* name;
};

// The players a desktop actually runs. Order does not matter: the first match
// wins, and the needles are specific enough not to collide.
constexpr std::array<KnownApp, 20> kKnownApps{{
    {"spotify", L"Spotify"},
    {"msedge", L"Microsoft Edge"},
    {"microsoftedge", L"Microsoft Edge"},
    {"chrome", L"Google Chrome"},
    {"firefox", L"Firefox"},
    {"opera", L"Opera"},
    {"brave", L"Brave"},
    {"vivaldi", L"Vivaldi"},
    {"zunemusic", L"Media Player"},
    {"groove", L"Media Player"},
    {"wmplayer", L"Windows Media Player"},
    {"musicbee", L"MusicBee"},
    {"foobar", L"foobar2000"},
    {"aimp", L"AIMP"},
    {"potplayer", L"PotPlayer"},
    {"itunes", L"iTunes"},
    {"tidal", L"TIDAL"},
    {"deezer", L"Deezer"},
    {"plex", L"Plex"},
    {"vlc", L"VLC"},
}};

std::string Lower(std::string_view text) {
    std::string lowered(text);
    for (char& character : lowered) {
        character = static_cast<char>(std::tolower(static_cast<unsigned char>(character)));
    }
    return lowered;
}

std::wstring Widen(std::string_view text) {
    // User model ids are ASCII in practice; anything else is passed through
    // byte by byte rather than dropped, so a name is still better than nothing.
    std::wstring wide;
    wide.reserve(text.size());
    for (const char character : text) {
        wide.push_back(static_cast<wchar_t>(static_cast<unsigned char>(character)));
    }
    return wide;
}

// "ZuneMusic" -> "Zune Music": an identifier reads as words once the humps are
// separated.
std::wstring SplitCamelCase(const std::wstring& text) {
    std::wstring spaced;
    spaced.reserve(text.size() + 4);
    for (std::size_t i = 0; i < text.size(); ++i) {
        const wchar_t character = text[i];
        const bool hump = i > 0 && std::iswupper(character) != 0 &&
                          std::iswlower(text[i - 1]) != 0;
        if (hump) {
            spaced.push_back(L' ');
        }
        spaced.push_back(character);
    }
    return spaced;
}

std::wstring Tidy(std::wstring text) {
    for (wchar_t& character : text) {
        if (character == L'_' || character == L'-' || character == L'.') {
            character = L' ';
        }
    }

    // Collapse runs of spaces and trim the ends.
    std::wstring tidied;
    tidied.reserve(text.size());
    for (const wchar_t character : text) {
        if (character == L' ' && (tidied.empty() || tidied.back() == L' ')) {
            continue;
        }
        tidied.push_back(character);
    }
    while (!tidied.empty() && tidied.back() == L' ') {
        tidied.pop_back();
    }
    return tidied;
}

}  // namespace

std::wstring FriendlyAppName(std::string_view userModelId) {
    if (userModelId.empty()) {
        return L"Media";
    }

    const std::string lowered = Lower(userModelId);
    for (const KnownApp& app : kKnownApps) {
        if (lowered.find(app.needle) != std::string::npos) {
            return app.name;
        }
    }

    // Unknown app: keep the part that names the product. A packaged app's id is
    // "Publisher.Product_hash!Publisher.Product", a desktop app's is a path to
    // the executable.
    std::string_view identifier = userModelId;
    const std::size_t bang = identifier.find('!');
    if (bang != std::string_view::npos && bang + 1 < identifier.size()) {
        identifier = identifier.substr(bang + 1);
    }

    // An executable path: keep the file name only.
    const std::size_t slash = identifier.find_last_of("\\/");
    if (slash != std::string_view::npos && slash + 1 < identifier.size()) {
        identifier = identifier.substr(slash + 1);
    }

    std::string name(identifier);
    const std::string loweredName = Lower(name);
    if (loweredName.size() > 4 && loweredName.compare(loweredName.size() - 4, 4, ".exe") == 0) {
        name.resize(name.size() - 4);
    }

    // "Publisher.Product" -> "Product".
    const std::size_t dot = name.find_last_of('.');
    if (dot != std::string::npos && dot + 1 < name.size()) {
        name = name.substr(dot + 1);
    }

    std::wstring friendly = Tidy(SplitCamelCase(Widen(name)));
    return friendly.empty() ? std::wstring(L"Media") : friendly;
}

}  // namespace di::media
