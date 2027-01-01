#pragma once

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "media/MediaSource.h"

namespace di::platform {

// Reads the Windows system media transport controls through WinRT.
//
// Windows exposes one session per app that publishes playback through
// GlobalSystemMediaTransportControlsSessionManager. Everything the island shows
// comes from there: no hooks, no per-app code, no UI automation.
//
// Threading: WinRT is owned by a worker thread in a multi-threaded apartment, so
// nothing here can block the thread that owns the window. Events arrive on
// thread pool threads; the notifier they fire is expected to post a message to
// the window, and the UI thread then reads a snapshot from Sessions().
//
// The WinRT headers stay in the implementation file: the header only names the
// interface, so the tests and the preview tool never see a Windows Runtime type.
class WinRtMediaSource final : public media::IMediaSource {
public:
    WinRtMediaSource();
    ~WinRtMediaSource() override;

    WinRtMediaSource(const WinRtMediaSource&) = delete;
    WinRtMediaSource& operator=(const WinRtMediaSource&) = delete;

    void Start() override;
    void Stop() override;
    // Defer reads while the visible screen has no media controls.
    void SetPanelVisible(bool visible);
    // Ask the worker to poll players that do not publish timeline events.
    void RequestPlaybackRefresh();

    std::vector<media::SessionState> Sessions() const override;
    media::CommandResult Send(const std::string& sessionId, media::Command command) override;
    media::CommandResult Seek(const std::string& sessionId, double positionSeconds) override;
    bool FetchArtwork(const std::string& sessionId, const std::string& key,
                      std::vector<std::uint8_t>* bytes) override;
    void SetNotifier(std::function<void()> notifier) override;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace di::platform
