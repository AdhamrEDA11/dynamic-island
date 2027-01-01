#include <catch2/catch.hpp>

#include <windows.h>
#include <objidl.h>

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <vector>

#include "core/Com.h"
#include "media/ArtworkCache.h"
#include "platform/Thumbnail.h"
#include "prayer/Adhkar.h"
#include "ui/Surface.h"
#include "ui/TextPainter.h"

namespace {
struct Apartment {
    HRESULT status = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    ~Apartment() { if (SUCCEEDED(status)) CoUninitialize(); }
};
}

TEST_CASE("the UI cache never retains more than three thumbnail buffers", "[memory]") {
    using di::media::ArtworkCache;
    ArtworkCache cache;
    constexpr auto bytes = ArtworkCache::kThumbnailEdge * ArtworkCache::kThumbnailEdge * 4u;
    for (int i = 0; i < 50; ++i) {
        cache.Put(std::to_string(i), std::vector<std::uint8_t>(bytes));
        REQUIRE(cache.Bytes() <= 128u * 1024u);
    }
    CHECK(cache.Size() == 3);
    CHECK(cache.Contains("49"));
    cache.Put("bad", std::vector<std::uint8_t>(ArtworkCache::kMaxBytes + 1));
    CHECK_FALSE(cache.Contains("bad"));
    cache.Retain({"49"});
    CHECK(cache.Bytes() == bytes);
}

TEST_CASE("every Arabic phrase fits the narrowest panel at common Windows scales", "[adhkar]") {
    using namespace di;
    for (unsigned dpi : {96u, 120u, 144u, 168u, 192u}) {
        ui::LayeredSurface surface;
        REQUIRE(surface.Resize(768, 100, dpi));
        auto* target = surface.Target(768, 100);
        ui::TextPainter labels;
        REQUIRE(target);
        REQUIRE(labels.Prepare(target));
        for (auto season : {prayer::Season::Ramadan, prayer::Season::DhulHijjah}) {
            prayer::Adhkar cycle;
            for (int i = 0; i < 18; ++i) {
                cycle.Next(season);
                const auto text = cycle.Current().text;
                const auto width = labels.Width(text, {14, 600, DT_CENTER | DT_VCENTER}, true);
                CHECK(width > 10);
                CHECK(width <= 384 - 2 * 14 - 16);
            }
        }
    }
}

TEST_CASE("the Windows thumbnail decoder crops to the middle and rejects broken streams", "[memory]") {
    Apartment com;
    REQUIRE(SUCCEEDED(com.status));
    di::Com<IStream> stream;
    REQUIRE(SUCCEEDED(CreateStreamOnHGlobal(nullptr, TRUE, stream.Put())));
    CHECK(di::platform::ReadThumbnail(stream.Get()).empty());

    // White margins around a blue square. A stretched image would include
    // white pixels at the two edges of the result.
    constexpr unsigned width = 512, height = 128;
    BITMAPFILEHEADER file{};
    BITMAPINFOHEADER info{};
    file.bfType = 0x4d42;
    file.bfOffBits = sizeof(file) + sizeof(info);
    file.bfSize = file.bfOffBits + width * height * 4;
    info.biSize = sizeof(info);
    info.biWidth = width;
    info.biHeight = height;
    info.biPlanes = 1;
    info.biBitCount = 32;
    std::vector<DWORD> row(width, 0xffffffff);
    std::fill_n(row.begin() + (width-height)/2, height, 0xff0000ff);
    REQUIRE(SUCCEEDED(stream->Seek({}, STREAM_SEEK_SET, nullptr)));
    REQUIRE(SUCCEEDED(stream->Write(&file, sizeof(file), nullptr)));
    REQUIRE(SUCCEEDED(stream->Write(&info, sizeof(info), nullptr)));
    for (unsigned y = 0; y < height; ++y) {
        REQUIRE(SUCCEEDED(stream->Write(row.data(), width * 4, nullptr)));
    }
    REQUIRE(SUCCEEDED(stream->Seek({}, STREAM_SEEK_SET, nullptr)));
    const auto pixels = di::platform::ReadThumbnail(stream.Get());
    REQUIRE(pixels.size() == 96 * 96 * 4);
    for (const auto i : {0u, 48u, 95u}) {
        CHECK(pixels[4*i] == 255);
        CHECK(pixels[4*i+1] == 0);
        CHECK(pixels[4*i+2] == 0);
        CHECK(pixels[4*i+3] == 255);
    }
}

TEST_CASE("the layered surface keeps the rendered pixels across reuse and resize", "[memory]") {
    Apartment com;
    REQUIRE(SUCCEEDED(com.status));
    di::ui::LayeredSurface surface;
    CHECK_FALSE(surface.Resize(0, 100, 96));
    CHECK_FALSE(surface.Resize(100000, 100000, 96));
    for (int w : {268, 448, 701, 268}) {
        REQUIRE(surface.Resize(w, 84, 96));
        auto* target = surface.Target(w, 84);
        REQUIRE(target);
        target->Clear();
        const di::ui::Brush red{{1,0,0,1}};
        target->FillRectangle({0,0,static_cast<float>(w),84}, &red);
        REQUIRE(surface.Resize(w, 84, 96));
        REQUIRE(surface.Target(w, 84));
        unsigned long pixel = 0;
        REQUIRE(surface.ReadPixel(w-1, 83, &pixel));
        CHECK(pixel == 0xffff0000u);
    }
}

TEST_CASE("animation frames clear only the visible viewport with the reserved stride", "[memory]") {
    using namespace di::ui;
    LayeredSurface surface;
    CHECK_FALSE(surface.Target(1, 1));
    REQUIRE(surface.Resize(96, 52, 192));
    auto* whole = surface.Target(96, 52);
    REQUIRE(whole);
    whole->Clear();
    const Brush red{{1, 0, 0, 1}};
    whole->FillRectangle({0, 0, 48, 26}, &red);
    auto* viewport = surface.Target(45, 17);
    REQUIRE(viewport);
    viewport->Clear();
    unsigned long pixel{};
    REQUIRE(surface.ReadPixel(44, 16, &pixel));
    CHECK(pixel == 0);
    REQUIRE(surface.ReadPixel(45, 16, &pixel));
    CHECK(pixel == 0xffff0000u);
    REQUIRE(surface.ReadPixel(0, 17, &pixel));
    CHECK(pixel == 0xffff0000u);
    CHECK_FALSE(surface.Target(97, 52));
    CHECK_FALSE(surface.Target(96, 53));
    CHECK_FALSE(surface.Target(0, 52));
    surface.Release();
    CHECK_FALSE(surface.Target(1, 1));
}

TEST_CASE("scaled nested clips isolate pixels and leave row padding untouched", "[memory][drawing]") {
    using namespace di::ui;
    constexpr int stride = 23, width = 20, height = 16;
    constexpr std::uint32_t guard = 0x12345678;
    std::vector<std::uint32_t> pixels(stride * height, guard);
    Raster raster(pixels.data(), width, height, stride, 2);
    raster.Clear();
    raster.PushClip({1, 0, 9, 8});
    raster.PushClip({0, 2, 10, 6});
    const Brush red{{1, 0, 0, .5f}};
    raster.FillRectangle({-10, -5, 25, 26}, &red);
    CHECK(pixels[4 * stride + 2] == 0x80800000u);
    raster.Gradient({{-1, 0, 10, 9}, 0}, {1, 0, 0, 1}, {0, 0, 1, 1}, true);
    CHECK((pixels[5 * stride + 3] & 255u) < (pixels[5 * stride + 16] & 255u));
    raster.DrawLine({-2, -1}, {13, 10}, &red, 1);
    raster.Moon({-1, 9}, &red);
    raster.PopClip();
    raster.PopClip();
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < stride; ++x) {
            const auto p = pixels[y * stride + x];
            if (x >= width) {
                CHECK(p == guard);
            } else if (x < 2 || x >= 18 || y < 4 || y >= 12) {
                CHECK(p == 0);
            } else {
                const auto alpha = p >> 24;
                CHECK((p & 255u) <= alpha);
                CHECK(((p >> 16) & 255u) <= alpha);
            }
        }
    }
}

TEST_CASE("off-screen artwork, text and map rings respect the target boundary", "[memory][drawing]") {
    using namespace di::ui;
    std::vector<std::uint32_t> pixels(16 * 16);
    Raster raster(pixels.data(), 16, 16, 16, 1);
    const std::uint32_t tile[4] = {0xff123456, 0xff123456, 0xff123456, 0xff123456};
    raster.Cover({-5, -5, 5, 5}, 1, reinterpret_cast<const std::uint8_t*>(tile), 2, 1);
    CHECK(pixels.front() == tile[0]);
    CHECK(pixels[5] == 0);
    raster.Bitmap(15, 15, 2, 2, tile);
    CHECK(pixels.back() == tile[0]);
    // Opposite winding cuts a lake out of a filled coastline.
    const MapPoint points[] = {{-1, 1}, {18, 1}, {18, -17}, {-1, -17},
                               {4, -4}, {4, -12}, {12, -12}, {12, -4}};
    const LandRing rings[] = {{0, 4}, {4, 4}};
    raster.Coastlines(points, rings, 2, {0, 0}, 1, {0, 1, 0, 1}, {0, 1, 0, 1});
    CHECK(pixels[8 * 16 + 2] == 0xff00ff00u);
    CHECK(pixels[8 * 16 + 8] == 0);
}
