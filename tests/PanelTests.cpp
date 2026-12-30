// Tests for the panel's geometry and its hit testing.
//
// The renderer draws the rects these tests check, and the click handling reads
// the same ones, so a control that is drawn where it cannot be hit (or hit where
// it is not drawn) fails here rather than on someone's desktop.

#include <catch2/catch.hpp>

#include <string>

#include "media/AppNames.h"
#include "ui/Layout.h"
#include "ui/MediaView.h"
#include "ui/IconArt.h"
#include "ui/PanelLayout.h"
#include "ui/Theme.h"

namespace {

using di::ui::IslandLayout;
using di::ui::MediaView;
using di::ui::PanelHit;
using di::ui::PanelLayout;
using di::ui::PanelTarget;
using di::ui::Point;
using di::ui::Rect;
using di::ui::SessionChip;

IslandLayout OpenPanel() {
    // The shipped default sizes; the layout maths does not depend on the settings
    // layer, which keeps this test free of anything Windows-specific.
    const di::ui::Metrics metrics;
    return di::ui::ComputeIslandLayout(metrics, 1.0f);
}

MediaView SingleSession(bool timeline) {
    MediaView media;
    media.hasSession = true;
    media.appName = L"Spotify";
    media.title = L"Lose Yourself";
    media.subtitle = L"Eminem \u00B7 8 Mile";
    media.playing = true;
    media.canSeek = timeline;
    media.progress = 0.25f;
    media.elapsedText = L"0:47";
    media.durationText = L"5:26";
    media.artworkKey = "cover";
    return media;
}

MediaView WithSessions(int count, int hidden = 0) {
    MediaView media = SingleSession(true);
    const wchar_t* names[] = {L"Spotify", L"Microsoft Edge", L"VLC"};
    for (int i = 0; i < count; ++i) {
        SessionChip chip;
        chip.appName = names[i % 3];
        chip.playing = i != 1;
        chip.selected = i == 0;
        media.chips.push_back(chip);
    }
    media.hiddenSessions = hidden;
    return media;
}

bool Inside(const Rect& outer, const Rect& inner) {
    return inner.left >= outer.left - 0.01f && inner.right <= outer.right + 0.01f &&
           inner.top >= outer.top - 0.01f && inner.bottom <= outer.bottom + 0.01f;
}

}  // namespace

TEST_CASE("one session fills the panel without a switcher", "[panel]") {
    const IslandLayout island = OpenPanel();
    const MediaView media = SingleSession(true);
    const PanelLayout layout = di::ui::ComputePanelLayout(island, media);

    CHECK(layout.hasSession);
    CHECK(layout.chips.empty());
    CHECK(layout.moreChip.Width() == 0.0f);

    // The cover sits at the panel's padding and is square.
    CHECK(layout.artwork.left == Approx(island.shape.left + di::ui::panel::kPadding));
    CHECK(layout.artwork.Width() == Approx(di::ui::panel::kArtworkSize));
    CHECK(layout.artwork.Height() == Approx(di::ui::panel::kArtworkSize));

    // The three transport controls are on the cover's centre line, in order, and
    // the last one stops at the panel's right padding.
    CHECK(layout.previous.CenterY() == Approx(layout.artwork.CenterY()));
    CHECK(layout.play.CenterY() == Approx(layout.artwork.CenterY()));
    CHECK(layout.next.CenterY() == Approx(layout.artwork.CenterY()));
    CHECK(layout.previous.CenterX() < layout.play.CenterX());
    CHECK(layout.play.CenterX() < layout.next.CenterX());
    CHECK(layout.next.right ==
          Approx(island.shape.right - di::ui::panel::kPadding + di::ui::panel::kControlRadius -
                 di::ui::panel::kControlRadius));

    // Text never runs under the controls.
    CHECK(layout.title.right <= layout.previous.left);
    CHECK(layout.appName.right <= layout.previous.left);

    CHECK(layout.hasSeekBar);
    CHECK(layout.seekTrack.top > layout.artwork.bottom);
    CHECK(layout.divider.top > layout.seekTrack.bottom);
}

TEST_CASE("the panel's content stays inside the panel's shape", "[panel]") {
    const IslandLayout island = OpenPanel();
    const PanelLayout layout = di::ui::ComputePanelLayout(island, WithSessions(3));

    CHECK(Inside(island.shape, layout.artwork));
    CHECK(Inside(island.shape, layout.title));
    CHECK(Inside(island.shape, layout.subtitle));
    CHECK(Inside(island.shape, layout.play));
    CHECK(Inside(island.shape, layout.seekTrack));
    CHECK(Inside(island.shape, layout.divider));
    CHECK(Inside(island.shape, layout.prayerValue));
    for (const Rect& chip : layout.chips) {
        CHECK(Inside(island.shape, chip));
    }
    for (const Rect& row : layout.prayerRows) {
        CHECK(Inside(island.shape, row));
    }
}

TEST_CASE("two and three sessions get a switcher under the scrub bar", "[panel]") {
    const IslandLayout island = OpenPanel();

    const PanelLayout two = di::ui::ComputePanelLayout(island, WithSessions(2));
    REQUIRE(two.chips.size() == 2);
    CHECK(two.chips[0].right <= two.chips[1].left);
    CHECK(two.chips[0].top >= two.seekTrack.bottom);
    CHECK(two.chips[0].bottom <= two.divider.top);

    const PanelLayout three = di::ui::ComputePanelLayout(island, WithSessions(3));
    REQUIRE(three.chips.size() == 3);
    for (std::size_t i = 1; i < three.chips.size(); ++i) {
        CHECK(three.chips[i - 1].right <= three.chips[i].left);
    }
    // Three chips share the row evenly, and none of them is wider than the cap.
    CHECK(three.chips[0].Width() == Approx(three.chips[2].Width()));
    CHECK(three.chips[0].Width() <= di::ui::panel::kChipMaxWidth + 0.01f);
    CHECK(three.chips[2].right == Approx(island.shape.right - di::ui::panel::kPadding));
}

TEST_CASE("more sessions than the row can hold are counted", "[panel]") {
    const IslandLayout island = OpenPanel();
    const PanelLayout layout = di::ui::ComputePanelLayout(island, WithSessions(3, 2));

    REQUIRE(layout.chips.size() == 3);
    CHECK(layout.moreChip.Width() > 0.0f);
    CHECK(di::ui::HitTestPanel(layout, {layout.moreChip.CenterX(), layout.moreChip.CenterY()}).target ==
          PanelTarget::MoreSessions);
    CHECK(layout.moreChip.left >= layout.chips.back().right);
    CHECK(layout.moreChip.right == Approx(island.shape.right - di::ui::panel::kPadding));
}

TEST_CASE("a session with no timeline gets no scrub bar and a higher switcher", "[panel]") {
    const IslandLayout island = OpenPanel();

    const PanelLayout seekable = di::ui::ComputePanelLayout(island, WithSessions(2));
    MediaView flat = WithSessions(2);
    flat.canSeek = false;
    const PanelLayout live = di::ui::ComputePanelLayout(island, flat);

    CHECK(seekable.hasSeekBar);
    CHECK_FALSE(live.hasSeekBar);
    CHECK(live.seekTrack.Width() == 0.0f);

    // With no bar the switcher moves up into the space it left, and still clears
    // the divider.
    CHECK(live.chips[0].top < seekable.chips[0].top);
    CHECK(live.chips[0].bottom <= live.divider.top);
}

TEST_CASE("nothing playing leaves the transport unclickable", "[panel]") {
    const IslandLayout island = OpenPanel();
    MediaView empty;
    empty.title = L"Nothing playing";
    const PanelLayout layout = di::ui::ComputePanelLayout(island, empty);

    CHECK_FALSE(layout.hasSession);
    CHECK(layout.chips.empty());
    CHECK_FALSE(layout.hasSeekBar);
    const auto& shortcut = layout.demosButton;
    CHECK(shortcut.top > layout.artwork.bottom);
    CHECK(shortcut.bottom < layout.divider.top);
    CHECK(di::ui::HitTestPanel(layout, {shortcut.CenterX(), shortcut.CenterY()}).target ==
          PanelTarget::Demos);
    const auto active = di::ui::ComputePanelLayout(island, SingleSession(true));
    CHECK(active.demosButton.Width() == 0.0f);

    const PanelHit hit = di::ui::HitTestPanel(layout, Point{layout.play.CenterX(), layout.play.CenterY()});
    CHECK(hit.target == PanelTarget::None);
}

TEST_CASE("the transport buttons are hit where they are drawn", "[panel]") {
    const IslandLayout island = OpenPanel();
    const PanelLayout layout = di::ui::ComputePanelLayout(island, SingleSession(true));

    CHECK(di::ui::HitTestPanel(layout, Point{layout.play.CenterX(), layout.play.CenterY()}).target ==
          PanelTarget::PlayPause);
    CHECK(di::ui::HitTestPanel(layout, Point{layout.previous.CenterX(), layout.previous.CenterY()})
              .target == PanelTarget::Previous);
    CHECK(di::ui::HitTestPanel(layout, Point{layout.next.CenterX(), layout.next.CenterY()}).target ==
          PanelTarget::Next);

    // Just outside the circle is not a press on the button.
    CHECK(di::ui::HitTestPanel(layout, Point{layout.play.left - 2.0f, layout.play.CenterY()}).target !=
          PanelTarget::PlayPause);
}

TEST_CASE("a press on the scrub bar becomes a fraction of the track", "[panel]") {
    const IslandLayout island = OpenPanel();
    const PanelLayout layout = di::ui::ComputePanelLayout(island, SingleSession(true));

    const float quarter = layout.seekTrack.left + layout.seekTrack.Width() * 0.25f;
    const PanelHit hit = di::ui::HitTestPanel(layout, Point{quarter, layout.seekTrack.CenterY()});
    CHECK(hit.target == PanelTarget::Seek);
    CHECK(hit.seekFraction == Approx(0.25f).margin(0.01f));

    // The bar is thin, so the target is taller than the bar itself.
    const PanelHit above =
        di::ui::HitTestPanel(layout, Point{quarter, layout.seekTrack.top - 4.0f});
    CHECK(above.target == PanelTarget::Seek);

    // Clamped at the ends rather than overshooting.
    const PanelHit end = di::ui::HitTestPanel(layout, Point{layout.seekTrack.right, layout.seekTrack.CenterY()});
    CHECK(end.seekFraction == Approx(1.0f));
}

TEST_CASE("each switcher chip is hit as its own session", "[panel]") {
    const IslandLayout island = OpenPanel();
    const PanelLayout layout = di::ui::ComputePanelLayout(island, WithSessions(3));

    for (std::size_t i = 0; i < layout.chips.size(); ++i) {
        const PanelHit hit = di::ui::HitTestPanel(
            layout, Point{layout.chips[i].CenterX(), layout.chips[i].CenterY()});
        CHECK(hit.target == PanelTarget::Chip);
        CHECK(hit.chipIndex == i);
    }
}

TEST_CASE("a press outside every control is not a control", "[panel]") {
    const IslandLayout island = OpenPanel();
    const PanelLayout layout = di::ui::ComputePanelLayout(island, SingleSession(true));

    // The prayer half belongs to Phase 3 and has nothing to press yet.
    const PanelHit prayer = di::ui::HitTestPanel(
        layout, Point{layout.prayerValue.CenterX(), layout.prayerValue.CenterY()});
    CHECK(prayer.target == PanelTarget::None);
}

TEST_CASE("app names read like product names", "[media]") {
    using di::media::FriendlyAppName;

    CHECK(FriendlyAppName("Spotify.exe") == L"Spotify");
    CHECK(FriendlyAppName("C:\\Program Files\\VideoLAN\\VLC\\vlc.exe") == L"VLC");
    CHECK(FriendlyAppName("Microsoft.ZuneMusic_8wekyb3d8bbwe!Microsoft.ZuneMusic") == L"Media Player");
    CHECK(FriendlyAppName("MSEdge") == L"Microsoft Edge");

    // An app the island has not met before still gets something worth showing.
    const std::wstring unknown = FriendlyAppName("SomePublisher.MyMusicApp_1234!SomePublisher.MyMusicApp");
    CHECK(unknown == L"My Music App");
    CHECK(FriendlyAppName("").empty() == false);
}

TEST_CASE("themes differ in surface, mode and accent", "[theme]") {
    using di::ui::ThemeFor;
    using di::ui::ThemeRequest;

    const di::ui::Theme dark = ThemeFor(ThemeRequest{});
    di::ui::ThemeRequest lightRequest;
    lightRequest.light = true;
    const di::ui::Theme light = ThemeFor(lightRequest);

    // A light surface is brighter than a dark one and its text is darker.
    CHECK(light.surfaceTop.r > dark.surfaceTop.r);
    CHECK(light.textPrimary.r < dark.textPrimary.r);

    // Every skin gives a different surface.
    di::ui::ThemeRequest plumRequest;
    plumRequest.skin = "plum";
    const di::ui::Theme plum = ThemeFor(plumRequest);
    CHECK(plum.surfaceTop.r != Approx(dark.surfaceTop.r));

    // An unknown skin falls back to the first one rather than to nothing.
    di::ui::ThemeRequest unknown;
    unknown.skin = "not-a-skin";
    CHECK(ThemeFor(unknown).surfaceTop.r == Approx(dark.surfaceTop.r));

    // The accent follows the hue the user picked.
    di::ui::ThemeRequest green;
    green.accentHue = 140.0;
    const di::ui::Theme greenTheme = ThemeFor(green);
    CHECK(greenTheme.accent.g > greenTheme.accent.r);
    CHECK(greenTheme.accent.g > greenTheme.accent.b);

    di::ui::ThemeRequest rose;
    rose.accentHue = 335.0;
    const di::ui::Theme roseTheme = ThemeFor(rose);
    CHECK(roseTheme.accent.r > roseTheme.accent.g);

    // Every skin has a name and a key, and the menu lists them all.
    for (const di::ui::Skin& skin : di::ui::AllSkins()) {
        CHECK(std::string(skin.key).empty() == false);
        CHECK(std::wstring(skin.name).empty() == false);
    }
    CHECK(di::ui::AllSkins().size() >= 5);
}

TEST_CASE("the panel carries its own appearance strip", "[panel]") {
    const IslandLayout island = OpenPanel();
    const PanelLayout layout = di::ui::ComputePanelLayout(island, SingleSession(true));

    CHECK(layout.skinSwatches.size() == di::ui::AllSkins().size());
    CHECK(layout.accentSwatches.size() == di::ui::AllAccents().size());
    CHECK(layout.lightToggle.Width() > 0.0f);

    // Below the day's times, inside the panel, and the three groups in order.
    for (const Rect& swatch : layout.skinSwatches) {
        CHECK(Inside(island.shape, swatch));
        CHECK(swatch.top > layout.prayerRows.back().bottom);
    }
    for (const Rect& dot : layout.accentSwatches) {
        CHECK(Inside(island.shape, dot));
    }
    // One row: surfaces, a hairline, the accents, then the light switch.
    CHECK(layout.skinSwatches.back().right < layout.swatchDivider.left);
    CHECK(layout.swatchDivider.right < layout.accentSwatches.front().left);
    CHECK(layout.accentSwatches.back().right < layout.lightToggle.left);
    for (const Rect& swatch : layout.skinSwatches) {
        CHECK(swatch.Height() == Approx(layout.accentSwatches.front().Height()));
    }
}

TEST_CASE("each swatch is hit as itself", "[panel]") {
    const IslandLayout island = OpenPanel();
    const PanelLayout layout = di::ui::ComputePanelLayout(island, SingleSession(true));

    for (std::size_t i = 0; i < layout.skinSwatches.size(); ++i) {
        const PanelHit hit = di::ui::HitTestPanel(
            layout, Point{layout.skinSwatches[i].CenterX(), layout.skinSwatches[i].CenterY()});
        CHECK(hit.target == PanelTarget::SkinSwatch);
        CHECK(hit.chipIndex == i);
    }

    const PanelHit toggle = di::ui::HitTestPanel(
        layout, Point{layout.lightToggle.CenterX(), layout.lightToggle.CenterY()});
    CHECK(toggle.target == PanelTarget::LightToggle);

    for (std::size_t i = 0; i < layout.accentSwatches.size(); ++i) {
        const PanelHit hit = di::ui::HitTestPanel(
            layout, Point{layout.accentSwatches[i].CenterX(), layout.accentSwatches[i].CenterY()});
        CHECK(hit.target == PanelTarget::AccentSwatch);
        CHECK(hit.chipIndex == i);
    }
}

TEST_CASE("the tray icon is a pill, not an empty square", "[icon]") {
    // A broken mask shows up as a solid white box in the notification area, so
    // these are the properties that catch it: some pixels are transparent, some
    // are opaque, and the middle is the body colour rather than white.
    for (const int extent : {16, 20, 24, 32}) {
        const di::ui::IconImage icon = di::ui::RenderIslandIcon(extent);
        REQUIRE(icon.width == extent);
        REQUIRE(icon.height == extent);
        REQUIRE(icon.pixels.size() == static_cast<std::size_t>(extent) * static_cast<std::size_t>(extent));

        // The corners are outside the capsule and must be fully transparent.
        CHECK(icon.AlphaAt(0, 0) == 0);
        CHECK(icon.AlphaAt(extent - 1, extent - 1) == 0);

        // The middle of the pill is fully opaque.
        CHECK(icon.AlphaAt(extent / 2, extent / 2) == 255);

        // Count what is what: a real icon has both transparent and opaque pixels.
        int transparent = 0;
        int opaque = 0;
        for (int y = 0; y < extent; ++y) {
            for (int x = 0; x < extent; ++x) {
                const std::uint8_t alpha = icon.AlphaAt(x, y);
                transparent += (alpha == 0) ? 1 : 0;
                opaque += (alpha == 255) ? 1 : 0;
            }
        }
        CHECK(transparent > extent);          // the corners at least
        CHECK(opaque > extent);               // a real body, not a hairline

        // And the body is not pure white: it carries a dark rim, so it reads on a
        // light taskbar too.
        const std::uint32_t centre = icon.pixels[static_cast<std::size_t>(extent / 2) *
                                                     static_cast<std::size_t>(extent) +
                                                 static_cast<std::size_t>(extent / 2)];
        const std::uint32_t red = (centre >> 16) & 0xFFu;
        CHECK(red < 255u);
        CHECK(red > 150u);
    }
}

TEST_CASE("the default panel is tall enough for everything it draws", "[panel]") {
    // The numbers come from the layout's own constants, so a taller row or a
    // bigger countdown cannot make the content overflow the shape again without
    // this failing.
    const di::ui::Metrics metrics;
    CHECK(metrics.expandedHeight >= di::ui::panel::kRequiredHeight);

    const IslandLayout island = OpenPanel();
    const PanelLayout layout = di::ui::ComputePanelLayout(island, WithSessions(3));

    for (const Rect& row : layout.prayerRows) {
        CHECK(Inside(island.shape, row));
    }
    for (const Rect& swatch : layout.skinSwatches) {
        CHECK(Inside(island.shape, swatch));
        CHECK(swatch.top > layout.prayerRows.back().bottom);
    }
    for (const Rect& dot : layout.accentSwatches) {
        CHECK(Inside(island.shape, dot));
        CHECK(dot.top > layout.prayerRows.back().bottom);
    }
    CHECK(Inside(island.shape, layout.lightToggle));

    // And the prayer block clears the divider above it.
    CHECK(layout.prayerLabel.top > layout.divider.bottom);
    CHECK(layout.prayerRows.front().top >= layout.prayerLabel.top);
}

TEST_CASE("Settings has its own hit target with and without media", "[panel]") {
    for (const MediaView& media : {MediaView{}, SingleSession(false), SingleSession(true)}) {
        for (float width : {384.0f, 404.0f, 480.0f}) {
            di::ui::Metrics metrics;
            metrics.expandedWidth = width;
            metrics.expandedHeight = di::ui::panel::kRequiredHeight;
            const auto island = di::ui::ComputeIslandLayout(metrics, 1.0f);
            const auto layout = di::ui::ComputePanelLayout(island, media);
            const auto& button = layout.settingsButton;
            CHECK(Inside(island.shape, button));
            CHECK(button.top > layout.remaining.bottom);
            CHECK(button.bottom < layout.skinSwatches.front().top);
            CHECK(button.right < layout.prayerRows.front().left);
            CHECK(button.Height() >= 32.0f);
            for (float x : {button.left + 3.0f, button.CenterX(), button.right - 3.0f}) {
                CHECK(di::ui::HitTestPanel(layout, {x, button.CenterY()}).target ==
                      PanelTarget::Settings);
            }
            CHECK(di::ui::HitTestPanel(layout, {button.right + 2.0f, button.CenterY()}).target ==
                  PanelTarget::None);
        }
    }
}
