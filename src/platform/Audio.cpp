#include "platform/Audio.h"

#include <windows.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <xaudio2.h>

#include <chrono>
#include <condition_variable>
#include <mutex>

#include "app/Log.h"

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
    void STDMETHODCALLTYPE OnVoiceError(void*, HRESULT) override {}

    void STDMETHODCALLTYPE OnBufferEnd(void* context) override {
        if (context != nullptr) {
            static_cast<IMFMediaBuffer*>(context)->Release();
        }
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
        room_.wait_for(lock, std::chrono::milliseconds(20),
                       [&] { return pending_ < limit || stop.load(); });
    }

    bool Idle() {
        std::lock_guard<std::mutex> lock(mutex_);
        return pending_ == 0;
    }

private:
    std::mutex mutex_;
    std::condition_variable room_;
    std::size_t pending_ = 0;
};

}  // namespace

struct AdhanPlayer::Impl {};

AdhanPlayer::~AdhanPlayer() { Stop(); }

bool AdhanPlayer::Play(const std::filesystem::path& path, float volume) {
    Stop();

    std::error_code error;
    if (path.empty() || !std::filesystem::exists(path, error)) {
        error_ = "no sound file at " + path.string();
        return false;
    }

    stop_ = false;
    error_.clear();
    worker_ = std::thread([this, path, volume] { Run(path, volume); });
    return true;
}

void AdhanPlayer::Stop() {
    stop_ = true;
    if (worker_.joinable()) {
        worker_.join();
    }
    playing_ = false;
}

void AdhanPlayer::Run(std::filesystem::path path, float volume) {
    const HRESULT com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    const bool uninitCom = SUCCEEDED(com);

    if (FAILED(MFStartup(MF_VERSION))) {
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

    do {
        if (FAILED(MFCreateSourceReaderFromURL(path.c_str(), nullptr, &reader))) {
            error_ = "the sound file could not be opened: " + path.string();
            break;
        }

        reader->SetStreamSelection(static_cast<DWORD>(MF_SOURCE_READER_ALL_STREAMS), FALSE);
        reader->SetStreamSelection(static_cast<DWORD>(MF_SOURCE_READER_FIRST_AUDIO_STREAM), TRUE);

        // Ask the decoder for plain 16-bit stereo PCM at the usual rate; Windows
        // resamples anything that is not already in that shape.
        IMFMediaType* requested = nullptr;
        if (FAILED(MFCreateMediaType(&requested))) {
            error_ = "the audio format could not be described";
            break;
        }
        requested->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio);
        requested->SetGUID(MF_MT_SUBTYPE, MFAudioFormat_PCM);
        requested->SetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE, 16);
        requested->SetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND, 44100);
        requested->SetUINT32(MF_MT_AUDIO_NUM_CHANNELS, 2);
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
        const HRESULT voiceResult =
            engine->CreateSourceVoice(&source, format, 0, XAUDIO2_DEFAULT_FREQ_RATIO, &callback);
        CoTaskMemFree(format);
        if (FAILED(voiceResult)) {
            error_ = "the sound could not be prepared for playback";
            break;
        }

        source->SetVolume(volume < 0.0f ? 0.0f : (volume > 1.0f ? 1.0f : volume));
        source->Start(0);
        playing_ = true;

        while (!stop_.load()) {
            DWORD flags = 0;
            LONGLONG timestamp = 0;
            IMFSample* sample = nullptr;
            const HRESULT read = reader->ReadSample(
                static_cast<DWORD>(MF_SOURCE_READER_FIRST_AUDIO_STREAM), 0, nullptr, &flags,
                &timestamp, &sample);
            if (FAILED(read)) {
                error_ = "the sound file stopped before it finished";
                break;
            }
            if ((flags & MF_SOURCE_READERF_ENDOFSTREAM) != 0) {
                break;
            }
            if (sample == nullptr) {
                continue;
            }

            IMFMediaBuffer* buffer = nullptr;
            if (SUCCEEDED(sample->ConvertToContiguousBuffer(&buffer)) && buffer != nullptr) {
                BYTE* data = nullptr;
                DWORD length = 0;
                if (SUCCEEDED(buffer->Lock(&data, nullptr, &length)) && length > 0) {
                    XAUDIO2_BUFFER packet{};
                    packet.AudioBytes = length;
                    packet.pAudioData = data;
                    // The callback releases the buffer once the speakers are done
                    // with it, so the memory cannot be freed under XAudio2.
                    packet.pContext = buffer;
                    callback.Submitted();
                    if (FAILED(source->SubmitSourceBuffer(&packet))) {
                        // Nothing will call back for a buffer that never queued.
                        buffer->Release();
                    }
                    buffer->Unlock();
                    buffer = nullptr;
                }
            }
            if (buffer != nullptr) {
                buffer->Release();
            }
            sample->Release();

            callback.WaitForRoom(kBuffersInFlight, stop_);
        }

        // Let the tail play out unless the user stopped it.
        if (!stop_.load()) {
            for (int attempt = 0; attempt < 400 && !callback.Idle(); ++attempt) {
                Sleep(25);
            }
        }
    } while (false);

    playing_ = false;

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
