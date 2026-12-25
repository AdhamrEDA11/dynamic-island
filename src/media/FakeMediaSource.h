#pragma once

#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include "media/MediaSource.h"

namespace di::media {

// A media source driven by hand.
//
// The tests use it to play out what a real desktop does: a session appearing, a
// track changing, a session closing under the panel's feet, an app that refuses
// a command. The preview tool uses it to hold still while it draws, which is why
// it lives next to the interface rather than inside the test folder.
class FakeMediaSource : public IMediaSource {
public:
    // --- what the fake reports -------------------------------------------------

    void SetSessions(std::vector<SessionState> sessions);
    void AddSession(SessionState session);
    void RemoveSession(const std::string& id);
    // Replaces the session with the same id. Does nothing when it is not there.
    void UpdateSession(SessionState session);

    // Artwork the fake hands out, keyed by session id.
    void SetArtwork(const std::string& sessionId, std::string key, std::vector<std::uint8_t> bytes);
    void SetArtworkFetchFails(bool fails) { artworkFails_ = fails; }

    // What the next Send() and Seek() answer.
    void SetSendResult(CommandResult result) { sendResult_ = result; }
    void SetSeekResult(CommandResult result) { seekResult_ = result; }

    // --- what the fake recorded ------------------------------------------------

    struct CommandCall {
        std::string sessionId;
        Command command = Command::Toggle;
    };

    struct SeekCall {
        std::string sessionId;
        double positionSeconds = 0.0;
    };

    const std::vector<CommandCall>& Commands() const { return commands_; }
    const std::vector<SeekCall>& Seeks() const { return seeks_; }
    int ArtworkFetchCount() const { return artworkFetches_; }
    int NotifyCount() const { return notifies_; }
    bool Started() const { return started_; }

    // Fires the notifier the way the real source does when Windows reports a
    // change.
    void NotifyChange();

    // --- IMediaSource ----------------------------------------------------------

    void Start() override { started_ = true; }
    void Stop() override { started_ = false; }
    std::vector<SessionState> Sessions() const override { return sessions_; }
    CommandResult Send(const std::string& sessionId, Command command) override;
    CommandResult Seek(const std::string& sessionId, double positionSeconds) override;
    bool FetchArtwork(const std::string& sessionId, const std::string& key,
                      std::vector<std::uint8_t>* bytes) override;
    void SetNotifier(std::function<void()> notifier) override { notifier_ = std::move(notifier); }

private:
    SessionState* FindSession(const std::string& id);

    std::vector<SessionState> sessions_;
    std::map<std::string, std::pair<std::string, std::vector<std::uint8_t>>> artwork_;
    std::function<void()> notifier_;

    CommandResult sendResult_ = CommandResult::Done;
    CommandResult seekResult_ = CommandResult::Done;
    bool artworkFails_ = false;
    bool started_ = false;

    std::vector<CommandCall> commands_;
    std::vector<SeekCall> seeks_;
    int artworkFetches_ = 0;
    int notifies_ = 0;
};

}  // namespace di::media
