#include "platform/MediaSessionsWinRt.h"

#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Media.Control.h>
#include <winrt/Windows.Storage.Streams.h>

#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <cstdio>
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <utility>

#include "app/Log.h"
#include "media/AppNames.h"
#include "media/ArtworkCache.h"

namespace di::platform {
namespace {

namespace winrt_control = winrt::Windows::Media::Control;
namespace winrt_streams = winrt::Windows::Storage::Streams;

using Session = winrt_control::GlobalSystemMediaTransportControlsSession;
using Manager = winrt_control::GlobalSystemMediaTransportControlsSessionManager;

// WinRT time is in 100-nanosecond ticks.
constexpr double kTicksPerSecond = 10'000'000.0;

double ToSeconds(winrt::Windows::Foundation::TimeSpan span) {
    return static_cast<double>(span.count()) / kTicksPerSecond;
}

winrt::Windows::Foundation::TimeSpan ToTicks(double seconds) {
    return winrt::Windows::Foundation::TimeSpan{
        static_cast<int64_t>(seconds * kTicksPerSecond)};
}

media::PlaybackState ToPlaybackState(winrt_control::GlobalSystemMediaTransportControlsSessionPlaybackStatus status) {
    using Status = winrt_control::GlobalSystemMediaTransportControlsSessionPlaybackStatus;
    switch (status) {
        case Status::Playing:
            return media::PlaybackState::Playing;
        case Status::Paused:
            return media::PlaybackState::Paused;
        case Status::Stopped:
        case Status::Opened:
        case Status::Changing:
            return media::PlaybackState::Stopped;
        case Status::Closed:
        default:
            return media::PlaybackState::Closed;
    }
}

// A short, stable key for a track's artwork. The same track keeps the same key
// across snapshots, so the artwork cache and the renderer do not decode the same
// picture again for every change event.
std::string ArtworkKeyFor(const std::string& appId, const media::Track& track) {
    std::uint64_t hash = 1469598103934665603ull;  // FNV-1a
    const auto feed = [&hash](const std::wstring& text) {
        for (const wchar_t character : text) {
            hash ^= static_cast<std::uint64_t>(character);
            hash *= 1099511628211ull;
        }
        hash ^= 0x1full;
        hash *= 1099511628211ull;
    };
    feed(track.title);
    feed(track.artist);
    feed(track.album);
    for (const char character : appId) {
        hash ^= static_cast<std::uint64_t>(static_cast<unsigned char>(character));
        hash *= 1099511628211ull;
    }

    char buffer[24] = {};
    std::snprintf(buffer, sizeof(buffer), "%016llx", static_cast<unsigned long long>(hash));
    return buffer;
}

// Everything shared with the coroutines that read metadata and artwork, and with
// the UI thread that reads snapshots. Held by a shared_ptr so a read that
// finishes after the source has stopped finds a live object and simply sees the
// stopping flag.
struct Shared {
    struct Handle {
        Session session{nullptr};
        std::uint64_t revision = 0;
        winrt::event_token propertiesToken{};
        winrt::event_token playbackToken{};
        winrt::event_token timelineToken{};
    };

    mutable std::mutex mutex;
    std::map<std::string, media::SessionState> sessions;  // by id
    std::map<std::string, Handle> handles;                // by id
    std::map<std::string, std::vector<std::uint8_t>> artwork;  // by artwork key
    std::uint64_t nextRevision = 0;
    std::mutex notifyMutex;
    std::function<void()> notifier;
    std::atomic<bool> stopping{false};
    Manager manager{nullptr};

    // The worker's wake-up. Event handlers only ever touch this object, which is
    // kept alive by the shared_ptr they capture, so a callback that arrives while
    // the source is shutting down cannot reach freed memory.
    std::mutex wakeMutex;
    std::condition_variable wakeCv;
    bool dirty = false;
    bool stopRequested = false;

    std::set<std::string> metadataChanges;

    void RequestSync(const std::string& changedTrack = {}) {
        {
            std::lock_guard<std::mutex> lock(wakeMutex);
            if (!changedTrack.empty()) {
                metadataChanges.insert(changedTrack);
            }
            dirty = true;
        }
        wakeCv.notify_all();
    }

    void RequestStop() {
        {
            std::lock_guard<std::mutex> lock(wakeMutex);
            stopRequested = true;
        }
        wakeCv.notify_all();
    }

    void Notify() {
        // Stop waits for an in-flight UI post before its owner can go away.
        std::lock_guard<std::mutex> lock(notifyMutex);
        if (!stopping && notifier) {
            notifier();
        }
    }
};

}  // namespace

struct WinRtMediaSource::Impl {
    void Start();
    void Stop();

    void WorkerMain();
    void SyncSessions(std::set<std::string> changes = {});
    void ReadPlayback(const std::string& id, const Session& session);

    std::shared_ptr<Shared> shared_ = std::make_shared<Shared>();
    std::thread worker_;
};

namespace {

// Reads a session's title, artist, album and artwork. Metadata is an async call
// in WinRT, so it runs as a coroutine on a thread pool thread and writes the
// result into the shared snapshot when it arrives. A session that closed while
// the read was in flight is simply not found any more.
winrt::fire_and_forget ReadMetadataOnPool(std::shared_ptr<Shared> shared, std::string id,
                                          Session session, std::uint64_t revision) {
    try {
        const auto properties = co_await session.TryGetMediaPropertiesAsync();
        if (!properties) {
            co_return;
        }

        media::Track track;
        track.title = std::wstring(properties.Title().c_str());
        track.artist = std::wstring(properties.Artist().c_str());
        track.album = std::wstring(properties.AlbumTitle().c_str());
        const auto thumbnail = properties.Thumbnail();

        std::string key;
        {
            std::lock_guard<std::mutex> lock(shared->mutex);
            if (shared->stopping) {
                co_return;
            }
            const auto state = shared->sessions.find(id);
            if (state == shared->sessions.end() || shared->handles.at(id).revision != revision) {
                co_return;
            }
            state->second.track = track;
            key = ArtworkKeyFor(id, track);
            if (!thumbnail || key != state->second.artworkKey) {
                shared->artwork.erase(state->second.artworkKey);
            }
            // Apps that publish no artwork keep an empty key, and the panel draws
            // its own placeholder instead of asking for a picture that is not
            // there.
            state->second.artworkKey = thumbnail ? key : std::string{};
        }
        shared->Notify();

        if (!thumbnail) {
            co_return;
        }

        // The cover is a stream the app owns; read it whole and hand the bytes to
        // the cache, which is what the renderer decodes.
        const auto stream = co_await thumbnail.OpenReadAsync();
        const auto bytesToRead = stream.Size();
        if (bytesToRead == 0 || bytesToRead > media::ArtworkCache::kMaxBytes) {
            co_return;
        }
        const auto size = static_cast<std::uint32_t>(bytesToRead);
        winrt_streams::DataReader reader(stream);
        reader.InputStreamOptions(winrt_streams::InputStreamOptions::None);
        const std::uint32_t loaded = co_await reader.LoadAsync(size);

        std::vector<std::uint8_t> bytes(loaded);
        if (loaded > 0) {
            reader.ReadBytes(winrt::array_view<std::uint8_t>(bytes.data(), bytes.data() + bytes.size()));
        }

        {
            std::lock_guard<std::mutex> lock(shared->mutex);
            if (shared->stopping) {
                co_return;
            }
            const auto state = shared->sessions.find(id);
            if (state == shared->sessions.end() || shared->handles.at(id).revision != revision ||
                state->second.artworkKey != key || bytes.empty()) {
                co_return;
            }
            shared->artwork[key] = std::move(bytes);
        }
        shared->Notify();
    } catch (const winrt::hresult_error& error) {
        Log::Debug("a media session's metadata could not be read: " +
                   winrt::to_string(error.message()));
    } catch (...) {
        Log::Debug("a media session's metadata could not be read");
    }
}

// Hands a control press to the owning app without blocking anyone.
//
// The island never waits on a media app: an app that has stopped pumping
// messages would otherwise freeze the widget. The result of the press reaches
// the panel the way every other change does, through the session's own events.
winrt::fire_and_forget RunCommandOnPool(std::shared_ptr<Shared> shared, Session session,
                                       media::Command command) {
    try {
        switch (command) {
            case media::Command::Toggle:
                co_await session.TryTogglePlayPauseAsync();
                break;
            case media::Command::Next:
                co_await session.TrySkipNextAsync();
                break;
            case media::Command::Previous:
                co_await session.TrySkipPreviousAsync();
                break;
        }
    } catch (const winrt::hresult_error& error) {
        Log::Debug("a media command failed: " + winrt::to_string(error.message()));
        shared->Notify();
    } catch (...) {
        shared->Notify();
    }
}

winrt::fire_and_forget RunSeekOnPool(std::shared_ptr<Shared> shared, Session session,
                                    double positionSeconds) {
    try {
        co_await session.TryChangePlaybackPositionAsync(
            static_cast<int64_t>(ToTicks(positionSeconds).count()));
    } catch (const winrt::hresult_error& error) {
        Log::Debug("a seek failed: " + winrt::to_string(error.message()));
        shared->Notify();
    } catch (...) {
        shared->Notify();
    }
}

}  // namespace

void WinRtMediaSource::Impl::Start() {
    if (worker_.joinable()) {
        return;
    }
    {
        std::lock_guard<std::mutex> lock(shared_->wakeMutex);
        shared_->stopRequested = false;
        shared_->dirty = false;
    }
    shared_->stopping = false;
    worker_ = std::thread([this] { WorkerMain(); });
}

void WinRtMediaSource::Impl::Stop() {
    if (!worker_.joinable()) {
        return;
    }

    {
        std::lock_guard<std::mutex> lock(shared_->notifyMutex);
        shared_->stopping = true;
    }
    shared_->RequestStop();
    worker_.join();

    // The session objects outlive this call in Windows' own registry; letting go
    // of our handlers means nothing can call back into a source that is gone.
    std::lock_guard<std::mutex> lock(shared_->mutex);
    for (auto& entry : shared_->handles) {
        Shared::Handle& handle = entry.second;
        try {
            if (handle.session != nullptr) {
                if (handle.propertiesToken.value != 0) {
                    handle.session.MediaPropertiesChanged(handle.propertiesToken);
                }
                if (handle.playbackToken.value != 0) {
                    handle.session.PlaybackInfoChanged(handle.playbackToken);
                }
                if (handle.timelineToken.value != 0) {
                    handle.session.TimelinePropertiesChanged(handle.timelineToken);
                }
            }
        } catch (...) {
            // A session that has gone away has nothing to unsubscribe from.
        }
    }
    shared_->handles.clear();
    shared_->sessions.clear();
    shared_->artwork.clear();
}

void WinRtMediaSource::Impl::WorkerMain() {
    try {
        // A multi-threaded apartment of its own: the UI thread stays free, and a
        // media app that stops answering cannot stall the window.
        winrt::init_apartment(winrt::apartment_type::multi_threaded);
    } catch (const winrt::hresult_error& error) {
        Log::Warning("the media session worker could not start: " + winrt::to_string(error.message()));
        return;
    }

    try {
        shared_->manager = Manager::RequestAsync().get();
    } catch (const winrt::hresult_error& error) {
        Log::Warning("media sessions are unavailable on this system: " +
                     winrt::to_string(error.message()));
        return;
    } catch (...) {
        Log::Warning("media sessions are unavailable on this system");
        return;
    }

    if (shared_->manager == nullptr) {
        Log::Warning("the system media transport controls reported no manager");
        return;
    }

    const auto sessionsToken = shared_->manager.SessionsChanged(
        [shared = shared_](auto&&, auto&&) { shared->RequestSync(); });
    const auto currentToken = shared_->manager.CurrentSessionChanged(
        [shared = shared_](auto&&, auto&&) { shared->RequestSync(); });

    SyncSessions();

    // Every event, from Windows or from an individual session, wakes this loop
    // and re-reads the whole list. Sessions come and go rarely; re-reading is
    // cheaper and far easier to trust than patching one entry at a time.
    while (true) {
        std::unique_lock<std::mutex> lock(shared_->wakeMutex);
        shared_->wakeCv.wait(lock, [this] {
            return shared_->dirty || shared_->stopRequested;
        });
        const bool stopping = shared_->stopRequested;
        shared_->dirty = false;
        std::set<std::string> changes;
        changes.swap(shared_->metadataChanges);
        lock.unlock();

        if (stopping) {
            break;
        }
        SyncSessions(std::move(changes));
    }

    try {
        shared_->manager.SessionsChanged(sessionsToken);
        shared_->manager.CurrentSessionChanged(currentToken);
    } catch (...) {
    }
}

void WinRtMediaSource::Impl::SyncSessions(std::set<std::string> changes) {
    std::map<std::string, Session> byId;
    try {
        for (const auto& session : shared_->manager.GetSessions()) {
            std::string appId;
            try {
                appId = winrt::to_string(session.SourceAppUserModelId());
            } catch (...) {
                continue;
            }
            if (appId.empty()) {
                continue;
            }

            // Two tabs of one browser publish two sessions with the same app id,
            // so the id is qualified by its position among them.
            std::string id = appId;
            for (int index = 1; byId.find(id) != byId.end(); ++index) {
                id = appId + "#" + std::to_string(index);
            }
            byId.emplace(id, session);
        }
    } catch (const winrt::hresult_error& error) {
        Log::Debug("the media session list could not be read: " + winrt::to_string(error.message()));
        return;
    } catch (...) {
        return;
    }

    std::map<std::string, std::uint64_t> reads;
    {
        std::lock_guard<std::mutex> lock(shared_->mutex);

        // Sessions Windows no longer reports are gone, and so is their artwork.
        for (auto session = shared_->sessions.begin(); session != shared_->sessions.end();) {
            if (byId.find(session->first) == byId.end()) {
                shared_->artwork.erase(session->second.artworkKey);
                session = shared_->sessions.erase(session);
            } else {
                ++session;
            }
        }

        for (const auto& entry : byId) {
            if (shared_->sessions.find(entry.first) != shared_->sessions.end()) {
                continue;
            }
            media::SessionState state;
            state.id = entry.first;
            state.appName = media::FriendlyAppName(entry.first);
            shared_->sessions.emplace(entry.first, std::move(state));
            changes.insert(entry.first);
        }

        for (auto handle = shared_->handles.begin(); handle != shared_->handles.end();) {
            if (byId.find(handle->first) == byId.end()) {
                handle = shared_->handles.erase(handle);
            } else {
                ++handle;
            }
        }

        for (const auto& entry : byId) {
            Shared::Handle& handle = shared_->handles[entry.first];
            if (changes.contains(entry.first)) {
                handle.revision = ++shared_->nextRevision;
                reads.emplace(entry.first, handle.revision);
            }
            if (handle.session != nullptr) {
                continue;
            }
            handle.session = entry.second;
            const std::weak_ptr<Shared> weak = shared_;
            try {
                handle.propertiesToken = entry.second.MediaPropertiesChanged(
                    [weak, id = entry.first](auto&&, auto&&) {
                        if (auto shared = weak.lock()) {
                            shared->RequestSync(id);
                        }
                    });
                const auto refresh = [weak](auto&&, auto&&) {
                    if (auto shared = weak.lock()) {
                        shared->RequestSync();
                    }
                };
                handle.playbackToken = entry.second.PlaybackInfoChanged(refresh);
                handle.timelineToken = entry.second.TimelinePropertiesChanged(refresh);
            } catch (const winrt::hresult_error&) {
                Log::Debug("the media session closed during event registration");
            }
        }
    }

    // Playback state and timeline are plain reads, so they are read straight away.
    for (const auto& entry : byId) {
        ReadPlayback(entry.first, entry.second);
    }

    // Re-read metadata only for new sessions and property events. Late
    // responses from an earlier track cannot overwrite the latest selection.
    for (const auto& [id, revision] : reads) {
        ReadMetadataOnPool(shared_, id, byId.at(id), revision);
    }

    shared_->Notify();
}

void WinRtMediaSource::Impl::ReadPlayback(const std::string& id, const Session& session) {
    media::PlaybackState state = media::PlaybackState::Closed;
    media::Timeline timeline;
    try {
        const auto info = session.GetPlaybackInfo();
        if (info != nullptr) {
            state = ToPlaybackState(info.PlaybackStatus());
        }

        const auto properties = session.GetTimelineProperties();
        if (properties != nullptr) {
            const double duration =
                ToSeconds(properties.EndTime() - properties.StartTime());
            const double position =
                ToSeconds(properties.Position() - properties.StartTime());
            timeline.present = duration > 0.0;
            timeline.durationSeconds = duration;
            timeline.positionSeconds = std::max(0.0, position);
        }
    } catch (...) {
        // A session that closed while being read keeps whatever it last reported.
        return;
    }

    std::lock_guard<std::mutex> lock(shared_->mutex);
    const auto entry = shared_->sessions.find(id);
    if (entry == shared_->sessions.end()) {
        return;
    }
    entry->second.state = state;
    entry->second.timeline = timeline;
}

WinRtMediaSource::WinRtMediaSource() : impl_(std::make_unique<Impl>()) {}

WinRtMediaSource::~WinRtMediaSource() { impl_->Stop(); }

void WinRtMediaSource::Start() { impl_->Start(); }

void WinRtMediaSource::Stop() { impl_->Stop(); }

void WinRtMediaSource::SetNotifier(std::function<void()> notifier) {
    std::lock_guard<std::mutex> lock(impl_->shared_->notifyMutex);
    impl_->shared_->notifier = std::move(notifier);
}

std::vector<media::SessionState> WinRtMediaSource::Sessions() const {
    std::lock_guard<std::mutex> lock(impl_->shared_->mutex);
    std::vector<media::SessionState> sessions;
    sessions.reserve(impl_->shared_->sessions.size());
    for (const auto& entry : impl_->shared_->sessions) {
        sessions.push_back(entry.second);
    }
    return sessions;
}

media::CommandResult WinRtMediaSource::Send(const std::string& sessionId, media::Command command) {
    Session session{nullptr};
    {
        std::lock_guard<std::mutex> lock(impl_->shared_->mutex);
        const auto handle = impl_->shared_->handles.find(sessionId);
        if (handle == impl_->shared_->handles.end() || handle->second.session == nullptr) {
            return media::CommandResult::SessionGone;
        }
        session = handle->second.session;
    }

    RunCommandOnPool(impl_->shared_, session, command);
    // The press has been handed to the app; what it does with it arrives back as
    // an event, so the panel never shows a state the app did not report.
    return media::CommandResult::Done;
}

media::CommandResult WinRtMediaSource::Seek(const std::string& sessionId, double positionSeconds) {
    Session session{nullptr};
    {
        std::lock_guard<std::mutex> lock(impl_->shared_->mutex);
        const auto handle = impl_->shared_->handles.find(sessionId);
        if (handle == impl_->shared_->handles.end() || handle->second.session == nullptr) {
            return media::CommandResult::SessionGone;
        }
        const auto state = impl_->shared_->sessions.find(sessionId);
        if (state == impl_->shared_->sessions.end() || !state->second.timeline.Seekable()) {
            return media::CommandResult::Unsupported;
        }
        session = handle->second.session;
    }

    RunSeekOnPool(impl_->shared_, session, positionSeconds);
    return media::CommandResult::Done;
}

bool WinRtMediaSource::FetchArtwork(const std::string& sessionId, const std::string& key,
                                   std::vector<std::uint8_t>* bytes) {
    if (bytes == nullptr || key.empty()) {
        return false;
    }

    std::lock_guard<std::mutex> lock(impl_->shared_->mutex);
    const auto state = impl_->shared_->sessions.find(sessionId);
    if (state == impl_->shared_->sessions.end() || state->second.artworkKey != key) {
        return false;
    }
    const auto artwork = impl_->shared_->artwork.find(key);
    if (artwork == impl_->shared_->artwork.end() || artwork->second.empty()) {
        return false;
    }
    *bytes = artwork->second;
    return true;
}

}  // namespace di::platform
