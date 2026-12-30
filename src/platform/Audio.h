#pragma once

#include <atomic>
#include <filesystem>
#include <string>
#include <thread>

namespace di::platform {

// Plays the adhan.
//
// The file is decoded by Media Foundation - the decoder Windows already has - and
// handed to XAudio2 as PCM, so an mp3 downloaded from anywhere plays with nothing
// installed, and a wav still works. Playback runs on its own thread: the window
// never waits on a decoder, and stopping is immediate.
//
// There is no third-party audio library in the build; both of these ship with
// Windows.
class AdhanPlayer {
public:
    AdhanPlayer() = default;
    ~AdhanPlayer();

    AdhanPlayer(const AdhanPlayer&) = delete;
    AdhanPlayer& operator=(const AdhanPlayer&) = delete;

    // Starts `path`, stopping anything already playing. False when the file is
    // missing or the platform refused it, with the reason in LastError().
    bool Play(const std::filesystem::path& path, float volume = 1.0f);

    void Stop();
    void SetVolume(float volume);
    bool IsPlaying() const { return playing_.load(); }
    unsigned ElapsedSeconds() const { return elapsed_.load(); }

    // Read after Stop() or a failed Play(), once the worker has joined.
    const std::string& LastError() const { return error_; }

private:
    void Run(const std::filesystem::path& path);

    std::atomic<float> volume_{1.0f};

    std::thread worker_;
    std::atomic<bool> stop_{false};
    std::atomic<bool> playing_{false};
    std::atomic<unsigned> elapsed_{0};
    std::string error_;
};

}  // namespace di::platform
