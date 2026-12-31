#include "ui/MediaView.h"

#include <algorithm>

namespace di::ui {
namespace {

std::wstring StateText(media::PlaybackState state) {
    switch (state) {
        case media::PlaybackState::Playing:
            return L"Playing";
        case media::PlaybackState::Paused:
            return L"Paused";
        case media::PlaybackState::Stopped:
        case media::PlaybackState::Closed:
            break;
    }
    return L"Not playing";
}

}  // namespace

MediaView BuildMediaView(const media::MediaController& controller) {
    MediaView view;

    const media::SessionState* selected = controller.Selected();
    if (selected == nullptr) {
        view.title = L"Nothing playing";
        view.subtitle = L"Play something and it shows up here";
        return view;
    }

    view.hasSession = true;
    view.appName = selected->appName;
    view.title = selected->track.title.empty() ? selected->appName : selected->track.title;

    view.subtitle = media::TrackSubtitle(selected->track);
    if (view.subtitle.empty()) {
        view.subtitle = StateText(selected->state);
    }

    view.playing = selected->IsPlaying();
    view.canSeek = selected->timeline.Seekable();
    view.progress = selected->timeline.Progress();
    if (view.canSeek) {
        view.elapsedText = media::FormatDuration(selected->timeline.positionSeconds);
        view.durationText = media::FormatDuration(selected->timeline.durationSeconds);
    }

    view.unresponsive = controller.IsUnresponsive(selected->id);
    if (view.unresponsive) {
        // The app has stopped answering commands; say so rather than looking
        // broken when a press does nothing.
        view.subtitle = L"Not responding";
    }

    view.artworkKey = selected->artworkKey;
    view.thumbnailPixels = selected->thumbnailPixels;
    view.artworkBytes = controller.SelectedArtwork();

    // The switcher only appears when there is something to switch between. With
    // one session the block is a single now-playing card, which is the layout
    // most people will ever see.
    const std::vector<media::SessionState>& sessions = controller.Sessions();
    if (sessions.size() > 1) {
        const std::size_t shown = std::min(sessions.size(), kVisibleChips);
        // The last chip cycles through overflow sessions. Each chip carries
        // its own id so the last slot still controls exactly what it shows.
        const auto current = static_cast<std::size_t>(selected - sessions.data());
        const auto last = std::max(shown - 1, current);
        view.chips.reserve(shown);
        for (std::size_t i = 0; i < shown; ++i) {
            const auto& session = sessions[i + 1 == shown ? last : i];
            view.chips.push_back({session.appName, session.IsPlaying(), session.id == selected->id,
                                  session.id});
        }
        if (sessions.size() > shown) {
            const auto next = last + 1 < sessions.size() ? last + 1 : shown - 1;
            view.nextHiddenId = sessions[next].id;
        }
        view.hiddenSessions = static_cast<int>(sessions.size() - shown);
    }

    return view;
}

}  // namespace di::ui
