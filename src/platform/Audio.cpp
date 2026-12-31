#include "platform/Audio.h"

#include <windows.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <xaudio2.h>

#include <algorithm>
#include <array>
#include <vector>
#include <chrono>
#include <condition_variable>
#include <mutex>

#include "app/Log.h"
#include "core/Com.h"

namespace di::platform {
namespace {

// How far ahead of the speakers the decoder may run. Four buffers of a few
// milliseconds each is enough to ride out a hiccup without holding a whole file
// in memory.
constexpr std::size_t kBuffersInFlight = 4;

// Keeps each decoded buffer alive until XAudio2 has played it, and lets the
// reader thread know when there is room for more.
class VoiceCallback final : public IXAudio2VoiceCallback {
public:
    void STDMETHODCALLTYPE OnVoiceProcessingPassStart(UINT32) override {}
    void STDMETHODCALLTYPE OnVoiceProcessingPassEnd() override {}
    void STDMETHODCALLTYPE OnStreamEnd() override {}
    void STDMETHODCALLTYPE OnBufferStart(void*) override {}
    void STDMETHODCALLTYPE OnLoopEnd(void*) override {}
    void STDMETHODCALLTYPE OnVoiceError(void*, HRESULT) override {
        failed_ = true;
        room_.notify_all();
    }

    bool Failed() const { return failed_.load(); }

    void STDMETHODCALLTYPE OnBufferEnd(void*) override {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            if (pending_ > 0) {
                --pending_;
            }
        }
        room_.notify_all();
    }

    void Submitted() {
        std::lock_guard<std::mutex> lock(mutex_);
        ++pending_;
    }

    // Waits until fewer than `limit` buffers are queued, or until `stop` is set.
    void WaitForRoom(std::size_t limit, const std::atomic<bool>& stop) {
        std::unique_lock<std::mutex> lock(mutex_);
        int timeouts = 0;
        while (pending_ >= limit && !stop.load() && !Failed()) {
            if (room_.wait_for(lock, std::chrono::milliseconds(20)) == std::cv_status::timeout &&
                ++timeouts >= 250) {
                failed_ = true;
            }
        }
    }

private:
    std::atomic<bool> failed_{false};
    std::mutex mutex_;
    std::condition_variable room_;
    std::size_t pending_ = 0;
};

}  // namespace

AdhanPlayer::~AdhanPlayer() { Stop(); }

bool AdhanPlayer::Play(const std::filesystem::path& path, float volume) {
    Stop();

    std::error_code error;
    if (path.empty() || !std::filesystem::is_regular_file(path, error)) {
        error_ = "the sound file is missing";
        return false;
    }

    stop_ = false;
    elapsed_ = 0;
    error_.clear();
    SetVolume(volume);
    playing_ = true;
    worker_ = std::thread([this, path] {
        Run(path);
        playing_ = false;
    });
    return true;
}

void AdhanPlayer::Stop() {
    stop_ = true;
    if (worker_.joinable()) {
        worker_.join();
    }
    playing_ = false;
}

void AdhanPlayer::SetVolume(float volume) {
    volume_ = std::clamp(volume, 0.0f, 1.0f);
}

void AdhanPlayer::Run(const std::filesystem::path& path) {
    const HRESULT com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    const bool uninitCom = SUCCEEDED(com);

    // Resolve the optional Windows media components from System32 before
    // calling a delay-loaded import. N editions can lack the Media Feature Pack.
    static const HMODULE platform = LoadLibraryExW(L"mfplat.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    static const HMODULE readers = LoadLibraryExW(L"mfreadwrite.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!platform || !readers || FAILED(MFStartup(MF_VERSION, MFSTARTUP_LITE))) {
        error_ = "the media foundation could not start";
        if (uninitCom) {
            CoUninitialize();
        }
        return;
    }

    IMFSourceReader* reader = nullptr;
    IXAudio2* engine = nullptr;
    IXAudio2MasteringVoice* master = nullptr;
    IXAudio2SourceVoice* source = nullptr;
    VoiceCallback callback;
    // XAudio2 reads submitted bytes asynchronously. The pointer returned by
    // IMFMediaBuffer::Lock is valid only until Unlock. Own a small FIFO of PCM
    // blocks and release them only after DestroyVoice, including on early stop.
    std::array<std::vector<BYTE>, kBuffersInFlight> blocks;
    std::size_t next = 0;

    do {
        if (FAILED(MFCreateSourceReaderFromURL(path.c_str(), nullptr, &reader))) {
            error_ = "the sound file could not be opened";
            break;
        }

        reader->SetStreamSelection(static_cast<DWORD>(MF_SOURCE_READER_ALL_STREAMS), FALSE);
        reader->SetStreamSelection(static_cast<DWORD>(MF_SOURCE_READER_FIRST_AUDIO_STREAM), TRUE);

        // Let XAudio2 handle sample rate conversion. Keep the file's native
        // channel count and sample rate so mono and 48 kHz files also decode.
        IMFMediaType* requested = nullptr;
        if (FAILED(MFCreateMediaType(&requested))) {
            error_ = "the audio format could not be described";
            break;
        }
        requested->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio);
        requested->SetGUID(MF_MT_SUBTYPE, MFAudioFormat_PCM);
        requested->SetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE, 16);
        const HRESULT setType = reader->SetCurrentMediaType(
            static_cast<DWORD>(MF_SOURCE_READER_FIRST_AUDIO_STREAM), nullptr, requested);
        requested->Release();
        if (FAILED(setType)) {
            error_ = "the sound file has no audio this machine can decode";
            break;
        }

        IMFMediaType* current = nullptr;
        if (FAILED(reader->GetCurrentMediaType(
                static_cast<DWORD>(MF_SOURCE_READER_FIRST_AUDIO_STREAM), &current))) {
            error_ = "the decoded audio format could not be read";
            break;
        }
        WAVEFORMATEX* format = nullptr;
        const HRESULT formatResult = MFCreateWaveFormatExFromMFMediaType(current, &format, nullptr);
        current->Release();
        if (FAILED(formatResult) || format == nullptr) {
            error_ = "the decoded audio format could not be described";
            break;
        }

        const HRESULT engineResult = XAudio2Create(&engine, 0, XAUDIO2_DEFAULT_PROCESSOR);
        if (FAILED(engineResult)) {
            CoTaskMemFree(format);
            error_ = "the audio engine could not be started";
            break;
        }
        if (FAILED(engine->CreateMasteringVoice(&master))) {
            CoTaskMemFree(format);
            error_ = "the audio output could not be opened";
            break;
        }
        const auto sampleRate = format->nSamplesPerSec;
        const HRESULT voiceResult =
            engine->CreateSourceVoice(&source, format, 0, XAUDIO2_DEFAULT_FREQ_RATIO, &callback);
        CoTaskMemFree(format);
        if (FAILED(voiceResult)) {
            error_ = "the sound could not be prepared for playback";
            break;
        }

        if (FAILED(source->Start(0))) {
            error_ = "the audio output could not start";
            break;
        }
        float appliedVolume = -1.0f;
        while (!stop_.load() && !callback.Failed()) {
            const float wanted = volume_.load();
            if (wanted != appliedVolume) {
                source->SetVolume(wanted);
                appliedVolume = wanted;
            }
            DWORD flags = 0;
            LONGLONG timestamp = 0;
            Com<IMFSample> sample;
            const HRESULT read = reader->ReadSample(
                static_cast<DWORD>(MF_SOURCE_READER_FIRST_AUDIO_STREAM), 0, nullptr, &flags,
                &timestamp, sample.Put());
            if (FAILED(read) || (flags & MF_SOURCE_READERF_ERROR) != 0) {
                error_ = "the sound file stopped before it finished";
                break;
            }
            if ((flags & MF_SOURCE_READERF_ENDOFSTREAM) != 0) {
                break;
            }
            if (!sample) {
                continue;
            }

            Com<IMFMediaBuffer> buffer;
            BYTE* data = nullptr;
            DWORD length = 0;
            if (FAILED(sample->ConvertToContiguousBuffer(buffer.Put())) || !buffer ||
                FAILED(buffer->Lock(&data, nullptr, &length))) {
                error_ = "the decoded samples could not be read";
                break;
            }
            auto& block = blocks[next];
            if (length != 0) {
                block.assign(data, data + length);
            }
            buffer->Unlock();
            if (length == 0) {
                continue;
            }
            XAUDIO2_BUFFER packet{};
            packet.AudioBytes = length;
            packet.pAudioData = block.data();
            callback.Submitted();
            if (FAILED(source->SubmitSourceBuffer(&packet))) {
                error_ = "the audio buffer could not be queued";
                break;
            }
            next = (next + 1) % blocks.size();
            callback.WaitForRoom(blocks.size(), stop_);
            // Count frames actually consumed by the voice. Decoding can be
            // several buffers ahead of playback, especially for local WAVs.
            XAUDIO2_VOICE_STATE state{};
            source->GetState(&state);
            if (sampleRate) elapsed_ = static_cast<unsigned>(state.SamplesPlayed / sampleRate);
        }
        if (error_.empty()) {
            callback.WaitForRoom(1, stop_);
            if (callback.Failed()) {
                error_ = "the audio device stopped responding";
            }
        }
    } while (false);

    if (source != nullptr) {
        source->Stop(0);
        source->DestroyVoice();
    }
    if (master != nullptr) {
        master->DestroyVoice();
    }
    if (engine != nullptr) {
        engine->Release();
    }
    if (reader != nullptr) {
        reader->Release();
    }

    MFShutdown();
    if (uninitCom) {
        CoUninitialize();
    }

    if (!error_.empty()) {
        Log::Warning("the adhan could not be played: " + error_);
    }
}

}  // namespace di::platform
