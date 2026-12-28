#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include "SnowCrunch.h"

namespace OASIS::VehicleLab {

enum class EngineModel { XL500R, BigRed250, Ford300, L6_japan, FourTrax300, Turbo3900 };

struct EngineTelemetry {
    float rpm{};
    float throttle{};
    float combustionLoad{}; // Positive simulated combustion torque / peak torque.
    float gain{1.f}; // Model-specific gain before existing soft limiter.
    bool misfire{}; // Physical missed combustion cycle (edge-triggered).
    int gear{-1};
    float rollingSpeed{},braking{},slipSpeed{},steer{},contact{1.f},pavement{1.f};
    float headSide{},headForward{1.f};
    bool transferOpen{};
    SnowMix snow{};
    float toolLoad{};unsigned stoneSerial{};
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
    bool trxCdi{};
    float overrunIdleRpm{};
    bool diesel{};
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

        std::array<float, 1024> history{};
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
    float phase_{}, rpm_{}, throttle_{}, charge_{}, gain_{1.f};
    float chamber1Filtered_{}, chamber2Filtered_{};
    float previous_{}, dc_{};
    float afterfireWindow_{}, afterfire_{}, valveRattle_{};
    int lastGear_{-1};
    float gearHit_{},gearPhase_{};
    float previousThrottle_{},unburnt_{},exhaustHeat_{};
    float boost_{},turboPhase_{},pumpPhase_{};
    float stoneHit_{},stonePhase_{},bladeLoad_{};
    unsigned lastStone_{};
    bool toolRunning_{};
    std::uint32_t airSeed_{0x290210u};
    bool transferOpen_{};
    unsigned transferCycles_{};
    bool missedPending_{},missedPrevious_{},skipCycle_{};
    std::uint32_t pulseSeed_{0x19a7235du};
};

} // namespace OASIS::VehicleLab
