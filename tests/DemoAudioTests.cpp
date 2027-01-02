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
#include "config/Settings.h"
#include "notify/DemoSounds.h"
#include "notify/SoundFiles.h"
#include "notify/Reminders.h"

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

std::filesystem::path DemosPath() {
    wchar_t module[MAX_PATH]{};
    const DWORD length = GetModuleFileNameW(nullptr, module, MAX_PATH);
    REQUIRE(length > 0);
    REQUIRE(length < MAX_PATH);
    return std::filesystem::path(module).parent_path() / "demos";
}

}  // namespace

TEST_CASE("the packaged audio needs no assignment for previews or the five prayers", "[demos]") {
    using namespace di::notify;
    const auto demos = DemosPath();
    const auto expected = (demos / kDefaultAdhan.file).wstring();
    const auto dawn = (demos / kDefaultFajr.file).wstring();
    REQUIRE(std::filesystem::is_regular_file(dawn));
    REQUIRE(dawn != expected);
    const auto adhan = di::config::Defaults().adhan;
    REQUIRE(adhan.enabled);
    REQUIRE(adhan.sound);
    REQUIRE_FALSE(adhan.silentMode);
    REQUIRE(adhan.volume > 0);
    REQUIRE(adhan.soundFile.empty());
    REQUIRE(std::filesystem::is_regular_file(expected));
    CHECK(ChooseSharedSound({}, {}, demos) == expected);
    unsigned enabled = 0;
    for (std::size_t i = 0; i < adhan.perPrayer.size(); ++i) {
        const auto prayer = static_cast<di::prayer::Prayer>(i);
        CHECK(adhan.perPrayer[i] == (prayer != di::prayer::Prayer::Sunrise));
        if (!adhan.perPrayer[i]) continue;
        ++enabled;
        CHECK(ChooseSoundFile({}, prayer, ResolveSound(adhan.prayerSounds[i], demos),
                              ResolveSound(adhan.soundFile, demos), demos) ==
              (prayer == di::prayer::Prayer::Fajr ? dawn : expected));
    }
    CHECK(enabled == 5);
}

TEST_CASE("each due prayer selects its call once without any voice setup", "[demos][reminders]") {
    using namespace di::notify;
    using di::prayer::Prayer;
    const auto demos = DemosPath();
    const di::prayer::Day day{5, 6, 12, 15, 18, 21};
    Schedule schedule;
    schedule.SetDay(20270102, day, day, Settings{});
    CHECK(schedule.Take(4.99).empty());
    for (const int hour : {5, 6, 12, 15, 18, 21}) {
        const auto events = schedule.Take(hour);
        if (hour == 6) {
            CHECK(events.empty());
            continue;
        }
        REQUIRE(events.size() == 1);
        const auto& event = events.front();
        CHECK_FALSE(event.silent);
        CHECK_FALSE(event.isBefore);
        CHECK((event.prayer == Prayer::Fajr) == (hour == 5));
        const auto& voice = hour == 5 ? kDefaultFajr : kDefaultAdhan;
        CHECK(ChooseSoundFile({}, event.prayer, {}, {}, demos) == (demos / voice.file).wstring());
        CHECK(schedule.Take(hour).empty());
    }
}

TEST_CASE("Fajr stays separate from shared choices and accepts a personal override", "[demos]") {
    using namespace di::notify;
    using di::prayer::Prayer;
    const auto demos = DemosPath();
    const auto expected = (demos / kDefaultAdhan.file).wstring();
    const auto individual = ResolveSound("demo:malmo-fajr", demos);
    const auto shared = ResolveSound("demo:shalqar", demos);
    const auto missing = (demos / "unavailable.mp3").wstring();
    const std::vector<std::wstring> files{individual, shared};
    CHECK(ChooseSoundFile({}, Prayer::Fajr, individual, shared, demos) == individual);
    const auto dawn = ResolveSound(kDefaultFajr.key, demos);
    CHECK(ChooseSoundFile({}, Prayer::Fajr, missing, shared, demos) == dawn);
    CHECK(ChooseSoundFile({shared}, Prayer::Fajr, {}, shared, demos) == dawn);
    CHECK(ChooseSoundFile({individual}, Prayer::Fajr, {}, shared, demos) == individual);
    CHECK(ChooseSoundFile({individual}, Prayer::Dhuhr, {}, {}, demos) == expected);
    CHECK(ChooseSharedSound({individual}, {}, demos) == expected);
    for (const auto prayer : {Prayer::Dhuhr, Prayer::Asr, Prayer::Maghrib, Prayer::Isha}) {
        CHECK(ChooseSoundFile({}, prayer, {}, shared, demos) == shared);
    }
    CHECK(ChooseSoundFile({}, Prayer::Fajr, {}, shared, demos / "missing") == shared);
    CHECK(ChooseSharedSound({}, shared, demos) == shared);
    CHECK(ChooseSoundFile(files, Prayer::Fajr, {}, {}, demos) == individual);
    CHECK(ChooseSoundFile({shared}, Prayer::Asr, {}, {}, demos) == shared);
    CHECK(ChooseSharedSound({shared}, {}, demos) == shared);
    CHECK(ChooseSoundFile(files, Prayer::Isha, missing, missing, demos) == expected);
    CHECK(ChooseSharedSound(files, missing, demos) == expected);
    CHECK(ChooseSoundFile({}, Prayer::Fajr, {}, {}, demos / "missing").empty());
    CHECK(ChooseSharedSound({}, {}, demos / "missing").empty());
}

TEST_CASE("every bundled voice decodes on Windows without speakers", "[demos]") {
    const DecoderRuntime runtime;
    REQUIRE(SUCCEEDED(runtime.media));
    const auto demos = DemosPath();
    REQUIRE(std::filesystem::is_regular_file(demos / "CREDITS.md"));
    std::set<std::wstring> files;
    for (const auto& demo : di::notify::kDemoSounds) {
        INFO(demo.key);
        REQUIRE(files.insert(demo.file).second);
        CheckRecording(di::notify::ResolveSound(demo.key, demos), demo.seconds);
    }
}
