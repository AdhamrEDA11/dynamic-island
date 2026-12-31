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
#include "ui/Surface.h"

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
    di::Com<ID2D1Factory> factory;
    REQUIRE(SUCCEEDED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, factory.Put())));
    di::ui::LayeredSurface surface;
    REQUIRE(surface.Initialize(factory.Get()));
    CHECK_FALSE(surface.Resize(0, 100, 96));
    CHECK_FALSE(surface.Resize(100000, 100000, 96));
    for (int w : {268, 448, 701, 268}) {
        REQUIRE(surface.Resize(w, 84, 96));
        auto* target = surface.Target();
        target->BeginDraw();
        target->Clear(D2D1::ColorF(1, 0, 0, 1));
        REQUIRE(SUCCEEDED(target->EndDraw()));
        REQUIRE(surface.Resize(w, 84, 96));
        CHECK(surface.Target() == target);
        unsigned long pixel = 0;
        REQUIRE(surface.ReadPixel(w-1, 83, &pixel));
        CHECK(pixel == 0xffff0000u);
    }
}
