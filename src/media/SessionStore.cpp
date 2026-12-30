#include "media/SessionStore.h"

#include <algorithm>
#include <iterator>

namespace di::media {
namespace {

const SessionState* Find(const std::vector<SessionState>& sessions, const std::string& id) {
    const auto match = std::find_if(sessions.begin(), sessions.end(),
                                    [&id](const SessionState& session) { return session.id == id; });
    return match == sessions.end() ? nullptr : &*match;
}

}  // namespace

void SessionStore::Apply(std::vector<SessionState> sessions) {
    std::vector<SessionState> ordered;
    ordered.reserve(sessions.size());

    // Sessions that were already on screen keep their place.
    for (const SessionState& existing : sessions_) {
        const auto match = std::find_if(sessions.begin(), sessions.end(),
                                        [&existing](const SessionState& incoming) {
                                            return incoming.id == existing.id;
                                        });
        if (match != sessions.end()) {
            ordered.push_back(*match);
        }
    }

    // Then whatever is new, in the order the source reported it.
    for (SessionState& incoming : sessions) {
        const bool alreadyPlaced =
            std::any_of(ordered.begin(), ordered.end(),
                        [&incoming](const SessionState& placed) { return placed.id == incoming.id; });
        if (!alreadyPlaced) {
            ordered.push_back(std::move(incoming));
        }
    }

    sessions_ = std::move(ordered);
    EnsureSelection();
}

const SessionState* SessionStore::Selected() const {
    return Find(sessions_, selectedId_);
}

bool SessionStore::Select(const std::string& id) {
    if (Find(sessions_, id) == nullptr) {
        return false;
    }
    selectedId_ = id;
    return true;
}

bool SessionStore::SelectNext() {
    if (sessions_.size() < 2) {
        return false;
    }

    const auto current = std::find_if(sessions_.begin(), sessions_.end(),
                                      [this](const SessionState& session) {
                                          return session.id == selectedId_;
                                      });
    const std::size_t index =
        current == sessions_.end() ? 0 : static_cast<std::size_t>(std::distance(sessions_.begin(), current));
    const std::size_t next = (index + 1) % sessions_.size();
    selectedId_ = sessions_[next].id;
    return true;
}

bool SessionStore::SelectPrevious() {
    if (sessions_.size() < 2) {
        return false;
    }

    const auto current = std::find_if(sessions_.begin(), sessions_.end(),
                                      [this](const SessionState& session) {
                                          return session.id == selectedId_;
                                      });
    const std::size_t index =
        current == sessions_.end() ? 0 : static_cast<std::size_t>(std::distance(sessions_.begin(), current));
    const std::size_t previous = (index + sessions_.size() - 1) % sessions_.size();
    selectedId_ = sessions_[previous].id;
    return true;
}

bool SessionStore::Remove(const std::string& id) {
    const auto match = std::find_if(sessions_.begin(), sessions_.end(),
                                    [&id](const SessionState& session) { return session.id == id; });
    if (match == sessions_.end()) {
        return false;
    }

    // The caller may have passed a reference into sessions_. After erasing,
    // validate the selection against the remaining rows without reading id.
    sessions_.erase(match);
    EnsureSelection();
    return true;
}

void SessionStore::EnsureSelection() {
    if (sessions_.empty()) {
        selectedId_.clear();
        return;
    }

    if (Find(sessions_, selectedId_) != nullptr) {
        return;
    }

    const auto playing = std::find_if(sessions_.begin(), sessions_.end(),
                                      [](const SessionState& session) { return session.IsPlaying(); });
    selectedId_ = (playing != sessions_.end()) ? playing->id : sessions_.front().id;
}

}  // namespace di::media
