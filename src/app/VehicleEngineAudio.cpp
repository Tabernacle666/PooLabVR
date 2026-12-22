#include "VehicleEngineAudio.h"
#include "CbRadioDsp.h"

#include <windows.h>
#include <objbase.h>
#include <xaudio2.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <system_error>
#include <thread>

namespace OASIS::VehicleLab {
namespace {

constexpr unsigned BlockFrames = 480;
constexpr unsigned BufferCount = 3;

struct AudioTarget {
    float rpm{};
    std::uint16_t throttle{};
    std::uint16_t load{};
};
static_assert(std::atomic<AudioTarget>::is_always_lock_free);

std::uint16_t EncodeUnit(float value) {
    if (!std::isfinite(value)) return 0;
    return static_cast<std::uint16_t>(65535.f * std::clamp(value, 0.f, 1.f) + .5f);
}

struct Buffer {
    std::array<std::int16_t, BlockFrames*2> samples{};
    std::atomic<bool> inUse{};
};

struct VoiceCallback final : IXAudio2VoiceCallback {
    explicit VoiceCallback(HANDLE event) : wake(event) {}

    void STDMETHODCALLTYPE OnVoiceProcessingPassStart(UINT32) override {}
    void STDMETHODCALLTYPE OnVoiceProcessingPassEnd() override {}
    void STDMETHODCALLTYPE OnStreamEnd() override {}
    void STDMETHODCALLTYPE OnBufferStart(void*) override {}
    void STDMETHODCALLTYPE OnBufferEnd(void* context) override {
        static_cast<Buffer*>(context)->inUse.store(false, std::memory_order_release);
        SetEvent(wake);
    }
    void STDMETHODCALLTYPE OnLoopEnd(void*) override {}
    void STDMETHODCALLTYPE OnVoiceError(void*, HRESULT) override {
        failed.store(true, std::memory_order_release);
        SetEvent(wake);
    }

    HANDLE wake;
    std::atomic<bool> failed{};
};

struct AudioDevice {
    const HRESULT com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    IXAudio2* engine{};
    IXAudio2MasteringVoice* output{};
    IXAudio2SourceVoice* voice{};

    ~AudioDevice() {
        if (voice) voice->DestroyVoice();
        if (output) output->DestroyVoice();
        if (engine) engine->Release();
        if (SUCCEEDED(com)) CoUninitialize();
    }

    bool Open(VoiceCallback& callback, WORD channels) {
        constexpr unsigned rate = VehicleEngineDsp::SampleRate;
        const WORD frameBytes = WORD(sizeof(std::int16_t)*channels);
        const WAVEFORMATEX format{WAVE_FORMAT_PCM, channels, rate, rate * frameBytes, frameBytes, 16, 0};
        return SUCCEEDED(com) &&
               SUCCEEDED(XAudio2Create(&engine)) &&
               SUCCEEDED(engine->CreateMasteringVoice(&output)) &&
               SUCCEEDED(engine->CreateSourceVoice(&voice, &format, XAUDIO2_VOICE_NOPITCH, 1.f, &callback));
    }
};

} // namespace

struct VehicleEngineAudio::Stream {
    std::atomic<AudioTarget> target{};
    std::atomic<std::uint64_t> radio{};
    std::atomic<float> gain{1.f};
    std::atomic<bool> misfire{};
    std::atomic<float> jetWet{},roadHz{},roadGrip{};
    std::atomic<Status> status{Status::Starting};
    HANDLE wake = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    std::jthread worker;

    explicit Stream(EngineModel model) {
        if (wake) {
            try {
                worker = std::jthread([this, model](std::stop_token stop) { Run(model, stop); });
                return;
            } catch (const std::system_error&) {
                // The vehicle session can still run if audio cannot start.
            }
        }
        status.store(Status::Unavailable, std::memory_order_relaxed);
    }

    ~Stream() {
        if (worker.joinable()) {
            worker.request_stop();
            SetEvent(wake);
            worker.join();
        }
        if (wake) CloseHandle(wake);
    }

    void Run(EngineModel model, std::stop_token stop) {
        std::array<Buffer, BufferCount> buffers;
        VoiceCallback callback(wake);
        AudioDevice device;
        const WORD channels=model==EngineModel::Tdi2495?2:1;
        static_assert(CbRadioDsp::rate==VehicleEngineDsp::SampleRate);
        CbRadioDsp cb(static_cast<unsigned>(GetTickCount64()));
        if (!device.Open(callback,channels)) {
            status.store(Status::Unavailable, std::memory_order_relaxed);
            return;
        }

        VehicleEngineDsp dsp(EngineProfile(model));
        // Submit in ring order. The callback releases the buffer only after
        // XAudio2 finishes reading it. Three queued blocks cover 30 ms.
        std::array<float, BlockFrames> samples{};
        unsigned next = 0;
        bool started = false;
        while (!stop.stop_requested() && !callback.failed.load(std::memory_order_acquire)) {
            auto& slot = buffers[next];
            if (slot.inUse.load(std::memory_order_acquire)) {
                if (WaitForSingleObject(wake, 50) == WAIT_FAILED) break;
                continue;
            }
            const auto commands = target.load(std::memory_order_relaxed);
            dsp.Render(samples, {commands.rpm, commands.throttle / 65535.f, commands.load / 65535.f,gain.load(std::memory_order_relaxed),misfire.load(std::memory_order_relaxed),jetWet.load(std::memory_order_relaxed),
                roadHz.load(std::memory_order_relaxed),roadGrip.load(std::memory_order_relaxed)});
            if(channels==2)
                cb.Mix(CbTarget::Unpack(radio.load(std::memory_order_relaxed)),samples,slot.samples);
            else for (std::size_t i = 0; i < samples.size(); ++i)
                slot.samples[i] = static_cast<std::int16_t>(samples[i] * 32767.f);
            XAUDIO2_BUFFER buffer{};
            buffer.AudioBytes = static_cast<UINT32>(BlockFrames*channels*sizeof(std::int16_t));
            buffer.pAudioData = reinterpret_cast<const BYTE*>(slot.samples.data());
            buffer.pContext = &slot;
            slot.inUse.store(true, std::memory_order_relaxed);
            if (FAILED(device.voice->SubmitSourceBuffer(&buffer))) break;
            next = (next + 1) % BufferCount;
            if (!started && next == 0) {
                if (FAILED(device.voice->Start())) break;
                started = true;
                status.store(Status::Playing, std::memory_order_relaxed);
            }
        }
        status.store(Status::Unavailable, std::memory_order_relaxed);
    }
};

VehicleEngineAudio::VehicleEngineAudio(EngineModel model) : stream_(std::make_unique<Stream>(model)) {}
VehicleEngineAudio::~VehicleEngineAudio() = default;

void VehicleEngineAudio::Update(EngineTelemetry telemetry,CbTarget cb) noexcept {
    stream_->radio.store(cb.Pack(),std::memory_order_relaxed);
    stream_->roadHz.store(telemetry.roadHz,std::memory_order_relaxed);
    stream_->roadGrip.store(telemetry.roadGrip,std::memory_order_relaxed);
    stream_->jetWet.store(telemetry.jetWet,std::memory_order_relaxed);
    stream_->misfire.store(telemetry.misfire,std::memory_order_relaxed);
    stream_->gain.store(std::clamp(telemetry.gain,0.f,5.f),std::memory_order_relaxed);
    stream_->target.store({telemetry.rpm, EncodeUnit(telemetry.throttle),
                          EncodeUnit(telemetry.combustionLoad)}, std::memory_order_relaxed);
}

VehicleEngineAudio::Status VehicleEngineAudio::CurrentStatus() const noexcept {
    return stream_->status.load(std::memory_order_relaxed);
}

} // namespace OASIS::VehicleLab
