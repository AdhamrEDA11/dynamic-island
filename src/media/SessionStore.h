#pragma once

#include <string>
#include <vector>

#include "media/MediaTypes.h"

namespace di::media {

// Holds the sessions the island is showing and which one the panel is about.
//
// The source hands over a whole snapshot every time something changes, so the
// store only has to answer two questions well: what is on screen, and which
// session the transport controls belong to. Both survive a snapshot that adds,
// drops or updates sessions.
class SessionStore {
public:
    // Replaces the session list with `sessions` (as the source reports it) and
    // keeps the selection sensible:
    //  - the selected session stays selected while it still exists;
    //  - otherwise the first playing session takes over;
    //  - otherwise the first session.
    //
    // The order is kept stable across snapshots: a session that was already
    // there keeps its place, so the switcher does not reshuffle every time a
    // track changes.
    void Apply(std::vector<SessionState> sessions);

    const std::vector<SessionState>& Sessions() const { return sessions_; }
    bool Empty() const { return sessions_.empty(); }
    std::size_t Count() const { return sessions_.size(); }

    const std::string& SelectedId() const { return selectedId_; }

    // The selected session, or nullptr when there are none.
    const SessionState* Selected() const;

    // Selects a session by id. False when no session has that id, in which case
    // the selection is left alone.
    bool Select(const std::string& id);

    // Moves the selection to the next or previous session, wrapping around.
    // Returns false when there is nothing to move to.
    bool SelectNext();
    bool SelectPrevious();

    // Drops a session that reported itself gone. The selection moves on the way
    // Apply would move it.
    bool Remove(const std::string& id);

private:
    void EnsureSelection();

    std::vector<SessionState> sessions_;
    std::string selectedId_;
};

}  // namespace di::media
