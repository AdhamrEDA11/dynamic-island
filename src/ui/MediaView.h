#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "media/MediaController.h"

namespace di::ui {

// One entry in the panel's session switcher.
struct SessionChip {
    std::wstring appName;
    bool playing = false;
    bool selected = false;
    std::string id;
};

// Everything the panel's media block draws, already resolved to text.
//
// The renderer never looks at a media session directly: it draws this, which the
// application and the preview tool both build from a MediaController. That is
// what lets a preview show the real thing with sample sessions in it.
struct MediaView {
    bool hasSession = false;
    std::wstring appName;
    std::wstring title;
    std::wstring subtitle;

    bool playing = false;
    bool canSeek = false;
    float progress = 0.0f;
    std::wstring elapsedText;
    std::wstring durationText;

    // Set when the app has stopped answering commands, so the panel can say so
    // instead of looking broken.
    bool unresponsive = false;

    std::string artworkKey;
    bool thumbnailPixels = false;
    const std::vector<std::uint8_t>* artworkBytes = nullptr;

    // Empty for a single session: one app needs no switcher, it just fills the
    // block.
    std::vector<SessionChip> chips;
    int hiddenSessions = 0;
    std::string nextHiddenId;
};

// How many sessions the switcher shows before it starts counting the rest.
constexpr std::size_t kVisibleChips = 3;

MediaView BuildMediaView(const media::MediaController& controller);

}  // namespace di::ui
