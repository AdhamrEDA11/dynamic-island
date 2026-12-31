#pragma once

#include <cstdint>
#include <optional>
#include <string>

namespace di::media {

// What a player reports for its playback state, in the order the system media
// transport controls report it.
enum class PlaybackState {
    Closed,   // the session is going away
    Stopped,
    Playing,
    Paused,
};

// The part of a session that only some apps publish. A browser tab or a video
// player often has no timeline at all, which is why `present` exists rather than
// a zero length standing in for "unknown".
struct Timeline {
    bool present = false;
    double positionSeconds = 0.0;
    double durationSeconds = 0.0;
    std::int64_t startTicks = 0;
    bool positionEnabled = true;

    // WinRT uses absolute 100 ns ticks. The panel always starts at zero.
    static Timeline FromTicks(std::int64_t start, std::int64_t end, std::int64_t position,
                              bool enabled);
    std::optional<std::int64_t> SeekTicks(double seconds) const;

    // A seek needs a timeline with a real length; a live stream reports a
    // position but no end.
    bool Seekable() const;

    // 0..1 through the track, clamped, and 0 when there is nothing to measure.
    float Progress() const;

    bool operator==(const Timeline&) const = default;
};

struct Track {
    std::wstring title;
    std::wstring artist;
    std::wstring album;

    bool operator==(const Track&) const = default;
};

// One media session as the rest of the island sees it.
//
// Deliberately plain data: the WinRT layer fills it, the fakes in the tests fill
// it, and everything above this point works the same either way.
struct SessionState {
    // Stable for the lifetime of one session. A reopened player gets a fresh
    // id so a delayed press cannot be delivered to a different tab.
    std::string id;

    // "Spotify", "Microsoft Edge". Shown in the switcher and next to the title.
    std::wstring appName;

    Track track;
    PlaybackState state = PlaybackState::Closed;
    Timeline timeline{};

    // A key that changes whenever the artwork changes and is empty when the app
    // publishes none. The artwork bytes themselves live in the artwork cache.
    std::string artworkKey;
    // Windows supplies a ready-to-draw square. Preview fixtures use encoded images.
    bool thumbnailPixels = false;

    bool IsPlaying() const { return state == PlaybackState::Playing; }

    bool operator==(const SessionState&) const = default;
};

// "3:07" for a track, "1:02:07" once it passes an hour, and "--:--" for a length
// that is not known. Rounds down, the way players count.
std::wstring FormatDuration(double seconds);

// The one-line subtitle the panel shows: "Artist - Album", or whichever of the
// two the app published.
std::wstring TrackSubtitle(const Track& track);

}  // namespace di::media
