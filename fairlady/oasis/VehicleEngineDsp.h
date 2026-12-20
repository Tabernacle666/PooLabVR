#pragma once
#include "../src/Ports.h"
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

namespace OASIS::VehicleLab {

enum class EngineModel { XL500R, BigRed250, Ford300, L6_japan, FourTrax300, GX390, Rotax657, Turbo3900, Civic1500, FordDiesel66, PomonaV8 };

struct EngineTelemetry {
    float rpm{};
    float throttle{};
    float combustionLoad{}; // Positive simulated combustion torque / peak torque.
    float gain{1.f}; // Model-specific gain before existing soft limiter.
    bool misfire{}; // Physical missed combustion cycle (edge-triggered).
    float fanRpm{},toolLoad{};
    int gear{-1};
    float swivel{},deflector{},hoist{};
    unsigned stoneSerial{};
    float jetWet{}; // Fraction of pump charge, independent of engine load.
    unsigned aperture{};
    float rollingSpeed{};
    bool exterior{},rally{};
    float turbineRpm{},boostBar{},afr{14.7f},lock{};
    float headSide{},headForward{1.f}; // vehicle forward in listener coordinates
    float braking{},slipSpeed{},steer{},contact{1.f},pavement{1.f};
    // Block, intake, turbo, muffler, transmission, tyres, wind, body.
    std::array<float,8> mix{1,1,1,1,1,1,1,1};
    float airGps{},fuelGps{},manifoldBar{-.6f},exhaustBar{},intakeK{298},exhaustK{650};
    float compressorKgS{},tipMach{},surgeMargin{1},chokeMargin{1};
    unsigned cabin{}; // automatic, machinery, car, luxury
};

struct EngineStems {
    float block{},intake{},exhaust{},compressor{},otherTail{};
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
    bool auxiliary{};
    bool waterJet{};
    float cycleDegrees{720.f};
    bool diesel{};
};

const EngineSoundProfile& EngineProfile(EngineModel model);

class VehicleEngineDsp {
public:
    static constexpr unsigned SampleRate = 48000;

    explicit VehicleEngineDsp(const EngineSoundProfile& profile);
    void Tune(const EngineSoundProfile& factory, const std::array<float,7>& factors);
    void Reconfigure(const EngineSoundProfile& p,float mechanical,float accessory);
    void Render(std::span<float> out, EngineTelemetry target,fairlady::wiring::Ports* ports=nullptr);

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
    float mechanical_=1,accessory_=1;
    Cycle pressure_;
    Cycle intakePulse_;
    std::array<Delay, CylinderSound::MaxCylinders> intakeRunners_, exhaustRunners_;
    Delay downpipe_, chamber1_, interconnect_, chamber2_, tailpipe_;
    Resonator block_, plenum_, manifold_;
    float phase_{}, rpm_{}, throttle_{}, charge_{}, gain_{1.f};
    float chamber1Filtered_{}, chamber2Filtered_{};
    float previous_{}, dc_{};
    float afterfireWindow_{}, afterfire_{}, valveRattle_{};
    float previousThrottle_{},boost_{},turboPhase_{},pumpPhase_{};
    struct Servo {float phase{},level{},hz{};};
    std::array<Servo,3> servos_{};
    int lastGear_{-1};
    float gearHit_{},gearPhase_{},stoneHit_{},stonePhase_{};
    unsigned lastStone_{};
    bool toolRunning_{};
    float jetWet_{},jetLow_{},jetHigh_{};
    float gxGain_{1.f},gxBody_{};
    float fanRpm_{},fanPhase_{},bladeLoad_{},airSlow_{},airFast_{},knock_{};
    std::uint32_t airSeed_{0x290210u};
    bool missedPending_{},missedPrevious_{},skipCycle_{};
    std::uint32_t pulseSeed_{0x19a7235du};
};

} // namespace OASIS::VehicleLab
