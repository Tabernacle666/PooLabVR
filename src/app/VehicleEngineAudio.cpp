#include "VehicleEngineAudio.h"
#include "VehicleCabin.h"
#include "CbRadioDsp.h"
#include <mutex>
#include "../../tools/gt94/V8.h"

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
    std::array<std::int16_t, 2*BlockFrames> samples{};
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

    bool Open(VoiceCallback& callback) {
        constexpr unsigned rate = VehicleEngineDsp::SampleRate;
        constexpr unsigned frameBytes = 2*sizeof(std::int16_t);
        const WAVEFORMATEX format{WAVE_FORMAT_PCM, 2, rate, rate * frameBytes, frameBytes, 16, 0};
        return SUCCEEDED(com) &&
               SUCCEEDED(XAudio2Create(&engine)) &&
               SUCCEEDED(engine->CreateMasteringVoice(&output)) &&
               SUCCEEDED(engine->CreateSourceVoice(&voice, &format, XAUDIO2_VOICE_NOPITCH, 1.f, &callback));
    }
};

} // namespace

struct VehicleEngineAudio::Stream {
    std::atomic<uint64_t> radio{};
    std::mutex state;
    EngineTelemetry target{};
    std::atomic<AudioTarget> blower{},rotor{};
    std::atomic<bool> blowerMiss{};
    std::atomic<float> swivel{},deflector{},hoist{};
    std::atomic<unsigned> stones{};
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
        if (!device.Open(callback)) {
            status.store(Status::Unavailable, std::memory_order_relaxed);
            return;
        }

        std::unique_ptr<VehicleEngineDsp> dsp;
        std::unique_ptr<GT94::V8> v8;
        if(model==EngineModel::PomonaV8)v8=std::make_unique<GT94::V8>();
        else dsp=std::make_unique<VehicleEngineDsp>(EngineProfile(model));
        static_assert(GT94::V8::rate==VehicleEngineDsp::SampleRate);
        CbRadioDsp cb(static_cast<unsigned>(GetTickCount64()));
        VehicleCabin cabin(model);
        EngineTelemetry motor{};
        std::array<EngineStems,BlockFrames> stems{};
        // Both voices share the existing device, queue and worker. Allocate
        // the auxiliary voice off the VR thread once, before the first snap.
        std::unique_ptr<VehicleEngineDsp> auxiliary;
        if(model==EngineModel::FourTrax300)
            auxiliary=std::make_unique<VehicleEngineDsp>(EngineProfile(EngineModel::GX390));
        std::array<float,BlockFrames> work{};
        unsigned tailBlocks=0;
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
            // One coherent physics/pose snapshot. Keep the last complete
            // frame on contention, never stall the audio callback.
            {
                std::unique_lock lock(state,std::try_to_lock);
                if(lock)motor=target;
            }
            if(v8)v8->Render(stems,motor);
            else dsp->Render(samples,motor);
            if(auxiliary){
                const auto b=blower.load(std::memory_order_acquire);
                if(b.rpm>0.f)tailBlocks=14;
                if(tailBlocks){
                    const auto f=rotor.load(std::memory_order_relaxed);
                    auxiliary->Render(work,{b.rpm,b.throttle/65535.f,b.load/65535.f,
                        b.rpm>0.f?.83f:0.f,blowerMiss.load(std::memory_order_relaxed),f.rpm,f.load/65535.f,-1,
                        swivel.load(std::memory_order_relaxed),deflector.load(std::memory_order_relaxed),
                        hoist.load(std::memory_order_relaxed),stones.load(std::memory_order_relaxed)});
                    for(size_t i=0;i<work.size();++i)
                        samples[i]=std::tanh(samples[i]+work[i]);
                    --tailBlocks;
                }
            }
            if(model==EngineModel::Tdi2495)cb.Mix(CbTarget::Unpack(radio.load(std::memory_order_relaxed)),samples,slot.samples);
            else for(std::size_t i=0;i<samples.size();++i){
                const auto pair=cabin.Tick(motor,samples[i],stems[i]);
                for(unsigned ch=0;ch<2;++ch)
                    slot.samples[2*i+ch]=static_cast<std::int16_t>(pair[ch]*32767.f);
            }
            XAUDIO2_BUFFER buffer{};
            buffer.AudioBytes = static_cast<UINT32>(sizeof(slot.samples));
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
    telemetry.gain=std::clamp(telemetry.gain,0.f,5.f);
    std::lock_guard lock(stream_->state);
    stream_->target=telemetry;
}

void VehicleEngineAudio::UpdateBlower(EngineTelemetry t) noexcept {
    stream_->swivel.store(t.swivel,std::memory_order_relaxed);
    stream_->deflector.store(t.deflector,std::memory_order_relaxed);
    stream_->hoist.store(t.hoist,std::memory_order_relaxed);
    stream_->stones.store(t.stoneSerial,std::memory_order_relaxed);
    stream_->blowerMiss.store(t.misfire,std::memory_order_relaxed);
    stream_->rotor.store({t.fanRpm,0,EncodeUnit(t.toolLoad)},std::memory_order_relaxed);
    stream_->blower.store({t.rpm,EncodeUnit(t.throttle),EncodeUnit(t.combustionLoad)},std::memory_order_release);
}

VehicleEngineAudio::Status VehicleEngineAudio::CurrentStatus() const noexcept {
    return stream_->status.load(std::memory_order_relaxed);
}

} // namespace OASIS::VehicleLab
