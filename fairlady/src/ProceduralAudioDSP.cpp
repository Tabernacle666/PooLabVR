#include "ProceduralAudioDSP.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace fairlady {
namespace {
constexpr float kPi = 3.14159265358979323846f;
constexpr float kTwoPi = 2.0f * kPi;
constexpr float kAirGasConstant = 287.05f;
constexpr float kGammaAir = 1.4f;
constexpr float kReferencePistonForceN = 22000.0f;
constexpr float kReferenceGearForceN = 6500.0f;
constexpr float kReferenceTurboForceN = 30.0f;
constexpr float kStoichiometricAfr = 14.7f;

float SafeFinite(float value, float fallback = 0.0f) {
    return std::isfinite(value) ? value : fallback;
}

float DbToLinear(float db) {
    return std::pow(10.0f, std::clamp(db, -80.0f, 40.0f) / 20.0f);
}

float SmoothStep01(float value) {
    const float x = std::clamp(value, 0.0f, 1.0f);
    return x * x * (3.0f - 2.0f * x);
}
}

ProceduralAudioDSP::DelayLine::DelayLine(std::size_t capacity)
    : samples_(std::max<std::size_t>(capacity, 64), 0.0f) {}

void ProceduralAudioDSP::DelayLine::Reset() {
    std::fill(samples_.begin(), samples_.end(), 0.0f);
    writeIndex_ = 0;
    feedbackLowpass_ = 0.0f;
}

float ProceduralAudioDSP::DelayLine::Read(float delaySamples) const {
    if (samples_.empty()) return 0.0f;
    const float maximum = static_cast<float>(samples_.size() - 2);
    const float delay = std::clamp(delaySamples, 1.0f, maximum);
    float read = static_cast<float>(writeIndex_) - delay;
    while (read < 0.0f) read += static_cast<float>(samples_.size());
    const std::size_t index0 = static_cast<std::size_t>(read) % samples_.size();
    const std::size_t index1 = (index0 + 1) % samples_.size();
    const float fraction = read - std::floor(read);
    return samples_[index0] + (samples_[index1] - samples_[index0]) * fraction;
}

float ProceduralAudioDSP::DelayLine::Process(float input, float delaySamples) {
    const float delayed = Read(delaySamples);
    samples_[writeIndex_] = SafeFinite(input);
    writeIndex_ = (writeIndex_ + 1) % samples_.size();
    return delayed;
}

float ProceduralAudioDSP::DelayLine::ProcessFeedback(float input, float delaySamples,
                                                     float feedback, float damping) {
    const float delayed = Read(delaySamples);
    const float damp = std::clamp(damping, 0.0f, 0.995f);
    feedbackLowpass_ += (delayed - feedbackLowpass_) * (1.0f - damp);
    const float write = SafeFinite(input + feedbackLowpass_ * std::clamp(feedback, -0.96f, 0.96f));
    samples_[writeIndex_] = write;
    writeIndex_ = (writeIndex_ + 1) % samples_.size();
    return delayed;
}

void ProceduralAudioDSP::Resonator::Reset() {
    y1 = 0.0f;
    y2 = 0.0f;
}

void ProceduralAudioDSP::Resonator::Configure(float frequency, float damping, float rate) {
    sampleRate = std::max(8000.0f, rate);
    frequencyHz = std::clamp(frequency, 8.0f, sampleRate * 0.45f);
    dampingRatio = std::clamp(damping, 0.005f, 0.98f);
}

float ProceduralAudioDSP::Resonator::Process(float input) {
    const float r = std::exp(-kTwoPi * frequencyHz * dampingRatio / sampleRate);
    const float a1 = 2.0f * r * std::cos(kTwoPi * frequencyHz / sampleRate);
    const float a2 = -r * r;
    const float excitation = (1.0f - r) * SafeFinite(input);
    const float y = excitation + a1 * y1 + a2 * y2;
    y2 = y1;
    y1 = SafeFinite(y);
    return y1;
}

void ProceduralAudioDSP::Biquad::Reset() {
    z1 = 0.0f;
    z2 = 0.0f;
}

void ProceduralAudioDSP::Biquad::SetBypass() {
    b0 = 1.0f; b1 = 0.0f; b2 = 0.0f;
    a1 = 0.0f; a2 = 0.0f;
    enabled = false;
    Reset();
}

void ProceduralAudioDSP::Biquad::ConfigurePeaking(float frequencyHz, float q,
                                                   float gainDb, float sampleRate) {
    if (std::abs(gainDb) < 0.005f) { SetBypass(); return; }
    const float rate = std::max(8000.0f, sampleRate);
    const float f = std::clamp(frequencyHz, 10.0f, rate * 0.45f);
    const float omega = kTwoPi * f / rate;
    const float sinOmega = std::sin(omega);
    const float cosOmega = std::cos(omega);
    const float alpha = sinOmega / (2.0f * std::clamp(q, 0.15f, 8.0f));
    const float A = std::pow(10.0f, std::clamp(gainDb, -18.0f, 18.0f) / 40.0f);
    const float a0 = 1.0f + alpha / A;
    b0 = (1.0f + alpha * A) / a0;
    b1 = (-2.0f * cosOmega) / a0;
    b2 = (1.0f - alpha * A) / a0;
    a1 = (-2.0f * cosOmega) / a0;
    a2 = (1.0f - alpha / A) / a0;
    enabled = true;
}

void ProceduralAudioDSP::Biquad::ConfigureHighPass(float frequencyHz, float q,
                                                    float sampleRate) {
    const float rate = std::max(8000.0f, sampleRate);
    if (frequencyHz <= 20.01f) { SetBypass(); return; }
    const float f = std::clamp(frequencyHz, 20.0f, rate * 0.40f);
    const float omega = kTwoPi * f / rate;
    const float sinOmega = std::sin(omega);
    const float cosOmega = std::cos(omega);
    const float alpha = sinOmega / (2.0f * std::clamp(q, 0.15f, 8.0f));
    const float a0 = 1.0f + alpha;
    b0 = ((1.0f + cosOmega) * 0.5f) / a0;
    b1 = (-(1.0f + cosOmega)) / a0;
    b2 = b0;
    a1 = (-2.0f * cosOmega) / a0;
    a2 = (1.0f - alpha) / a0;
    enabled = true;
}

void ProceduralAudioDSP::Biquad::ConfigureLowPass(float frequencyHz, float q,
                                                   float sampleRate) {
    const float rate = std::max(8000.0f, sampleRate);
    if (frequencyHz >= std::min(20000.0f, rate * 0.49f) - 0.01f) { SetBypass(); return; }
    const float f = std::clamp(frequencyHz, 30.0f, rate * 0.45f);
    const float omega = kTwoPi * f / rate;
    const float sinOmega = std::sin(omega);
    const float cosOmega = std::cos(omega);
    const float alpha = sinOmega / (2.0f * std::clamp(q, 0.15f, 8.0f));
    const float a0 = 1.0f + alpha;
    b0 = ((1.0f - cosOmega) * 0.5f) / a0;
    b1 = (1.0f - cosOmega) / a0;
    b2 = b0;
    a1 = (-2.0f * cosOmega) / a0;
    a2 = (1.0f - alpha) / a0;
    enabled = true;
}

float ProceduralAudioDSP::Biquad::Process(float input) {
    if (!enabled) return input;
    const float output = b0 * input + z1;
    z1 = b1 * input - a1 * output + z2;
    z2 = b2 * input - a2 * output;
    return SafeFinite(output);
}

void ProceduralAudioDSP::MixerProcessState::Reset() {
    highPass.Reset();
    for (auto& band : equalizer) band.Reset();
    lowPass.Reset();
    tailEnvelope = 0.0f;
}

ProceduralAudioDSP::ProceduralAudioDSP(float sampleRate, TurboModel turbo)
    : turboModel_(turbo), sampleRate_(sampleRate) {
    Reset();
}

void ProceduralAudioDSP::Reset() {
    cyclePhase_ = 0.0f;
    turboCompressorPhase_ = 0.0f;
    turboTurbinePhase_ = 0.0f;
    turboShaftPhase_ = 0.0f;
    turboSurgePhase_ = 0.0f;
    turboVolutePhase_ = 0.0f;
    converterPumpPhase_ = 0.0f;
    converterTurbinePhase_ = 0.0f;
    transmissionMeshPhase_ = 0.0f;
    for (auto& delay : exhaustRunnerDelay_) delay.Reset();
    for (auto& delay : intakeRunnerDelay_) delay.Reset();
    downpipeDelay_.Reset();
    mufflerInletDelay_.Reset();
    mufflerChamber1_.Reset();
    mufflerInterconnect_.Reset();
    mufflerChamber2_.Reset();
    tailpipeDelay_.Reset();
    turboInletDelay_.Reset();
    turboDiffuserDelay_.Reset();
    turboVoluteDelay_.Reset();
    turboChargePipeDelay_.Reset();
    turboIntercoolerDelay_.Reset();
    turboPostIntercoolerDelay_.Reset();
    blockMode_.Reset();
    intakePlenumMode_.Reset();
    exhaustManifoldMode_.Reset();
    turboDuctMode_.Reset();
    turboDiffuserMode_.Reset();
    turboVoluteMode_.Reset();
    turboIntercoolerMode_.Reset();
    turboHousingMode_.Reset();
    converterHousingMode_.Reset();
    transmissionCaseMode_.Reset();
    dcLeft_ = dcRight_ = previousLeft_ = previousRight_ = 0.0f;
    for (auto& mixer : busMixerState_) mixer.Reset();
    masterMixerState_.Reset();
    rightMaster_.Reset();
    for(auto& m:sideMixer_)m.Reset();
    split_={}; seat_={};
    for (std::size_t i = 0; i < kTurboTurbulenceBands; ++i) {
        turboNoiseState_[i] = 0x6d2b79f5u ^ static_cast<std::uint32_t>(0x9e3779b9u * (i + 1));
        turboNoiseLow_[i] = 0.0f;
        turboNoiseHigh_[i] = 0.0f;
    }
    smooth_ = {};
    smooth_.manifoldPressureBar = -0.6f;
    smooth_.intakeTemperatureK = 298.0f;
    smooth_.exhaustTemperatureK = 650.0f;
}

void ProceduralAudioDSP::SetSampleRate(float sampleRate) {
    sampleRate_ = std::max(8000.0f, sampleRate);
}

float ProceduralAudioDSP::ClampAudio(float value) {
    return std::clamp(SafeFinite(value), -1.0f, 1.0f);
}

float ProceduralAudioDSP::SoftLimit(float value) {
    return std::tanh(SafeFinite(value));
}

float ProceduralAudioDSP::Wrap01(float value) {
    value -= std::floor(value);
    return value;
}

float ProceduralAudioDSP::CrossSection(float diameterM) {
    const float radius = std::max(0.0005f, diameterM) * 0.5f;
    return kPi * radius * radius;
}

float ProceduralAudioDSP::GasSpeedOfSound(float temperatureK) {
    return std::sqrt(kGammaAir * kAirGasConstant * std::clamp(temperatureK, 180.0f, 1600.0f));
}

float ProceduralAudioDSP::GasDensity(float temperatureK) {
    constexpr float pressurePa = 101325.0f;
    return pressurePa / (kAirGasConstant * std::clamp(temperatureK, 180.0f, 1600.0f));
}

float ProceduralAudioDSP::HelmholtzFrequency(float volumeM3, float neckDiameterM,
                                             float neckLengthM, float soundSpeed) {
    const float volume = std::max(1.0e-5f, volumeM3);
    const float area = CrossSection(neckDiameterM);
    const float radius = std::max(0.0005f, neckDiameterM * 0.5f);
    const float effectiveLength = std::max(0.002f, neckLengthM + 1.7f * radius);
    return soundSpeed / kTwoPi * std::sqrt(area / (volume * effectiveLength));
}

float ProceduralAudioDSP::InterfaceReflection(float diameterFromM, float diameterToM) {
    // Characteristic gas impedance is rho*c/area. rho*c cancels at an interface.
    const float zFrom = 1.0f / CrossSection(diameterFromM);
    const float zTo = 1.0f / CrossSection(diameterToM);
    return std::clamp((zTo - zFrom) / (zTo + zFrom), -0.98f, 0.98f);
}

float ProceduralAudioDSP::InterfaceTransmission(float diameterFromM, float diameterToM) {
    const float zFrom = 1.0f / CrossSection(diameterFromM);
    const float zTo = 1.0f / CrossSection(diameterToM);
    return std::clamp((2.0f * zTo) / (zFrom + zTo), 0.02f, 1.98f);
}

float ProceduralAudioDSP::PresetWave(float phase, CylinderWaveform waveform,
                                     int harmonicCount, float durationDegrees) {
    const float p = Wrap01(phase);
    switch (waveform) {
        case CylinderWaveform::Sine:
            return std::cos(kTwoPi * p);
        case CylinderWaveform::Square:
            return std::sin(kTwoPi * p) >= 0.0f ? 1.0f : -1.0f;
        case CylinderWaveform::Saw:
            return 1.0f - 2.0f * p;
        case CylinderWaveform::DieselDirectPulse: {
            // Mechanical direct injection: fast premixed pressure rise followed
            // by the finite injection burn. The periodic wave is represented by
            // a finite cosine bank so it remains inspectable in the source lab.
            const int harmonics = std::clamp(harmonicCount, 1, 96);
            const float widthCycles = std::clamp(durationDegrees / 720.0f, 0.006f, 0.18f);
            float sum = 0.0f;
            float norm = 0.0f;
            for (int h = 1; h <= harmonics; ++h) {
                const float hf = static_cast<float>(h);
                const float fast = std::exp(-0.5f * std::pow(kTwoPi * hf * widthCycles * 0.22f, 2.0f));
                const float burn = 0.48f * std::exp(-0.5f * std::pow(kTwoPi * hf * widthCycles * 0.62f, 2.0f));
                const float weight = fast + burn;
                const float phaseLag = -0.12f * hf;
                sum += weight * std::cos(kTwoPi * hf * p + phaseLag);
                norm += weight;
            }
            return norm > 1.0e-6f ? sum / norm : 0.0f;
        }
        case CylinderWaveform::DieselIndirectPulse: {
            // IDI prechamber: the first pressure event is followed by a delayed,
            // broader transfer into the main chamber. Both components are fully
            // deterministic and share the same event energy authority.
            const int harmonics = std::clamp(harmonicCount, 1, 96);
            const float widthCycles = std::clamp(durationDegrees / 720.0f, 0.010f, 0.24f);
            const float transferDelay = 18.0f / 720.0f;
            float sum = 0.0f;
            float norm = 0.0f;
            for (int h = 1; h <= harmonics; ++h) {
                const float hf = static_cast<float>(h);
                const float prechamber = 0.42f * std::exp(-0.5f * std::pow(kTwoPi * hf * widthCycles * 0.32f, 2.0f));
                const float mainBurn = std::exp(-0.5f * std::pow(kTwoPi * hf * widthCycles * 0.78f, 2.0f));
                sum += prechamber * std::cos(kTwoPi * hf * p) +
                       mainBurn * std::cos(kTwoPi * hf * (p - transferDelay));
                norm += prechamber + mainBurn;
            }
            return norm > 1.0e-6f ? sum / norm : 0.0f;
        }
        case CylinderWaveform::PressurePulse:
        default: {
            // Periodic Gaussian-like pressure pulse built only from a finite bank
            // of cosines. Every cylinder uses exactly the same coefficients.
            const int harmonics = std::clamp(harmonicCount, 1, 96);
            const float widthCycles = std::clamp(durationDegrees / 720.0f, 0.008f, 0.35f);
            float sum = 0.0f;
            float norm = 0.0f;
            for (int h = 1; h <= harmonics; ++h) {
                const float hf = static_cast<float>(h);
                const float weight = std::exp(-0.5f * std::pow(kTwoPi * hf * widthCycles * 0.36f, 2.0f));
                sum += weight * std::cos(kTwoPi * hf * p);
                norm += weight;
            }
            return norm > 1.0e-6f ? sum / norm : 0.0f;
        }
    }
}

float ProceduralAudioDSP::HarmonicBankWave(float phase, const EngineWaveConfig& config) {
    const float p = Wrap01(phase);
    const int count = std::clamp(config.harmonicCount, 1, static_cast<int>(kMaxHarmonics));
    float sum = 0.0f;
    float norm = 0.0f;
    for (int i = 0; i < count; ++i) {
        const float amplitude = std::clamp(config.harmonicAmplitude[static_cast<std::size_t>(i)], -2.0f, 2.0f);
        const float phaseRadians = config.harmonicPhaseDegrees[static_cast<std::size_t>(i)] * kPi / 180.0f;
        const float harmonic = static_cast<float>(i + 1);
        sum += amplitude * std::cos(kTwoPi * harmonic * p + phaseRadians);
        norm += std::abs(amplitude);
    }
    return norm > 1.0e-6f ? sum / norm : 0.0f;
}

float ProceduralAudioDSP::Approach(float current, float target, float coefficient) {
    return current + (target - current) * coefficient;
}

float ProceduralAudioDSP::BandLimitedSine(float& phase, float frequencyHz) const {
    if (frequencyHz <= 0.0f || frequencyHz >= sampleRate_ * 0.45f) return 0.0f;
    phase = Wrap01(phase + frequencyHz / sampleRate_);
    return std::sin(kTwoPi * phase);
}

float ProceduralAudioDSP::DeterministicNoise(std::size_t stream) {
    // Fixed-state xorshift: deterministic turbulent excitation. The noise is not
    // a guessed parasite; its amplitude is zero unless mass flow and pressure
    // drop create a physical compressor/duct source.
    const std::size_t index = stream % kTurboTurbulenceBands;
    std::uint32_t x = turboNoiseState_[index];
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    turboNoiseState_[index] = x;
    return static_cast<float>(static_cast<std::int32_t>(x)) / 2147483648.0f;
}

void ProceduralAudioDSP::ConfigureMixerState(MixerProcessState& state,
                                                  const MixerChannelConfig& config) {
    state.highPass.ConfigureHighPass(config.highPassHz, 0.70710678f, sampleRate_);
    for (std::size_t i = 0; i < kMixerEqBandCount; ++i) {
        state.equalizer[i].ConfigurePeaking(kMixerEqFrequenciesHz[i], 0.90f,
                                             config.eqGainDb[i], sampleRate_);
    }
    state.lowPass.ConfigureLowPass(config.lowPassHz, 0.70710678f, sampleRate_);
}

float ProceduralAudioDSP::ProcessMixerChannel(MixerProcessState& state,
                                               const MixerChannelConfig& config,
                                               float input) {
    float value = state.highPass.Process(input);
    for (auto& band : state.equalizer) value = band.Process(value);
    value = state.lowPass.Process(value);

    const float damping = std::clamp(config.tailDamping, 0.0f, 1.0f);
    if (damping > 0.0001f) {
        const float magnitude = std::abs(value);
        const float release = std::exp(-1.0f / (sampleRate_ * 0.18f));
        state.tailEnvelope = std::max(magnitude, state.tailEnvelope * release);
        const float instantaneousRatio = magnitude / std::max(1.0e-7f, state.tailEnvelope);
        const float reduction = damping * std::clamp(1.0f - instantaneousRatio, 0.0f, 1.0f);
        value *= 1.0f - reduction;
    } else {
        state.tailEnvelope = 0.0f;
    }
    return SafeFinite(value);
}

void ProceduralAudioDSP::Generate(float* out, std::size_t frames,
                                  const AudioControlFrame& target,
                                  const AudioParameters& p,
                                  AudioMeters* meters,
                                  float* monitorMono,wiring::Ports* ports) {
    if (!out || frames == 0) return;

    AudioMeters localMeters{};
    double sumSquares = 0.0;

    const int cylinderCount = std::clamp(p.cylinders ? p.cylinders : target.cylinderCount, 1, static_cast<int>(kMaxCylinders));
    const float engineHzTarget = std::max(0.0f, target.rpm / 60.0f);
    const float perCylinderEventHz = engineHzTarget * 0.5f;
    const float totalEventHz = perCylinderEventHz * static_cast<float>(cylinderCount);

    const float fuelKgPerSecond = std::max(0.0f, target.fuelFlowGps) * 0.001f;
    const float airKgPerSecond = std::max(0.0f, target.airFlowGps) * 0.001f;
    const float burnableFuelKgPerSecond = std::min(fuelKgPerSecond, airKgPerSecond / kStoichiometricAfr);
    const float burnedFuelKgPerEvent = totalEventHz > 0.05f ? burnableFuelKgPerSecond / totalEventHz : 0.0f;
    const float eventEnergyJ = burnedFuelKgPerEvent * p.engine.fuelLowerHeatingValueJPerKg * p.engine.combustionEfficiency;
    const float cylinderVolumeM3 = std::max(1.0e-7f,
        (p.engine.displacementL * 0.001f) / static_cast<float>(cylinderCount));
    const float pressureRisePa = std::clamp(eventEnergyJ * p.engine.pressureConversionEfficiency / cylinderVolumeM3,
                                            0.0f, std::max(100000.0f, p.engine.peakCylinderPressurePa));
    const float pressureNormalized = pressureRisePa / std::max(100000.0f, p.engine.peakCylinderPressurePa);
    const float pistonAreaM2 = CrossSection(p.engine.boreM);
    const float pistonForceN = pressureRisePa * pistonAreaM2;

    const float exhaustSoundSpeed = GasSpeedOfSound(target.exhaustTemperatureK);
    const float intakeSoundSpeed = GasSpeedOfSound(target.intakeTemperatureK);
    const float intakeHelmholtz = HelmholtzFrequency(p.intake.plenumVolumeM3, p.intake.mouthDiameterM,
                                                     p.intake.plenumNeckLengthM, intakeSoundSpeed);
    const float manifoldHelmholtz = HelmholtzFrequency(p.exhaust.manifoldVolumeM3,
                                                       p.exhaust.manifoldOutletDiameterM,
                                                       p.exhaust.manifoldNeckLengthM,
                                                       exhaustSoundSpeed);

    blockMode_.Configure(p.engine.blockModalFrequencyHz, p.engine.blockDampingRatio, sampleRate_);
    intakePlenumMode_.Configure(intakeHelmholtz, 0.20f + p.intake.wallLossNepersPerM * 0.12f, sampleRate_);
    exhaustManifoldMode_.Configure(manifoldHelmholtz, 0.16f + p.exhaust.wallLossNepersPerM * 0.10f, sampleRate_);
    turboDuctMode_.Configure(p.turbo.ductModalFrequencyHz, p.turbo.ductDampingRatio, sampleRate_);
    const float intakeC = GasSpeedOfSound(target.intakeTemperatureK);
    const float diffuserModeHz = intakeC / std::max(0.03f, kPi * p.turbo.diffuserOuterDiameterM);
    const float voluteModeHz = intakeC / std::max(0.03f, kPi *
        (p.turbo.diffuserOuterDiameterM + p.turbo.voluteOutletDiameterM));
    const float intercoolerModeHz = HelmholtzFrequency(p.turbo.intercoolerVolumeM3,
        p.turbo.postIntercoolerDiameterM, std::max(0.03f, p.turbo.postIntercoolerLengthM), intakeC);
    turboDiffuserMode_.Configure(diffuserModeHz, 0.24f, sampleRate_);
    turboVoluteMode_.Configure(voluteModeHz, 0.20f, sampleRate_);
    turboIntercoolerMode_.Configure(intercoolerModeHz,
        std::clamp(0.16f + p.turbo.intercoolerLoss * 0.45f, 0.05f, 0.80f), sampleRate_);
    turboHousingMode_.Configure(p.turbo.housingModalFrequencyHz, p.turbo.housingDampingRatio, sampleRate_);
    converterHousingMode_.Configure(p.converter.housingModalFrequencyHz, p.converter.housingDampingRatio, sampleRate_);
    transmissionCaseMode_.Configure(p.transmission.caseModalFrequencyHz, p.transmission.caseDampingRatio, sampleRate_);

    localMeters.perCylinderEventHz = perCylinderEventHz;
    localMeters.totalCombustionEventHz = totalEventHz;
    localMeters.burnedFuelMgPerEvent = burnedFuelKgPerEvent * 1.0e6f;
    localMeters.combustionEnergyJPerEvent = eventEnergyJ;
    localMeters.peakCylinderPressureKPa = pressureRisePa * 0.001f;
    localMeters.pistonForceN = pistonForceN;
    localMeters.exhaustSpeedOfSoundMps = exhaustSoundSpeed;
    localMeters.intakeHelmholtzHz = intakeHelmholtz;
    localMeters.manifoldHelmholtzHz = manifoldHelmholtz;
    localMeters.mufflerRoundTrip1Hz = exhaustSoundSpeed / std::max(0.05f, 2.0f * p.exhaust.chamber1LengthM);
    localMeters.mufflerRoundTrip2Hz = exhaustSoundSpeed / std::max(0.05f, 2.0f * p.exhaust.chamber2LengthM);
    localMeters.turboBladePassHz = target.turboRpm / 60.0f * static_cast<float>(std::max(1, p.turbo.compressorBladeCount));
    localMeters.turboCorrectedFlowKgS = target.compressorCorrectedFlowKgS;
    localMeters.turboFlowCoefficient = target.compressorFlowCoefficient;
    localMeters.turboSurgeMargin = target.compressorSurgeMargin;
    localMeters.turboChokeMargin = target.compressorChokeMargin;
    localMeters.turboTipSpeedMps = target.compressorTipSpeedMps;
    localMeters.turboTipMach = target.compressorTipMach;
    localMeters.converterPumpBladeHz = target.pumpRpm / 60.0f * static_cast<float>(std::max(1, p.converter.pumpBladeCount));
    if (target.gear > 0) {
        const int gearIndex = std::clamp(target.gear - 1, 0, 3);
        localMeters.transmissionMeshHz = target.turbineRpm / 60.0f *
            static_cast<float>(std::max(1, p.transmission.drivingToothCount[static_cast<std::size_t>(gearIndex)]));
    }
    localMeters.stageFrequencyHz[static_cast<std::size_t>(WaveStage::CylinderSource)] = perCylinderEventHz;
    localMeters.stageFrequencyHz[static_cast<std::size_t>(WaveStage::BlockForce)] = perCylinderEventHz;
    localMeters.stageFrequencyHz[static_cast<std::size_t>(WaveStage::BlockRadiation)] = p.engine.blockModalFrequencyHz;
    localMeters.stageFrequencyHz[static_cast<std::size_t>(WaveStage::IntakeRunner)] = perCylinderEventHz;
    localMeters.stageFrequencyHz[static_cast<std::size_t>(WaveStage::IntakeMouth)] = intakeHelmholtz;
    localMeters.stageFrequencyHz[static_cast<std::size_t>(WaveStage::TurboInducer)] =
        std::max(20.0f, target.compressorTipSpeedMps / std::max(0.002f, p.turbo.compressorInducerDiameterM));
    localMeters.stageFrequencyHz[static_cast<std::size_t>(WaveStage::TurboDiffuser)] = diffuserModeHz;
    localMeters.stageFrequencyHz[static_cast<std::size_t>(WaveStage::TurboVolute)] = voluteModeHz;
    localMeters.stageFrequencyHz[static_cast<std::size_t>(WaveStage::TurboChargePipe)] =
        intakeC / std::max(0.05f, 4.0f * p.turbo.chargePipeLengthM);
    localMeters.stageFrequencyHz[static_cast<std::size_t>(WaveStage::TurboIntercooler)] = intercoolerModeHz;
    localMeters.stageFrequencyHz[static_cast<std::size_t>(WaveStage::ExhaustRunner)] = perCylinderEventHz;
    localMeters.stageFrequencyHz[static_cast<std::size_t>(WaveStage::ExhaustManifold)] = manifoldHelmholtz;
    localMeters.stageFrequencyHz[static_cast<std::size_t>(WaveStage::MufflerChamber1)] = localMeters.mufflerRoundTrip1Hz;
    localMeters.stageFrequencyHz[static_cast<std::size_t>(WaveStage::MufflerChamber2)] = localMeters.mufflerRoundTrip2Hz;
    localMeters.stageFrequencyHz[static_cast<std::size_t>(WaveStage::TurboHousing)] = localMeters.turboBladePassHz;
    localMeters.stageFrequencyHz[static_cast<std::size_t>(WaveStage::ConverterHousing)] = localMeters.converterPumpBladeHz;
    localMeters.stageFrequencyHz[static_cast<std::size_t>(WaveStage::TransmissionCase)] = localMeters.transmissionMeshHz;

    const float smoothCoeff = 1.0f - std::exp(-1.0f / (sampleRate_ * 0.018f));
    const float stopCoeff = 1.0f - std::exp(-1.0f / (sampleRate_ * 0.060f));

    for (std::size_t bus = 0; bus < kAudioBusCount; ++bus) {
        ConfigureMixerState(busMixerState_[bus], p.busMixer[bus]);
    }
    ConfigureMixerState(masterMixerState_, p.masterMixer);
    const auto& recipe=p.pipes;
    const bool devilVoice=p.cylinders!=0;
    std::array<float,kAudioBusCount> gains{};
    if(devilVoice){
        split_.Prepare(recipe,p.exhaust.runnerLengthM,p.exhaust.wallLossNepersPerM);
        seat_.Prepare(recipe);
        ConfigureMixerState(rightMaster_,p.masterMixer);
        for(auto& m:sideMixer_) ConfigureMixerState(m,p.busMixer[2]);
        for(std::size_t i=0;i<kAudioBusCount;i++)
            gains[i]=p.busEnabled[i]?DbToLinear(p.busTrimDb[i]):0;
    }

    for (std::size_t frame = 0; frame < frames; ++frame) {
        const float c = target.engineRunning ? smoothCoeff : stopCoeff;
        smooth_.rpm = Approach(smooth_.rpm, target.rpm, c);
        smooth_.throttle = Approach(smooth_.throttle, target.throttle, c);
        smooth_.combustionLoad = Approach(smooth_.combustionLoad, target.combustionLoad, c);
        smooth_.engineLoad = Approach(smooth_.engineLoad, target.engineLoad, c);
        smooth_.engineTorqueNm = Approach(smooth_.engineTorqueNm, target.engineTorqueNm, c);
        smooth_.netCrankTorqueNm = Approach(smooth_.netCrankTorqueNm, target.netCrankTorqueNm, c);
        smooth_.fuelFlowGps = Approach(smooth_.fuelFlowGps, target.fuelFlowGps, c);
        smooth_.airFlowGps = Approach(smooth_.airFlowGps, target.airFlowGps, c);
        smooth_.throttleAirFlowGps = Approach(smooth_.throttleAirFlowGps, target.throttleAirFlowGps, c);
        smooth_.manifoldPressureBar = Approach(smooth_.manifoldPressureBar, target.manifoldPressureBar, c);
        smooth_.compressorOutletPressureBar = Approach(smooth_.compressorOutletPressureBar, target.compressorOutletPressureBar, c);
        smooth_.exhaustPressureBar = Approach(smooth_.exhaustPressureBar, target.exhaustPressureBar, c);
        smooth_.intakeTemperatureK = Approach(smooth_.intakeTemperatureK, target.intakeTemperatureK, c);
        smooth_.exhaustTemperatureK = Approach(smooth_.exhaustTemperatureK, target.exhaustTemperatureK, c);
        smooth_.turboRpm = Approach(smooth_.turboRpm, target.turboRpm, c);
        smooth_.compressorCorrectedFlowKgS = Approach(smooth_.compressorCorrectedFlowKgS, target.compressorCorrectedFlowKgS, c);
        smooth_.compressorFlowCoefficient = Approach(smooth_.compressorFlowCoefficient, target.compressorFlowCoefficient, c);
        smooth_.compressorSurgeMargin = Approach(smooth_.compressorSurgeMargin, target.compressorSurgeMargin, c);
        smooth_.compressorChokeMargin = Approach(smooth_.compressorChokeMargin, target.compressorChokeMargin, c);
        smooth_.compressorTipSpeedMps = Approach(smooth_.compressorTipSpeedMps, target.compressorTipSpeedMps, c);
        smooth_.compressorTipMach = Approach(smooth_.compressorTipMach, target.compressorTipMach, c);
        smooth_.pumpRpm = Approach(smooth_.pumpRpm, target.pumpRpm, c);
        smooth_.turbineRpm = Approach(smooth_.turbineRpm, target.turbineRpm, c);
        smooth_.outputShaftRpm = Approach(smooth_.outputShaftRpm, target.outputShaftRpm, c);
        smooth_.transmissionInputTorqueNm = Approach(smooth_.transmissionInputTorqueNm, target.transmissionInputTorqueNm, c);
        smooth_.converterSlip = Approach(smooth_.converterSlip, target.converterSlip, c);
        smooth_.lockupCommand = Approach(smooth_.lockupCommand, target.lockupCommand, c);
        smooth_.lockupTorqueNm = Approach(smooth_.lockupTorqueNm, target.lockupTorqueNm, c);
        smooth_.speedMps = Approach(smooth_.speedMps, target.speedMps, c);

        const float runGate = target.engineRunning ? 1.0f : 0.0f;
        const float engineHz = std::max(0.0f, smooth_.rpm / 60.0f);
        const float cycleHz = engineHz * 0.5f;
        cyclePhase_ = Wrap01(cyclePhase_ + cycleHz / sampleRate_);
        localMeters.engineCycleDegrees = cyclePhase_ * 720.0f;

        float split[2]{};
        float rawCylinderSource = 0.0f;
        float blockStructureSource = 0.0f;
        float exhaustCollectorInput = 0.0f;
        float intakePlenumInput = 0.0f;

        // Pressure and piston force already come from the burnable air/fuel mass
        // per firing event. Do not multiply them by a second invented "load tone"
        // envelope: the physical event energy is the amplitude authority.
        const float currentPressureNorm = pressureNormalized * runGate;
        const float currentForceNorm = (pistonForceN / kReferencePistonForceN) * runGate;
        const float exhaustAmplitude = currentPressureNorm *
            std::clamp(0.18f + smooth_.exhaustPressureBar, 0.0f, 1.6f);
        const float intakePressureDifference = std::clamp(-smooth_.manifoldPressureBar +
            std::max(0.0f, smooth_.throttle - 0.15f) * 0.35f, 0.0f, 1.4f);
        const float intakeAmplitude = intakePressureDifference *
            std::clamp(smooth_.airFlowGps / 280.0f, 0.0f, 1.4f) * runGate;

        const float exhaustRunnerDelaySamples = p.exhaust.runnerLengthM /
            std::max(120.0f, GasSpeedOfSound(smooth_.exhaustTemperatureK)) * sampleRate_;
        const float intakeRunnerDelaySamples = p.intake.runnerLengthM /
            std::max(120.0f, GasSpeedOfSound(smooth_.intakeTemperatureK)) * sampleRate_;
        const float exhaustRunnerLoss = std::exp(-p.exhaust.wallLossNepersPerM * p.exhaust.runnerLengthM);
        const float intakeRunnerLoss = std::exp(-p.intake.wallLossNepersPerM * p.intake.runnerLengthM);

        for (int sequence = 0; sequence < cylinderCount; ++sequence) {
            const int orderValue = p.engine.firingOrder[static_cast<std::size_t>(sequence)];
            const int cylinderIndex = std::clamp(orderValue - 1, 0, cylinderCount - 1);
            const float firingOffset = static_cast<float>(sequence) / static_cast<float>(cylinderCount);
            const float phaseTrim = p.engine.ignitionPhaseTrimDegrees[static_cast<std::size_t>(cylinderIndex)] / 720.0f;
            const float cylinderPhase = Wrap01(cyclePhase_ - firingOffset - phaseTrim);
            const float combustionWave = p.engine.waveform == CylinderWaveform::HarmonicBank
                ? HarmonicBankWave(cylinderPhase, p.engine)
                : PresetWave(cylinderPhase, p.engine.waveform, p.engine.harmonicCount,
                             p.engine.combustionDurationDegrees);

            // The source is identical for every cylinder. Only its physical bank
            // orientation changes the force transmitted toward the selected block
            // radiating surface. This is path geometry, not per-cylinder timbre.
            const float halfBankRad = 0.5f * p.engine.bankAngleDegrees * kPi / 180.0f;
            const float normalRad = p.engine.blockRadiatorNormalDegrees * kPi / 180.0f;
            const float bankSign = p.engine.cylinderBank[static_cast<std::size_t>(cylinderIndex)] == 0 ? -1.0f : 1.0f;
            const float forceX = bankSign * std::sin(halfBankRad);
            const float forceY = std::cos(halfBankRad);
            const float normalX = std::sin(normalRad);
            const float normalY = std::cos(normalRad);
            const float pathProjection = forceX * normalX + forceY * normalY;
            rawCylinderSource += combustionWave * currentPressureNorm;
            blockStructureSource += combustionWave * currentForceNorm * pathProjection;

            const float exhaustEventPosition = p.engine.exhaustValveOpenDegreesAfterFire / 720.0f;
            const float exhaustBase = p.engine.waveform == CylinderWaveform::HarmonicBank
                ? HarmonicBankWave(cylinderPhase - exhaustEventPosition, p.engine)
                : PresetWave(cylinderPhase - exhaustEventPosition, p.engine.waveform,
                             p.engine.harmonicCount, p.engine.combustionDurationDegrees);
            const float exhaustWave = exhaustBase * exhaustAmplitude;
            exhaustCollectorInput += exhaustRunnerDelay_[static_cast<std::size_t>(cylinderIndex)].Process(
                exhaustWave, exhaustRunnerDelaySamples) * exhaustRunnerLoss;

            if(devilVoice){
                const float age=720.f*Wrap01(cylinderPhase-exhaustEventPosition);
                const float drive=devil::Valve(age,exhaustBase,smooth_.combustionLoad,exhaustAmplitude,recipe);
                const int bank=p.engine.cylinderBank[cylinderIndex]==0?0:1;
                split[bank]+=split_.Primary(cylinderIndex,drive,sampleRate_/GasSpeedOfSound(smooth_.exhaustTemperatureK));
            }
            const float intakeEventPosition = 1.0f - p.engine.intakeValveEventDegreesBeforeFire / 720.0f;
            const float intakeBase = p.engine.waveform == CylinderWaveform::HarmonicBank
                ? HarmonicBankWave(cylinderPhase - intakeEventPosition, p.engine)
                : PresetWave(cylinderPhase - intakeEventPosition, p.engine.waveform,
                             p.engine.harmonicCount, p.engine.combustionDurationDegrees * 1.35f);
            const float intakeWave = -intakeBase * intakeAmplitude;
            intakePlenumInput += intakeRunnerDelay_[static_cast<std::size_t>(cylinderIndex)].Process(
                intakeWave, intakeRunnerDelaySamples) * intakeRunnerLoss;
        }

        // The cylinders are identical. Scaling by cylinder count prevents the
        // normalized lab output from clipping while preserving timing and phase.
        rawCylinderSource /= static_cast<float>(cylinderCount);
        blockStructureSource /= static_cast<float>(cylinderCount);
        exhaustCollectorInput /= static_cast<float>(cylinderCount);
        intakePlenumInput /= static_cast<float>(cylinderCount);

        // STRUCTURE PATH: cylinder pressure -> piston force -> block acceleration -> block mode -> air.
        // The same force excites a lighter block more strongly; block mass is not a cosmetic parameter.
        const float blockAccelerationScale = 178.0f / std::max(20.0f, p.engine.blockMassKg);
        float blockAir = blockMode_.Process(blockStructureSource * blockAccelerationScale) *
                         p.engine.blockRadiationEfficiency;

        // GAS PATH: intake valve pulses -> runner -> plenum Helmholtz mode -> mouth -> air.
        const float intakeMode = intakePlenumMode_.Process(intakePlenumInput);
        const float intakeDirectTransmission = InterfaceTransmission(p.intake.runnerDiameterM,
                                                                      p.intake.mouthDiameterM);
        float intakeAir = (0.45f * intakePlenumInput * intakeDirectTransmission + 0.85f * intakeMode) *
                          p.intake.radiationEfficiency;

        // GAS PATH: exhaust valves -> runners -> collector mode -> turbine -> downpipe.
        const float runnerCollectorTransmission = InterfaceTransmission(
            p.exhaust.runnerDiameterM, p.exhaust.manifoldOutletDiameterM);
        exhaustCollectorInput *= runnerCollectorTransmission;
        const float manifoldMode = exhaustManifoldMode_.Process(exhaustCollectorInput);
        float exhaustGas = 0.58f * exhaustCollectorInput + 0.82f * manifoldMode;
        const float turbineTransmission = 1.0f -
            std::clamp(smooth_.engineLoad, 0.0f, 1.0f) *
            (1.0f - std::clamp(p.exhaust.turbinePressureTransmissionAtFullLoad, 0.05f, 1.0f));
        exhaustGas *= turbineTransmission;
        if(ports)exhaustGas=ports->Gas(exhaustGas);
        const float currentExhaustC = std::max(120.0f, GasSpeedOfSound(smooth_.exhaustTemperatureK));
        const float downpipeDelaySamples = p.exhaust.downpipeLengthM / currentExhaustC * sampleRate_;
        exhaustGas = downpipeDelay_.Process(exhaustGas, downpipeDelaySamples) *
                     std::exp(-p.exhaust.wallLossNepersPerM * p.exhaust.downpipeLengthM);

        // MUFFLER: dimensions set propagation delay, impedance mismatch and decay.
        const float inletDelaySamples = std::max(1.0f, 0.10f / currentExhaustC * sampleRate_);
        const float mufflerIn = mufflerInletDelay_.Process(exhaustGas, inletDelaySamples);

        const float t1 = InterfaceTransmission(p.exhaust.downpipeDiameterM, p.exhaust.chamber1DiameterM);
        const float r1 = InterfaceReflection(p.exhaust.downpipeDiameterM, p.exhaust.chamber1DiameterM);
        const float chamber1Input = mufflerIn * t1;
        const float chamber1RoundTrip = 2.0f * p.exhaust.chamber1LengthM / currentExhaustC * sampleRate_;
        const float chamber1Feedback = r1 * (1.0f - std::clamp(p.exhaust.chamber1Absorption, 0.0f, 0.98f));
        const float chamber1Reverb = mufflerChamber1_.ProcessFeedback(
            chamber1Input, chamber1RoundTrip, chamber1Feedback, p.exhaust.chamber1Absorption);
        float chamber1Out = 0.62f * chamber1Input + 0.52f * chamber1Reverb;

        const float tInter = InterfaceTransmission(p.exhaust.chamber1DiameterM,
                                                   p.exhaust.interconnectDiameterM);
        const float interconnectDelay = p.exhaust.interconnectLengthM / currentExhaustC * sampleRate_;
        chamber1Out = mufflerInterconnect_.Process(chamber1Out * tInter, interconnectDelay);

        const float t2 = InterfaceTransmission(p.exhaust.interconnectDiameterM, p.exhaust.chamber2DiameterM);
        const float r2 = InterfaceReflection(p.exhaust.interconnectDiameterM, p.exhaust.chamber2DiameterM);
        const float chamber2Input = chamber1Out * t2;
        const float chamber2RoundTrip = 2.0f * p.exhaust.chamber2LengthM / currentExhaustC * sampleRate_;
        const float chamber2Feedback = r2 * (1.0f - std::clamp(p.exhaust.chamber2Absorption, 0.0f, 0.98f));
        const float chamber2Reverb = mufflerChamber2_.ProcessFeedback(
            chamber2Input, chamber2RoundTrip, chamber2Feedback, p.exhaust.chamber2Absorption);
        float chamber2Out = 0.62f * chamber2Input + 0.52f * chamber2Reverb;

        const float tailTransmission = InterfaceTransmission(p.exhaust.chamber2DiameterM,
                                                              p.exhaust.tailpipeDiameterM);
        const float tailDelaySamples = p.exhaust.tailpipeLengthM / currentExhaustC * sampleRate_;
        const float tailGas = tailpipeDelay_.Process(chamber2Out * tailTransmission, tailDelaySamples) *
                              std::exp(-p.exhaust.wallLossNepersPerM * p.exhaust.tailpipeLengthM);
        if(ports)ports->Outlet(tailGas);
        float tailpipeAir = tailGas * p.exhaust.tailpipeRadiationEfficiency;

        std::array<float, kWaveStageCount> stages{};
        float turboAir, turboDiagnostic;
        if (turboModel_ == TurboModel::Housing06) {
            // 0.6.0-r2 routes compressor and turbine excitations to the
            // housing only. No compressor duct is mixed into the intake.
            // TURBO HOUSING PATHS.
            const float compressorBladeHz = smooth_.turboRpm / 60.0f *
                static_cast<float>(std::max(1, p.turbo.compressorBladeCount));
            const float turbineBladeHz = smooth_.turboRpm / 60.0f *
                static_cast<float>(std::max(1, p.turbo.turbineBladeCount));
            const float shaftHz = smooth_.turboRpm / 60.0f;

            const float massFlowNorm = std::clamp(smooth_.airFlowGps / 300.0f, 0.0f, 1.5f);
            const float pressureRatio = std::max(1.0f, 1.0f + smooth_.manifoldPressureBar);
            // Frequencies above the representable audio band are not clamped back into
            // the band. Clamping created the identical artificial whistles reported in
            // v0.5.0. An unrepresentable blade-pass source contributes zero here.
            const float compressorExcitation = BandLimitedSine(turboCompressorPhase_, compressorBladeHz) *
                massFlowNorm * std::clamp(pressureRatio - 1.0f, 0.0f, 1.5f);
            const float turbineExcitation = BandLimitedSine(turboTurbinePhase_, turbineBladeHz) *
                std::clamp(smooth_.exhaustPressureBar, 0.0f, 1.8f) * 0.72f;

            const float thermalEccentricity = std::max(0.0f, smooth_.exhaustTemperatureK -
                p.turbo.thermalClearanceStartK) * p.turbo.thermalEccentricityPerK;
            const float effectiveEccentricity = std::max(0.0f, p.turbo.eccentricityM + thermalEccentricity);
            const float shaftOmega = smooth_.turboRpm * kTwoPi / 60.0f;
            const float imbalanceForceN = std::max(0.0f, p.turbo.imbalanceMassKg) *
                                          effectiveEccentricity * shaftOmega * shaftOmega;
            localMeters.turboImbalanceForceN = std::max(localMeters.turboImbalanceForceN, imbalanceForceN);
            const float imbalanceExcitation = BandLimitedSine(turboShaftPhase_, shaftHz) *
                                              (imbalanceForceN / kReferenceTurboForceN);
            const float turboStructureSource = compressorExcitation + turbineExcitation + imbalanceExcitation;
            turboAir = turboHousingMode_.Process(turboStructureSource) *
                             p.turbo.housingRadiationEfficiency;
            turboDiagnostic = turboAir;
        } else {
            // TURBO FLOW ACOUSTICS + STRUCTURE PATHS.
            // The compressor is a chain of physical excitations and propagation
            // elements: convected eddies at the inducer, tip leakage, periodic blade
            // loading, diffuser/volute interaction, surge/choke and the actual duct
            // network. No standalone "turbo note" is mixed into the output.
            const int compressorMainBlades = std::max(1, p.turbo.compressorBladeCount);
            const int compressorTotalBlades = compressorMainBlades +
                std::max(0, p.turbo.compressorSplitterBladeCount);
            const float compressorBladeHz = smooth_.turboRpm / 60.0f *
                static_cast<float>(compressorTotalBlades);
            const float turbineBladeHz = smooth_.turboRpm / 60.0f *
                static_cast<float>(std::max(1, p.turbo.turbineBladeCount));
            const float shaftHz = smooth_.turboRpm / 60.0f;
            const float turboRunGate = target.engineRunning && smooth_.turboRpm > 250.0f ? 1.0f : 0.0f;

            const float inletDensityKgM3 = GasDensity(smooth_.intakeTemperatureK);
            const float inducerAreaM2 = CrossSection(p.turbo.compressorInducerDiameterM);
            const float inletDuctAreaM2 = CrossSection(p.turbo.inletDuctDiameterM);
            const float compressorMassFlowKgS = std::max(0.0f, smooth_.compressorCorrectedFlowKgS > 0.0f
                ? smooth_.compressorCorrectedFlowKgS
                : smooth_.throttleAirFlowGps * 0.001f);
            const float inducerVelocityMps = compressorMassFlowKgS /
                std::max(1.0e-6f, inletDensityKgM3 * inducerAreaM2);
            const float inletVelocityMps = compressorMassFlowKgS /
                std::max(1.0e-6f, inletDensityKgM3 * inletDuctAreaM2);
            const float dynamicPressurePa = 0.5f * inletDensityKgM3 * inducerVelocityMps * inducerVelocityMps;
            const float compressorPressureRisePa = std::max(0.0f,
                smooth_.compressorOutletPressureBar) * 100000.0f;
            const float flowPresence = std::clamp(compressorMassFlowKgS / 0.008f, 0.0f, 1.0f);
            const float flowAuthority = turboRunGate *
                std::clamp(dynamicPressurePa / 4200.0f, 0.0f, 2.5f) *
                std::sqrt(std::clamp(compressorPressureRisePa / 85000.0f, 0.0f, 2.0f));

            // Convected turbulence is represented by deterministic eddy bands. Their
            // centre frequencies move with local velocity / eddy scale, while energy
            // comes from dynamic pressure. This is not a fixed white-noise bed.
            static constexpr std::array<float, kTurboTurbulenceBands> eddyScaleFractions{
                0.020f, 0.032f, 0.052f, 0.085f, 0.140f, 0.230f, 0.380f, 0.620f};
            float inducerTurbulence = 0.0f;
            std::array<float, kTurboTurbulenceBands> turbulenceBands{};
            for (std::size_t band = 0; band < kTurboTurbulenceBands; ++band) {
                const float eddyScaleM = std::max(0.00018f,
                    p.turbo.compressorInducerDiameterM * eddyScaleFractions[band]);
                const float centreHz = std::clamp(inducerVelocityMps /
                    std::max(0.0002f, kTwoPi * eddyScaleM), 45.0f, sampleRate_ * 0.40f);
                const float lowHz = std::clamp(centreHz * 0.52f, 18.0f, sampleRate_ * 0.38f);
                const float highHz = std::clamp(centreHz * 1.85f, lowHz + 8.0f, sampleRate_ * 0.44f);
                const float lowCoeff = 1.0f - std::exp(-kTwoPi * lowHz / sampleRate_);
                const float highCoeff = 1.0f - std::exp(-kTwoPi * highHz / sampleRate_);
                const float noise = DeterministicNoise(band);
                turboNoiseLow_[band] += (noise - turboNoiseLow_[band]) * lowCoeff;
                turboNoiseHigh_[band] += (noise - turboNoiseHigh_[band]) * highCoeff;
                const float bandPressure = turboNoiseHigh_[band] - turboNoiseLow_[band];
                const float scaleWeight = 1.0f / std::sqrt(1.0f + static_cast<float>(band));
                turbulenceBands[band] = bandPressure * scaleWeight;
                inducerTurbulence += turbulenceBands[band];
            }
            const float inletContractionAuthority = std::clamp(
                inducerVelocityMps / std::max(1.0f, inletVelocityMps), 0.55f, 3.0f);
            inducerTurbulence *= flowAuthority * p.turbo.inducerTurbulenceEfficiency *
                std::sqrt(inletContractionAuthority);

            // Tip leakage is a pressure-driven secondary jet through the declared
            // wheel-to-housing clearance. It emphasizes the smaller eddy scales but
            // remains a turbulent band rather than a pure whistle.
            const float clearanceRatio = std::clamp(p.turbo.compressorTipClearanceM /
                std::max(0.002f, p.turbo.compressorExducerDiameterM), 0.0f, 0.05f);
            const float tipLeakAuthority = turboRunGate *
                std::clamp(compressorPressureRisePa / 90000.0f, 0.0f, 2.0f) *
                std::clamp(clearanceRatio / 0.006f, 0.0f, 3.0f) *
                std::clamp(smooth_.compressorTipMach, 0.0f, 1.8f) *
                p.turbo.tipLeakageEfficiency;
            const float tipLeakage = (0.48f * turbulenceBands[5] +
                                      0.78f * turbulenceBands[6] +
                                      1.00f * turbulenceBands[7]) * tipLeakAuthority;

            // Blade loading is periodic pressure work. It colours and modulates the
            // flow field; its declared efficiency is deliberately small so the result
            // is not an isolated sine-wave siren.
            const float compressorRipple = BandLimitedSine(turboCompressorPhase_, compressorBladeHz);
            const float turbineRipple = BandLimitedSine(turboTurbinePhase_, turbineBladeHz);
            const float bladeLoadingAuthority = turboRunGate *
                flowPresence *
                std::clamp(compressorPressureRisePa / 100000.0f, 0.0f, 1.8f) *
                std::clamp(smooth_.compressorTipMach, 0.0f, 1.7f) *
                p.turbo.bladeLoadingEfficiency;
            const float bladeLoading = (0.76f * compressorRipple + 0.24f * turbineRipple) *
                bladeLoadingAuthority;
            const float bladeModulation = 1.0f +
                std::clamp(p.turbo.bladeFlowModulationDepth, 0.0f, 0.65f) *
                (0.65f * compressorRipple + 0.20f * turbineRipple);

            // Surge is a low-frequency flow/pressure exchange with the charge volume;
            // choke adds high-frequency turbulence only when the point approaches the
            // high-flow boundary of the compressor map.
            const float compressorPressureAuthority = std::clamp(
                compressorPressureRisePa / 70000.0f, 0.0f, 1.5f);
            const float surgeAuthority = SmoothStep01(std::clamp(
                (0.22f - smooth_.compressorSurgeMargin) / 0.42f, 0.0f, 1.0f)) *
                p.turbo.surgePulsationEfficiency * turboRunGate * compressorPressureAuthority;
            const float chargeAreaM2 = CrossSection(p.turbo.chargePipeDiameterM);
            const float equivalentChargeLengthM = p.turbo.chargePipeLengthM +
                p.turbo.postIntercoolerLengthM +
                p.turbo.intercoolerVolumeM3 / std::max(1.0e-5f, chargeAreaM2);
            const float surgeHz = std::clamp(GasSpeedOfSound(smooth_.intakeTemperatureK) /
                std::max(2.0f, 4.0f * equivalentChargeLengthM), 5.0f, 42.0f);
            const float surgeOscillation = BandLimitedSine(turboSurgePhase_, surgeHz);
            const float surgeFlow = surgeOscillation * surgeAuthority *
                (0.36f + 0.64f * std::abs(inducerTurbulence));

            const float chokeAuthority = SmoothStep01(std::clamp(
                (0.20f - smooth_.compressorChokeMargin) / 0.36f, 0.0f, 1.0f)) *
                p.turbo.chokeTurbulenceEfficiency * turboRunGate * flowPresence;
            const float chokeFlow = (0.35f * turbulenceBands[4] +
                                     0.72f * turbulenceBands[5] +
                                     0.94f * turbulenceBands[6] +
                                     1.15f * turbulenceBands[7]) * chokeAuthority;

            const float inducerSource = (inducerTurbulence * bladeModulation + tipLeakage +
                                         0.24f * bladeLoading + surgeFlow + chokeFlow);
            const float currentIntakeC = std::max(180.0f, GasSpeedOfSound(smooth_.intakeTemperatureK));
            const float turboInletDelaySamples = p.turbo.inletDuctLengthM / currentIntakeC * sampleRate_;
            float turboInducerWave = turboInletDelay_.Process(inducerSource, turboInletDelaySamples);

            // Diffuser: blade pressure field expands radially and converts velocity to
            // pressure. Geometry supplies both delay and a real annular mode.
            const float diffuserTravelM = std::max(0.002f,
                0.5f * (p.turbo.diffuserOuterDiameterM - p.turbo.compressorExducerDiameterM));
            const float diffuserDelaySamples = diffuserTravelM / currentIntakeC * sampleRate_;
            const float diffuserTransmission = InterfaceTransmission(
                p.turbo.compressorExducerDiameterM,
                std::max(p.turbo.compressorExducerDiameterM, p.turbo.diffuserOuterDiameterM));
            float turboDiffuserWave = turboDiffuserDelay_.Process(
                turboInducerWave * diffuserTransmission + bladeLoading,
                diffuserDelaySamples);
            turboDiffuserWave = 0.68f * turboDiffuserWave +
                0.52f * turboDiffuserMode_.Process(turboDiffuserWave);

            // Volute tongue: the rotating pressure field encounters a fixed geometric
            // discontinuity once per blade passage. The result passes through the
            // volute mode and remains coupled to the broadband flow.
            const float tongueClearanceRatio = std::clamp(p.turbo.voluteTongueClearanceM /
                std::max(0.002f, p.turbo.diffuserOuterDiameterM), 0.0f, 0.30f);
            const float tongueAuthority = (1.0f - SmoothStep01(tongueClearanceRatio / 0.16f)) *
                std::clamp(compressorPressureRisePa / 100000.0f, 0.0f, 1.8f) *
                p.turbo.voluteTongueEfficiency * turboRunGate * flowPresence;
            const float tonguePulse = BandLimitedSine(turboVolutePhase_, compressorBladeHz) *
                tongueAuthority * (0.35f + 0.65f * std::abs(turboDiffuserWave));
            const float volutePathM = std::max(0.015f, kPi * p.turbo.diffuserOuterDiameterM * 0.72f);
            const float voluteDelaySamples = volutePathM / currentIntakeC * sampleRate_;
            float turboVoluteWave = turboVoluteDelay_.Process(turboDiffuserWave + tonguePulse,
                                                               voluteDelaySamples);
            turboVoluteWave = 0.72f * turboVoluteWave +
                0.46f * turboVoluteMode_.Process(turboVoluteWave);

            // Charge pipe and intercooler are propagation elements. The intercooler
            // volume creates a mode while core passages dissipate pressure-wave energy.
            const float chargeDelaySamples = p.turbo.chargePipeLengthM / currentIntakeC * sampleRate_;
            float turboChargePipeWave = turboChargePipeDelay_.Process(
                turboVoluteWave * InterfaceTransmission(p.turbo.voluteOutletDiameterM,
                                                        p.turbo.chargePipeDiameterM),
                chargeDelaySamples);
            const float intercoolerEquivalentLengthM = p.turbo.intercoolerVolumeM3 /
                std::max(1.0e-5f, CrossSection(p.turbo.intercoolerHydraulicDiameterM));
            const float intercoolerDelaySamples = std::clamp(intercoolerEquivalentLengthM /
                currentIntakeC * sampleRate_, 1.0f, 8190.0f);
            const float intercoolerLoss = std::clamp(p.turbo.intercoolerLoss, 0.0f, 0.96f);
            float turboIntercoolerWave = turboIntercoolerDelay_.ProcessFeedback(
                turboChargePipeWave, intercoolerDelaySamples,
                0.18f * (1.0f - intercoolerLoss), 0.62f + 0.30f * intercoolerLoss);
            turboIntercoolerWave = (0.62f * turboChargePipeWave +
                0.44f * turboIntercoolerMode_.Process(turboIntercoolerWave)) *
                (1.0f - 0.74f * intercoolerLoss);
            const float postDelaySamples = p.turbo.postIntercoolerLengthM /
                currentIntakeC * sampleRate_;
            const float turboPostIntercoolerWave = turboPostIntercoolerDelay_.Process(
                turboIntercoolerWave * InterfaceTransmission(p.turbo.chargePipeDiameterM,
                                                             p.turbo.postIntercoolerDiameterM),
                postDelaySamples);

            const float turboDuctAir = turboDuctMode_.Process(turboPostIntercoolerWave) *
                p.turbo.ductRadiationEfficiency;
            intakeAir += turboDuctAir;

            localMeters.turboInducerPeak = std::max(localMeters.turboInducerPeak, std::abs(turboInducerWave));
            localMeters.turboTipLeakagePeak = std::max(localMeters.turboTipLeakagePeak, std::abs(tipLeakage));
            localMeters.turboBladeLoadingPeak = std::max(localMeters.turboBladeLoadingPeak, std::abs(bladeLoading));
            localMeters.turboVoluteTonguePeak = std::max(localMeters.turboVoluteTonguePeak, std::abs(tonguePulse));
            localMeters.turboSurgePeak = std::max(localMeters.turboSurgePeak, std::abs(surgeFlow));
            localMeters.turboChokePeak = std::max(localMeters.turboChokePeak, std::abs(chokeFlow));

            // Separate structural path from explicit rotating imbalance/tolerance.
            const float thermalEccentricity = std::max(0.0f, smooth_.exhaustTemperatureK -
                p.turbo.thermalClearanceStartK) * p.turbo.thermalEccentricityPerK;
            const float effectiveEccentricity = std::max(0.0f, p.turbo.eccentricityM + thermalEccentricity);
            const float shaftOmega = smooth_.turboRpm * kTwoPi / 60.0f;
            const float imbalanceForceN = std::max(0.0f, p.turbo.imbalanceMassKg) *
                                          effectiveEccentricity * shaftOmega * shaftOmega;
            localMeters.turboImbalanceForceN = std::max(localMeters.turboImbalanceForceN, imbalanceForceN);
            const float imbalanceExcitation = BandLimitedSine(turboShaftPhase_, shaftHz) *
                                              (imbalanceForceN / kReferenceTurboForceN);
            const float turboStructureAir = turboHousingMode_.Process(imbalanceExcitation) *
                                            p.turbo.housingRadiationEfficiency;
            turboDiagnostic = turboPostIntercoolerWave + turboStructureAir;
            turboAir = turboStructureAir;
            stages[static_cast<std::size_t>(WaveStage::TurboInducer)] = turboInducerWave;
            stages[static_cast<std::size_t>(WaveStage::TurboDiffuser)] = turboDiffuserWave;
            stages[static_cast<std::size_t>(WaveStage::TurboVolute)] = turboVoluteWave;
            stages[static_cast<std::size_t>(WaveStage::TurboChargePipe)] = turboChargePipeWave;
            stages[static_cast<std::size_t>(WaveStage::TurboIntercooler)] = turboIntercoolerWave;
        }

        // CONVERTER PATH: fluid blade pressure ripple -> housing -> air.
        const float pumpBladeHz = smooth_.pumpRpm / 60.0f *
            static_cast<float>(std::max(1, p.converter.pumpBladeCount));
        const float turbineHydraulicHz = smooth_.turbineRpm / 60.0f *
            static_cast<float>(std::max(1, p.converter.turbineBladeCount));
        const float converterTorqueNorm = std::clamp(std::abs(smooth_.engineTorqueNm) / 430.0f, 0.0f, 1.5f);
        const float hydraulicSlip = std::clamp(smooth_.converterSlip, 0.0f, 1.0f);
        const float converterFluidSource = (BandLimitedSine(converterPumpPhase_, pumpBladeHz) -
                                            BandLimitedSine(converterTurbinePhase_, turbineHydraulicHz)) *
                                            converterTorqueNorm * hydraulicSlip *
                                            (target.converterCoupled ? 1.0f : 0.0f);
        float converterAir = converterHousingMode_.Process(converterFluidSource) *
                             p.converter.housingRadiationEfficiency;

        // TRANSMISSION PATH: tooth contact force -> shafts/bearings -> case -> air.
        float transmissionAir = 0.0f;
        if (target.gear > 0) {
            const int gearIndex = std::clamp(target.gear - 1, 0, 3);
            const int teeth = std::max(1, p.transmission.drivingToothCount[static_cast<std::size_t>(gearIndex)]);
            const float meshHz = smooth_.turbineRpm / 60.0f * static_cast<float>(teeth);
            const float toothForceN = std::abs(smooth_.transmissionInputTorqueNm) /
                                      std::max(0.005f, p.transmission.gearPitchRadiusM);
            const float meshSource = BandLimitedSine(transmissionMeshPhase_, meshHz) *
                                     (toothForceN / kReferenceGearForceN) *
                                     (target.shifting ? 0.38f : 1.0f);
            transmissionAir = transmissionCaseMode_.Process(meshSource) *
                              p.transmission.caseRadiationEfficiency;
        }

        // No starter sound is emitted in the current causal model. The mechanical simulation does not
        // expose starter-motor shaft speed, tooth count or transmitted torque yet;
        // synthesizing a generic whine here would violate the causal-source rule.

        // Road path remains intentionally silent until a physical contact source exists.
        float tireRoadAir = 0.0f;
        if (p.road.enabled && p.road.sourceModelImplemented) {
            tireRoadAir = 0.0f;
        }

        stages[static_cast<std::size_t>(WaveStage::CylinderSource)] = rawCylinderSource;
        stages[static_cast<std::size_t>(WaveStage::BlockForce)] = blockStructureSource;
        stages[static_cast<std::size_t>(WaveStage::BlockRadiation)] = blockAir;
        stages[static_cast<std::size_t>(WaveStage::IntakeRunner)] = intakePlenumInput;
        stages[static_cast<std::size_t>(WaveStage::IntakeMouth)] = intakeAir;
        stages[static_cast<std::size_t>(WaveStage::ExhaustRunner)] = exhaustCollectorInput;
        stages[static_cast<std::size_t>(WaveStage::ExhaustManifold)] = manifoldMode;
        stages[static_cast<std::size_t>(WaveStage::TurbineOutlet)] = exhaustGas;
        stages[static_cast<std::size_t>(WaveStage::Downpipe)] = mufflerIn;
        stages[static_cast<std::size_t>(WaveStage::MufflerChamber1)] = chamber1Out;
        stages[static_cast<std::size_t>(WaveStage::MufflerChamber2)] = chamber2Out;
        stages[static_cast<std::size_t>(WaveStage::Tailpipe)] = tailpipeAir;
        stages[static_cast<std::size_t>(WaveStage::TurboHousing)] = turboDiagnostic;
        stages[static_cast<std::size_t>(WaveStage::ConverterHousing)] = converterAir;
        stages[static_cast<std::size_t>(WaveStage::TransmissionCase)] = transmissionAir;
        stages[static_cast<std::size_t>(WaveStage::TireRoad)] = tireRoadAir;

        for (std::size_t stage = 0; stage < stages.size(); ++stage) {
            localMeters.stagePeak[stage] = std::max(localMeters.stagePeak[stage], std::abs(stages[stage]));
        }

        std::array<float, kAudioBusCount> buses{
            blockAir, intakeAir, tailpipeAir, turboAir,
            converterAir, transmissionAir, tireRoadAir
        };

        // The physical graph ends at the radiator amplitudes above. The mapping
        // below is a declared monitor calibration plus mixer trims; it does not
        // create or alter any mechanical source.
        const float referenceAmplitude = std::max(1.0e-5f, p.outputReferenceAmplitude);
        float exits[2]{};
        if(devilVoice){
            const float travel=sampleRate_/std::sqrt(1.4f*287.f*std::max(smooth_.exhaustTemperatureK,295.f));
            for(int i=0;i<2;i++)exits[i]=split_.Exit(i,ports?ports->Side(split[i],i):split[i],travel,recipe);
        }
        if(ports){
            wiring::Frame pins{};
            std::copy(buses.begin(),buses.end(),pins.begin());
            pins[wiring::Left]=exits[0];pins[wiring::Right]=exits[1];
            ports->Route(pins);
            std::copy_n(pins.begin(),buses.size(),buses.begin());
            exits[0]=pins[wiring::Left];exits[1]=pins[wiring::Right];
        }
        if(devilVoice){
            // Apply the regular channel strips before radiation. Bus 2 controls
            // the common outlet and both side pipes, with independent EQ state.
            buses[0]*=recipe.block; buses[1]*=recipe.intake; buses[2]*=recipe.common;
            float core=0;
            for(std::size_t i=0;i<buses.size();i++){
                float x=ProcessMixerChannel(busMixerState_[i],p.busMixer[i],buses[i])*gains[i];
                localMeters.busPeak[i]=std::max(localMeters.busPeak[i],std::abs(x*recipe.drive));
                if(!p.isolated||i==0)core+=x;
            }
            std::array<float,2> side{};
            for(int i=0;i<2;i++){
                auto y=exits[i];
                y=ProcessMixerChannel(sideMixer_[i],p.busMixer[2],y)*gains[2];
                localMeters.busPeak[2]=std::max(localMeters.busPeak[2],std::abs(y*recipe.drive));
                if(!p.isolated)side[i]=y;
            }
            auto pair=seat_.Tick(core,side,recipe);
            if(p.isolated)pair.fill(core*recipe.drive*recipe.level);
            const auto tap=std::min(std::size_t(p.monitorStage),kWaveStageCount-1);
            const float probe=p.monitorStage==WaveStage::FinalMix?
                .5f*(pair[0]+pair[1]):stages[tap]/referenceAmplitude;
            if(monitorMono)monitorMono[frame]=ClampAudio(probe);
            if(p.monitorSolo) pair.fill(probe*DbToLinear(p.monitorTrimDb));
            for(int i=0;i<2;i++){
                const float master=ProcessMixerChannel(i?rightMaster_:masterMixerState_,p.masterMixer,pair[i]);
                float y=master*DbToLinear(p.masterTrimDb)*(.020f/referenceAmplitude);
                if(std::abs(y)>.85f)y=std::copysign(.85f+.15f*std::tanh((std::abs(y)-.85f)/.15f),y);
                out[frame*2+i]=p.muted?0.f:ClampAudio(y);
                localMeters.masterPeak=std::max(localMeters.masterPeak,std::abs(out[frame*2+i]));
                sumSquares+=.5*double(out[frame*2+i])*out[frame*2+i];
            }
            continue;
        }
        float mono = 0.0f;
        for (std::size_t bus = 0; bus < buses.size(); ++bus) {
            const float calibrated = buses[bus] / referenceAmplitude;
            const float processed = ProcessMixerChannel(busMixerState_[bus], p.busMixer[bus], calibrated);
            const float radiated = p.busEnabled[bus] ? processed * DbToLinear(p.busTrimDb[bus]) : 0.0f;
            localMeters.busPeak[bus] = std::max(localMeters.busPeak[bus], std::abs(radiated));
            mono += radiated;
        }

        stages[static_cast<std::size_t>(WaveStage::FinalMix)] = mono;
        const std::size_t monitorIndex = std::min(static_cast<std::size_t>(p.monitorStage), kWaveStageCount - 1);
        const float monitorSample = stages[monitorIndex] / referenceAmplitude;
        if (monitorMono) monitorMono[frame] = ClampAudio(monitorSample);
        if (p.monitorSolo) mono = monitorSample * DbToLinear(p.monitorTrimDb);
        mono = ProcessMixerChannel(masterMixerState_, p.masterMixer, mono);
        mono = SoftLimit(mono * DbToLinear(p.masterTrimDb));
        if (p.muted) mono = 0.0f;

        // Final DC blocker. Both channels are intentionally identical in the current causal model;
        // spatial emitter placement belongs to the game, not to the source model.
        const float left = mono;
        const float right = mono;
        const float hpLeft = left - previousLeft_ + 0.995f * dcLeft_;
        const float hpRight = right - previousRight_ + 0.995f * dcRight_;
        previousLeft_ = left;
        previousRight_ = right;
        dcLeft_ = hpLeft;
        dcRight_ = hpRight;

        out[frame * 2] = ClampAudio(hpLeft);
        out[frame * 2 + 1] = ClampAudio(hpRight);
        const float outputMono = 0.5f * (out[frame * 2] + out[frame * 2 + 1]);
        localMeters.masterPeak = std::max(localMeters.masterPeak, std::abs(outputMono));
        sumSquares += static_cast<double>(outputMono) * static_cast<double>(outputMono);
    }

    localMeters.masterRms = static_cast<float>(std::sqrt(sumSquares / static_cast<double>(frames)));
    if (meters) *meters = localMeters;
}

} // namespace fairlady
