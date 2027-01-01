// Renders the island off-screen and writes PNG previews.
//
// The point of this tool is honesty: it builds the same ui::Renderer the
// application builds, draws the same ui::ComputeIslandLayout, and draws into an
// off-screen bitmap instead of the layered window's. Every pixel in a
// preview comes from the shipping drawing code, so a preview cannot drift away
// from what the widget actually paints.
//
// Usage: DynamicIslandPreview [output-directory]

#include <windows.h>
#include "platform/Thumbnail.h"
#include <objbase.h>
#include <wincodec.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <string>
#include <utility>
#include <vector>

#include "core/Com.h"
#include "media/FakeMediaSource.h"
#include "media/MediaController.h"
#include "ui/Layout.h"
#include "ui/MediaView.h"
#include "ui/Renderer.h"
#include "ui/SettingsModel.h"
#include "ui/SettingsView.h"
#include "platform/SystemTheme.h"
#include "ui/Theme.h"

namespace {

struct PreviewCase {
    const wchar_t* name;
    float progress;  // 0 collapsed, 1 expanded
    float scale;     // 1.0 is 100% DPI, 1.5 is 150%
    int sessions;    // media sessions to put in the panel, 0 for none
    bool timeline;   // whether those sessions report a seekable timeline
    bool brokenArtwork;  // hand the renderer artwork bytes that will not decode
    bool lightTheme;     // the light surface instead of the dark one
    const char* skin = nullptr;
    double hour = -1;  // Set for the daily dashboard
    bool fasting = false;
    int visits = 1;  // Consecutive pointer entries to render in the same panel
    std::chrono::sys_days date = std::chrono::year{2026}/12/25;
};

// The panel is drawn with one, two and three sessions so the switcher, the
// single-session layout and the awkward cases can be looked at side by side.
constexpr PreviewCase kCases[] = {
    {L"home", 1, 1.5f, 3, true, false, false, nullptr, 10.7},
    {L"adhkar-daily", 1, 1.5f, 0, false, false, false, nullptr, 10.7, false, 12},
    {L"adhkar-ramadan", 1, 1.5f, 0, false, false, false, nullptr, 17.6, true,
        18, std::chrono::year{2027}/2/16},
    {L"adhkar-hajj", 1, 1.5f, 0, false, false, true, nullptr, 5.4, false,
        14, std::chrono::year{2027}/5/9},
    {L"morning", 1, 2, 0, false, false, true, nullptr, 6.3},
    {L"evening", 1, 2, 0, false, false, false, nullptr, 16.5, true},
    {L"night", 1, 1.5f, 1, true, false, false, nullptr, 21.5},
    {L"pill-100", 0.0f, 1.0f, 0, false, false},
    {L"idle", 1.0f, 1.0f, 0, false, false},
    {L"panel-100", 1.0f, 1.0f, 1, true, false},
    {L"opening-100", 0.55f, 1.0f, 0, false, false},
    {L"pill-150", 0.0f, 1.5f, 0, false, false},
    {L"panel-150", 1.0f, 1.5f, 1, true, false},
    {L"sessions-two", 1.0f, 1.0f, 2, true, false},
    {L"sessions-three", 1.0f, 1.0f, 3, true, false},
    {L"sessions-overflow", 1.0f, 1.5f, 4, true, false},
    {L"sessions-three-150", 1.0f, 1.5f, 3, true, false},
    {L"no-timeline", 1.0f, 1.0f, 1, false, false},
    {L"artwork-broken", 1.0f, 1.0f, 1, true, true, false},
    // The light surface, so a palette that reads badly is visible here rather
    // than on someone's desktop.
    {L"theme-light", 1.0f, 1.0f, 2, true, false, true},
    // The same two shapes on a second surface, so the palettes can be compared
    // side by side rather than one at a time.
    {L"pill-graphite", 0.0f, 1.0f, 0, false, false, false, "graphite"},
    {L"panel-graphite", 1.0f, 1.0f, 1, true, false, false, "graphite"},
};

// Room around the island in the composed previews, in pixels, so the shadow is
// visible against something other than the image edge.
constexpr int kCompositeMargin = 56;

std::wstring Join(const std::wstring& directory, const std::wstring& name) {
    if (directory.empty()) {
        return name;
    }
    if (directory.back() == L'\\' || directory.back() == L'/') {
        return directory + name;
    }
    return directory + L"\\" + name;
}

bool EncodePng(IWICImagingFactory* imaging, IWICBitmapSource* source, const std::wstring& path) {
    di::Com<IWICStream> stream;
    if (FAILED(imaging->CreateStream(stream.Put())) ||
        FAILED(stream->InitializeFromFilename(path.c_str(), GENERIC_WRITE))) {
        std::fwprintf(stderr, L"cannot open %ls for writing\n", path.c_str());
        return false;
    }

    di::Com<IWICBitmapEncoder> encoder;
    if (FAILED(imaging->CreateEncoder(GUID_ContainerFormatPng, nullptr, encoder.Put())) ||
        FAILED(encoder->Initialize(stream.Get(), WICBitmapEncoderNoCache))) {
        std::fwprintf(stderr, L"cannot start the PNG encoder for %ls\n", path.c_str());
        return false;
    }

    di::Com<IWICBitmapFrameEncode> frame;
    di::Com<IPropertyBag2> properties;
    if (FAILED(encoder->CreateNewFrame(frame.Put(), properties.Put())) ||
        FAILED(frame->Initialize(properties.Get()))) {
        return false;
    }

    UINT width = 0;
    UINT height = 0;
    if (FAILED(source->GetSize(&width, &height))) {
        return false;
    }
    if (FAILED(frame->SetSize(width, height))) {
        return false;
    }

    WICPixelFormatGUID format = GUID_WICPixelFormat32bppBGRA;
    if (FAILED(frame->SetPixelFormat(&format))) {
        return false;
    }
    if (FAILED(frame->WriteSource(source, nullptr)) || FAILED(frame->Commit())) {
        return false;
    }

    return SUCCEEDED(encoder->Commit());
}

// PNG stores straight alpha, so premultiplied pixels have to be converted first
// or semi-transparent edges come out too dark.
bool SavePng(IWICImagingFactory* imaging, IWICBitmap* bitmap, const std::wstring& path) {
    di::Com<IWICFormatConverter> converter;
    if (FAILED(imaging->CreateFormatConverter(converter.Put())) ||
        FAILED(converter->Initialize(bitmap, GUID_WICPixelFormat32bppBGRA, WICBitmapDitherTypeNone,
                                     nullptr, 0.0, WICBitmapPaletteTypeCustom))) {
        return false;
    }
    return EncodePng(imaging, converter.Get(), path);
}

// A neutral wallpaper to judge the island against: a dark blue-grey gradient with
// one soft light, close to what a real desktop looks like behind it.
void FillWallpaper(BYTE* pixels, int width, int height, int stride) {
    for (int y = 0; y < height; ++y) {
        const float vertical = (height > 1) ? static_cast<float>(y) / static_cast<float>(height - 1) : 0.0f;
        for (int x = 0; x < width; ++x) {
            const float horizontal =
                (width > 1) ? static_cast<float>(x) / static_cast<float>(width - 1) : 0.0f;

            float r = 0.121f + (0.043f - 0.121f) * vertical;
            float g = 0.176f + (0.063f - 0.176f) * vertical;
            float b = 0.243f + (0.086f - 0.243f) * vertical;

            // Soft light near the upper left, like a window in the room.
            const float dx = horizontal - 0.24f;
            const float dy = vertical - 0.08f;
            const float glow = std::max(0.0f, 1.0f - std::sqrt(dx * dx + dy * dy) * 1.9f);
            const float light = glow * glow * 0.16f;
            r += light;
            g += light * 0.98f;
            b += light * 0.92f;

            const auto quantise = [](float value) {
                return static_cast<BYTE>(std::lround(std::clamp(value, 0.0f, 1.0f) * 255.0f));
            };

            BYTE* pixel = pixels + static_cast<size_t>(y) * static_cast<size_t>(stride) +
                          static_cast<size_t>(x) * 4u;
            pixel[0] = quantise(b);
            pixel[1] = quantise(g);
            pixel[2] = quantise(r);
            pixel[3] = 255;
        }
    }
}

// Places the island's own pixels over the wallpaper. Both sides are
// premultiplied, so a single source-over blend is exact: out = src + dst * (1-a).
bool WriteComposite(IWICImagingFactory* imaging, IWICBitmap* island, const std::wstring& path) {
    UINT islandWidth = 0;
    UINT islandHeight = 0;
    if (FAILED(island->GetSize(&islandWidth, &islandHeight))) {
        return false;
    }

    const int width = static_cast<int>(islandWidth) + 2 * kCompositeMargin;
    const int height = static_cast<int>(islandHeight) + 2 * kCompositeMargin;

    di::Com<IWICBitmap> canvas;
    if (FAILED(imaging->CreateBitmap(static_cast<UINT>(width), static_cast<UINT>(height),
                                     GUID_WICPixelFormat32bppPBGRA, WICBitmapCacheOnLoad,
                                     canvas.Put()))) {
        return false;
    }

    {
        WICRect area{0, 0, width, height};
        di::Com<IWICBitmapLock> lock;
        if (FAILED(canvas->Lock(&area, WICBitmapLockWrite, lock.Put()))) {
            return false;
        }

        UINT stride = 0;
        UINT size = 0;
        BYTE* pixels = nullptr;
        if (FAILED(lock->GetStride(&stride)) || FAILED(lock->GetDataPointer(&size, &pixels))) {
            return false;
        }
        FillWallpaper(pixels, width, height, static_cast<int>(stride));

        WICRect islandArea{0, 0, static_cast<int>(islandWidth), static_cast<int>(islandHeight)};
        di::Com<IWICBitmapLock> sourceLock;
        if (SUCCEEDED(island->Lock(&islandArea, WICBitmapLockRead, sourceLock.Put()))) {
            UINT sourceStride = 0;
            UINT sourceSize = 0;
            BYTE* source = nullptr;
            if (SUCCEEDED(sourceLock->GetStride(&sourceStride)) &&
                SUCCEEDED(sourceLock->GetDataPointer(&sourceSize, &source))) {
                for (UINT y = 0; y < islandHeight; ++y) {
                    const BYTE* from = source + static_cast<size_t>(y) * sourceStride;
                    BYTE* to = pixels + static_cast<size_t>(y + kCompositeMargin) * stride +
                               static_cast<size_t>(kCompositeMargin) * 4u;
                    for (UINT x = 0; x < islandWidth; ++x) {
                        const unsigned int alpha = from[static_cast<size_t>(x) * 4u + 3u];
                        const unsigned int inverse = 255u - alpha;
                        for (int channel = 0; channel < 3; ++channel) {
                            const unsigned int over =
                                static_cast<unsigned int>(from[static_cast<size_t>(x) * 4u +
                                                               static_cast<size_t>(channel)]) +
                                static_cast<unsigned int>(
                                    to[static_cast<size_t>(x) * 4u + static_cast<size_t>(channel)]) *
                                    inverse / 255u;
                            to[static_cast<size_t>(x) * 4u + static_cast<size_t>(channel)] =
                                static_cast<BYTE>(std::min(over, 255u));
                        }
                        to[static_cast<size_t>(x) * 4u + 3u] = 255;
                    }
                }
            }
        }
    }

    return SavePng(imaging, canvas.Get(), path);
}

// --- sample media sessions -------------------------------------------------

struct SampleSession {
    const char* id;
    const wchar_t* app;
    const wchar_t* title;
    const wchar_t* artist;
    const wchar_t* album;
    bool playing;
    double position;
    double duration;
    bool hasTimeline;
    int artworkIndex;  // 0 means the app publishes no artwork
};

constexpr SampleSession kSamples[] = {
    {"spotify", L"Spotify", L"Lose Yourself", L"Eminem", L"8 Mile", true, 47.0, 326.0, true, 1},
    {"msedge", L"Microsoft Edge", L"Native Windows apps, rebuilt", L"Microsoft Developer", L"",
     false, 0.0, 0.0, false, 2},
    {"vlc", L"VLC", L"Blade Runner 2049", L"Hans Zimmer",
     L"Original Motion Picture Soundtrack", true, 723.0, 2671.0, true, 3},
    {"radio", L"Radio", L"News", L"", L"", false, 0.0, 0.0, false, 0},
};

// A cover the preview can really draw: a gradient with a light and a printed
// band, encoded to PNG and then read back as bytes. Those bytes go through the
// same decoder and the same drawing path a real album cover takes, so what the
// preview shows is what a session with artwork produces.
std::vector<std::uint8_t> MakeArtwork(IWICImagingFactory* imaging, const std::wstring& directory,
                                     int index) {
    constexpr UINT kSize = 128;

    di::Com<IWICBitmap> bitmap;
    if (FAILED(imaging->CreateBitmap(kSize, kSize, GUID_WICPixelFormat32bppPBGRA,
                                     WICBitmapCacheOnLoad, bitmap.Put()))) {
        return {};
    }

    WICRect area{0, 0, static_cast<int>(kSize), static_cast<int>(kSize)};
    di::Com<IWICBitmapLock> lock;
    if (FAILED(bitmap->Lock(&area, WICBitmapLockWrite, lock.Put()))) {
        return {};
    }

    UINT stride = 0;
    UINT bufferSize = 0;
    BYTE* pixels = nullptr;
    if (FAILED(lock->GetStride(&stride)) || FAILED(lock->GetDataPointer(&bufferSize, &pixels))) {
        return {};
    }

    // One palette per app, so three covers are told apart at a glance.
    const float palette[3][3] = {{0.10f, 0.58f, 0.38f}, {0.22f, 0.40f, 0.78f}, {0.66f, 0.26f, 0.52f}};
    const int tone = std::clamp(index - 1, 0, 2);

    for (UINT y = 0; y < kSize; ++y) {
        for (UINT x = 0; x < kSize; ++x) {
            const float u = static_cast<float>(x) / static_cast<float>(kSize - 1);
            const float v = static_cast<float>(y) / static_cast<float>(kSize - 1);

            float r = palette[tone][0] * (0.45f + 0.55f * v);
            float g = palette[tone][1] * (0.40f + 0.60f * v);
            float b = palette[tone][2] * (0.35f + 0.65f * v);

            const float dx = u - 0.32f;
            const float dy = v - 0.28f;
            const float glow = std::max(0.0f, 1.0f - std::sqrt(dx * dx + dy * dy) * 2.4f);
            r += glow * 0.42f;
            g += glow * 0.40f;
            b += glow * 0.34f;

            // A printed band across the lower third, the way a sleeve carries its
            // label.
            if (v > 0.66f && v < 0.80f) {
                r *= 0.55f;
                g *= 0.55f;
                b *= 0.58f;
            }

            const auto quantise = [](float value) {
                return static_cast<BYTE>(std::lround(std::clamp(value, 0.0f, 1.0f) * 255.0f));
            };

            BYTE* pixel = pixels + static_cast<size_t>(y) * stride + static_cast<size_t>(x) * 4u;
            pixel[0] = quantise(b);
            pixel[1] = quantise(g);
            pixel[2] = quantise(r);
            pixel[3] = 255;
        }
    }
    lock.Reset();

    const std::wstring path = Join(directory, L"artwork-sample-" + std::to_wstring(index) + L".png");
    if (!SavePng(imaging, bitmap.Get(), path)) {
        return {};
    }

    di::Com<IWICStream> stream;
    std::vector<std::uint8_t> thumbnail;
    if (SUCCEEDED(imaging->CreateStream(stream.Put())) &&
        SUCCEEDED(stream->InitializeFromFilename(path.c_str(), GENERIC_READ))) {
        thumbnail = di::platform::ReadThumbnail(stream.Get());
    }
    stream.Reset();
    _wremove(path.c_str());
    return thumbnail;
}

// Fills a fake source with the sample sessions the panel is drawn with.
void SetupMedia(const PreviewCase& preview, IWICImagingFactory* imaging,
                const std::wstring& directory, di::media::FakeMediaSource& source,
                std::vector<std::vector<std::uint8_t>>& artwork) {
    const int count = std::min(preview.sessions, static_cast<int>(std::size(kSamples)));
    for (int i = 0; i < count; ++i) {
        const SampleSession& sample = kSamples[i];

        di::media::SessionState session;
        session.id = sample.id;
        session.appName = sample.app;
        session.track.title = sample.title;
        session.track.artist = sample.artist;
        session.track.album = sample.album;
        session.state = sample.playing ? di::media::PlaybackState::Playing
                                       : di::media::PlaybackState::Paused;

        if (preview.timeline && sample.hasTimeline) {
            session.timeline.present = true;
            session.timeline.positionSeconds = sample.position;
            session.timeline.durationSeconds = sample.duration;
        }

        if (sample.artworkIndex > 0) {
            // A distinct key for the broken case, so it cannot mark the good
            // cover of a later case as undecodable.
            session.artworkKey = (preview.brokenArtwork ? "sample-broken-" : "sample-") +
                                 std::to_string(sample.artworkIndex);
            artwork.push_back(preview.brokenArtwork
                                  ? std::vector<std::uint8_t>(64, 0x00)
                                  : MakeArtwork(imaging, directory, sample.artworkIndex));
            source.SetArtwork(session.id, session.artworkKey, artwork.back());
        }

        source.AddSession(std::move(session));
    }
}

// Renders one case into a fresh bitmap and writes both the transparent image and
// the composed one.
bool Paint(di::ui::Renderer& renderer, IWICBitmap* bitmap, const di::ui::Frame& frame,
           int width, int height, unsigned dpi) {
    WICRect area{0, 0, width, height};
    di::Com<IWICBitmapLock> lock;
    if (FAILED(bitmap->Lock(&area, WICBitmapLockWrite, lock.Put()))) return false;
    UINT stride = 0, bytes = 0;
    BYTE* pixels = nullptr;
    if (FAILED(lock->GetStride(&stride)) || FAILED(lock->GetDataPointer(&bytes, &pixels)) ||
        !pixels || stride % 4 || stride < static_cast<UINT>(width) * 4u ||
        bytes < stride * static_cast<UINT>(height)) return false;
    di::ui::Raster target(reinterpret_cast<std::uint32_t*>(pixels), width, height,
                          static_cast<int>(stride / 4), static_cast<float>(dpi) / 96);
    return renderer.Draw(&target, frame);
}

bool RenderCase(IWICImagingFactory* imaging, di::ui::Renderer& renderer,
                di::ui::Metrics metrics, const PreviewCase& preview,
                const std::wstring& directory) {
    // Each case picks its own look, so a palette that reads badly shows up here.
    di::ui::ThemeRequest themeRequest;
    themeRequest.skin =
        preview.skin != nullptr ? preview.skin : (preview.lightTheme ? "graphite" : "midnight");
    themeRequest.light = preview.lightTheme;
    // The accent the program ships with, so the pictures are what a fresh
    // install looks like rather than the Windows blue.
    themeRequest.accentHue = di::config::Defaults().theme.accentHue;
    const di::ui::Theme theme = di::platform::ThemeForSystem(themeRequest);
    if (preview.hour >= 0) {
        metrics.expandedHeight = di::ui::HomeHeight(preview.sessions > 0, preview.timeline,
                                                   preview.sessions > 1, preview.fasting);
    } else {
        metrics.expandedHeight = std::max(metrics.expandedHeight,
            di::ui::panel::kRequiredHeight + di::ui::kDhikrHeight);
    }
    const float scale = preview.scale;
    const unsigned int dpi = static_cast<unsigned int>(std::lround(96.0f * scale));

    const int pixelWidth =
        std::max(1, static_cast<int>(std::lround(di::ui::WindowDipWidth(metrics, preview.progress) * scale)));
    const int pixelHeight =
        std::max(1, static_cast<int>(std::lround(di::ui::WindowDipHeight(metrics, preview.progress) * scale)));

    di::Com<IWICBitmap> bitmap;
    if (FAILED(imaging->CreateBitmap(static_cast<UINT>(pixelWidth), static_cast<UINT>(pixelHeight),
                                     GUID_WICPixelFormat32bppPBGRA, WICBitmapCacheOnLoad,
                                     bitmap.Put()))) {
        return false;
    }

    // The panel is drawn from the same media controller the application uses,
    // driven by a fake source instead of Windows.
    di::media::FakeMediaSource source;
    di::media::MediaController controller(source);
    std::vector<std::vector<std::uint8_t>> artwork;
    SetupMedia(preview, imaging, directory, source, artwork);
    controller.Refresh();

    di::ui::Frame frame;
    frame.layout = di::ui::ComputeIslandLayout(metrics, preview.progress);
    frame.theme = theme;
    auto prayer = di::ui::SamplePrayerView();
    frame.prayer = &prayer;
    auto season = di::prayer::Season::Daily;
    if (preview.hour >= 0) {
        using namespace std::chrono;
        const sys_days date = preview.date;
        const auto week = di::prayer::PlanWeek(date, {}, {}, {});
        season = di::prayer::AdhkarSeason("auto", date, preview.hour, week.days[0].maghrib);
        frame.dashboard = true;
        frame.daily.place = L"Cairo";
        frame.daily.date = di::prayer::DateLabel(date);
        frame.daily.audio = L"Mute 1 hr";
        frame.daily.sky = di::ui::SkyFor(week.days[0], preview.hour);
        frame.daily.showFast = preview.fasting;
        if (preview.fasting) {
            frame.daily.fast = di::prayer::FastingAt(week.days[0], week.days[0],
                                                      week.days[1], preview.hour);
        }
        prayer = di::ui::BuildPrayerView(week.days[0], week.days[1], {}, preview.hour);
    }
    frame.skinKey = themeRequest.skin;
    frame.lightSurface = themeRequest.light;
    frame.accentHue = themeRequest.accentHue;
    frame.hovered = preview.progress > 0.99f;
    frame.media = di::ui::BuildMediaView(controller);

    // Reuse the same bitmap and rotation as the app. A full cycle gives
    // each phrase its own preview for visual checks of Arabic shaping.
    const std::wstring base = Join(directory, std::wstring(L"preview-") + preview.name);
    di::prayer::Adhkar rotation;
    for (int visit = 1; visit <= preview.visits; ++visit) {
        rotation.Next(season);
        frame.dhikr = rotation.Current();
        if (!Paint(renderer, bitmap.Get(), frame, pixelWidth, pixelHeight, dpi)) return false;
        const auto path = preview.visits > 1 ? base + L"-" + std::to_wstring(visit) : base;
        if (!SavePng(imaging, bitmap.Get(), path + L"-alpha.png") ||
            !WriteComposite(imaging, bitmap.Get(), path + L".png")) return false;
    }

    std::wprintf(L"%ls: %dx%d pixels at %u DPI (%.0f%%), %d session(s)%ls\n", preview.name,
                 pixelWidth, pixelHeight, dpi, scale * 100.0f, preview.sessions,
                 preview.brokenArtwork ? L", artwork that will not decode" : L"");
    return true;
}

// The settings screen, drawn by the same renderer the application uses. A
// preview here is the screen's real output, not a mock-up, so a spacing mistake
// or a missing label shows up in CI before the program is run.
bool RenderSettings(IWICImagingFactory* imaging, di::ui::Renderer& renderer,
                    const std::wstring& directory) {
    constexpr float kScale = 2.0f;  // the screen at 200%, the way a modern display shows it
    const unsigned int dpi = static_cast<unsigned int>(std::lround(96.0f * kScale));
    const int pixelWidth = static_cast<int>(di::ui::settings::kWidth * kScale);

    // The theme the program ships with, accent included, so the picture is what
    // a fresh install looks like.
    di::ui::SettingsModel model(di::config::Defaults());

    di::ui::ThemeRequest request;
    request.skin = model.Settings().theme.skin;
    request.light = model.Settings().theme.light;
    request.accentHue = model.Settings().theme.accentHue;
    const di::ui::Theme theme = di::platform::ThemeForSystem(request);

    di::ui::Frame frame;
    frame.theme = theme;
    frame.accentHue = request.accentHue;
    frame.settingsOpen = true;
    frame.settings = &model;
    frame.settingsFocus = model.Focus();
    frame.layout.shape = di::ui::Rect{0.0f, 0.0f, di::ui::settings::kWidth,
                                      di::ui::settings::kHeight};
    frame.layout.cornerRadius = 22.0f;
    frame.settingsLayout =
        di::ui::ComputeSettingsLayout(model, frame.layout.shape, 0.0f);

    // Anything drawn at the settings screen's size, saved under its own name.
    const auto drawFrame = [&](di::ui::Frame& shape, const std::wstring& name) {
        const int pixelHeight = static_cast<int>(shape.layout.shape.Height() * kScale);
        di::Com<IWICBitmap> bitmap;
        if (FAILED(imaging->CreateBitmap(static_cast<UINT>(pixelWidth),
                                         static_cast<UINT>(pixelHeight),
                                         GUID_WICPixelFormat32bppPBGRA, WICBitmapCacheOnLoad,
                                         bitmap.Put()))) {
            return false;
        }

        if (!Paint(renderer, bitmap.Get(), shape, pixelWidth, pixelHeight, dpi)) return false;

        const std::wstring base = Join(directory, name);
        if (!SavePng(imaging, bitmap.Get(), base + L"-alpha.png")) {
            return false;
        }
        return WriteComposite(imaging, bitmap.Get(), base + L".png");
    };

    // One page of the screen, drawn from the model it is handed.
    const auto renderPage = [&](di::ui::SettingsModel& pageModel, int page,
                                const std::wstring& name) {
        pageModel.SetTab(static_cast<di::ui::Tab>(page));
        const float pageHeight = di::ui::SettingsHeightFor(pageModel);
        frame.settings = &pageModel;
        frame.layout.shape = di::ui::Rect{0.0f, 0.0f, di::ui::settings::kWidth, pageHeight};
        frame.settingsFocus = pageModel.Focus();
        frame.settingsLayout =
            di::ui::ComputeSettingsLayout(pageModel, frame.layout.shape, 0.0f);
        return drawFrame(frame, name);
    };

    {
        using namespace std::chrono;
        di::ui::ToolView tool;
        tool.method = di::prayer::EgyptianGeneralAuthority().name;
        tool.week = di::prayer::PlanWeek(2026y/December/25, {}, {}, {});
        tool.cities = di::prayer::FindCities(L"");
        auto toolFrame = frame;
        toolFrame.layout.shape.bottom = 414;
        toolFrame.tool = &tool;
        tool.page = di::ui::Tool::Week;
        if (!drawFrame(toolFrame, L"preview-week")) return false;
        tool.page = di::ui::Tool::Cities;
        if (!drawFrame(toolFrame, L"preview-cities")) return false;
        tool.page = di::ui::Tool::Qibla;
        if (!drawFrame(toolFrame, L"preview-qibla")) return false;
        tool.page = di::ui::Tool::Shortcuts;
        if (!drawFrame(toolFrame, L"preview-shortcuts")) return false;
    }

    // Every page, so a page that does not fit or a row that overflows shows up
    // in CI rather than on the user's screen.
    for (int page = 0; page < di::ui::kTabCount; ++page) {
        if (!renderPage(model, page, L"preview-settings-" + std::to_wstring(page))) {
            return false;
        }
    }

    // The Sound page once files have been chosen: each row then carries a file
    // name in its own column beside its button. One name is deliberately longer
    // than the column so the picture shows where a long name is cut, and another
    // is short enough to show the column's normal look. Worth a picture of its
    // own, since the defaults only ever show "Auto".
    di::config::Settings withSound = di::config::Defaults();
    withSound.adhan.soundFile = "C:\\Users\\adhas\\Music\\adhan-maghrib.mp3";
    withSound.adhan.prayerSounds[0] =
        "C:\\Users\\adhas\\Music\\adhan-fajr-makkah-haram-1447-ramadan-laylatul-qadr-night-full-quality-320kbps.mp3";
    di::ui::SettingsModel chosen(withSound);
    if (!renderPage(chosen, static_cast<int>(di::ui::Tab::Sound),
                    L"preview-settings-3-chosen")) {
        return false;
    }

    di::config::Settings demos = di::config::Defaults();
    demos.adhan.soundFile = "demo:aaqib-azeez";
    di::ui::SettingsModel demoModel(demos);
    frame.previewId = "demo:shalqar";
    frame.previewSeconds = 49;
    request.light = true;
    frame.theme = di::ui::ThemeFor(request);
    if (!renderPage(demoModel, static_cast<int>(di::ui::Tab::Demos), L"preview-demos-light")) {
        return false;
    }

    // The place picker: the whole world, and the same map zoomed in on Cairo.
    // The coastlines are the ones the program carries, drawn by the renderer the
    // program uses.
    for (const auto& [name, span] : {std::pair{L"preview-map", 360.0},
                                     std::pair{L"preview-map-zoomed", 30.0}}) {
        di::ui::Frame mapFrame;
        mapFrame.theme = theme;
        mapFrame.mapOpen = true;
        mapFrame.map = di::ui::ViewFor(30.04, 31.24, span);
        mapFrame.mapLatitude = 30.04;
        mapFrame.mapLongitude = 31.24;
        mapFrame.layout.cornerRadius = 22.0f;
        mapFrame.layout.shape = di::ui::Rect{0.0f, 0.0f, di::ui::settings::kWidth,
                                            di::ui::map::kTotalHeight};
        if (!drawFrame(mapFrame, name)) {
            return false;
        }
    }

    std::wprintf(L"settings: %d pages, %d pixels wide at %u DPI\n", di::ui::kTabCount, pixelWidth,
                 dpi);
    return true;
}

}  // namespace

int wmain(int argumentCount, wchar_t** arguments) {
    const std::wstring directory = argumentCount > 1 ? arguments[1] : L".";

    const HRESULT com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    if (FAILED(com)) {
        std::fwprintf(stderr, L"COM could not be started\n");
        return 1;
    }

    int exitCode = 0;
    {
        di::Com<IWICImagingFactory> imaging;
        if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                                    IID_IWICImagingFactory,
                                    reinterpret_cast<void**>(imaging.Put())))) {
            std::fwprintf(stderr, L"the Windows Imaging Component could not be started\n");
            CoUninitialize();
            return 1;
        }

        di::ui::Renderer renderer;
        std::wprintf(L"font family: %ls\n", renderer.FontFamily().c_str());

        const di::config::Settings defaults = di::config::Defaults();
        const di::ui::Metrics metrics = di::ui::MetricsFromSettings(defaults);
        for (const PreviewCase& preview : kCases) {
            if (!RenderCase(imaging.Get(), renderer, metrics, preview, directory)) {
                exitCode = 1;
            }
        }
        if (!RenderSettings(imaging.Get(), renderer, directory)) {
            exitCode = 1;
        }
    }

    CoUninitialize();
    return exitCode;
}
