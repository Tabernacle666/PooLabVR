#pragma once
#include "Ports.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>
#include "Devil.h"

namespace fairlady {

// Mixer buses are radiating endpoints. They never create a source.
enum class AudioBus : std::uint8_t {
    BlockRadiation,
    IntakeMouth,
    Tailpipe,
    TurboHousing,
    ConverterHousing,
    TransmissionCase,
    TireRoad,
    Count
};

enum class WaveDomain : std::uint8_t {
    GasPressure,
    StructureVibration,
    AirPressure
};

enum class CylinderWaveform : std::uint8_t {
    Sine,
    Square,
    Saw,
    PressurePulse,
    HarmonicBank,
    DieselDirectPulse,
    DieselIndirectPulse
};

// Probe points expose the actual wave as it travels through the causal network.
// The monitor can listen to any one of them without changing the physical graph.
enum class WaveStage : std::uint8_t {
    CylinderSource,
    BlockForce,
    BlockRadiation,
    IntakeRunner,
    IntakeMouth,
    TurboInducer,
    TurboDiffuser,
    TurboVolute,
    TurboChargePipe,
    TurboIntercooler,
    ExhaustRunner,
    ExhaustManifold,
    TurbineOutlet,
    Downpipe,
    MufflerChamber1,
    MufflerChamber2,
    Tailpipe,
    TurboHousing,
    ConverterHousing,
    TransmissionCase,
    TireRoad,
    FinalMix,
    Count
};

constexpr std::size_t kAudioBusCount = static_cast<std::size_t>(AudioBus::Count);
constexpr std::size_t kWaveStageCount = static_cast<std::size_t>(WaveStage::Count);
constexpr std::size_t kMaxCylinders = 12;
constexpr std::size_t kMaxHarmonics = 24;
constexpr std::size_t kMixerEqBandCount = 7;
inline constexpr std::array<float, kMixerEqBandCount> kMixerEqFrequenciesHz{
    80.0f, 200.0f, 500.0f, 1200.0f, 3000.0f, 7000.0f, 14000.0f};

struct EngineWaveConfig {
    // The preset is only a deterministic initializer. HarmonicBank is the real
    // source model used by the editor: a shared set of sinusoids for every cylinder.
    CylinderWaveform waveform = CylinderWaveform::HarmonicBank;
    int harmonicCount = 16;
    // Neutral deterministic seed: the exact Fourier coefficients 1/n of a
    // canonical sawtooth. This is a declared waveform, not guessed engine noise;
    // the user can replace every coefficient and phase in the source editor.
    std::array<float, kMaxHarmonics> harmonicAmplitude{
        1.000000f, 0.500000f, 0.333333f, 0.250000f, 0.200000f, 0.166667f,
        0.142857f, 0.125000f, 0.111111f, 0.100000f, 0.090909f, 0.083333f,
        0.076923f, 0.071429f, 0.066667f, 0.062500f, 0.0f, 0.0f,
        0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f};
    std::array<float, kMaxHarmonics> harmonicPhaseDegrees{};

    float combustionDurationDegrees = 72.0f;
    float fuelLowerHeatingValueJPerKg = 44.0e6f;
    float combustionEfficiency = 0.29f;
    float pressureConversionEfficiency = 0.23f;
    float peakCylinderPressurePa = 6.5e6f;
    float boreM = 0.087f;
    float displacementL = 2.96f;
    float exhaustValveOpenDegreesAfterFire = 118.0f;
    float intakeValveEventDegreesBeforeFire = 360.0f;
    float dieselIgnitionDelayDegrees = 8.0f;
    float dieselInjectionDurationDegrees = 24.0f;
    float dieselPrechamberTransferDegrees = 34.0f;

    // Every cylinder uses the exact same harmonic bank and amplitude law.
    // Only firing sequence and explicit user-authored ignition phase trim differ.
    std::array<int, kMaxCylinders> firingOrder{1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12};
    std::array<float, kMaxCylinders> ignitionPhaseTrimDegrees{};
    std::array<int, kMaxCylinders> cylinderBank{0, 1, 0, 1, 0, 1, 0, 1, 0, 1, 0, 1};
    float bankAngleDegrees = 60.0f;
    float blockRadiatorNormalDegrees = 30.0f;

    // Structural path: cylinder pressure -> piston force -> block mode -> air.
    float blockModalFrequencyHz = 235.0f;
    float blockDampingRatio = 0.19f;
    float blockMassKg = 178.0f;
    float blockRadiationEfficiency = 0.035f;
};

struct IntakeWaveConfig {
    float runnerLengthM = 0.42f;
    float runnerDiameterM = 0.038f;
    float plenumVolumeM3 = 0.0048f;
    float plenumNeckLengthM = 0.10f;
    float mouthDiameterM = 0.085f;
    float wallLossNepersPerM = 0.22f;
    float radiationEfficiency = 0.055f;
};

struct ExhaustWaveConfig {
    float runnerLengthM = 0.48f;
    float runnerDiameterM = 0.036f;
    float manifoldVolumeM3 = 0.0036f;
    float manifoldOutletDiameterM = 0.052f;
    float manifoldNeckLengthM = 0.12f;
    float downpipeLengthM = 0.92f;
    float downpipeDiameterM = 0.066f;
    float wallLossNepersPerM = 0.18f;
    float turbinePressureTransmissionAtFullLoad = 0.58f;

    // Two actual lumped chambers. Geometry controls delay, impedance reflection
    // and resonant decay; absorption controls energy loss.
    float chamber1LengthM = 0.40f;
    float chamber1DiameterM = 0.24f;
    float chamber1Absorption = 0.38f;
    float interconnectLengthM = 0.24f;
    float interconnectDiameterM = 0.050f;
    float chamber2LengthM = 0.34f;
    float chamber2DiameterM = 0.22f;
    float chamber2Absorption = 0.46f;
    float tailpipeLengthM = 0.62f;
    float tailpipeDiameterM = 0.060f;
    float tailpipeRadiationEfficiency = 0.070f;
};

struct TurboWaveConfig {
    int compressorBladeCount = 10;
    int compressorSplitterBladeCount = 5;
    int turbineBladeCount = 12;
    float compressorInletDiameterM = 0.060f;
    float compressorInducerDiameterM = 0.046f;
    float compressorExducerDiameterM = 0.060f;
    float compressorTipClearanceM = 0.00025f;
    float diffuserOuterDiameterM = 0.092f;
    float diffuserPassageWidthM = 0.008f;
    int diffuserVaneCount = 0;
    float voluteOutletDiameterM = 0.055f;
    float voluteTongueClearanceM = 0.006f;

    float inletDuctLengthM = 0.32f;
    float inletDuctDiameterM = 0.080f;
    float chargePipeLengthM = 0.62f;
    float chargePipeDiameterM = 0.055f;
    float intercoolerVolumeM3 = 0.0046f;
    float intercoolerHydraulicDiameterM = 0.0045f;
    float intercoolerLoss = 0.48f;
    float postIntercoolerLengthM = 0.46f;
    float postIntercoolerDiameterM = 0.060f;

    float surgeFlowCoefficient = 0.030f;
    float chokeFlowCoefficient = 0.125f;
    float inducerTurbulenceEfficiency = 0.045f;
    float tipLeakageEfficiency = 0.022f;
    float bladeLoadingEfficiency = 0.010f;
    float voluteTongueEfficiency = 0.014f;
    float surgePulsationEfficiency = 0.080f;
    float chokeTurbulenceEfficiency = 0.040f;

    float ductModalFrequencyHz = 2850.0f;
    float ductDampingRatio = 0.46f;
    float ductRadiationEfficiency = 0.030f;
    float bladeFlowModulationDepth = 0.16f;
    float housingModalFrequencyHz = 4200.0f;
    float housingDampingRatio = 0.16f;
    float housingRadiationEfficiency = 0.0f;

    // Explicit tolerance source. Zero means no imbalance force, no invented whine.
    float imbalanceMassKg = 0.0f;
    float eccentricityM = 0.0f;
    float thermalClearanceStartK = 430.0f;
    float thermalEccentricityPerK = 0.0f;
};

struct ConverterWaveConfig {
    int pumpBladeCount = 31;
    int turbineBladeCount = 29;
    float housingModalFrequencyHz = 720.0f;
    float housingDampingRatio = 0.24f;
    float housingRadiationEfficiency = 0.0f;
};

struct TransmissionWaveConfig {
    std::array<int, 4> drivingToothCount{17, 21, 26, 31};
    float gearPitchRadiusM = 0.055f;
    float caseModalFrequencyHz = 1650.0f;
    float caseDampingRatio = 0.18f;
    float caseRadiationEfficiency = 0.0f;
};

struct RoadWaveConfig {
    bool sourceModelImplemented = false;
    bool enabled = false;
};

// Post-propagation mixer processing. Neutral defaults are true bypasses, so
// these controls never alter a physical source, chamber or wave path unless the
// user explicitly moves them.
struct MixerChannelConfig {
    std::array<float, kMixerEqBandCount> eqGainDb{};
    float highPassHz = 20.0f;
    float lowPassHz = 20000.0f;
    // 0 = untouched. 1 = strongest suppression of decaying tails after peaks.
    float tailDamping = 0.0f;
};

struct AudioParameters {
    // The physical network remains untouched. These are final-radiator trims only.
    // The lab maps a declared reference wave amplitude to 0 dBFS, then applies
    // per-radiator and master trims in decibels.
    float outputReferenceAmplitude = 0.020f;
    float masterTrimDb = 12.0f;
    std::array<float, kAudioBusCount> busTrimDb{0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, -20.0f};
    std::array<bool, kAudioBusCount> busEnabled{true, true, true, false, false, false, false};
    std::array<MixerChannelConfig, kAudioBusCount> busMixer{};
    MixerChannelConfig masterMixer{};
    bool muted = false;

    WaveStage monitorStage = WaveStage::CylinderSource;
    bool monitorSolo = false;
    float monitorTrimDb = 0.0f;

    EngineWaveConfig engine{};
    IntakeWaveConfig intake{};
    ExhaustWaveConfig exhaust{};
    TurboWaveConfig turbo{};
    ConverterWaveConfig converter{};
    TransmissionWaveConfig transmission{};
    RoadWaveConfig road{};
    // Separate extension. EngineWaveConfig and all historical component files
    // keep their original binary layout.
    devil::Recipe pipes{};
    int cylinders=0; // 0 = unchanged original routing
    bool isolated=false;
};

struct AudioControlFrame {
    bool engineRunning = false;
    bool starterActive = false;
    bool shifting = false;
    bool converterCoupled = false;
    bool converterLocked = false;
    float rpm = 0.0f;
    float throttle = 0.0f;
    float combustionLoad = 0.0f;
    float engineLoad = 0.0f;
    float engineTorqueNm = 0.0f;
    float netCrankTorqueNm = 0.0f;
    float fuelFlowGps = 0.0f;
    float airFlowGps = 0.0f;
    float throttleAirFlowGps = 0.0f;
    float manifoldPressureBar = -0.6f;
    float compressorOutletPressureBar = 0.0f;
    float exhaustPressureBar = 0.0f;
    float intakeTemperatureK = 298.0f;
    float exhaustTemperatureK = 650.0f;
    float turboRpm = 0.0f;
    float compressorCorrectedFlowKgS = 0.0f;
    float compressorFlowCoefficient = 0.0f;
    float compressorSurgeMargin = 1.0f;
    float compressorChokeMargin = 1.0f;
    float compressorTipSpeedMps = 0.0f;
    float compressorTipMach = 0.0f;
    float pumpRpm = 0.0f;
    float turbineRpm = 0.0f;
    float outputShaftRpm = 0.0f;
    float transmissionInputTorqueNm = 0.0f;
    float converterSlip = 0.0f;
    float lockupCommand = 0.0f;
    float lockupTorqueNm = 0.0f;
    float speedMps = 0.0f;
    int gear = 0;
    int cylinderCount = 6;
};

struct AudioMeters {
    float masterPeak = 0.0f;
    float masterRms = 0.0f;
    std::array<float, kAudioBusCount> busPeak{};
    std::array<float, kWaveStageCount> stagePeak{};
    std::array<float, kWaveStageCount> stageFrequencyHz{};

    float engineCycleDegrees = 0.0f;
    float perCylinderEventHz = 0.0f;
    float totalCombustionEventHz = 0.0f;
    float burnedFuelMgPerEvent = 0.0f;
    float combustionEnergyJPerEvent = 0.0f;
    float peakCylinderPressureKPa = 0.0f;
    float pistonForceN = 0.0f;
    float exhaustSpeedOfSoundMps = 0.0f;
    float intakeHelmholtzHz = 0.0f;
    float manifoldHelmholtzHz = 0.0f;
    float mufflerRoundTrip1Hz = 0.0f;
    float mufflerRoundTrip2Hz = 0.0f;
    float turboBladePassHz = 0.0f;
    float turboCorrectedFlowKgS = 0.0f;
    float turboFlowCoefficient = 0.0f;
    float turboSurgeMargin = 0.0f;
    float turboChokeMargin = 0.0f;
    float turboTipSpeedMps = 0.0f;
    float turboTipMach = 0.0f;
    float turboInducerPeak = 0.0f;
    float turboTipLeakagePeak = 0.0f;
    float turboBladeLoadingPeak = 0.0f;
    float turboVoluteTonguePeak = 0.0f;
    float turboSurgePeak = 0.0f;
    float turboChokePeak = 0.0f;
    float turboImbalanceForceN = 0.0f;
    float converterPumpBladeHz = 0.0f;
    float transmissionMeshHz = 0.0f;
};

enum class TurboModel { Housing06, Flow10 };

class ProceduralAudioDSP {
public:
    explicit ProceduralAudioDSP(float sampleRate = 48000.0f, TurboModel turbo = TurboModel::Flow10);

    void Reset();
    void SetSampleRate(float sampleRate);
    void Generate(float* interleavedStereo, std::size_t frames,
                  const AudioControlFrame& control,
                  const AudioParameters& parameters,
                  AudioMeters* meters = nullptr,
                  float* monitorMono = nullptr, wiring::Ports* ports=nullptr);

private:
    class DelayLine {
    public:
        DelayLine(std::size_t capacity = 8192);
        void Reset();
        float Process(float input, float delaySamples);
        float ProcessFeedback(float input, float delaySamples, float feedback, float damping);
    private:
        float Read(float delaySamples) const;
        std::vector<float> samples_;
        std::size_t writeIndex_ = 0;
        float feedbackLowpass_ = 0.0f;
    };

    struct Resonator {
        float y1 = 0.0f;
        float y2 = 0.0f;
        float frequencyHz = 1000.0f;
        float dampingRatio = 0.2f;
        float sampleRate = 48000.0f;
        void Reset();
        void Configure(float frequency, float damping, float rate);
        float Process(float input);
    };

    struct Biquad {
        float b0 = 1.0f, b1 = 0.0f, b2 = 0.0f;
        float a1 = 0.0f, a2 = 0.0f;
        float z1 = 0.0f, z2 = 0.0f;
        bool enabled = false;
        void Reset();
        void SetBypass();
        void ConfigurePeaking(float frequencyHz, float q, float gainDb, float sampleRate);
        void ConfigureHighPass(float frequencyHz, float q, float sampleRate);
        void ConfigureLowPass(float frequencyHz, float q, float sampleRate);
        float Process(float input);
    };

    struct MixerProcessState {
        Biquad highPass{};
        std::array<Biquad, kMixerEqBandCount> equalizer{};
        Biquad lowPass{};
        float tailEnvelope = 0.0f;
        void Reset();
    };

    static float ClampAudio(float value);
    static float SoftLimit(float value);
    static float Wrap01(float value);
    static float CrossSection(float diameterM);
    static float GasSpeedOfSound(float temperatureK);
    static float GasDensity(float temperatureK);
    static float HelmholtzFrequency(float volumeM3, float neckDiameterM,
                                    float neckLengthM, float soundSpeed);
    static float InterfaceReflection(float diameterFromM, float diameterToM);
    static float InterfaceTransmission(float diameterFromM, float diameterToM);
    static float PresetWave(float phase, CylinderWaveform waveform,
                            int harmonicCount, float durationDegrees);
    static float HarmonicBankWave(float phase, const EngineWaveConfig& config);
    static float Approach(float current, float target, float coefficient);
    float BandLimitedSine(float& phase, float frequencyHz) const;
    float DeterministicNoise(std::size_t stream);
    void ConfigureMixerState(MixerProcessState& state, const MixerChannelConfig& config);
    float ProcessMixerChannel(MixerProcessState& state, const MixerChannelConfig& config, float input);

    TurboModel turboModel_;
    float sampleRate_ = 48000.0f;
    float cyclePhase_ = 0.0f;
    float turboCompressorPhase_ = 0.0f;
    float turboTurbinePhase_ = 0.0f;
    float turboShaftPhase_ = 0.0f;
    float turboSurgePhase_ = 0.0f;
    float turboVolutePhase_ = 0.0f;
    float converterPumpPhase_ = 0.0f;
    float converterTurbinePhase_ = 0.0f;
    float transmissionMeshPhase_ = 0.0f;

    std::array<DelayLine, kMaxCylinders> exhaustRunnerDelay_{};
    std::array<DelayLine, kMaxCylinders> intakeRunnerDelay_{};
    DelayLine downpipeDelay_{};
    DelayLine mufflerInletDelay_{};
    DelayLine mufflerChamber1_{};
    DelayLine mufflerInterconnect_{};
    DelayLine mufflerChamber2_{};
    DelayLine tailpipeDelay_{};
    DelayLine turboInletDelay_{};
    DelayLine turboDiffuserDelay_{};
    DelayLine turboVoluteDelay_{};
    DelayLine turboChargePipeDelay_{};
    DelayLine turboIntercoolerDelay_{};
    DelayLine turboPostIntercoolerDelay_{};

    Resonator blockMode_{};
    Resonator intakePlenumMode_{};
    Resonator exhaustManifoldMode_{};
    Resonator turboDuctMode_{};
    Resonator turboDiffuserMode_{};
    Resonator turboVoluteMode_{};
    Resonator turboIntercoolerMode_{};
    Resonator turboHousingMode_{};
    Resonator converterHousingMode_{};
    Resonator transmissionCaseMode_{};

    float dcLeft_ = 0.0f;
    float dcRight_ = 0.0f;
    float previousLeft_ = 0.0f;
    float previousRight_ = 0.0f;
    std::array<MixerProcessState, kAudioBusCount> busMixerState_{};
    MixerProcessState masterMixerState_{},rightMaster_{},sideMixer_[2]{};
    devil::Pipes split_{};
    devil::Seat seat_{};
    static constexpr std::size_t kTurboTurbulenceBands = 8;
    std::array<std::uint32_t, kTurboTurbulenceBands> turboNoiseState_{};
    std::array<float, kTurboTurbulenceBands> turboNoiseLow_{};
    std::array<float, kTurboTurbulenceBands> turboNoiseHigh_{};
    AudioControlFrame smooth_{};
};

} // namespace fairlady
