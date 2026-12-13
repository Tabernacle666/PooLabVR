#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

namespace OASIS::VehicleLab {

enum class EngineModel { XL500R, BigRed250, Ford300, L6_japan, FordDiesel66 };

struct EngineTelemetry {
    float rpm{};
    float throttle{};
    float combustionLoad{}; // Signed crank load: positive combustion, negative road-driven compression.
    float gain{1.f}; // Model-specific gain before existing soft limiter.
    float fuelFlowGps{-1.f},airFlowGps{},turboRpm{},boostPa{},exhaustTemperatureK{650.f};
    float turbineRpm{},converterTorqueNm{},transmissionTorqueNm{};
    int gear{};
    bool shifting{};
};

struct CylinderSound {
    static constexpr std::size_t MaxCylinders = 8;
    static constexpr std::size_t MaxHarmonics = 96;

    std::size_t count{1};
    std::array<unsigned, MaxCylinders> firingOrder{1};
    std::array<float, MaxCylinders> ignitionTrimDegrees{};
    std::array<float, MaxCylinders> exhaustRunnerTrimM{};
    float displacementL{};
    float boreM{};
    float combustionDegrees{};
    float exhaustOpenAfterFire{};
    float intakeOpenBeforeFire{};
    float blockFrequencyHz{};
    float blockDamping{};
    float blockMassKg{};
    int harmonicCount{48};
    // A zero amplitude bank uses the Fairlady pressure pulse.
    std::array<float, MaxHarmonics> harmonicAmplitude{};
    std::array<float, MaxHarmonics> harmonicPhaseDegrees{};
};

struct GasPath {
    float runnerLengthM;
    float runnerDiameterM;
    float volumeM3;
    float neckLengthM;
    float outletDiameterM;
    float wallLoss;
};

struct MufflerChamber {
    float lengthM;
    float diameterM;
    float absorption;
};

struct EngineSoundProfile {
    CylinderSound engine;
    GasPath intake;
    GasPath exhaust;
    float downpipeM;
    float downpipeDiameterM;
    MufflerChamber firstChamber;
    float interconnectM;
    float interconnectDiameterM;
    MufflerChamber secondChamber;
    float tailpipeM;
    float tailpipeDiameterM;
    float exhaustTemperatureK;
    float idleCharge;
    float blockGain;
    float intakeGain;
    float exhaustGain;
    float redlineRpm;
    bool diesel{};
    // Authored physical dimensions; no event samples or throttle-triggered whistles.
    float compressorInducerM{.052f},compressorExducerM{.076f},diffuserM{.102f};
    float inletDuctM{.42f},chargeDuctM{.48f},chargeDiameterM{.067f};
    float tipClearanceM{.00035f},tongueClearanceM{.004f};
    unsigned compressorBlades{12},turbineBlades{11},pumpBlades{29},converterTurbineBlades{31};
    std::array<unsigned,4> gearTeeth{36,36,36,36};
};

const EngineSoundProfile& EngineProfile(EngineModel model);

class VehicleEngineDsp {
public:
    static constexpr unsigned SampleRate = 48000;

    explicit VehicleEngineDsp(const EngineSoundProfile& profile);
    void Render(std::span<float> out, EngineTelemetry target);

private:
    static constexpr std::size_t CycleSamples = 4096;
    using Cycle = std::array<float, CycleSamples>;
    struct Delay {
        float Process(float input, float samples, float feedback = 0.f, float absorption = 0.f);

        std::array<float, 2048> history{};
        unsigned write{};
        float lowpass{};
    };
    struct Resonator {
        void Configure(float frequency, float damping);
        float Process(float input);

        float a1{}, a2{}, gain{}, y1{}, y2{};
    };

    static Cycle BuildCycle(const CylinderSound& engine, float durationScale);
    static float Wave(const Cycle& table, float phase);

    EngineSoundProfile profile_;
    Cycle pressure_;
    Cycle intakePulse_;
    std::array<Delay, CylinderSound::MaxCylinders> intakeRunners_, exhaustRunners_;
    Delay downpipe_, chamber1_, interconnect_, chamber2_, tailpipe_;
    Resonator block_, plenum_, manifold_;
    Resonator turboDuct_, turboHousing_, turboDiffuser_, turboVolute_, converterHousing_, gearCase_;
    Delay turboInlet_,turboDiffuserDelay_,turboCharge_;
    std::array<float,8> turboLow_{},turboHigh_{};
    float shaftPhase_{},compressorPhase_{},turbinePhase_{},pumpPhase_{},converterTurbinePhase_{},gearPhase_{};
    float turboRpm_{},boostPa_{},airGps_{},turbineRpm_{},converterTorque_{},transmissionTorque_{},turbineFiltered_{};
    float physicalPressure_{};
    std::uint32_t flowSeed_{0x36adf159u};
    float phase_{}, rpm_{}, throttle_{}, charge_{}, braking_{}, gain_{1.f};
    float chamber1Filtered_{}, chamber2Filtered_{};
    float previous_{}, dc_{};
    float afterfireWindow_{}, afterfire_{}, valveRattle_{};
    float previousThrottle_{};
    std::uint32_t pulseSeed_{0x19a7235du};
};

} // namespace OASIS::VehicleLab
