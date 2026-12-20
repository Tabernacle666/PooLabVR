#include "VehicleEngineAudio.h"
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
    std::array<std::int16_t, BlockFrames> samples{};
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
        constexpr unsigned frameBytes = sizeof(std::int16_t);
        const WAVEFORMATEX format{WAVE_FORMAT_PCM, 1, rate, rate * frameBytes, frameBytes, 16, 0};
        return SUCCEEDED(com) &&
               SUCCEEDED(XAudio2Create(&engine)) &&
               SUCCEEDED(engine->CreateMasteringVoice(&output)) &&
               SUCCEEDED(engine->CreateSourceVoice(&voice, &format, XAUDIO2_VOICE_NOPITCH, 1.f, &callback));
    }
};

} // namespace

struct VehicleEngineAudio::Stream {
    std::atomic<AudioTarget> target{};
    std::atomic<AudioTarget> blower{},rotor{};
    std::atomic<bool> blowerMiss{};
    std::atomic<float> hydraulic{},turbo{},pump{};
    std::atomic<unsigned> endStop{},cabin{};
    std::atomic<float> roadSpeed{};
    std::atomic<int> gear{-1};
    std::atomic<float> swivel{},deflector{},hoist{};
    std::atomic<unsigned> stones{};
    std::atomic<float> gain{1.f};
    std::atomic<bool> misfire{};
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
        double rpm=550.,noise=0.,roadGain=0.;
        uint32_t seed=94;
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
            const auto commands = target.load(std::memory_order_acquire);
            EngineTelemetry motor{commands.rpm, commands.throttle / 65535.f, commands.load / 65535.f,gain.load(std::memory_order_relaxed),misfire.load(std::memory_order_relaxed),0.f,0.f,gear.load(std::memory_order_relaxed)};
            motor.fanRpm=turbo.load(std::memory_order_relaxed);
            motor.jetWet=pump.load(std::memory_order_relaxed);
            motor.toolLoad=hydraulic.load(std::memory_order_relaxed);
            motor.stoneSerial=endStop.load(std::memory_order_relaxed);
            if(v8){
                const unsigned mode=cabin.load(std::memory_order_relaxed);
                const auto glass=static_cast<GT94::Opening>(mode&3u);
                const bool outside=(mode&4u)!=0;
                const double speed=roadSpeed.load(std::memory_order_relaxed);
                const double tire=std::min(1.,speed/65.)*((mode&8u)?.33:.21)*(outside?1.:mode&3u?.67:.34);
                const double step=(motor.rpm-rpm)/samples.size();
                for(auto& sample:samples){
                    rpm+=step;
                    const auto pair=v8->Tick(rpm,motor.throttle,outside,glass);
                    seed=seed*1664525u+1013904223u;
                    noise+=.19*(seed/2147483648.-1.-noise);
                    roadGain+=.0004*(tire-roadGain);
                    sample=motor.rpm>0?float(std::tanh(motor.gain*(.47*(pair[0]+pair[1])+noise*roadGain))):0.f;
                }
            }else dsp->Render(samples,motor);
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
            for (std::size_t i = 0; i < samples.size(); ++i)
                slot.samples[i] = static_cast<std::int16_t>(samples[i] * 32767.f);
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

void VehicleEngineAudio::Update(EngineTelemetry telemetry) noexcept {
    stream_->cabin.store(telemetry.aperture|(telemetry.exterior?4u:0u)|(telemetry.rally?8u:0u),std::memory_order_relaxed);
    stream_->roadSpeed.store(telemetry.rollingSpeed,std::memory_order_relaxed);
    stream_->turbo.store(telemetry.fanRpm,std::memory_order_relaxed);
    stream_->pump.store(telemetry.jetWet,std::memory_order_relaxed);
    stream_->hydraulic.store(telemetry.toolLoad,std::memory_order_relaxed);
    stream_->endStop.store(telemetry.stoneSerial,std::memory_order_relaxed);
    stream_->gear.store(telemetry.gear,std::memory_order_relaxed);
    stream_->misfire.store(telemetry.misfire,std::memory_order_relaxed);
    stream_->gain.store(std::clamp(telemetry.gain,0.f,5.f),std::memory_order_relaxed);
    stream_->target.store({telemetry.rpm, EncodeUnit(telemetry.throttle),
                          EncodeUnit(telemetry.combustionLoad)}, std::memory_order_release);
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
