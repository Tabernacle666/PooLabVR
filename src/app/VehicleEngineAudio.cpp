#include "VehicleEngineAudio.h"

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
    std::int16_t load{};
};
static_assert(std::atomic<AudioTarget>::is_always_lock_free);

std::uint16_t EncodeUnit(float value) {
    if (!std::isfinite(value)) return 0;
    return static_cast<std::uint16_t>(65535.f * std::clamp(value, 0.f, 1.f) + .5f);
}

std::int16_t EncodeLoad(float value) {
    if (!std::isfinite(value)) return 0;
    return static_cast<std::int16_t>(std::lround(32767.f*std::clamp(value,-1.f,1.f)));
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
    std::atomic<AudioTarget> target{};
    std::atomic<float> gain{1.f};
    // Coherent snapshot protected by a sequence counter; the render thread never locks.
    std::atomic<unsigned> sequence{};
    std::array<std::atomic<float>,8> physical{};
    std::atomic<int> gear{};
    std::array<std::atomic<float>,51> tireValues{};
    std::atomic<bool> tiresEnabled{};
    std::array<std::atomic<float>,6> acousticValues{};
    std::array<std::atomic<float>,MasteringSettings::Buses*MasteringSettings::Parameters> masteringValues{};
    std::atomic<bool> masteringBypass{};
    std::atomic<bool> shifting{};
    std::atomic<Status> status{Status::Starting};
    HANDLE wake = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    std::jthread worker;

    explicit Stream(EngineModel model) {
        physical[0].store(-1.f);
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

        VehicleEngineDsp dsp(EngineProfile(model));
        VehicleTireDsp tireDsp;
        VehicleAcousticDsp acousticDsp;
        std::array<MasteringStrip,MasteringSettings::Buses> masteringDsp;
        // Submit in ring order. The callback releases the buffer only after
        // XAudio2 finishes reading it. Three queued blocks cover 30 ms.
        std::array<float, BlockFrames> samples{};
        unsigned next = 0;
        bool started = false;
        EngineTelemetry lastTelemetry{};
        TireTelemetry lastTires{};
        VehicleAcousticFrame lastAcoustics{};
        MasteringSettings lastMastering{};
        std::array<float,BlockFrames> left{},right{},engineL{},engineR{},airL{},airR{};
        while (!stop.stop_requested() && !callback.failed.load(std::memory_order_acquire)) {
            auto& slot = buffers[next];
            if (slot.inUse.load(std::memory_order_acquire)) {
                if (WaitForSingleObject(wake, 50) == WAIT_FAILED) break;
                continue;
            }
            // Single writer; bound retries and keep the last complete frame if the writer is preempted.
            for(int retry=0;retry<3;++retry){
                const unsigned before=sequence.load(std::memory_order_seq_cst);
                if(before&1u)continue;
                const auto commands=target.load(std::memory_order_seq_cst);
                EngineTelemetry nextTarget{commands.rpm,commands.throttle/65535.f,commands.load/32767.f,gain.load(std::memory_order_seq_cst)};
                nextTarget.fuelFlowGps=physical[0].load();nextTarget.airFlowGps=physical[1].load();
                nextTarget.turboRpm=physical[2].load();nextTarget.boostPa=physical[3].load();
                nextTarget.exhaustTemperatureK=physical[4].load();nextTarget.turbineRpm=physical[5].load();
                nextTarget.converterTorqueNm=physical[6].load();nextTarget.transmissionTorqueNm=physical[7].load();
                nextTarget.gear=gear.load();nextTarget.shifting=shifting.load();
                TireTelemetry nextTires{};nextTires.enabled=tiresEnabled.load();
                for(unsigned w=0;w<3;++w){
                    const unsigned k=w*17;
                    nextTires.wheels[w]={tireValues[k].load(),tireValues[k+1].load(),
                        tireValues[k+2].load(),tireValues[k+3].load(),
                        static_cast<TireSurface>(unsigned(tireValues[k+4].load())),tireValues[k+5].load()!=0.f,
                        tireValues[k+6].load(),tireValues[k+7].load(),tireValues[k+8].load(),
                        tireValues[k+9].load(),tireValues[k+10].load(),tireValues[k+11].load(),
                        tireValues[k+12].load(),tireValues[k+13].load(),tireValues[k+14].load(),
                        tireValues[k+15].load(),tireValues[k+16].load()};
                }
                const VehicleAcousticFrame nextAcoustics{acousticValues[0].load(),acousticValues[1].load(),
                    acousticValues[2].load(),acousticValues[3].load(),acousticValues[4].load(),acousticValues[5].load()};
                MasteringSettings nextMastering;
                for(unsigned b=0;b<MasteringSettings::Buses;++b)
                    for(unsigned p=0;p<MasteringSettings::Parameters;++p)
                        nextMastering.strips[b][p]=masteringValues[b*MasteringSettings::Parameters+p].load();
                nextMastering.bypass=masteringBypass.load();
                if(sequence.load(std::memory_order_seq_cst)==before){lastTelemetry=nextTarget;lastTires=nextTires;lastAcoustics=nextAcoustics;lastMastering=nextMastering;break;}
            }
            dsp.Render(samples,lastTelemetry);
            acousticDsp.Render(samples,engineL,engineR,airL,airR,lastAcoustics);
            left.fill(0.f);right.fill(0.f);
            if(model==EngineModel::BigRed250)tireDsp.Mix(left,right,lastTires);
            if(model==EngineModel::BigRed250){
                masteringDsp[0].Process(engineL,engineR,lastMastering.strips[0],lastMastering.bypass);
                masteringDsp[1].Process(left,right,lastMastering.strips[1],lastMastering.bypass);
                masteringDsp[2].Process(airL,airR,lastMastering.strips[2],lastMastering.bypass);
            }
            for(std::size_t i=0;i<samples.size();++i){left[i]+=engineL[i]+airL[i];right[i]+=engineR[i]+airR[i];}
            if(model==EngineModel::BigRed250)
                masteringDsp[3].Process(left,right,lastMastering.strips[3],lastMastering.bypass);
            for(std::size_t i=0;i<samples.size();++i){
                slot.samples[2*i]=static_cast<std::int16_t>(std::clamp(left[i],-1.f,1.f)*32767.f);
                slot.samples[2*i+1]=static_cast<std::int16_t>(std::clamp(right[i],-1.f,1.f)*32767.f);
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

void VehicleEngineAudio::Update(EngineTelemetry telemetry, TireTelemetry tires, VehicleAcousticFrame acoustics, const MasteringSettings& mastering) noexcept {
    stream_->sequence.fetch_add(1);
    stream_->gain.store(std::clamp(telemetry.gain,0.f,5.f));
    stream_->target.store({telemetry.rpm,EncodeUnit(telemetry.throttle),EncodeLoad(telemetry.combustionLoad)});
    const float values[]={telemetry.fuelFlowGps,telemetry.airFlowGps,telemetry.turboRpm,telemetry.boostPa,
        telemetry.exhaustTemperatureK,telemetry.turbineRpm,telemetry.converterTorqueNm,telemetry.transmissionTorqueNm};
    for(unsigned i=0;i<8;++i)stream_->physical[i].store(values[i]);
    stream_->gear.store(telemetry.gear);stream_->shifting.store(telemetry.shifting);
    for(unsigned w=0;w<3;++w){
        const auto& v=tires.wheels[w];const unsigned k=w*17;
        const float values[]={v.speed,v.rotationsPerSecond,v.pan,v.attenuation,float(v.surface),v.contact?1.f:0.f,
            v.gain,v.rolling,v.impacts,v.brightness,v.decay,v.tone,
            v.sing,v.h2,v.h3,v.upper,v.singSpeed};
        for(unsigned i=0;i<17;++i)stream_->tireValues[k+i].store(values[i]);
    }
    stream_->tiresEnabled.store(tires.enabled);
    const float av[]{acoustics.distanceM,acoustics.pan,acoustics.front,acoustics.earPressureL,acoustics.earPressureR,acoustics.bodyDragN};
    for(unsigned i=0;i<6;++i)stream_->acousticValues[i].store(av[i]);
    for(unsigned b=0;b<MasteringSettings::Buses;++b)
        for(unsigned p=0;p<MasteringSettings::Parameters;++p)
            stream_->masteringValues[b*MasteringSettings::Parameters+p].store(mastering.strips[b][p]);
    stream_->masteringBypass.store(mastering.bypass);
    stream_->sequence.fetch_add(1);
}

VehicleEngineAudio::Status VehicleEngineAudio::CurrentStatus() const noexcept {
    return stream_->status.load(std::memory_order_relaxed);
}

} // namespace OASIS::VehicleLab
