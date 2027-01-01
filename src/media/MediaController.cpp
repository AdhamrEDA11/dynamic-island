#include "media/MediaController.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace di::media {
namespace {

const SessionState* FindSession(const std::vector<SessionState>& sessions, const std::string& id) {
    const auto match = std::find_if(sessions.begin(), sessions.end(),
                                    [&id](const SessionState& session) { return session.id == id; });
    return match == sessions.end() ? nullptr : &*match;
}

}  // namespace

MediaController::MediaController(IMediaSource& source) : source_(source) {}

bool MediaController::Refresh() {
    const std::vector<SessionState> before = store_.Sessions();
    store_.Apply(source_.Sessions());
    const std::vector<SessionState>& now = store_.Sessions();
    const bool changed = before != now;

    // Sessions that answered again, or came back with new metadata, get a clean
    // slate; sessions that are gone are forgotten entirely.
    for (auto failure = failures_.begin(); failure != failures_.end();) {
        const SessionState* current = FindSession(now, failure->first);
        if (current == nullptr) {
            failure = failures_.erase(failure);
            continue;
        }
        const SessionState* previous = FindSession(before, failure->first);
        if (previous == nullptr || !(*previous == *current)) {
            failure = failures_.erase(failure);
            continue;
        }
        ++failure;
    }

    // Keep only the artwork the sessions on screen still reference.
    std::vector<std::string> keys;
    keys.reserve(now.size());
    for (const SessionState& session : now) {
        if (!session.artworkKey.empty()) {
            keys.push_back(session.artworkKey);
        }
    }
    artwork_.Retain(keys);

    return LoadSelectedArtwork() || changed;
}

bool MediaController::LoadSelectedArtwork() {
    // Fetch on selection. Walking every cover can evict the visible one and
    // cause the entire collection to be fetched again on every timeline tick.
    const auto* session = Selected();
    if (!session || session->artworkKey.empty() || artwork_.Contains(session->artworkKey) ||
        artwork_.IsUndecodable(session->artworkKey)) {
        return false;
    }
    std::vector<std::uint8_t> bytes;
    if (!source_.FetchArtwork(session->id, session->artworkKey, &bytes) || bytes.empty()) {
        return false;
    }
    artwork_.Put(session->artworkKey, std::move(bytes));
    return artwork_.Contains(session->artworkKey);
}

bool MediaController::CanSeek() const {
    const SessionState* session = store_.Selected();
    return session != nullptr && session->timeline.Seekable();
}

bool MediaController::NeedsTimelinePoll() const {
    const auto* session = Selected();
    return session && session->IsPlaying() && session->timeline.Seekable();
}

const std::vector<std::uint8_t>* MediaController::SelectedArtwork() const {
    const SessionState* session = store_.Selected();
    if (session == nullptr || session->artworkKey.empty()) {
        return nullptr;
    }
    return artwork_.Get(session->artworkKey);
}

CommandResult MediaController::Run(std::string sessionId, Command command) {
    if (FindSession(store_.Sessions(), sessionId) == nullptr) {
        return CommandResult::SessionGone;
    }
    if (IsUnresponsive(sessionId)) {
        // The app has stopped answering; pressing again would only queue work
        // behind whatever has it stuck.
        return CommandResult::Failed;
    }

    const CommandResult result = source_.Send(sessionId, command);
    if (result == CommandResult::SessionGone) {
        store_.Remove(sessionId);
        LoadSelectedArtwork();
        failures_.erase(sessionId);
    } else if (result == CommandResult::Failed) {
        ++failures_[sessionId];
    } else if (result == CommandResult::Done) {
        failures_.erase(sessionId);
    }
    return result;
}

CommandResult MediaController::TogglePlayback() {
    const SessionState* session = store_.Selected();
    return session == nullptr ? CommandResult::SessionGone : Run(session->id, Command::Toggle);
}

CommandResult MediaController::Next() {
    const SessionState* session = store_.Selected();
    return session == nullptr ? CommandResult::SessionGone : Run(session->id, Command::Next);
}

CommandResult MediaController::Previous() {
    const SessionState* session = store_.Selected();
    return session == nullptr ? CommandResult::SessionGone : Run(session->id, Command::Previous);
}

CommandResult MediaController::Seek(double positionSeconds) {
    const SessionState* session = store_.Selected();
    if (session == nullptr) {
        return CommandResult::SessionGone;
    }
    if (!session->timeline.Seekable() || !std::isfinite(positionSeconds)) {
        // No timeline means no seeking, and the panel does not offer it either.
        return CommandResult::Unsupported;
    }
    if (IsUnresponsive(session->id)) {
        return CommandResult::Failed;
    }

    const std::string sessionId = session->id;
    const CommandResult result = source_.Seek(
        sessionId, std::clamp(positionSeconds, 0.0, session->timeline.durationSeconds));
    if (result == CommandResult::SessionGone) {
        store_.Remove(sessionId);
        LoadSelectedArtwork();
        failures_.erase(sessionId);
    } else if (result == CommandResult::Failed) {
        ++failures_[sessionId];
    } else if (result == CommandResult::Done) {
        failures_.erase(sessionId);
    }
    return result;
}

CommandResult MediaController::SeekFraction(float fraction) {
    const SessionState* session = store_.Selected();
    if (session == nullptr) {
        return CommandResult::SessionGone;
    }
    if (!session->timeline.Seekable() || !std::isfinite(fraction)) {
        return CommandResult::Unsupported;
    }

    const double clamped = std::clamp(static_cast<double>(fraction), 0.0, 1.0);
    return Seek(session->timeline.durationSeconds * clamped);
}

bool MediaController::SelectSession(const std::string& id) {
    if (!store_.Select(id)) {
        return false;
    }
    LoadSelectedArtwork();
    return true;
}

bool MediaController::SelectNext() {
    if (!store_.SelectNext()) {
        return false;
    }
    LoadSelectedArtwork();
    return true;
}

bool MediaController::SelectPrevious() {
    if (!store_.SelectPrevious()) {
        return false;
    }
    LoadSelectedArtwork();
    return true;
}

bool MediaController::IsUnresponsive(const std::string& id) const {
    const auto failure = failures_.find(id);
    return failure != failures_.end() && failure->second >= kFailureLimit;
}

void MediaController::MarkArtworkUndecodable(const std::string& key) { artwork_.MarkUndecodable(key); }

}  // namespace di::media
