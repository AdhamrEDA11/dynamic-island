// Tests for the media layer: the session store, the controller that sits
// between a media source and the panel, the artwork cache and the change
// notifier.
//
// Every one of these runs against FakeMediaSource, which plays the part of
// Windows: it can add a session, change a track, close a session, refuse a
// command or hand out artwork bytes. That is what makes a headless CI run able
// to prove the behaviour the README promises: sessions coming and going, apps
// with no timeline, apps that stop answering, artwork that will not load.

#include <catch2/catch.hpp>

#include <cstdint>
#include <limits>
#include <string>
#include <vector>

#include "media/FakeMediaSource.h"
#include "media/MediaController.h"
#include "media/MediaTypes.h"
#include "media/SessionBindings.h"
#include "media/SessionStore.h"
#include "ui/MediaView.h"

namespace {

using di::media::ArtworkCache;
using di::media::ChangeNotifier;
using di::media::Command;
using di::media::CommandResult;
using di::media::FakeMediaSource;
using di::media::MediaController;
using di::media::PlaybackState;
using di::media::SessionState;
using di::media::SessionStore;
using di::media::Timeline;

SessionState MakeSession(std::string id, std::wstring appName, std::wstring title,
                         PlaybackState state = PlaybackState::Playing) {
    SessionState session;
    session.id = std::move(id);
    session.appName = std::move(appName);
    session.track.title = std::move(title);
    session.state = state;
    return session;
}

SessionState WithTimeline(SessionState session, double position, double duration) {
    session.timeline.present = true;
    session.timeline.positionSeconds = position;
    session.timeline.durationSeconds = duration;
    return session;
}

std::vector<std::uint8_t> Bytes(std::size_t count, std::uint8_t seed = 0x42) {
    return std::vector<std::uint8_t>(count, seed);
}

}  // namespace

TEST_CASE("a session that appears is the one the panel shows", "[media]") {
    FakeMediaSource source;
    MediaController controller(source);

    CHECK_FALSE(controller.HasSessions());
    CHECK(controller.Selected() == nullptr);

    source.SetSessions({MakeSession("spotify", L"Spotify", L"Track one")});
    CHECK(controller.Refresh());

    REQUIRE(controller.SessionCount() == 1);
    REQUIRE(controller.Selected() != nullptr);
    CHECK(controller.Selected()->id == "spotify");
    CHECK(controller.Selected()->appName == L"Spotify");
    CHECK(controller.Selected()->track.title == L"Track one");
    CHECK(controller.Selected()->IsPlaying());
}

TEST_CASE("polling follows the selected moving timeline only", "[media][memory]") {
    FakeMediaSource source;
    MediaController controller(source);
    CHECK_FALSE(controller.NeedsTimelinePoll());
    auto song = WithTimeline(MakeSession("song", L"Player", L"Song"), 5, 100);
    const auto live = MakeSession("live", L"Browser", L"Radio");
    source.SetSessions({song, live});
    controller.Refresh();
    REQUIRE(controller.SelectSession("live"));
    CHECK_FALSE(controller.NeedsTimelinePoll());
    REQUIRE(controller.SelectSession("song"));
    CHECK(controller.NeedsTimelinePoll());
    for (auto state : {PlaybackState::Paused, PlaybackState::Stopped, PlaybackState::Playing}) {
        song.state = state;
        source.UpdateSession(song);
        controller.Refresh();
        REQUIRE(controller.Selected());
        CHECK(controller.Selected()->id == "song");
        CHECK(controller.NeedsTimelinePoll() == (state == PlaybackState::Playing));
    }
    song.timeline.positionEnabled = false;
    source.UpdateSession(song);
    controller.Refresh();
    CHECK_FALSE(controller.NeedsTimelinePoll());
}

TEST_CASE("a track change updates the metadata and keeps the session order", "[media]") {
    FakeMediaSource source;
    MediaController controller(source);

    source.SetSessions({MakeSession("spotify", L"Spotify", L"First"),
                        MakeSession("edge", L"Microsoft Edge", L"Video")});
    controller.Refresh();
    const std::vector<SessionState> before = controller.Sessions();

    // Spotify changes track; Edge stays exactly as it was.
    SessionState changed = MakeSession("spotify", L"Spotify", L"Second");
    changed.track.artist = L"An artist";
    changed.track.album = L"An album";
    source.UpdateSession(changed);

    CHECK(controller.Refresh());
    REQUIRE(controller.SessionCount() == 2);
    CHECK(controller.Sessions()[0].id == before[0].id);
    CHECK(controller.Sessions()[1].id == before[1].id);
    CHECK(controller.Sessions()[0].track.title == L"Second");
    CHECK(controller.Sessions()[0].track.artist == L"An artist");
    CHECK(di::media::TrackSubtitle(controller.Sessions()[0].track) == L"An artist \u00B7 An album");

    // Nothing changed in the second snapshot, so the panel does not redraw.
    CHECK_FALSE(controller.Refresh());
}

TEST_CASE("removing a row by its own id keeps a later selection", "[media]") {
    SessionStore store;
    store.Apply({MakeSession("first", L"Edge", L"Playing"),
                 MakeSession("second", L"Edge", L"Closing", PlaybackState::Paused),
                 MakeSession("third", L"Edge", L"Selected", PlaybackState::Paused)});
    REQUIRE(store.Select("third"));
    REQUIRE(store.Remove(store.Sessions()[1].id));
    REQUIRE(store.Selected() != nullptr);
    CHECK(store.Selected()->id == "third");
    REQUIRE(store.Remove(store.Selected()->id));
    REQUIRE(store.Selected() != nullptr);
    CHECK(store.Selected()->id == "first");
}

TEST_CASE("closing the selected session hands the panel to what is still playing", "[media]") {
    FakeMediaSource source;
    MediaController controller(source);

    source.SetSessions({MakeSession("edge", L"Microsoft Edge", L"Video", PlaybackState::Paused),
                        MakeSession("spotify", L"Spotify", L"Song", PlaybackState::Playing)});
    controller.Refresh();
    REQUIRE(controller.Selected() != nullptr);
    // The playing session wins over the paused one that arrived first.
    CHECK(controller.Selected()->id == "spotify");

    source.RemoveSession("spotify");
    CHECK(controller.Refresh());
    REQUIRE(controller.Selected() != nullptr);
    CHECK(controller.Selected()->id == "edge");

    source.RemoveSession("edge");
    CHECK(controller.Refresh());
    CHECK_FALSE(controller.HasSessions());
    CHECK(controller.Selected() == nullptr);
}

TEST_CASE("a session that reports no timeline offers no seek", "[media]") {
    FakeMediaSource source;
    MediaController controller(source);

    // A browser video that publishes metadata but no timeline.
    source.SetSessions({MakeSession("edge", L"Microsoft Edge", L"Video")});
    controller.Refresh();

    CHECK_FALSE(controller.CanSeek());
    CHECK(controller.Seek(30.0) == CommandResult::Unsupported);
    CHECK(controller.SeekFraction(0.5f) == CommandResult::Unsupported);
    // The island does not even ask the app, because it knows there is nothing to
    // seek in.
    CHECK(source.Seeks().empty());

    // The same session with a real timeline becomes scrubbable.
    source.UpdateSession(WithTimeline(MakeSession("edge", L"Microsoft Edge", L"Video"), 10.0, 100.0));
    CHECK(controller.Refresh());
    CHECK(controller.CanSeek());

    CHECK(controller.SeekFraction(0.25f) == CommandResult::Done);
    REQUIRE(source.Seeks().size() == 1);
    CHECK(source.Seeks().front().positionSeconds == Approx(25.0));
    CHECK(controller.SeekFraction(std::numeric_limits<float>::quiet_NaN()) == CommandResult::Unsupported);
    CHECK(controller.Seek(std::numeric_limits<double>::infinity()) == CommandResult::Unsupported);
    CHECK(source.Seeks().size() == 1);
    CHECK(controller.Seek(220) == CommandResult::Done);
    CHECK(source.Seeks().back().positionSeconds == Approx(100));
}

TEST_CASE("seek requests preserve the player's timeline origin and transport controls", "[media]") {
    constexpr std::int64_t second = 10'000'000;
    const auto clip = Timeline::FromTicks(80 * second, 100 * second, 85 * second, true);
    CHECK(clip.Progress() == Approx(0.25));
    CHECK(clip.SeekTicks(10.5) == 90 * second + second / 2);
    CHECK(clip.SeekTicks(-1) == 80 * second);
    CHECK(clip.SeekTicks(45) == 100 * second);
    CHECK_FALSE(clip.SeekTicks(std::numeric_limits<double>::quiet_NaN()));
    const auto live = Timeline::FromTicks(-second, second, 5 * second, false);
    CHECK(live.positionSeconds == 2);
    CHECK_FALSE(live.Seekable());
    CHECK_FALSE(live.SeekTicks(0));
    CHECK(Timeline::FromTicks(-second, second, 0, true).SeekTicks(0.25) == -7'500'000);
}

TEST_CASE("malformed player timelines are safe to display and scrub", "[media]") {
    using Ticks = std::numeric_limits<std::int64_t>;
    CHECK_FALSE(Timeline::FromTicks(Ticks::min(), Ticks::max(), 1, true).Seekable());
    CHECK_FALSE(Timeline::FromTicks(0, Ticks::max(), 1, true).Seekable());
    CHECK_FALSE(Timeline::FromTicks(1, 0, 0, true).Seekable());
    const Timeline invalid{true, std::numeric_limits<double>::quiet_NaN(), 12};
    CHECK_FALSE(invalid.Seekable());
    CHECK(invalid.Progress() == 0);
    CHECK(di::media::FormatDuration(std::numeric_limits<double>::max()) == L"--:--");
}

TEST_CASE("a session that closes mid-update is dropped instead of breaking the panel", "[media]") {
    FakeMediaSource source;
    MediaController controller(source);

    source.SetSessions({MakeSession("spotify", L"Spotify", L"Song")});
    controller.Refresh();
    REQUIRE(controller.Selected() != nullptr);

    // Windows has already lost the session but the panel has not been told yet:
    // the press reaches the source, which reports the session as gone.
    source.RemoveSession("spotify");
    const CommandResult result = controller.TogglePlayback();

    CHECK(result == CommandResult::SessionGone);
    CHECK_FALSE(controller.HasSessions());
    CHECK(controller.Selected() == nullptr);
    // A second press with nothing selected is answered without a call.
    CHECK(controller.TogglePlayback() == CommandResult::SessionGone);
    CHECK(source.Commands().size() == 1);
}

TEST_CASE("a session that stops answering is not hammered with commands", "[media]") {
    FakeMediaSource source;
    MediaController controller(source);

    source.SetSessions({MakeSession("vlc", L"VLC", L"Film")});
    controller.Refresh();

    source.SetSendResult(CommandResult::Failed);
    CHECK(controller.TogglePlayback() == CommandResult::Failed);
    CHECK_FALSE(controller.IsUnresponsive("vlc"));
    CHECK(controller.TogglePlayback() == CommandResult::Failed);
    CHECK(controller.IsUnresponsive("vlc"));

    // The third press never reaches the app: it would only queue behind whatever
    // has it stuck.
    CHECK(controller.TogglePlayback() == CommandResult::Failed);
    CHECK(source.Commands().size() == 2);

    // A new snapshot from that app is a sign of life, and pressing works again.
    source.SetSendResult(CommandResult::Done);
    source.UpdateSession(MakeSession("vlc", L"VLC", L"Film, part two"));
    CHECK(controller.Refresh());
    CHECK_FALSE(controller.IsUnresponsive("vlc"));
    CHECK(controller.TogglePlayback() == CommandResult::Done);
    CHECK(source.Commands().size() == 3);
}

TEST_CASE("controls act on the selected session, not on the first one", "[media]") {
    FakeMediaSource source;
    MediaController controller(source);

    source.SetSessions({MakeSession("spotify", L"Spotify", L"Song"),
                        MakeSession("vlc", L"VLC", L"Film", PlaybackState::Paused),
                        MakeSession("edge", L"Microsoft Edge", L"Video")});
    controller.Refresh();
    REQUIRE(controller.Selected() != nullptr);
    CHECK(controller.Selected()->id == "spotify");

    CHECK(controller.SelectSession("vlc"));
    CHECK(controller.Next() == CommandResult::Done);
    REQUIRE(source.Commands().size() == 1);
    CHECK(source.Commands().back().sessionId == "vlc");
    CHECK(source.Commands().back().command == Command::Next);

    // Selecting something that is not there changes nothing.
    CHECK_FALSE(controller.SelectSession("winamp"));
    CHECK(controller.Selected()->id == "vlc");
}

TEST_CASE("the switcher cycles through the sessions and wraps", "[media]") {
    FakeMediaSource source;
    MediaController controller(source);

    source.SetSessions({MakeSession("a", L"One", L"Track A"),
                        MakeSession("b", L"Two", L"Track B"),
                        MakeSession("c", L"Three", L"Track C")});
    controller.Refresh();
    REQUIRE(controller.Selected() != nullptr);
    CHECK(controller.Selected()->id == "a");

    CHECK(controller.SelectNext());
    CHECK(controller.Selected()->id == "b");
    CHECK(controller.SelectNext());
    CHECK(controller.Selected()->id == "c");
    CHECK(controller.SelectNext());
    CHECK(controller.Selected()->id == "a");

    CHECK(controller.SelectPrevious());
    CHECK(controller.Selected()->id == "c");

    // One session has nowhere to cycle to.
    source.SetSessions({MakeSession("a", L"One", L"Track A")});
    controller.Refresh();
    CHECK_FALSE(controller.SelectNext());
}

TEST_CASE("artwork is fetched once per key and released when the session goes", "[media]") {
    FakeMediaSource source;
    MediaController controller(source);

    SessionState session = MakeSession("spotify", L"Spotify", L"Song");
    session.artworkKey = "cover-1";
    source.SetSessions({session});
    source.SetArtwork("spotify", "cover-1", Bytes(64));

    CHECK(controller.Refresh());
    CHECK(source.ArtworkFetchCount() == 1);
    CHECK(controller.SelectedArtwork() != nullptr);
    CHECK(controller.SelectedArtwork()->size() == 64);

    // Nothing changed: the same picture is not fetched again.
    controller.Refresh();
    CHECK(source.ArtworkFetchCount() == 1);

    // A new track with a new cover replaces it.
    SessionState next = MakeSession("spotify", L"Spotify", L"Song two");
    next.artworkKey = "cover-2";
    source.UpdateSession(next);
    source.SetArtwork("spotify", "cover-2", Bytes(32));
    CHECK(controller.Refresh());
    CHECK(source.ArtworkFetchCount() == 2);
    REQUIRE(controller.SelectedArtwork() != nullptr);
    CHECK(controller.SelectedArtwork()->size() == 32);
    CHECK(controller.Artwork().Size() == 1);

    // When the session closes, its artwork goes with it.
    source.RemoveSession("spotify");
    controller.Refresh();
    CHECK(controller.Artwork().Size() == 0);
}

TEST_CASE("an app that publishes no artwork simply has none", "[media]") {
    FakeMediaSource source;
    MediaController controller(source);

    source.SetSessions({MakeSession("radio", L"Radio", L"Live")});
    CHECK(controller.Refresh());

    // No artwork key at all: no fetch is attempted and nothing is drawn.
    CHECK(controller.SelectedArtwork() == nullptr);
    CHECK(source.ArtworkFetchCount() == 0);
}

TEST_CASE("artwork that fails to load is retried on the next change, not on every frame", "[media]") {
    FakeMediaSource source;
    MediaController controller(source);

    SessionState session = MakeSession("spotify", L"Spotify", L"Song");
    session.artworkKey = "cover-1";
    source.SetSessions({session});

    source.SetArtworkFetchFails(true);
    controller.Refresh();
    CHECK(source.ArtworkFetchCount() == 1);
    CHECK(controller.SelectedArtwork() == nullptr);

    // The app publishes the picture a moment later and Windows reports a change.
    source.SetArtworkFetchFails(false);
    source.SetArtwork("spotify", "cover-1", Bytes(48));
    CHECK(controller.Refresh());
    CHECK(source.ArtworkFetchCount() == 2);
    CHECK(controller.SelectedArtwork() != nullptr);
}

TEST_CASE("artwork that will not decode is not fetched again", "[media]") {
    FakeMediaSource source;
    MediaController controller(source);

    SessionState session = MakeSession("spotify", L"Spotify", L"Song");
    session.artworkKey = "cover-broken";
    source.SetSessions({session});
    source.SetArtwork("spotify", "cover-broken", Bytes(16, 0x00));
    controller.Refresh();
    REQUIRE(controller.SelectedArtwork() != nullptr);

    // The renderer reports that these bytes would not decode. The bytes go and
    // the key stays on the failure list.
    controller.MarkArtworkUndecodable("cover-broken");
    CHECK(controller.Artwork().IsUndecodable("cover-broken"));
    CHECK_FALSE(controller.Artwork().Contains("cover-broken"));
    CHECK(controller.SelectedArtwork() == nullptr);

    // A later snapshot for the same session does not go back for them: a picture
    // that does not decode will not decode next time either.
    const int fetchesBefore = source.ArtworkFetchCount();
    source.UpdateSession(session);
    controller.Refresh();
    CHECK(source.ArtworkFetchCount() == fetchesBefore);
    CHECK(controller.SelectedArtwork() == nullptr);

    // Once no session references the key any more, the record goes with it.
    SessionState other = MakeSession("vlc", L"VLC", L"Film");
    other.artworkKey = "cover-other";
    source.SetSessions({other});
    controller.Refresh();
    CHECK_FALSE(controller.Artwork().IsUndecodable("cover-broken"));
}

TEST_CASE("the artwork cache keeps a bounded number of pictures", "[media]") {
    ArtworkCache cache;

    for (std::size_t i = 0; i < ArtworkCache::kMaxEntries + 4; ++i) {
        cache.Put("key-" + std::to_string(i), Bytes(8, static_cast<std::uint8_t>(i)));
    }

    CHECK(cache.Size() == ArtworkCache::kMaxEntries);
    // The oldest went first and the newest is still there.
    CHECK_FALSE(cache.Contains("key-0"));
    CHECK(cache.Contains("key-" + std::to_string(ArtworkCache::kMaxEntries + 3)));

    // Re-storing a key keeps it, and empty bytes are ignored.
    cache.Put("key-empty", {});
    CHECK_FALSE(cache.Contains("key-empty"));

    cache.Retain({});
    CHECK(cache.Size() == 0);
    CHECK(cache.Bytes() == 0);
}

TEST_CASE("the change notifier collapses a burst into one callback", "[media]") {
    ChangeNotifier notifier;

    int calls = 0;
    notifier.SetHandler([&calls]() { ++calls; });

    // Windows reports the same track change through several events at once.
    notifier.Notify();
    notifier.Notify();
    notifier.Notify();
    CHECK(calls == 1);
    CHECK(notifier.IsPending());

    // The UI thread has picked it up, so the next change notifies again.
    notifier.Acknowledge();
    CHECK_FALSE(notifier.IsPending());
    notifier.Notify();
    CHECK(calls == 2);

    // Without a handler nothing is counted and nothing crashes.
    ChangeNotifier silent;
    silent.Notify();
    CHECK_FALSE(silent.IsPending());
}

TEST_CASE("durations read the way players show them", "[media]") {
    using di::media::FormatDuration;

    CHECK(FormatDuration(0.0) == L"0:00");
    CHECK(FormatDuration(7.9) == L"0:07");
    CHECK(FormatDuration(67.0) == L"1:07");
    CHECK(FormatDuration(3.0 * 3600.0 + 62.0) == L"3:01:02");
    CHECK(FormatDuration(-1.0) == L"--:--");
}

TEST_CASE("the subtitle joins artist and album, and copes with either missing", "[media]") {
    di::media::Track track;
    CHECK(di::media::TrackSubtitle(track).empty());

    track.artist = L"Artist";
    CHECK(di::media::TrackSubtitle(track) == L"Artist");

    track.album = L"Album";
    CHECK(di::media::TrackSubtitle(track) == L"Artist \u00B7 Album");

    track.artist.clear();
    CHECK(di::media::TrackSubtitle(track) == L"Album");
}

TEST_CASE("the overflow button makes every session selectable", "[media][panel]") {
    FakeMediaSource source;
    MediaController controller(source);
    source.SetSessions({MakeSession("a", L"A", L"First"), MakeSession("b", L"B", L"Second"),
                        MakeSession("c", L"C", L"Third"), MakeSession("d", L"D", L"Fourth"),
                        MakeSession("e", L"E", L"Fifth")});
    REQUIRE(controller.Refresh());
    auto view = di::ui::BuildMediaView(controller);
    for (const auto* expected : {"d", "e", "c"}) {
        REQUIRE(view.hiddenSessions == 2);
        REQUIRE(view.nextHiddenId == expected);
        REQUIRE(controller.SelectSession(view.nextHiddenId));
        view = di::ui::BuildMediaView(controller);
        REQUIRE(view.chips.size() == 3);
        CHECK(view.chips.back().selected);
        CHECK(view.chips.back().id == expected);
        CHECK(view.chips.back().appName == view.appName);
    }
    REQUIRE(controller.SelectSession(view.chips.front().id));
    source.RemoveSession("d");
    source.RemoveSession("e");
    REQUIRE(controller.Refresh());
    view = di::ui::BuildMediaView(controller);
    CHECK(view.nextHiddenId.empty());
    CHECK(view.hiddenSessions == 0);
    CHECK(view.chips.front().selected);
}

TEST_CASE("background covers cannot evict the visible session or churn the cache", "[media]") {
    FakeMediaSource source;
    MediaController controller(source);
    std::vector<SessionState> sessions;
    for (std::size_t i = 0; i <= ArtworkCache::kMaxEntries; ++i) {
        const auto id = "player" + std::to_string(i);
        auto session = MakeSession(id, L"Player", L"Song");
        session.artworkKey = "art-" + id;
        source.SetArtwork(id, session.artworkKey, Bytes(20, static_cast<std::uint8_t>(i)));
        sessions.push_back(session);
    }
    source.SetSessions(sessions);
    REQUIRE(controller.Refresh());
    REQUIRE(controller.SelectedArtwork() != nullptr);
    const int fetches = source.ArtworkFetchCount();
    CHECK_FALSE(controller.Refresh());
    CHECK(source.ArtworkFetchCount() == fetches);
    REQUIRE(controller.SelectSession(sessions.back().id));
    REQUIRE(controller.SelectedArtwork() != nullptr);
    CHECK(controller.SelectedArtwork()->front() == ArtworkCache::kMaxEntries);
    REQUIRE(controller.SelectNext());
    REQUIRE(controller.SelectedArtwork() != nullptr);
    CHECK(controller.SelectedArtwork()->front() == 0);
}

TEST_CASE("closing or reordering browser tabs keeps controls bound to the same player", "[media]") {
    di::media::SessionBindings<int> bindings;
    bindings.Update({{"browser", 101}, {"browser", 102}});
    REQUIRE(bindings.Active().size() == 2);
    const auto first = bindings.Active().begin()->first;
    const auto second = bindings.Active().rbegin()->first;
    bindings.Update({{"browser", 102}, {"browser", 101}});
    CHECK(bindings.Active().at(first).session == 101);
    CHECK(bindings.Active().at(second).session == 102);
    bindings.Update({{"browser", 102}});
    REQUIRE(bindings.Active().size() == 1);
    CHECK_FALSE(bindings.Active().contains(first));
    CHECK(bindings.Active().at(second).session == 102);
    bindings.Update({{"browser", 103}, {"browser", 102}});
    CHECK_FALSE(bindings.Active().contains(first));
    CHECK(bindings.Active().at(second).session == 102);
    bindings.Update({});
    bindings.Update({{"browser", 102}});
    CHECK_FALSE(bindings.Active().contains(second));
}
