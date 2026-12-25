#include "media/FakeMediaSource.h"

#include <algorithm>
#include <utility>

namespace di::media {

void FakeMediaSource::SetSessions(std::vector<SessionState> sessions) {
    sessions_ = std::move(sessions);
    NotifyChange();
}

void FakeMediaSource::AddSession(SessionState session) {
    sessions_.push_back(std::move(session));
    NotifyChange();
}

void FakeMediaSource::RemoveSession(const std::string& id) {
    const auto match = std::find_if(sessions_.begin(), sessions_.end(),
                                    [&id](const SessionState& session) { return session.id == id; });
    if (match == sessions_.end()) {
        return;
    }
    sessions_.erase(match);
    artwork_.erase(id);
    NotifyChange();
}

void FakeMediaSource::UpdateSession(SessionState session) {
    SessionState* existing = FindSession(session.id);
    if (existing == nullptr) {
        return;
    }
    *existing = std::move(session);
    NotifyChange();
}

void FakeMediaSource::SetArtwork(const std::string& sessionId, std::string key,
                                 std::vector<std::uint8_t> bytes) {
    artwork_[sessionId] = std::make_pair(std::move(key), std::move(bytes));
}

CommandResult FakeMediaSource::Send(const std::string& sessionId, Command command) {
    commands_.push_back(CommandCall{sessionId, command});
    if (FindSession(sessionId) == nullptr) {
        // A real app that closes between the snapshot and the press answers this
        // way, and the island has to cope with it.
        return CommandResult::SessionGone;
    }
    return sendResult_;
}

CommandResult FakeMediaSource::Seek(const std::string& sessionId, double positionSeconds) {
    seeks_.push_back(SeekCall{sessionId, positionSeconds});
    if (FindSession(sessionId) == nullptr) {
        return CommandResult::SessionGone;
    }
    return seekResult_;
}

bool FakeMediaSource::FetchArtwork(const std::string& sessionId, const std::string& key,
                                   std::vector<std::uint8_t>* bytes) {
    ++artworkFetches_;
    if (artworkFails_ || bytes == nullptr) {
        return false;
    }

    const auto entry = artwork_.find(sessionId);
    if (entry == artwork_.end() || entry->second.first != key || entry->second.second.empty()) {
        return false;
    }
    *bytes = entry->second.second;
    return true;
}

void FakeMediaSource::NotifyChange() {
    ++notifies_;
    if (notifier_) {
        notifier_();
    }
}

SessionState* FakeMediaSource::FindSession(const std::string& id) {
    const auto match = std::find_if(sessions_.begin(), sessions_.end(),
                                    [&id](const SessionState& session) { return session.id == id; });
    return match == sessions_.end() ? nullptr : &*match;
}

}  // namespace di::media
