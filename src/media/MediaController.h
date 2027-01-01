#pragma once

#include <map>
#include <string>
#include <vector>

#include "media/ArtworkCache.h"
#include "media/MediaSource.h"
#include "media/SessionStore.h"

namespace di::media {

// Everything between a media source and the panel.
//
// One place that pulls a snapshot, keeps the sessions and their artwork, and
// turns a control press into a call on the right session. It holds no Windows
// types and touches no UI, so the whole of it runs in the unit tests against a
// fake source.
class MediaController {
public:
    // How many failed commands in a row mark a session as not responding. Past
    // that the island stops sending it commands until it shows a sign of life,
    // rather than queueing presses at an app that is not answering.
    static constexpr int kFailureLimit = 2;

    explicit MediaController(IMediaSource& source);

    // Reads the source, applies the snapshot and fetches any artwork that is
    // missing. Returns true when what the panel draws changed.
    bool Refresh();

    const SessionStore& Store() const { return store_; }
    const std::vector<SessionState>& Sessions() const { return store_.Sessions(); }
    const SessionState* Selected() const { return store_.Selected(); }
    const ArtworkCache& Artwork() const { return artwork_; }

    bool HasSessions() const { return !store_.Empty(); }
    std::size_t SessionCount() const { return store_.Count(); }

    // True when the selected session published a timeline that can be scrubbed.
    bool CanSeek() const;

    // Only the visible scrubber can move between Windows playback events.
    bool NeedsTimelinePoll() const;

    // The artwork bytes for the selected session, or nullptr.
    const std::vector<std::uint8_t>* SelectedArtwork() const;

    // Control presses. Each acts on the selected session and returns what the
    // source said, after dropping a session that turned out to be gone.
    CommandResult TogglePlayback();
    CommandResult Next();
    CommandResult Previous();

    // Absolute seek, and the same as a fraction of the track for the panel's
    // scrub bar.
    CommandResult Seek(double positionSeconds);
    CommandResult SeekFraction(float fraction);

    bool SelectSession(const std::string& id);
    bool SelectNext();
    bool SelectPrevious();

    // True once a session has failed to answer kFailureLimit commands in a row.
    bool IsUnresponsive(const std::string& id) const;

    // Records that the bytes for `key` would not decode, so they are not decoded
    // again. The renderer calls this through the frame's failure hook.
    void MarkArtworkUndecodable(const std::string& key);

private:
    bool LoadSelectedArtwork();
    CommandResult Run(std::string sessionId, Command command);

    IMediaSource& source_;
    SessionStore store_;
    ArtworkCache artwork_;
    std::map<std::string, int> failures_;
};

}  // namespace di::media
