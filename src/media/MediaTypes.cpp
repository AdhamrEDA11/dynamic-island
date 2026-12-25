#include "media/MediaTypes.h"

#include <algorithm>
#include <cmath>
#include <cwchar>
#include <iterator>

namespace di::media {
namespace {

// Everything past the first hour is shown in hours, so a podcast does not read
// as "754:12".
constexpr double kSecondsPerHour = 3600.0;
constexpr double kSecondsPerMinute = 60.0;

}  // namespace

float Timeline::Progress() const {
    if (!Seekable() || positionSeconds <= 0.0) {
        return 0.0f;
    }
    const double fraction = positionSeconds / durationSeconds;
    return static_cast<float>(std::clamp(fraction, 0.0, 1.0));
}

std::wstring FormatDuration(double seconds) {
    if (!std::isfinite(seconds) || seconds < 0.0) {
        return L"--:--";
    }

    const auto total = static_cast<long long>(seconds);
    const long long hours = total / static_cast<long long>(kSecondsPerHour);
    const long long minutes =
        (total % static_cast<long long>(kSecondsPerHour)) / static_cast<long long>(kSecondsPerMinute);
    const long long remainder = total % static_cast<long long>(kSecondsPerMinute);

    wchar_t buffer[24] = {};
    if (hours > 0) {
        if (std::swprintf(buffer, std::size(buffer), L"%lld:%02lld:%02lld", hours, minutes, remainder) < 0) {
            return L"--:--";
        }
    } else if (std::swprintf(buffer, std::size(buffer), L"%lld:%02lld", minutes, remainder) < 0) {
        return L"--:--";
    }
    return buffer;
}

std::wstring TrackSubtitle(const Track& track) {
    if (track.artist.empty()) {
        return track.album;
    }
    if (track.album.empty()) {
        return track.artist;
    }
    return track.artist + L" \u00B7 " + track.album;
}

}  // namespace di::media
