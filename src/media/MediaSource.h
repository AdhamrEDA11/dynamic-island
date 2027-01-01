#pragma once

#include <cstdint>
#include <functional>
#include <mutex>
#include <string>
#include <vector>

#include "media/MediaTypes.h"

namespace di::media {

// What a control press asks the owning app to do.
enum class Command {
    Toggle,    // play when paused, pause when playing
    Next,
    Previous,
};

enum class CommandResult {
    Done,        // the app accepted the command
    Unsupported, // the app does not offer it (no next track, no seekable timeline)
    Failed,      // the call itself failed; the session is still there
    SessionGone, // the session closed between the snapshot and the press
};

// Collapses a burst of change notifications into one callback.
//
// The WinRT events arrive on thread pool threads, often several at once for a
// single track change. The handler is expected to post a message to the window
// (which is thread-safe and cheap); everything that arrives before the UI thread
// has dealt with the first message is dropped, because the UI re-reads the whole
// session list anyway and cannot miss anything by coalescing.
class ChangeNotifier {
public:
    void SetHandler(std::function<void()> handler);

    // Safe from any thread. Calls the handler only when no notification is
    // already outstanding.
    void Notify();

    // Called by the UI thread once it has picked the change up, so the next
    // change notifies again.
    void Acknowledge();

    bool IsPending() const;

private:
    mutable std::mutex mutex_;
    std::function<void()> handler_;
    bool pending_ = false;
};

// Where the island's media sessions come from.
//
// The application uses the WinRT implementation over the system media transport
// controls; the tests use a fake with the same interface, so the session model,
// the artwork cache and the panel logic are all exercised without a media app,
// a window or a real desktop.
class IMediaSource {
public:
    virtual ~IMediaSource() = default;

    // Begins listening. Called once, after the notifier is set.
    virtual void Start() = 0;
    virtual void Stop() = 0;

    // A consistent copy of every session the source currently knows about. Safe
    // to call from the UI thread while the source is updating itself.
    virtual std::vector<SessionState> Sessions() const = 0;

    // Routes a control press to one session. Must not block for long: the real
    // implementation hands the work to the system and returns.
    virtual CommandResult Send(const std::string& sessionId, Command command) = 0;

    // Seeks to an absolute position. Sources that have no timeline answer
    // Unsupported rather than pretending.
    virtual CommandResult Seek(const std::string& sessionId, double positionSeconds) = 0;

    // Fetches a thumbnail for the current artwork key. The Windows source
    // returns 96 x 96 premultiplied BGRA pixels. If a read is still pending
    // or unavailable, leave `bytes` untouched and return false.
    virtual bool FetchArtwork(const std::string& sessionId, const std::string& key,
                              std::vector<std::uint8_t>* bytes) = 0;

    // Installed once, before Start(). The source calls it from whichever thread
    // its events arrive on.
    virtual void SetNotifier(std::function<void()> notifier) = 0;
};

}  // namespace di::media
