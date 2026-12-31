#include "platform/MediaSessionsWinRt.h"

#include <windows.h>
#include <objidl.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Media.Control.h>
#include <winrt/Windows.Storage.Streams.h>

#include <shcore.h>

#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <utility>

#include "app/Log.h"
#include "core/Com.h"
#include "platform/Thumbnail.h"
#include "media/AppNames.h"
#include "media/ArtworkCache.h"
#include "media/SessionBindings.h"

namespace di::platform {
namespace {

namespace winrt_control = winrt::Windows::Media::Control;
namespace winrt_streams = winrt::Windows::Storage::Streams;

using Session = winrt_control::GlobalSystemMediaTransportControlsSession;
using Manager = winrt_control::GlobalSystemMediaTransportControlsSessionManager;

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

// Everything shared with the coroutines that read metadata and artwork, and with
// the UI thread that reads snapshots. Held by a shared_ptr so a read that
// finishes after the source has stopped finds a live object and simply sees the
// stopping flag.
struct Shared {
    struct Handle {
        Session session{nullptr};
        std::uint64_t revision = 0;
        winrt_streams::IRandomAccessStreamReference thumbnail{nullptr};
        winrt::event_token propertiesToken{};
        winrt::event_token playbackToken{};
        winrt::event_token timelineToken{};

        void Disconnect() const noexcept {
            if (!session) {
                return;
            }
            if (propertiesToken.value) {
                session.MediaPropertiesChanged(propertiesToken);
            }
            if (playbackToken.value) {
                session.PlaybackInfoChanged(playbackToken);
            }
            if (timelineToken.value) {
                session.TimelinePropertiesChanged(timelineToken);
            }
        }
    };

    mutable std::mutex mutex;
    std::map<std::string, media::SessionState> sessions;  // by id
    std::map<std::string, Handle> handles;                // by id
    // One in-flight selection and at most one completed thumbnail for the UI.
    std::string requestedCover;
    std::vector<std::uint8_t> readyCover;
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
    bool listChanged = false;
    bool stopRequested = false;
    bool panelVisible = true;

    std::set<std::string> metadataChanges;

    void RequestSync(const std::string& changedTrack = {}, bool refreshList = false) {
        {
            std::lock_guard<std::mutex> lock(wakeMutex);
            if (!changedTrack.empty()) {
                metadataChanges.insert(changedTrack);
            }
            listChanged = listChanged || refreshList;
            dirty = true;
            if (!panelVisible) return;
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
    void SyncSessions(bool refreshList, std::set<std::string> changes = {});
    media::SessionBindings<Session> bindings_;  // worker thread only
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

        {
            std::lock_guard<std::mutex> lock(shared->mutex);
            const auto state = shared->sessions.find(id);
            if (shared->stopping || state == shared->sessions.end() ||
                shared->handles.at(id).revision != revision) {
                co_return;
            }
            shared->handles.at(id).thumbnail = thumbnail;
            state->second.artworkKey = thumbnail ? std::to_string(revision) : std::string{};
            state->second.thumbnailPixels = true;
            state->second.track = std::move(track);
        }
        shared->Notify();
    } catch (const winrt::hresult_error& error) {
        Log::Debug("a media session's metadata could not be read: " +
                   winrt::to_string(error.message()));
    } catch (...) {
        Log::Debug("a media session's metadata could not be read");
    }
}

// The player retains its encoded image. Do not load every tab's full album
// cover, copy it through DataReader, or decode again on each animation frame.
winrt::fire_and_forget ReadCover(std::shared_ptr<Shared> shared, std::string key,
                                winrt_streams::IRandomAccessStreamReference thumbnail) {
    try {
        co_await winrt::resume_background();
        if (shared->stopping) co_return;
        const auto input = co_await thumbnail.OpenReadAsync();
        if (!input || input.Size() == 0 || input.Size() > 8u * 1024u * 1024u) co_return;
        {
            std::lock_guard<std::mutex> lock(shared->mutex);
            if (shared->stopping || key != shared->requestedCover) co_return;
        }
        Com<IStream> stream;
        if (FAILED(CreateStreamOverRandomAccessStream(winrt::get_unknown(input), IID_IStream,
                   reinterpret_cast<void**>(stream.Put())))) co_return;
        auto pixels = ReadThumbnail(stream.Get());
        if (pixels.empty()) co_return;
        {
            std::lock_guard<std::mutex> lock(shared->mutex);
            if (shared->stopping || key != shared->requestedCover) co_return;
            shared->readyCover = std::move(pixels);
        }
        shared->Notify();
    } catch (...) {
        // A provider can close during a read. Leave the placeholder until
        // the next selection or property change instead of polling it.
        Log::Debug("a media thumbnail was unavailable");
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
        co_await winrt::resume_background();
        if (shared->stopping) {
            co_return;
        }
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
                                    std::int64_t positionTicks) {
    try {
        co_await winrt::resume_background();
        if (shared->stopping) {
            co_return;
        }
        co_await session.TryChangePlaybackPositionAsync(positionTicks);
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
    worker_ = std::thread([this] {
        try {
            winrt::init_apartment(winrt::apartment_type::multi_threaded);
        } catch (const winrt::hresult_error& error) {
            Log::Warning("the media session worker could not start: " + winrt::to_string(error.message()));
            return;
        }
        WorkerMain();
        winrt::uninit_apartment();
    });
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
}

void WinRtMediaSource::Impl::WorkerMain() {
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

    const std::weak_ptr<Shared> weak = shared_;
    const auto refresh = [weak](auto&&, auto&&) {
        if (const auto shared = weak.lock()) {
            shared->RequestSync({}, true);
        }
    };
    winrt::event_token sessionsToken{};
    winrt::event_token currentToken{};
    try {
        sessionsToken = shared_->manager.SessionsChanged(refresh);
        currentToken = shared_->manager.CurrentSessionChanged(refresh);
    } catch (const winrt::hresult_error&) {
        Log::Warning("some media session changes may be unavailable");
    }
    SyncSessions(true);

    // Playback and track events don't require re-enumerating every player.
    while (true) {
        std::unique_lock<std::mutex> lock(shared_->wakeMutex);
        shared_->wakeCv.wait(lock, [this] {
            return (shared_->panelVisible && shared_->dirty) || shared_->stopRequested;
        });
        const bool stopping = shared_->stopRequested;
        shared_->dirty = false;
        const bool refreshList = std::exchange(shared_->listChanged, false);
        std::set<std::string> changes;
        changes.swap(shared_->metadataChanges);
        lock.unlock();

        if (stopping) {
            break;
        }
        SyncSessions(refreshList, std::move(changes));
    }

    if (sessionsToken.value) {
        shared_->manager.SessionsChanged(sessionsToken);
    }
    if (currentToken.value) {
        shared_->manager.CurrentSessionChanged(currentToken);
    }
    // Release subscriptions on the worker before leaving its apartment.
    std::map<std::string, Shared::Handle> retired;
    {
        std::lock_guard<std::mutex> lock(shared_->mutex);
        retired.swap(shared_->handles);
        shared_->sessions.clear();
        shared_->requestedCover.clear();
        shared_->readyCover = {};
    }
    for (const auto& entry : retired) {
        entry.second.Disconnect();
    }
    bindings_.Update({});
    shared_->manager = nullptr;
}

void WinRtMediaSource::Impl::SyncSessions(bool refreshList, std::set<std::string> changes) {
    if (refreshList) {
        try {
            std::vector<media::SessionBindings<Session>::Binding> current;
            for (const auto& session : shared_->manager.GetSessions()) {
                try {
                    const auto appId = winrt::to_string(session.SourceAppUserModelId());
                    if (!appId.empty()) {
                        current.push_back({appId, session});
                    }
                } catch (const winrt::hresult_error&) {
                    // A tab closed during enumeration.
                }
            }
            bindings_.Update(current);
        } catch (const winrt::hresult_error& error) {
            Log::Debug("the media session list could not be read: " + winrt::to_string(error.message()));
        }
    }
    const auto& byId = bindings_.Active();
    if (!refreshList && changes.empty()) {
        for (const auto& entry : byId) {
            ReadPlayback(entry.first, entry.second.session);
        }
        if (!byId.empty()) {
            shared_->Notify();
        }
        return;
    }
    std::vector<Shared::Handle> retired;
    std::map<std::string, std::uint64_t> reads;
    std::map<std::string, Shared::Handle> added;
    {
        std::lock_guard<std::mutex> lock(shared_->mutex);

        // Sessions Windows no longer reports are gone, and so is their artwork.
        for (auto session = shared_->sessions.begin(); session != shared_->sessions.end();) {
            if (byId.find(session->first) == byId.end()) {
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
            state.appName = media::FriendlyAppName(entry.second.appId);
            shared_->sessions.emplace(entry.first, std::move(state));
            changes.insert(entry.first);
        }

        for (auto handle = shared_->handles.begin(); handle != shared_->handles.end();) {
            if (byId.find(handle->first) == byId.end()) {
                retired.push_back(std::move(handle->second));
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
            handle.session = entry.second.session;
            added.emplace(entry.first, handle);
        }
    }

    for (const auto& handle : retired) {
        handle.Disconnect();
    }

    // A provider can block or deliver callbacks during registration. Only
    // this worker changes the handle map, so publish tokens after subscribing.
    const std::weak_ptr<Shared> weak = shared_;
    for (auto& [id, handle] : added) {
        try {
            handle.propertiesToken = handle.session.MediaPropertiesChanged(
                [weak, key = id](auto&&, auto&&) {
                    if (auto shared = weak.lock()) {
                        shared->RequestSync(key);
                    }
                });
            const auto refresh = [weak](auto&&, auto&&) {
                if (auto shared = weak.lock()) {
                    shared->RequestSync();
                }
            };
            handle.playbackToken = handle.session.PlaybackInfoChanged(refresh);
            handle.timelineToken = handle.session.TimelinePropertiesChanged(refresh);
        } catch (const winrt::hresult_error&) {
            Log::Debug("the media session closed during event registration");
        }
        std::lock_guard<std::mutex> lock(shared_->mutex);
        shared_->handles.at(id) = std::move(handle);
    }

    // Playback state and timeline are plain reads, so they are read straight away.
    for (const auto& entry : byId) {
        ReadPlayback(entry.first, entry.second.session);
    }

    // Re-read metadata only for new sessions and property events. Late
    // responses from an earlier track cannot overwrite the latest selection.
    for (const auto& [id, revision] : reads) {
        ReadMetadataOnPool(shared_, id, byId.at(id).session, revision);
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
        if (properties != nullptr && info != nullptr) {
            const auto controls = info.Controls();
            timeline = media::Timeline::FromTicks(properties.StartTime().count(),
                properties.EndTime().count(), properties.Position().count(),
                controls != nullptr && controls.IsPlaybackPositionEnabled());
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
void WinRtMediaSource::SetPanelVisible(bool visible) {
    auto& shared = *impl_->shared_;
    {
        std::lock_guard<std::mutex> lock(shared.wakeMutex);
        if (shared.panelVisible == visible) return;
        shared.panelVisible = visible;
        if (!visible) return;
        // Coalesce changes while hidden. Re-read playback on every return,
        // including the players that don't send timeline notifications.
        shared.dirty = true;
    }
    shared.wakeCv.notify_one();
}

void WinRtMediaSource::RequestPlaybackRefresh() { impl_->shared_->RequestSync(); }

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
    std::int64_t ticks{};
    {
        std::lock_guard<std::mutex> lock(impl_->shared_->mutex);
        const auto handle = impl_->shared_->handles.find(sessionId);
        if (handle == impl_->shared_->handles.end() || handle->second.session == nullptr) {
            return media::CommandResult::SessionGone;
        }
        const auto state = impl_->shared_->sessions.find(sessionId);
        if (state == impl_->shared_->sessions.end()) {
            return media::CommandResult::Unsupported;
        }
        const auto target = state->second.timeline.SeekTicks(positionSeconds);
        if (!target) return media::CommandResult::Unsupported;
        ticks = *target;
        session = handle->second.session;
    }

    RunSeekOnPool(impl_->shared_, session, ticks);
    return media::CommandResult::Done;
}

bool WinRtMediaSource::FetchArtwork(const std::string& sessionId, const std::string& key,
                                   std::vector<std::uint8_t>* bytes) {
    if (bytes == nullptr || key.empty()) {
        return false;
    }

    const auto shared = impl_->shared_;
    winrt_streams::IRandomAccessStreamReference thumbnail{nullptr};
    {
        std::lock_guard<std::mutex> lock(shared->mutex);
        const auto state = shared->sessions.find(sessionId);
        if (state == shared->sessions.end() || state->second.artworkKey != key) return false;
        if (shared->requestedCover == key) {
            if (shared->readyCover.empty()) return false;
            *bytes = std::move(shared->readyCover);
            shared->requestedCover.clear();
            return true;
        }
        thumbnail = shared->handles.at(sessionId).thumbnail;
        if (!thumbnail) return false;
        shared->requestedCover = key;
        shared->readyCover.clear();
    }
    ReadCover(shared, key, std::move(thumbnail));
    return false;
}

}  // namespace di::platform
