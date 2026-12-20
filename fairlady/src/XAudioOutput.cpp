#include "XAudioOutput.h"
#include "Reprise.h"

#include <algorithm>
#include <cmath>

namespace fairlady {

XAudioOutput::XAudioOutput() : callback_(*this) {
    waveform_.assign(512, 0.0f);
}

XAudioOutput::~XAudioOutput() {
    Shutdown();
}

void STDMETHODCALLTYPE XAudioOutput::VoiceCallback::OnBufferEnd(void* context) {
    if (context) static_cast<BufferSlot*>(context)->inUse.store(false, std::memory_order_release);
    if (owner_.wakeEvent_) SetEvent(owner_.wakeEvent_);
}

void STDMETHODCALLTYPE XAudioOutput::VoiceCallback::OnVoiceError(void*, HRESULT) {
    owner_.voiceError_.store(true);
    owner_.available_.store(false);
    if (owner_.wakeEvent_) SetEvent(owner_.wakeEvent_);
}

bool XAudioOutput::Initialize() {
    if (available_.load()) return true;
    wakeEvent_ = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    if (!wakeEvent_) return false;

    HRESULT hr = XAudio2Create(xaudio_.GetAddressOf(), 0, XAUDIO2_DEFAULT_PROCESSOR);
    if (FAILED(hr)) {
        Shutdown();
        return false;
    }
    hr = xaudio_->CreateMasteringVoice(&masteringVoice_, XAUDIO2_DEFAULT_CHANNELS, 48000);
    if (FAILED(hr)) {
        Shutdown();
        return false;
    }

    WAVEFORMATEX format{};
    format.wFormatTag = WAVE_FORMAT_PCM;
    format.nChannels = 2;
    format.nSamplesPerSec = 48000;
    format.wBitsPerSample = 16;
    format.nBlockAlign = static_cast<WORD>(format.nChannels * format.wBitsPerSample / 8);
    format.nAvgBytesPerSec = format.nSamplesPerSec * format.nBlockAlign;

    hr = xaudio_->CreateSourceVoice(&sourceVoice_, &format, 0, 2.0f, &callback_);
    if (FAILED(hr)) {
        Shutdown();
        return false;
    }

    hr = sourceVoice_->Start(0);
    if (FAILED(hr)) {
        Shutdown();
        return false;
    }
    running_.store(true);
    voiceError_.store(false);
    worker_ = std::thread(&XAudioOutput::WorkerMain, this);
    available_.store(true);
    return true;
}

void XAudioOutput::Shutdown() {
    available_.store(false);
    running_.store(false);
    if (wakeEvent_) SetEvent(wakeEvent_);
    if (worker_.joinable()) worker_.join();

    if (sourceVoice_) {
        sourceVoice_->Stop(0);
        sourceVoice_->FlushSourceBuffers();
        sourceVoice_->DestroyVoice();
        sourceVoice_ = nullptr;
    }
    if (masteringVoice_) {
        masteringVoice_->DestroyVoice();
        masteringVoice_ = nullptr;
    }
    xaudio_.Reset();
    if (wakeEvent_) {
        CloseHandle(wakeEvent_);
        wakeEvent_ = nullptr;
    }
    for (auto& slot : slots_) slot.inUse.store(false);
}

void XAudioOutput::PublishStudio(const studio::Frame& frame,bool reset){
    auto replacement=reset?std::make_shared<studio::Synth>():nullptr;
    std::lock_guard lock(stateMutex_);
    studioFrame_=frame;
    if(reset){
        studioVoice_.swap(replacement);
        studioLevels_={};
        testFrame_=-1;
    }
}
studio::Levels XAudioOutput::StudioLevels()const{
    std::lock_guard lock(stateMutex_);
    return studioLevels_;
}
void XAudioOutput::LeaveStudio(){
    std::lock_guard lock(stateMutex_);
    studioVoice_.reset();
    control_={};
}

void XAudioOutput::UpdateControl(const AudioControlFrame& control) {
    std::lock_guard lock(stateMutex_);
    control_ = control;
}

AudioParameters XAudioOutput::Parameters() const {
    std::lock_guard lock(stateMutex_);
    return parameters_;
}

void XAudioOutput::Select(VehiclePreset id, const AudioParameters& parameters) {
    // Build delay lines outside the worker and publish the whole preset atomically.
    auto fresh = std::make_shared<BankVoice>(id);
    std::lock_guard lock(stateMutex_);
    voice_.swap(fresh);
    testFrame_=-1;
    control_ = {};
    ApplyParameters(parameters);
}

// Run the reference on the sound device clock, independently of GUI frame rate.
// Return -1 at the end or when the driver takes over.
float XAudioOutput::TestClock(bool run,bool shortTest,bool gallardo,float idle,float limit){
    std::lock_guard lock(stateMutex_);
    if(!run || testFrame_>=(shortTest?264000:1200000)){
        testFrame_=-1;
        return -1;
    }
    if(testFrame_<0)testFrame_=0;
    shortTest_=shortTest;gallardo_=gallardo;testIdle_=idle;testLimit_=limit;
    return float(testFrame_)/48000;
}

void XAudioOutput::SetParameters(const AudioParameters& parameters) {
    std::lock_guard lock(stateMutex_);
    ApplyParameters(parameters);
}

void XAudioOutput::ApplyParameters(const AudioParameters& parameters) {
    parameters_ = parameters;
    parameters_.outputReferenceAmplitude = std::clamp(parameters_.outputReferenceAmplitude, 1.0e-5f, 1.0f);
    parameters_.masterTrimDb = std::clamp(parameters_.masterTrimDb, -20.0f, 20.0f);
    parameters_.monitorTrimDb = std::clamp(parameters_.monitorTrimDb, -20.0f, 20.0f);
    for (float& db : parameters_.busTrimDb) db = std::clamp(db, -20.0f, 20.0f);
    const auto clampMixer = [](MixerChannelConfig& mixer) {
        for (float& db : mixer.eqGainDb) db = std::clamp(db, -18.0f, 18.0f);
        mixer.highPassHz = std::clamp(mixer.highPassHz, 20.0f, 2000.0f);
        mixer.lowPassHz = std::clamp(mixer.lowPassHz, 500.0f, 20000.0f);
        if (mixer.lowPassHz < mixer.highPassHz + 40.0f) {
            mixer.lowPassHz = std::min(20000.0f, mixer.highPassHz + 40.0f);
        }
        mixer.tailDamping = std::clamp(mixer.tailDamping, 0.0f, 1.0f);
    };
    for (auto& mixer : parameters_.busMixer) clampMixer(mixer);
    clampMixer(parameters_.masterMixer);
    parameters_.engine.harmonicCount = std::clamp(parameters_.engine.harmonicCount, 1, static_cast<int>(kMaxHarmonics));
    for (float& amplitude : parameters_.engine.harmonicAmplitude) amplitude = std::clamp(amplitude, -2.0f, 2.0f);
    for (float& phase : parameters_.engine.harmonicPhaseDegrees) phase = std::clamp(phase, -180.0f, 180.0f);
    for (float& phase : parameters_.engine.ignitionPhaseTrimDegrees) phase = std::clamp(phase, -90.0f, 90.0f);
    parameters_.engine.combustionDurationDegrees = std::clamp(parameters_.engine.combustionDurationDegrees, 8.0f, 240.0f);
    parameters_.engine.peakCylinderPressurePa = std::clamp(parameters_.engine.peakCylinderPressurePa, 0.5e6f, 20.0e6f);
    parameters_.exhaust.chamber1Absorption = std::clamp(parameters_.exhaust.chamber1Absorption, 0.0f, 0.98f);
    parameters_.exhaust.chamber2Absorption = std::clamp(parameters_.exhaust.chamber2Absorption, 0.0f, 0.98f);
    parameters_.turbo.compressorInducerDiameterM = std::clamp(parameters_.turbo.compressorInducerDiameterM, 0.020f, 0.130f);
    parameters_.turbo.compressorExducerDiameterM = std::clamp(parameters_.turbo.compressorExducerDiameterM,
        parameters_.turbo.compressorInducerDiameterM, 0.180f);
    parameters_.turbo.diffuserOuterDiameterM = std::clamp(parameters_.turbo.diffuserOuterDiameterM,
        parameters_.turbo.compressorExducerDiameterM, 0.260f);
    parameters_.turbo.surgeFlowCoefficient = std::clamp(parameters_.turbo.surgeFlowCoefficient, 0.002f, 0.20f);
    parameters_.turbo.chokeFlowCoefficient = std::clamp(parameters_.turbo.chokeFlowCoefficient,
        parameters_.turbo.surgeFlowCoefficient + 0.005f, 0.40f);
    parameters_.turbo.intercoolerLoss = std::clamp(parameters_.turbo.intercoolerLoss, 0.0f, 0.98f);
}

void XAudioOutput::SetBusTrimDb(AudioBus bus, float db) {
    const std::size_t index = static_cast<std::size_t>(bus);
    if (index >= kAudioBusCount) return;
    std::lock_guard lock(stateMutex_);
    parameters_.busTrimDb[index] = std::clamp(db, -20.0f, 20.0f);
}

void XAudioOutput::SetMasterTrimDb(float db) {
    std::lock_guard lock(stateMutex_);
    parameters_.masterTrimDb = std::clamp(db, -20.0f, 20.0f);
}

void XAudioOutput::SetMonitorTrimDb(float db) {
    std::lock_guard lock(stateMutex_);
    parameters_.monitorTrimDb = std::clamp(db, -20.0f, 20.0f);
}

void XAudioOutput::SetMixerEqGainDb(bool master, AudioBus bus, int band, float db) {
    if (band < 0 || band >= static_cast<int>(kMixerEqBandCount)) return;
    const std::size_t index = static_cast<std::size_t>(bus);
    if (!master && index >= kAudioBusCount) return;
    std::lock_guard lock(stateMutex_);
    auto& config = master ? parameters_.masterMixer : parameters_.busMixer[index];
    config.eqGainDb[static_cast<std::size_t>(band)] = std::clamp(db, -18.0f, 18.0f);
}

void XAudioOutput::SetMixerHighPassHz(bool master, AudioBus bus, float hz) {
    const std::size_t index = static_cast<std::size_t>(bus);
    if (!master && index >= kAudioBusCount) return;
    std::lock_guard lock(stateMutex_);
    auto& config = master ? parameters_.masterMixer : parameters_.busMixer[index];
    config.highPassHz = std::clamp(hz, 20.0f, 2000.0f);
    if (config.lowPassHz < config.highPassHz + 40.0f) config.lowPassHz = config.highPassHz + 40.0f;
}

void XAudioOutput::SetMixerLowPassHz(bool master, AudioBus bus, float hz) {
    const std::size_t index = static_cast<std::size_t>(bus);
    if (!master && index >= kAudioBusCount) return;
    std::lock_guard lock(stateMutex_);
    auto& config = master ? parameters_.masterMixer : parameters_.busMixer[index];
    config.lowPassHz = std::clamp(hz, 500.0f, 20000.0f);
    if (config.lowPassHz < config.highPassHz + 40.0f) config.highPassHz = std::max(20.0f, config.lowPassHz - 40.0f);
}

void XAudioOutput::SetMixerTailDamping(bool master, AudioBus bus, float amount) {
    const std::size_t index = static_cast<std::size_t>(bus);
    if (!master && index >= kAudioBusCount) return;
    std::lock_guard lock(stateMutex_);
    auto& config = master ? parameters_.masterMixer : parameters_.busMixer[index];
    config.tailDamping = std::clamp(amount, 0.0f, 1.0f);
}

void XAudioOutput::ResetMixer() {
    std::lock_guard lock(stateMutex_);
    parameters_.masterTrimDb = parameters_.cylinders?0.f:12.f;
    parameters_.busTrimDb.fill(0.0f);
    parameters_.busTrimDb[static_cast<std::size_t>(AudioBus::TireRoad)] = -20.0f;
    parameters_.busEnabled = {true, true, true, false, false, false, false};
    parameters_.busMixer = {};
    parameters_.masterMixer = {};
}

void XAudioOutput::SetPhysicalParameter(AudioBus bus, int slot, float normalized) {
    const float n = std::clamp(normalized, 0.0f, 1.0f);
    const auto lerp = [n](float lo, float hi) { return lo + (hi - lo) * n; };
    std::lock_guard lock(stateMutex_);

    switch (bus) {
        case AudioBus::BlockRadiation:
            switch (slot) {
                case 0: parameters_.engine.waveform = static_cast<CylinderWaveform>(std::clamp(static_cast<int>(std::lround(n * 4.0f)), 0, 4)); break;
                case 1: parameters_.engine.harmonicCount = std::clamp(static_cast<int>(std::lround(lerp(1.0f, static_cast<float>(kMaxHarmonics)))), 1, static_cast<int>(kMaxHarmonics)); break;
                case 2: parameters_.engine.combustionDurationDegrees = lerp(18.0f, 180.0f); break;
                case 3: parameters_.engine.peakCylinderPressurePa = lerp(2.0e6f, 12.0e6f); break;
                case 4: parameters_.engine.boreM = lerp(0.050f, 0.130f); break;
                case 5: parameters_.engine.displacementL = lerp(0.25f, 8.0f); break;
                case 6: parameters_.engine.fuelLowerHeatingValueJPerKg = lerp(30.0e6f, 55.0e6f); break;
                case 7: parameters_.engine.combustionEfficiency = lerp(0.05f, 0.50f); break;
                case 8: parameters_.engine.pressureConversionEfficiency = lerp(0.02f, 0.50f); break;
                case 9: parameters_.engine.exhaustValveOpenDegreesAfterFire = lerp(60.0f, 220.0f); break;
                case 10: parameters_.engine.intakeValveEventDegreesBeforeFire = lerp(240.0f, 520.0f); break;
                case 11: parameters_.engine.blockModalFrequencyHz = lerp(70.0f, 1200.0f); break;
                case 12: parameters_.engine.blockDampingRatio = lerp(0.01f, 0.80f); break;
                case 13: parameters_.engine.blockMassKg = lerp(60.0f, 420.0f); break;
                case 14: parameters_.engine.blockRadiationEfficiency = lerp(0.0f, 0.50f); break;
                case 15: parameters_.engine.bankAngleDegrees = lerp(0.0f, 180.0f); break;
                case 16: parameters_.engine.blockRadiatorNormalDegrees = lerp(-180.0f, 180.0f); break;
                default: break;
            }
            break;
        case AudioBus::IntakeMouth:
            switch (slot) {
                case 0: parameters_.intake.runnerLengthM = lerp(0.08f, 1.50f); break;
                case 1: parameters_.intake.runnerDiameterM = lerp(0.018f, 0.090f); break;
                case 2: parameters_.intake.plenumVolumeM3 = lerp(0.0008f, 0.016f); break;
                case 3: parameters_.intake.plenumNeckLengthM = lerp(0.02f, 0.45f); break;
                case 4: parameters_.intake.mouthDiameterM = lerp(0.030f, 0.180f); break;
                case 5: parameters_.intake.wallLossNepersPerM = lerp(0.0f, 2.0f); break;
                case 6: parameters_.intake.radiationEfficiency = lerp(0.0f, 0.50f); break;
                default: break;
            }
            break;
        case AudioBus::Tailpipe:
            switch (slot) {
                case 0: parameters_.exhaust.runnerLengthM = lerp(0.08f, 1.80f); break;
                case 1: parameters_.exhaust.runnerDiameterM = lerp(0.018f, 0.090f); break;
                case 2: parameters_.exhaust.manifoldVolumeM3 = lerp(0.0005f, 0.020f); break;
                case 3: parameters_.exhaust.manifoldOutletDiameterM = lerp(0.025f, 0.110f); break;
                case 4: parameters_.exhaust.manifoldNeckLengthM = lerp(0.02f, 0.50f); break;
                case 5: parameters_.exhaust.downpipeLengthM = lerp(0.15f, 2.50f); break;
                case 6: parameters_.exhaust.downpipeDiameterM = lerp(0.030f, 0.130f); break;
                case 7: parameters_.exhaust.wallLossNepersPerM = lerp(0.0f, 2.0f); break;
                case 8: parameters_.exhaust.turbinePressureTransmissionAtFullLoad = lerp(0.05f, 1.0f); break;
                case 9: parameters_.exhaust.chamber1LengthM = lerp(0.10f, 1.00f); break;
                case 10: parameters_.exhaust.chamber1DiameterM = lerp(0.08f, 0.42f); break;
                case 11: parameters_.exhaust.chamber1Absorption = lerp(0.0f, 0.96f); break;
                case 12: parameters_.exhaust.interconnectLengthM = lerp(0.03f, 1.00f); break;
                case 13: parameters_.exhaust.interconnectDiameterM = lerp(0.015f, 0.120f); break;
                case 14: parameters_.exhaust.chamber2LengthM = lerp(0.10f, 1.00f); break;
                case 15: parameters_.exhaust.chamber2DiameterM = lerp(0.08f, 0.42f); break;
                case 16: parameters_.exhaust.chamber2Absorption = lerp(0.0f, 0.96f); break;
                case 17: parameters_.exhaust.tailpipeLengthM = lerp(0.10f, 2.00f); break;
                case 18: parameters_.exhaust.tailpipeDiameterM = lerp(0.025f, 0.140f); break;
                case 19: parameters_.exhaust.tailpipeRadiationEfficiency = lerp(0.0f, 0.50f); break;
                default: break;
            }
            break;
        case AudioBus::TurboHousing:
            switch (slot) {
                case 0: parameters_.turbo.compressorBladeCount = std::clamp(static_cast<int>(std::lround(lerp(4.0f, 20.0f))), 4, 20); break;
                case 1: parameters_.turbo.compressorSplitterBladeCount = std::clamp(static_cast<int>(std::lround(lerp(0.0f, 16.0f))), 0, 16); break;
                case 2: parameters_.turbo.turbineBladeCount = std::clamp(static_cast<int>(std::lround(lerp(4.0f, 28.0f))), 4, 28); break;
                case 3: parameters_.turbo.compressorInducerDiameterM = lerp(0.025f, 0.110f); break;
                case 4: parameters_.turbo.compressorExducerDiameterM = lerp(0.035f, 0.140f); break;
                case 5: parameters_.turbo.compressorTipClearanceM = lerp(0.00005f, 0.00120f); break;
                case 6: parameters_.turbo.diffuserOuterDiameterM = lerp(0.045f, 0.220f); break;
                case 7: parameters_.turbo.diffuserPassageWidthM = lerp(0.002f, 0.025f); break;
                case 8: parameters_.turbo.diffuserVaneCount = std::clamp(static_cast<int>(std::lround(lerp(0.0f, 32.0f))), 0, 32); break;
                case 9: parameters_.turbo.voluteOutletDiameterM = lerp(0.030f, 0.150f); break;
                case 10: parameters_.turbo.voluteTongueClearanceM = lerp(0.001f, 0.025f); break;
                case 11: parameters_.turbo.inletDuctLengthM = lerp(0.05f, 1.50f); break;
                case 12: parameters_.turbo.inletDuctDiameterM = lerp(0.035f, 0.180f); break;
                case 13: parameters_.turbo.chargePipeLengthM = lerp(0.08f, 2.50f); break;
                case 14: parameters_.turbo.chargePipeDiameterM = lerp(0.030f, 0.140f); break;
                case 15: parameters_.turbo.intercoolerVolumeM3 = lerp(0.0005f, 0.030f); break;
                case 16: parameters_.turbo.intercoolerHydraulicDiameterM = lerp(0.001f, 0.018f); break;
                case 17: parameters_.turbo.intercoolerLoss = lerp(0.0f, 0.96f); break;
                case 18: parameters_.turbo.postIntercoolerLengthM = lerp(0.05f, 2.0f); break;
                case 19: parameters_.turbo.postIntercoolerDiameterM = lerp(0.030f, 0.150f); break;
                case 20: parameters_.turbo.surgeFlowCoefficient = lerp(0.005f, 0.100f); break;
                case 21: parameters_.turbo.chokeFlowCoefficient = lerp(0.040f, 0.300f); break;
                case 22: parameters_.turbo.inducerTurbulenceEfficiency = lerp(0.0f, 0.20f); break;
                case 23: parameters_.turbo.tipLeakageEfficiency = lerp(0.0f, 0.15f); break;
                case 24: parameters_.turbo.bladeLoadingEfficiency = lerp(0.0f, 0.08f); break;
                case 25: parameters_.turbo.voluteTongueEfficiency = lerp(0.0f, 0.10f); break;
                case 26: parameters_.turbo.surgePulsationEfficiency = lerp(0.0f, 0.30f); break;
                case 27: parameters_.turbo.chokeTurbulenceEfficiency = lerp(0.0f, 0.20f); break;
                case 28: parameters_.turbo.ductRadiationEfficiency = lerp(0.0f, 0.30f); break;
                case 29: parameters_.turbo.housingRadiationEfficiency = lerp(0.0f, 0.40f); break;
                case 30: parameters_.turbo.housingModalFrequencyHz = lerp(300.0f, 14000.0f); break;
                case 31: parameters_.turbo.housingDampingRatio = lerp(0.01f, 0.80f); break;
                case 32: parameters_.turbo.imbalanceMassKg = lerp(0.0f, 10.0e-6f); break;
                case 33: parameters_.turbo.eccentricityM = lerp(0.0f, 25.0e-6f); break;
                case 34: parameters_.turbo.thermalClearanceStartK = lerp(320.0f, 900.0f); break;
                case 35: parameters_.turbo.thermalEccentricityPerK = lerp(0.0f, 0.08e-6f); break;
                case 36: parameters_.turbo.bladeFlowModulationDepth = lerp(0.0f, 0.65f); break;
                default: break;
            }
            break;
        case AudioBus::ConverterHousing:
            switch (slot) {
                case 0: parameters_.converter.pumpBladeCount = std::clamp(static_cast<int>(std::lround(lerp(8.0f, 48.0f))), 8, 48); break;
                case 1: parameters_.converter.turbineBladeCount = std::clamp(static_cast<int>(std::lround(lerp(8.0f, 48.0f))), 8, 48); break;
                case 2: parameters_.converter.housingModalFrequencyHz = lerp(80.0f, 4200.0f); break;
                case 3: parameters_.converter.housingDampingRatio = lerp(0.01f, 0.80f); break;
                case 4: parameters_.converter.housingRadiationEfficiency = lerp(0.0f, 0.40f); break;
                default: break;
            }
            break;
        case AudioBus::TransmissionCase:
            switch (slot) {
                case 0: parameters_.transmission.drivingToothCount[0] = std::clamp(static_cast<int>(std::lround(lerp(8.0f, 48.0f))), 8, 48); break;
                case 1: parameters_.transmission.drivingToothCount[1] = std::clamp(static_cast<int>(std::lround(lerp(8.0f, 48.0f))), 8, 48); break;
                case 2: parameters_.transmission.drivingToothCount[2] = std::clamp(static_cast<int>(std::lround(lerp(8.0f, 48.0f))), 8, 48); break;
                case 3: parameters_.transmission.drivingToothCount[3] = std::clamp(static_cast<int>(std::lround(lerp(8.0f, 48.0f))), 8, 48); break;
                case 4: parameters_.transmission.gearPitchRadiusM = lerp(0.015f, 0.150f); break;
                case 5: parameters_.transmission.caseModalFrequencyHz = lerp(100.0f, 10000.0f); break;
                case 6: parameters_.transmission.caseDampingRatio = lerp(0.01f, 0.80f); break;
                case 7: parameters_.transmission.caseRadiationEfficiency = lerp(0.0f, 0.40f); break;
                default: break;
            }
            break;
        case AudioBus::TireRoad:
        case AudioBus::Count:
            break;
    }
}

void XAudioOutput::SetMonitorStage(WaveStage stage) {
    std::lock_guard lock(stateMutex_);
    parameters_.monitorStage = stage;
}

void XAudioOutput::ToggleMonitorSolo() {
    std::lock_guard lock(stateMutex_);
    parameters_.monitorSolo = !parameters_.monitorSolo;
}

void XAudioOutput::SetCylinderWaveform(CylinderWaveform waveform) {
    std::lock_guard lock(stateMutex_);
    parameters_.engine.waveform = waveform;
}

void XAudioOutput::SetHarmonicCount(int harmonicCount) {
    std::lock_guard lock(stateMutex_);
    parameters_.engine.harmonicCount = std::clamp(harmonicCount, 1, static_cast<int>(kMaxHarmonics));
}

void XAudioOutput::SetHarmonicAmplitude(int harmonicIndex, float amplitude) {
    if (harmonicIndex < 0 || harmonicIndex >= static_cast<int>(kMaxHarmonics)) return;
    std::lock_guard lock(stateMutex_);
    parameters_.engine.waveform = CylinderWaveform::HarmonicBank;
    parameters_.engine.harmonicAmplitude[static_cast<std::size_t>(harmonicIndex)] =
        std::clamp(amplitude, -2.0f, 2.0f);
    parameters_.engine.harmonicCount = std::max(parameters_.engine.harmonicCount, harmonicIndex + 1);
}

void XAudioOutput::SetHarmonicPhase(int harmonicIndex, float phaseDegrees) {
    if (harmonicIndex < 0 || harmonicIndex >= static_cast<int>(kMaxHarmonics)) return;
    std::lock_guard lock(stateMutex_);
    parameters_.engine.waveform = CylinderWaveform::HarmonicBank;
    parameters_.engine.harmonicPhaseDegrees[static_cast<std::size_t>(harmonicIndex)] =
        std::clamp(phaseDegrees, -180.0f, 180.0f);
    parameters_.engine.harmonicCount = std::max(parameters_.engine.harmonicCount, harmonicIndex + 1);
}

void XAudioOutput::SetCylinderPhaseTrim(int cylinderIndex, float phaseDegrees) {
    if (cylinderIndex < 0 || cylinderIndex >= static_cast<int>(kMaxCylinders)) return;
    std::lock_guard lock(stateMutex_);
    parameters_.engine.ignitionPhaseTrimDegrees[static_cast<std::size_t>(cylinderIndex)] =
        std::clamp(phaseDegrees, -90.0f, 90.0f);
}

void XAudioOutput::CycleFiringOrderSlot(int sequenceSlot, int cylinderCount) {
    const int count = std::clamp(cylinderCount, 1, static_cast<int>(kMaxCylinders));
    if (sequenceSlot < 0 || sequenceSlot >= count) return;
    std::lock_guard lock(stateMutex_);
    auto& order = parameters_.engine.firingOrder;
    const int current = std::clamp(order[static_cast<std::size_t>(sequenceSlot)], 1, count);
    const int desired = current % count + 1;
    int desiredSlot = -1;
    for (int i = 0; i < count; ++i) {
        if (order[static_cast<std::size_t>(i)] == desired) {
            desiredSlot = i;
            break;
        }
    }
    if (desiredSlot >= 0) {
        std::swap(order[static_cast<std::size_t>(sequenceSlot)],
                  order[static_cast<std::size_t>(desiredSlot)]);
    }
}

void XAudioOutput::ToggleBus(AudioBus bus) {
    const std::size_t index = static_cast<std::size_t>(bus);
    if (index >= kAudioBusCount) return;
    std::lock_guard lock(stateMutex_);
    parameters_.busEnabled[index] = !parameters_.busEnabled[index];
}

void XAudioOutput::ToggleMute() {
    std::lock_guard lock(stateMutex_);
    parameters_.muted = !parameters_.muted;
}

AudioMeters XAudioOutput::Meters() const {
    std::lock_guard lock(stateMutex_);
    return meters_;
}

std::vector<float> XAudioOutput::Waveform() const {
    std::lock_guard lock(stateMutex_);
    return waveform_;
}

bool XAudioOutput::SubmitSlot(BufferSlot& slot) {
    if (!sourceVoice_) return false;
    std::array<float, 1024 * 2> temp{};
    std::array<float, 1024> monitor{};
    std::shared_ptr<BankVoice> voice;
    std::shared_ptr<studio::Synth> instrument;
    studio::Frame frame;
    studio::Levels levels;
    AudioControlFrame control;
    AudioParameters parameters;
    {
        std::lock_guard lock(stateMutex_);
        instrument=studioVoice_;
        if(instrument)frame=studioFrame_;
        voice = voice_;
        control = control_;
        parameters = parameters_;
        if(testFrame_>=0 && testFrame_<(shortTest_?264000:1200000)){
            const float t=float(testFrame_)/48000;
            control=shortTest_?FourthPass(t,parameters.engine.displacementL,parameters.cylinders):
                Reprise(gallardo_,t,parameters.engine.displacementL,parameters.cylinders,testIdle_,testLimit_);
            testFrame_+=int(monitor.size());
        }
    }

    AudioMeters meters{};
    if(instrument){
        instrument->Render(frame,temp.data(),monitor.size(),levels);
        if(parameters.muted)temp.fill(0);
    }else if (voice) voice->Render(temp.data(), monitor.size(), control, parameters, meters, monitor.data());
    for (std::size_t i = 0; i < temp.size(); ++i) {
        const float v = std::clamp(temp[i], -1.0f, 1.0f);
        slot.pcm[i] = static_cast<std::int16_t>(std::lrint(v * 32767.0f));
    }

    {
        std::lock_guard lock(stateMutex_);
        if(instrument&&instrument==studioVoice_)studioLevels_=levels;
        meters_ = meters;
        waveform_.resize(512);
        for (std::size_t i = 0; i < waveform_.size(); ++i) {
            const std::size_t source = i * 2;
            waveform_[i] = monitor[source];
        }
    }

    XAUDIO2_BUFFER buffer{};
    buffer.AudioBytes = static_cast<UINT32>(slot.pcm.size() * sizeof(std::int16_t));
    buffer.pAudioData = reinterpret_cast<const BYTE*>(slot.pcm.data());
    buffer.pContext = &slot;
    slot.inUse.store(true, std::memory_order_release);
    const HRESULT hr = sourceVoice_->SubmitSourceBuffer(&buffer);
    if (FAILED(hr)) {
        slot.inUse.store(false, std::memory_order_release);
        voiceError_.store(true);
        return false;
    }
    return true;
}

void XAudioOutput::WorkerMain() {
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_ABOVE_NORMAL);
    while (running_.load()) {
        if (voiceError_.load()) {
            WaitForSingleObject(wakeEvent_, 25);
            continue;
        }

        XAUDIO2_VOICE_STATE state{};
        if (sourceVoice_) sourceVoice_->GetState(&state, XAUDIO2_VOICE_NOSAMPLESPLAYED);
        while (running_.load() && state.BuffersQueued < 3) {
            BufferSlot* freeSlot = nullptr;
            for (auto& slot : slots_) {
                if (!slot.inUse.load(std::memory_order_acquire)) {
                    freeSlot = &slot;
                    break;
                }
            }
            if (!freeSlot || !SubmitSlot(*freeSlot)) break;
            ++state.BuffersQueued;
        }
        WaitForSingleObject(wakeEvent_, 8);
    }
}

} // namespace fairlady
