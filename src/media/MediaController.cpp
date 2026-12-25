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
    bool changed = !(before == now);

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

    for (const SessionState& session : now) {
        if (session.artworkKey.empty() || artwork_.Contains(session.artworkKey) ||
            artwork_.IsUndecodable(session.artworkKey)) {
            continue;
        }
        std::vector<std::uint8_t> bytes;
        if (source_.FetchArtwork(session.id, session.artworkKey, &bytes) && !bytes.empty()) {
            artwork_.Put(session.artworkKey, std::move(bytes));
            changed = true;
        }
    }

    return changed;
}

bool MediaController::CanSeek() const {
    const SessionState* session = store_.Selected();
    return session != nullptr && session->timeline.Seekable();
}

const std::vector<std::uint8_t>* MediaController::SelectedArtwork() const {
    const SessionState* session = store_.Selected();
    if (session == nullptr || session->artworkKey.empty()) {
        return nullptr;
    }
    return artwork_.Get(session->artworkKey);
}

CommandResult MediaController::Run(const std::string& sessionId, Command command) {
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
    if (!session->timeline.Seekable()) {
        // No timeline means no seeking, and the panel does not offer it either.
        return CommandResult::Unsupported;
    }
    if (IsUnresponsive(session->id)) {
        return CommandResult::Failed;
    }

    const std::string sessionId = session->id;
    const CommandResult result = source_.Seek(sessionId, positionSeconds);
    if (result == CommandResult::SessionGone) {
        store_.Remove(sessionId);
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
    if (!session->timeline.Seekable()) {
        return CommandResult::Unsupported;
    }

    const double clamped = std::clamp(static_cast<double>(fraction), 0.0, 1.0);
    return Seek(session->timeline.durationSeconds * clamped);
}

bool MediaController::SelectSession(const std::string& id) { return store_.Select(id); }

bool MediaController::SelectNext() { return store_.SelectNext(); }

bool MediaController::SelectPrevious() { return store_.SelectPrevious(); }

bool MediaController::IsUnresponsive(const std::string& id) const {
    const auto failure = failures_.find(id);
    return failure != failures_.end() && failure->second >= kFailureLimit;
}

void MediaController::MarkArtworkUndecodable(const std::string& key) { artwork_.MarkUndecodable(key); }

}  // namespace di::media
