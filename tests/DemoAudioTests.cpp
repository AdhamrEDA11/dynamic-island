#include <catch2/catch.hpp>

#include <windows.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <set>

#include "core/Com.h"
#include "notify/DemoSounds.h"

namespace {

struct DecoderRuntime {
    HRESULT com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    HRESULT media = SUCCEEDED(com) ? MFStartup(MF_VERSION, MFSTARTUP_LITE) : com;

    ~DecoderRuntime() {
        if (SUCCEEDED(media)) {
            MFShutdown();
        }
        if (SUCCEEDED(com)) {
            CoUninitialize();
        }
    }
};

// Decode to the same PCM type requested by the player. No audio device is
// needed, so we can test the actual files even on a headless Windows runner.
void CheckRecording(const std::filesystem::path& file, unsigned seconds) {
    di::Com<IMFSourceReader> reader;
    REQUIRE(SUCCEEDED(MFCreateSourceReaderFromURL(file.c_str(), nullptr, reader.Put())));
    di::Com<IMFMediaType> type;
    REQUIRE(SUCCEEDED(MFCreateMediaType(type.Put())));
    type->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio);
    type->SetGUID(MF_MT_SUBTYPE, MFAudioFormat_PCM);
    type->SetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE, 16);
    constexpr DWORD audio = static_cast<DWORD>(MF_SOURCE_READER_FIRST_AUDIO_STREAM);
    REQUIRE(SUCCEEDED(reader->SetCurrentMediaType(audio, nullptr, type.Get())));

    std::uint64_t bytes = 0;
    std::uint64_t audible = 0;
    for (;;) {
        DWORD flags = 0;
        di::Com<IMFSample> sample;
        const HRESULT read = reader->ReadSample(audio, 0, nullptr, &flags, nullptr, sample.Put());
        if (FAILED(read) || (flags & MF_SOURCE_READERF_ERROR)) {
            FAIL("Media Foundation could not decode the complete call");
        }
        if (flags & MF_SOURCE_READERF_ENDOFSTREAM) {
            break;
        }
        if (!sample) {
            continue;
        }
        di::Com<IMFMediaBuffer> buffer;
        BYTE* data = nullptr;
        DWORD length = 0;
        if (FAILED(sample->ConvertToContiguousBuffer(buffer.Put())) ||
            FAILED(buffer->Lock(&data, nullptr, &length))) {
            FAIL("Decoded samples inaccessible");
        }
        bytes += length;
        // Count 16-bit samples above a small noise floor.
        for (DWORD i = 1; i < length; i += 2) {
            if (data[i] >= 2 && data[i] < 254) {
                ++audible;
            }
        }
        buffer->Unlock();
    }
    CHECK(bytes > 60u * 44100u * 2u * 2u);
    di::Com<IMFMediaType> pcm;
    REQUIRE(SUCCEEDED(reader->GetCurrentMediaType(audio, pcm.Put())));
    UINT32 bytesPerSecond = 0;
    REQUIRE(SUCCEEDED(pcm->GetUINT32(MF_MT_AUDIO_AVG_BYTES_PER_SECOND, &bytesPerSecond)));
    REQUIRE(bytesPerSecond > 0);
    CHECK(static_cast<double>(bytes) / bytesPerSecond == Approx(seconds).margin(1.0));
    CHECK(audible > 44100u * 10u);
}

}  // namespace

TEST_CASE("every bundled voice decodes on Windows without speakers", "[demos]") {
    const DecoderRuntime runtime;
    REQUIRE(SUCCEEDED(runtime.media));
    wchar_t module[MAX_PATH]{};
    const DWORD length = GetModuleFileNameW(nullptr, module, MAX_PATH);
    REQUIRE(length > 0);
    REQUIRE(length < MAX_PATH);
    const auto demos = std::filesystem::path(module).parent_path() / "demos";
    REQUIRE(std::filesystem::is_regular_file(demos / "CREDITS.md"));
    std::set<std::wstring> files;
    for (const auto& demo : di::notify::kDemoSounds) {
        INFO(demo.key);
        REQUIRE(files.insert(demo.file).second);
        CheckRecording(di::notify::ResolveSound(demo.key, demos), demo.seconds);
    }
}
