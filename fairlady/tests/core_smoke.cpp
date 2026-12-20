#include "../src/PowertrainSimulation.h"
#include "../src/ProceduralAudioDSP.h"
#include "../src/UserLibrary.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <vector>

namespace {
using fairlady::AudioBus;
using fairlady::AudioControlFrame;
using fairlady::AudioMeters;
using fairlady::AudioParameters;
using fairlady::ModuleType;
using fairlady::PowertrainSimulation;
using fairlady::ProceduralAudioDSP;
using fairlady::ReferenceComponent;
using fairlady::UserLibrary;
using fairlady::WaveStage;

[[noreturn]] void Fail(const char* message) {
    std::cerr << "FAIL: " << message << "\n";
    std::exit(2);
}

void InstallAndStart(PowertrainSimulation& sim) {
    sim.SetInstalled(ModuleType::Engine, true);
    sim.StartEngine();
}

void Step(PowertrainSimulation& sim, float seconds, float throttle, float brake = 0.0f) {
    const int ticks = static_cast<int>(seconds * 240.0f);
    for (int i = 0; i < ticks; ++i) {
        sim.SetControls(throttle, brake);
        sim.Update(1.0f / 240.0f);
    }
}

bool FiniteState(const fairlady::PowertrainState& s) {
    const float values[]{
        s.rpm, s.speedMps, s.accelerationMps2, s.engineTorqueNm, s.wheelTorqueNm,
        s.converterSlip, s.converterPumpTorqueNm, s.converterTurbineTorqueNm,
        s.engineLoad, s.manifoldPressureBar, s.turboRpm, s.roadLoadForceN,
        s.intakeTemperatureK, s.exhaustTemperatureK, s.turboAngularAccelerationRadS2,
        s.turbinePowerW, s.compressorPowerW, s.turboBearingPowerW, s.wastegateOpen,
        s.throttleAirFlowGps, s.throttlePlateAngleDegrees, s.throttleEffectiveAreaM2,
        s.manifoldAirMassKg, s.compressorOutletPressureBar, s.actualAfr,
        s.acceleratorPumpFuelGps, s.compressorCorrectedFlowKgS, s.compressorFlowCoefficient,
        s.compressorSurgeMargin, s.compressorChokeMargin, s.compressorTipSpeedMps,
        s.compressorTipMach, s.indicatedSpeedMps
    };
    for (float value : values) if (!std::isfinite(value)) return false;
    return true;
}

AudioControlFrame MakeControl(const PowertrainSimulation& sim) {
    const auto& s = sim.State();
    AudioControlFrame c{};
    c.engineRunning = s.engineRunning;
    c.starterActive = s.starterActive;
    c.shifting = s.shifting;
    c.converterCoupled = s.converterCoupled;
    c.converterLocked = s.converterLocked;
    c.rpm = s.rpm;
    c.throttle = s.throttle;
    c.combustionLoad = s.combustionLoad;
    c.engineLoad = s.engineLoad;
    c.engineTorqueNm = s.engineTorqueNm;
    c.netCrankTorqueNm = s.netCrankTorqueNm;
    c.fuelFlowGps = s.fuelFlowGps;
    c.airFlowGps = s.airFlowGps;
    c.throttleAirFlowGps = s.throttleAirFlowGps;
    c.manifoldPressureBar = s.manifoldPressureBar;
    c.compressorOutletPressureBar = s.compressorOutletPressureBar;
    c.exhaustPressureBar = s.exhaustPressureBar;
    c.intakeTemperatureK = s.intakeTemperatureK;
    c.exhaustTemperatureK = s.exhaustTemperatureK;
    c.turboRpm = s.turboRpm;
    c.compressorCorrectedFlowKgS = s.compressorCorrectedFlowKgS;
    c.compressorFlowCoefficient = s.compressorFlowCoefficient;
    c.compressorSurgeMargin = s.compressorSurgeMargin;
    c.compressorChokeMargin = s.compressorChokeMargin;
    c.compressorTipSpeedMps = s.compressorTipSpeedMps;
    c.compressorTipMach = s.compressorTipMach;
    c.pumpRpm = s.pumpRpm;
    c.turbineRpm = s.turbineRpm;
    c.outputShaftRpm = s.outputShaftRpm;
    c.transmissionInputTorqueNm = s.converterTurbineTorqueNm;
    c.converterSlip = s.converterSlip;
    c.lockupCommand = s.lockupCommand;
    c.lockupTorqueNm = s.lockupTorqueNm;
    c.speedMps = s.speedMps;
    c.gear = s.gear;
    c.cylinderCount = sim.Config().cylinderCount;
    return c;
}

double Energy(const std::vector<float>& audio) {
    double e = 0.0;
    for (float v : audio) {
        if (!std::isfinite(v) || std::abs(v) > 1.001f) Fail("DSP output out of range");
        e += static_cast<double>(v) * static_cast<double>(v);
    }
    return e;
}

double Difference(const std::vector<float>& a, const std::vector<float>& b) {
    if (a.size() != b.size()) Fail("comparison buffer size mismatch");
    double d = 0.0;
    for (std::size_t i = 0; i < a.size(); ++i) d += std::abs(a[i] - b[i]);
    return d;
}

AudioParameters Solo(AudioBus bus) {
    AudioParameters p{};
    p.busEnabled.fill(false);
    p.busTrimDb.fill(-20.0f);
    const std::size_t i = static_cast<std::size_t>(bus);
    p.busEnabled[i] = true;
    p.busTrimDb[i] = 0.0f;
    p.masterTrimDb = 0.0f;
    p.outputReferenceAmplitude = 1.0f;
    return p;
}

AudioParameters Probe(WaveStage stage) {
    AudioParameters p{};
    p.busEnabled.fill(false);
    p.busTrimDb.fill(-20.0f);
    p.monitorStage = stage;
    p.monitorSolo = true;
    p.monitorTrimDb = 0.0f;
    p.masterTrimDb = 0.0f;
    p.outputReferenceAmplitude = 1.0f;
    return p;
}


}

int main() {
    // 1. Vehicle mass acts through F=ma. No RPM-derived speed shortcut.
    PowertrainSimulation heavy;
    PowertrainSimulation light;
    InstallAndStart(heavy);
    InstallAndStart(light);
    heavy.Config().vehicleMassKg = 1460.0f;
    light.Config().vehicleMassKg = 800.0f;
    Step(heavy, 10.0f, 0.65f);
    Step(light, 10.0f, 0.65f);
    if (!FiniteState(heavy.State()) || !FiniteState(light.State())) Fail("non-finite mechanical state");
    if (!(light.SpeedKmh() > heavy.SpeedKmh() * 1.18f)) Fail("vehicle mass does not affect longitudinal acceleration");
    if (!(heavy.State().roadLoadForceN > 0.0f && heavy.State().driveForceN > 0.0f)) Fail("mechanical force chain is inactive");

    // 2. The relaxed shift schedule still works and lock-up is a rigid path.
    PowertrainSimulation relaxed;
    InstallAndStart(relaxed);
    Step(relaxed, 15.0f, 0.34f);
    if (relaxed.State().rpm > 2800.0f || relaxed.State().gear < 3) {
        Fail("light-throttle acceleration does not settle into a relaxed high gear");
    }

    PowertrainSimulation cruise;
    InstallAndStart(cruise);
    Step(cruise, 55.0f, 0.12f);
    if (!cruise.State().converterLocked) Fail("lock-up did not engage during steady cruise");
    if (cruise.State().converterSlip > 0.012f) Fail("locked converter still has excessive slip");

    // Closed-pedal automatic creep must settle near idle instead of feeding a
    // self-accelerating RPM/speed loop through a fixed idle-air bypass.
    PowertrainSimulation creep;
    InstallAndStart(creep);
    Step(creep, 180.0f, 0.0f);
    if (!(creep.State().rpm > creep.Config().idleRpm - 80.0f &&
          creep.State().rpm < creep.Config().idleRpm + 90.0f)) {
        Fail("closed-pedal EFI RPM does not settle near idle");
    }
    if (!(creep.SpeedKmh() > 1.0f && creep.SpeedKmh() < 16.0f)) {
        Fail("automatic creep does not settle to a bounded low speed");
    }
    if (std::abs(cruise.State().pumpRpm - cruise.State().turbineRpm) > 3.0f) Fail("locked pump and turbine are not synchronized");
    const float lockedSlip = cruise.State().converterSlip;

    // 3. Full-throttle terminal state must converge instead of accelerating the
    // turbo forever. The final speed/rpm/boost are bounded mechanical results.
    PowertrainSimulation terminal;
    InstallAndStart(terminal);
    Step(terminal, 170.0f, 1.0f);
    const float turboBefore = terminal.State().turboRpm;
    Step(terminal, 10.0f, 1.0f);
    const auto& ts = terminal.State();
    if (!FiniteState(ts)) Fail("terminal state is non-finite");
    if (!(terminal.SpeedKmh() > 190.0f && terminal.SpeedKmh() < 260.0f)) Fail("terminal road speed is implausible");
    if (!(ts.rpm > 3500.0f && ts.rpm < terminal.Config().redlineRpm)) Fail("terminal engine RPM is not mechanically bounded");
    if (!(ts.engineTorqueNm > 100.0f)) Fail("engine torque collapsed to zero at full load");
    if (std::abs(ts.manifoldPressureBar - terminal.Config().wastegateTargetBoostBar) > 0.035f) Fail("wastegate does not regulate boost target");
    if (ts.turboRpm > terminal.Config().turboMaximumRpm + 1.0f) Fail("turbo exceeds configured shaft limit");
    if (std::abs(ts.turboRpm - turboBefore) > 120.0f) Fail("turbo shaft has no terminal equilibrium");
    const float turboPowerError = std::abs(ts.turbinePowerW - ts.compressorPowerW - ts.turboBearingPowerW);
    if (turboPowerError > 180.0f) Fail("turbo power balance does not close at equilibrium");
    if (std::abs(ts.accelerationMps2) > 0.03f) Fail("vehicle did not converge toward road-load equilibrium");

    // 4. Four-stroke event mathematics: 600 RPM = 5 events/s/cylinder.
    AudioControlFrame eventControl{};
    eventControl.engineRunning = true;
    eventControl.rpm = 600.0f;
    eventControl.combustionLoad = 0.5f;
    eventControl.fuelFlowGps = 3.0f;
    eventControl.airFlowGps = 50.0f;
    eventControl.intakeTemperatureK = 298.0f;
    eventControl.exhaustTemperatureK = 700.0f;
    eventControl.cylinderCount = 1;
    ProceduralAudioDSP eventDsp;
    AudioParameters eventParams = Probe(WaveStage::CylinderSource);
    std::vector<float> stereo(4096 * 2);
    std::vector<float> monitor(4096);
    AudioMeters monoMeters{};
    eventDsp.Generate(stereo.data(), monitor.size(), eventControl, eventParams, &monoMeters, monitor.data());
    if (std::abs(monoMeters.perCylinderEventHz - 5.0f) > 0.001f) Fail("single-cylinder event frequency is not RPM/120");
    if (std::abs(monoMeters.totalCombustionEventHz - 5.0f) > 0.001f) Fail("single-cylinder total event frequency is wrong");
    if (Energy(monitor) <= 1.0e-8) Fail("editable cylinder pressure source is silent");
    eventControl.cylinderCount = 6;
    AudioMeters v6Meters{};
    eventDsp.Reset();
    eventDsp.Generate(stereo.data(), monitor.size(), eventControl, eventParams, &v6Meters, monitor.data());
    if (std::abs(v6Meters.perCylinderEventHz - 5.0f) > 0.001f) Fail("V6 per-cylinder event frequency changed");
    if (std::abs(v6Meters.totalCombustionEventHz - 30.0f) > 0.001f) Fail("V6 total firing event frequency is wrong");

    // 5. The DSP is deterministic. Same states and same explicit parameters
    // produce sample-identical output; no hidden jitter or invented parasite.
    AudioControlFrame control = MakeControl(cruise);
    control.throttle = 0.62f;
    control.combustionLoad = std::max(control.combustionLoad, 0.55f);
    control.fuelFlowGps = std::max(control.fuelFlowGps, 8.0f);
    control.airFlowGps = std::max(control.airFlowGps, 120.0f);
    std::vector<float> deterministicA(8192 * 2);
    std::vector<float> deterministicB(8192 * 2);
    ProceduralAudioDSP deterministicDsp;
    AudioParameters deterministicParams{};
    deterministicDsp.Generate(deterministicA.data(), 8192, control, deterministicParams, nullptr);
    deterministicDsp.Reset();
    deterministicDsp.Generate(deterministicB.data(), 8192, control, deterministicParams, nullptr);
    if (Difference(deterministicA, deterministicB) > 1.0e-7) Fail("DSP contains non-deterministic variation");

    // 6. The user-authored cylinder harmonic bank and explicit phase trim change
    // the actual source node, not a post-process bus.
    control.cylinderCount = 1;
    AudioParameters harmonicA = Probe(WaveStage::CylinderSource);
    harmonicA.engine.harmonicCount = 4;
    harmonicA.engine.harmonicAmplitude.fill(0.0f);
    harmonicA.engine.harmonicAmplitude[0] = 1.0f;
    AudioParameters harmonicB = harmonicA;
    harmonicB.engine.harmonicAmplitude[1] = 0.75f;
    harmonicB.engine.harmonicPhaseDegrees[1] = 37.0f;
    std::vector<float> sourceA(16384);
    std::vector<float> sourceB(16384);
    std::vector<float> scratch(16384 * 2);
    ProceduralAudioDSP sourceDsp;
    sourceDsp.Generate(scratch.data(), sourceA.size(), control, harmonicA, nullptr, sourceA.data());
    sourceDsp.Reset();
    sourceDsp.Generate(scratch.data(), sourceB.size(), control, harmonicB, nullptr, sourceB.data());
    const double harmonicDifference = Difference(sourceA, sourceB);
    if (harmonicDifference < 0.05) Fail("harmonic editor does not alter the cylinder source wave");

    AudioParameters phaseB = harmonicA;
    phaseB.engine.ignitionPhaseTrimDegrees[0] = 32.0f;
    sourceDsp.Reset();
    sourceDsp.Generate(scratch.data(), sourceB.size(), control, phaseB, nullptr, sourceB.data());
    const double phaseDifference = Difference(sourceA, sourceB);
    if (phaseDifference < 0.05) Fail("explicit cylinder phase trim is not applied at the source");

    // 7. Muffler geometry changes only the exhaust route. It cannot alter the
    // independent block-radiation path.
    control.cylinderCount = 6;
    std::vector<float> pathA(32768 * 2);
    std::vector<float> pathB(32768 * 2);
    AudioParameters tailA = Solo(AudioBus::Tailpipe);
    AudioParameters tailB = tailA;
    tailB.exhaust.chamber1LengthM = 0.78f;
    tailB.exhaust.chamber1DiameterM = 0.34f;
    tailB.exhaust.chamber1Absorption = 0.72f;
    ProceduralAudioDSP pathDsp;
    pathDsp.Generate(pathA.data(), 32768, control, tailA, nullptr);
    pathDsp.Reset();
    pathDsp.Generate(pathB.data(), 32768, control, tailB, nullptr);
    const double tailDifference = Difference(pathA, pathB);
    if (Energy(pathA) < 1.0e-8 || Energy(pathB) < 1.0e-8 || tailDifference < 0.01) {
        Fail("muffler geometry does not alter the tailpipe wave");
    }

    AudioParameters blockA = Solo(AudioBus::BlockRadiation);
    AudioParameters blockB = blockA;
    blockB.exhaust = tailB.exhaust;
    pathDsp.Reset();
    pathDsp.Generate(pathA.data(), 8192, control, blockA, nullptr);
    pathDsp.Reset();
    pathDsp.Generate(pathB.data(), 8192, control, blockB, nullptr);
    for (std::size_t i = 0; i < 8192 * 2; ++i) {
        if (std::abs(pathA[i] - pathB[i]) > 1.0e-7f) Fail("muffler changed an unrelated block path");
    }

    // 8. Turbo sound is a deterministic broadband flow source. Blade passage
    // modulates the flow field but cannot create output without mass flow and
    // compressor pressure difference. Explicit imbalance remains independent.
    control.turboRpm = 90000.0f;
    control.throttleAirFlowGps = 150.0f;
    control.airFlowGps = 145.0f;
    control.compressorOutletPressureBar = 0.62f;
    control.manifoldPressureBar = 0.38f;
    AudioParameters turboFlow = Probe(WaveStage::TurboHousing);
    turboFlow.turbo.ductRadiationEfficiency = 0.08f;
    turboFlow.turbo.housingRadiationEfficiency = 0.0f;
    std::vector<float> turboMonitorA(8192);
    std::vector<float> turboMonitorB(8192);
    pathDsp.Reset();
    std::fill(pathA.begin(), pathA.end(), 0.0f);
    pathDsp.Generate(pathA.data(), 8192, control, turboFlow, nullptr, turboMonitorA.data());
    if (Energy(turboMonitorA) <= 1.0e-9) Fail("physical turbo airflow source is silent");

    AudioParameters turboNoFlow = turboFlow;
    control.throttleAirFlowGps = 0.0f;
    control.airFlowGps = 0.0f;
    control.compressorCorrectedFlowKgS = 0.0f;
    control.compressorFlowCoefficient = 0.0f;
    control.compressorOutletPressureBar = 0.0f;
    control.compressorTipMach = 0.0f;
    pathDsp.Reset();
    std::fill(pathB.begin(), pathB.end(), 0.0f);
    pathDsp.Generate(pathB.data(), 8192, control, turboNoFlow, nullptr, turboMonitorB.data());
    if (Energy(turboMonitorB) > Energy(turboMonitorA) * 0.001) Fail("turbo emits flow sound without airflow");

    control.throttleAirFlowGps = 120.0f;
    control.airFlowGps = 115.0f;
    AudioParameters turboExplicit = turboFlow;
    turboExplicit.turbo.ductRadiationEfficiency = 0.0f;
    turboExplicit.turbo.housingRadiationEfficiency = 0.12f;
    turboExplicit.turbo.imbalanceMassKg = 4.0e-6f;
    turboExplicit.turbo.eccentricityM = 8.0e-6f;
    AudioMeters turboExplicitMeters{};
    pathDsp.Reset();
    pathDsp.Generate(pathB.data(), 8192, control, turboExplicit, &turboExplicitMeters);
    if (!(turboExplicitMeters.turboImbalanceForceN > 0.0f)) Fail("explicit turbo imbalance does not create physical force");
    if (Energy(pathB) <= 1.0e-10) Fail("explicit turbo structure source does not reach its housing radiator");

    // 9. Road path exists but remains silent until a contact excitation model is implemented.
    AudioParameters road = Solo(AudioBus::TireRoad);
    road.road.enabled = true;
    road.road.sourceModelImplemented = false;
    pathDsp.Reset();
    std::fill(pathA.begin(), pathA.end(), 0.0f);
    pathDsp.Generate(pathA.data(), 8192, control, road, nullptr);
    if (Energy(pathA) > 1.0e-12) Fail("road path invents noise without a contact source model");

    // 10. A naturally aspirated three-speed 4WD preset cannot create turbo
    // speed or boost and cannot select a fourth gear.
    PowertrainSimulation k10;
    k10.Config().engineDisplacementL = 5.735f;
    k10.Config().cylinderCount = 8;
    k10.Config().gearCount = 3;
    k10.Config().turboEnabled = false;
    k10.Config().fuelMetering = fairlady::FuelMeteringType::Carburetor;
    k10.Config().kickdownType = fairlady::KickdownType::MechanicalForced;
    k10.Config().transferCaseRequired = true;
    k10.Config().gearRatios = {2.52f, 1.52f, 1.0f, 1.0f};
    k10.Config().finalDrive = 3.73f;
    k10.Config().lockupCapacityNm = 0.0f;
    k10.SetInstalled(ModuleType::TransferCase, true);
    InstallAndStart(k10);
    Step(k10, 35.0f, 0.72f);
    if (k10.State().gear > 3) Fail("three-speed preset selected a fourth gear");
    if (k10.State().turboRpm > 0.01f || k10.State().manifoldPressureBar > 0.01f) {
        Fail("naturally aspirated preset created turbo boost");
    }

    // 11. The EFI induction path can remain in manifold vacuum during a
    // slow acceleration, then build compressor pressure from exhaust energy.
    PowertrainSimulation induction;
    InstallAndStart(induction);
    Step(induction, 30.0f, 0.15f);
    const float lowThrottleTurboRpm = induction.State().turboRpm;
    if (!(induction.State().manifoldPressureBar < -0.15f)) {
        Fail("slow EFI acceleration does not preserve manifold vacuum");
    }
    Step(induction, 5.0f, 0.80f);
    if (!(induction.State().turboRpm > lowThrottleTurboRpm + 30000.0f &&
          induction.State().manifoldPressureBar > 0.10f)) {
        Fail("turbo does not spool from exhaust energy after a large throttle opening");
    }

    // 12. A carburetor accelerator pump reacts to positive cable travel, has a
    // finite shot and adds fuel on top of the steady metering circuits.
    PowertrainSimulation carbPump;
    carbPump.Config().fuelMetering = fairlady::FuelMeteringType::Carburetor;
    InstallAndStart(carbPump);
    Step(carbPump, 2.0f, 0.10f);
    Step(carbPump, 1.0f / 240.0f, 0.70f);
    if (!(carbPump.State().acceleratorPumpFuelGps > 0.10f &&
          carbPump.State().fuelFlowGps > carbPump.State().meteredFuelFlowGps)) {
        Fail("carburetor accelerator pump does not deliver a transient shot");
    }

    // 13. A mechanical floor switch can command the lowest ratio allowed by
    // mechanical RPM and releases when the pedal is lifted through hysteresis.
    PowertrainSimulation floorKickdown;
    floorKickdown.Config().engineDisplacementL = 5.735f;
    floorKickdown.Config().cylinderCount = 8;
    floorKickdown.Config().gearCount = 3;
    floorKickdown.Config().redlineRpm = 4400.0f;
    floorKickdown.Config().turboEnabled = false;
    floorKickdown.Config().fuelMetering = fairlady::FuelMeteringType::Carburetor;
    floorKickdown.Config().kickdownType = fairlady::KickdownType::MechanicalForced;
    floorKickdown.Config().kickdownActivationPedal = 0.985f;
    floorKickdown.Config().kickdownReleasePedal = 0.90f;
    floorKickdown.Config().kickdownMaximumRpmFraction = 0.995f;
    floorKickdown.Config().transferCaseRequired = true;
    floorKickdown.Config().gearRatios = {2.52f, 1.52f, 1.0f, 1.0f};
    floorKickdown.Config().finalDrive = 3.73f;
    floorKickdown.Config().lockupCapacityNm = 0.0f;
    floorKickdown.SetInstalled(ModuleType::TransferCase, true);
    InstallAndStart(floorKickdown);
    Step(floorKickdown, 30.0f, 0.25f);
    if (floorKickdown.State().gear != 3) Fail("floor-kickdown setup did not reach third gear");
    Step(floorKickdown, 0.20f, 1.0f);
    if (!(floorKickdown.State().kickdownSwitchActive && floorKickdown.State().shifting &&
          floorKickdown.State().pendingGear == 2)) {
        Fail("mechanical floor switch did not request the admissible lower ratio");
    }
    Step(floorKickdown, 0.30f, 0.85f);
    if (floorKickdown.State().kickdownSwitchActive) Fail("floor kickdown did not release with pedal lift");

    // 14. Mixer dB trim is post-propagation and has an audible, monotonic effect.
    AudioParameters quiet = Solo(AudioBus::BlockRadiation);
    quiet.outputReferenceAmplitude = 0.020f;
    quiet.masterTrimDb = -20.0f;
    AudioParameters loud = quiet;
    loud.masterTrimDb = 20.0f;
    std::vector<float> quietAudio(8192 * 2);
    std::vector<float> loudAudio(8192 * 2);
    pathDsp.Reset();
    pathDsp.Generate(quietAudio.data(), 8192, control, quiet, nullptr);
    pathDsp.Reset();
    pathDsp.Generate(loudAudio.data(), 8192, control, loud, nullptr);
    if (!(Energy(loudAudio) > Energy(quietAudio) * 10.0)) Fail("master dB trim does not raise output level");

    // 15. Tire dimensions alter the real road speed at a fixed shaft speed,
    // while an unrecalibrated speedometer continues to report the stock radius.
    PowertrainSimulation tire31;
    PowertrainSimulation tire35;
    for (PowertrainSimulation* sim : {&tire31, &tire35}) {
        sim->Config().engineDisplacementL = 5.735f;
        sim->Config().cylinderCount = 8;
        sim->Config().gearCount = 3;
        sim->Config().turboEnabled = false;
        sim->Config().fuelMetering = fairlady::FuelMeteringType::Carburetor;
        sim->Config().transferCaseRequired = true;
        sim->Config().gearRatios = {2.52f, 1.52f, 1.0f, 1.0f};
        sim->Config().finalDrive = 3.73f;
        sim->Config().lockupCapacityNm = 0.0f;
        sim->SetInstalled(ModuleType::TransferCase, true);
        InstallAndStart(*sim);
    }
    tire31.Config().tireNominalDiameterIn = 31.0f;
    tire31.Config().tireRadiusM = 31.0f * 0.0254f * 0.5f * 0.960f;
    tire31.Config().speedometerCalibrationRadiusM = tire31.Config().tireRadiusM;
    tire35.Config().tireNominalDiameterIn = 35.0f;
    tire35.Config().tireRadiusM = 35.0f * 0.0254f * 0.5f * 0.960f;
    tire35.Config().speedometerCalibrationRadiusM = tire31.Config().tireRadiusM;
    Step(tire31, 50.0f, 0.55f);
    Step(tire35, 50.0f, 0.55f);
    if (!(tire35.SpeedKmh() > tire35.IndicatedSpeedKmh() * 1.10f)) {
        Fail("35-inch tire does not create the expected unrecalibrated speedometer offset");
    }
    const float fixedOutputRpm = 1500.0f;
    const float stockRoadMps = (fixedOutputRpm / 60.0f / tire31.Config().finalDrive) *
        (2.0f * 3.14159265358979323846f * tire31.Config().tireRadiusM);
    const float largeRoadMps = (fixedOutputRpm / 60.0f / tire35.Config().finalDrive) *
        (2.0f * 3.14159265358979323846f * tire35.Config().tireRadiusM);
    if (!(largeRoadMps > stockRoadMps * 1.12f)) Fail("tire diameter is not part of shaft-to-road kinematics");

    // 16. Mechanical diesel injection leaves the intake unthrottled and never
    // calls the gasoline accelerator pump. Direct and IDI combustion remain
    // physically distinct source envelopes.
    PowertrainSimulation dieselNa;
    dieselNa.Config().idleRpm = 650.0f;
    dieselNa.Config().redlineRpm = 3600.0f;
    dieselNa.Config().engineDisplacementL = 6.2f;
    dieselNa.Config().cylinderCount = 8;
    dieselNa.Config().peakTorqueNm = 325.0f;
    dieselNa.Config().gearCount = 3;
    dieselNa.Config().turboEnabled = false;
    dieselNa.Config().fuelMetering = fairlady::FuelMeteringType::MechanicalDieselInjection;
    dieselNa.Config().combustionType = fairlady::EngineCombustionType::DieselIndirectInjection;
    dieselNa.Config().transferCaseRequired = true;
    dieselNa.Config().gearRatios = {2.52f, 1.52f, 1.0f, 1.0f};
    dieselNa.Config().finalDrive = 3.73f;
    dieselNa.Config().lockupCapacityNm = 0.0f;
    dieselNa.SetInstalled(ModuleType::TransferCase, true);
    InstallAndStart(dieselNa);
    Step(dieselNa, 12.0f, 0.35f);
    if (!(dieselNa.State().manifoldPressureBar > -0.08f)) Fail("mechanical diesel intake is incorrectly throttled into vacuum");
    if (dieselNa.State().acceleratorPumpFuelGps > 1.0e-6f) Fail("diesel path called a carburetor accelerator pump");

    AudioControlFrame dieselControl{};
    dieselControl.engineRunning = true;
    dieselControl.rpm = 1800.0f;
    dieselControl.combustionLoad = 0.65f;
    dieselControl.engineLoad = 0.65f;
    dieselControl.fuelFlowGps = 9.0f;
    dieselControl.airFlowGps = 260.0f;
    dieselControl.intakeTemperatureK = 310.0f;
    dieselControl.exhaustTemperatureK = 760.0f;
    dieselControl.cylinderCount = 6;
    AudioParameters directDiesel = Probe(WaveStage::CylinderSource);
    directDiesel.engine.waveform = fairlady::CylinderWaveform::DieselDirectPulse;
    directDiesel.engine.harmonicCount = 24;
    AudioParameters idiDiesel = directDiesel;
    idiDiesel.engine.waveform = fairlady::CylinderWaveform::DieselIndirectPulse;
    std::vector<float> directWave(8192 * 2), idiWave(8192 * 2);
    pathDsp.Reset();
    pathDsp.Generate(directWave.data(), 8192, dieselControl, directDiesel, nullptr);
    pathDsp.Reset();
    pathDsp.Generate(idiWave.data(), 8192, dieselControl, idiDiesel, nullptr);
    if (Difference(directWave, idiWave) < 1.0) Fail("direct and IDI diesel pressure sources are indistinguishable");

    // 17. The turbo flow path exposes distinct acoustic stages instead of one
    // white-noise signal whose volume is copied everywhere.
    AudioControlFrame flowControl{};
    flowControl.engineRunning = true;
    flowControl.rpm = 2200.0f;
    flowControl.combustionLoad = 0.78f;
    flowControl.engineLoad = 0.78f;
    flowControl.fuelFlowGps = 12.0f;
    flowControl.airFlowGps = 260.0f;
    flowControl.throttleAirFlowGps = 270.0f;
    flowControl.manifoldPressureBar = 0.62f;
    flowControl.compressorOutletPressureBar = 0.78f;
    flowControl.exhaustPressureBar = 0.95f;
    flowControl.intakeTemperatureK = 320.0f;
    flowControl.exhaustTemperatureK = 850.0f;
    flowControl.turboRpm = 98000.0f;
    flowControl.compressorCorrectedFlowKgS = 0.27f;
    flowControl.compressorFlowCoefficient = 0.070f;
    flowControl.compressorSurgeMargin = 1.0f;
    flowControl.compressorChokeMargin = 0.40f;
    flowControl.compressorTipSpeedMps = 421.0f;
    flowControl.compressorTipMach = 1.18f;
    flowControl.cylinderCount = 6;
    AudioParameters flowParams{};
    flowParams.turbo.compressorInducerDiameterM = 0.060f;
    flowParams.turbo.compressorExducerDiameterM = 0.082f;
    flowParams.turbo.chargePipeLengthM = 0.95f;
    flowParams.turbo.intercoolerVolumeM3 = 0.010f;
    const std::array<WaveStage, 5> flowStages{
        WaveStage::TurboInducer, WaveStage::TurboDiffuser, WaveStage::TurboVolute,
        WaveStage::TurboChargePipe, WaveStage::TurboIntercooler};
    std::array<std::vector<float>, 5> flowBuffers;
    for (std::size_t i = 0; i < flowStages.size(); ++i) {
        flowBuffers[i].assign(8192 * 2, 0.0f);
        AudioParameters probe = flowParams;
        probe.busEnabled.fill(false);
        probe.monitorSolo = true;
        probe.monitorStage = flowStages[i];
        probe.masterTrimDb = 0.0f;
        probe.outputReferenceAmplitude = 1.0f;
        pathDsp.Reset();
        pathDsp.Generate(flowBuffers[i].data(), 8192, flowControl, probe, nullptr);
        if (Energy(flowBuffers[i]) <= 1.0e-10) Fail("a turbo flow propagation stage is silent under loaded flow");
    }
    if (Difference(flowBuffers[0], flowBuffers[1]) < 0.1 ||
        Difference(flowBuffers[1], flowBuffers[2]) < 0.1 ||
        Difference(flowBuffers[2], flowBuffers[3]) < 0.1 ||
        Difference(flowBuffers[3], flowBuffers[4]) < 0.1) {
        Fail("turbo flow stages are copies of one generic noise track");
    }

    // 18. The two K10 diesel engine options run through the same mechanical
    // chain while retaining their different induction architectures.
    PowertrainSimulation sixBt;
    sixBt.Config().idleRpm = 750.0f;
    sixBt.Config().redlineRpm = 2800.0f;
    sixBt.Config().peakTorqueNm = 542.0f;
    sixBt.Config().torquePeakRpmFraction = 0.57f;
    sixBt.Config().engineDisplacementL = 5.9f;
    sixBt.Config().cylinderCount = 6;
    sixBt.Config().turboEnabled = true;
    sixBt.Config().combustionType = fairlady::EngineCombustionType::DieselDirectInjection;
    sixBt.Config().fuelMetering = fairlady::FuelMeteringType::MechanicalDieselInjection;
    sixBt.Config().gearCount = 3;
    sixBt.Config().gearRatios = {2.52f, 1.52f, 1.0f, 1.0f};
    sixBt.Config().finalDrive = 3.73f;
    sixBt.Config().transferCaseRequired = true;
    sixBt.Config().drivenWheelCount = 4;
    sixBt.Config().lockupCapacityNm = 0.0f;
    sixBt.Config().maximumFuelFlowGps = 15.5f;
    sixBt.Config().dieselFullLoadAfr = 18.0f;
    sixBt.Config().dieselCruiseAfr = 42.0f;
    sixBt.Config().dieselBoostFuelAuthority = 0.30f;
    sixBt.Config().turboMaximumRpm = 118000.0f;
    sixBt.Config().wastegateTargetBoostBar = 0.72f;
    sixBt.Config().turboCompressorMapMaxBoostBar = 0.86f;
    sixBt.Config().tireNominalDiameterIn = 35.0f;
    sixBt.Config().tireRadiusM = 35.0f * 0.0254f * 0.5f * 0.960f;
    sixBt.Config().speedometerCalibrationRadiusM = 31.0f * 0.0254f * 0.5f * 0.960f;
    sixBt.SetInstalled(ModuleType::TransferCase, true);
    InstallAndStart(sixBt);
    Step(sixBt, 45.0f, 0.72f);
    if (!FiniteState(sixBt.State())) Fail("6BT option produced a non-finite state");
    if (!(sixBt.State().manifoldPressureBar > 0.05f && sixBt.State().turboRpm > 20000.0f)) {
        Fail("6BT option does not build turbo airflow under load");
    }
    if (!(sixBt.SpeedKmh() > sixBt.IndicatedSpeedKmh() * 1.10f)) {
        Fail("6BT K10 35-inch tire does not preserve true/indicated speed separation");
    }

    PowertrainSimulation gm62;
    gm62.Config().idleRpm = 650.0f;
    gm62.Config().redlineRpm = 3600.0f;
    gm62.Config().peakTorqueNm = 325.0f;
    gm62.Config().engineDisplacementL = 6.2f;
    gm62.Config().cylinderCount = 8;
    gm62.Config().turboEnabled = false;
    gm62.Config().combustionType = fairlady::EngineCombustionType::DieselIndirectInjection;
    gm62.Config().fuelMetering = fairlady::FuelMeteringType::MechanicalDieselInjection;
    gm62.Config().gearCount = 3;
    gm62.Config().gearRatios = {2.52f, 1.52f, 1.0f, 1.0f};
    gm62.Config().finalDrive = 3.73f;
    gm62.Config().transferCaseRequired = true;
    gm62.Config().lockupCapacityNm = 0.0f;
    gm62.SetInstalled(ModuleType::TransferCase, true);
    InstallAndStart(gm62);
    Step(gm62, 25.0f, 0.55f);
    if (!FiniteState(gm62.State())) Fail("6.2 IDI option produced a non-finite state");
    if (gm62.State().turboRpm != 0.0f || gm62.State().compressorCorrectedFlowKgS != 0.0f) {
        Fail("naturally aspirated 6.2 IDI created a turbo state");
    }
    if (!(gm62.SpeedKmh() > 45.0f && gm62.State().combustionLoad > 0.45f)) {
        Fail("6.2 IDI rack/air normalization leaves the engine effectively inoperative");
    }

    // Post-propagation EQ/filter/tail controls must operate independently of
    // the physical source graph.
    AudioControlFrame mixerControl{};
    mixerControl.engineRunning = true;
    mixerControl.rpm = 2600.0f;
    mixerControl.throttle = 0.58f;
    mixerControl.combustionLoad = 0.72f;
    mixerControl.engineLoad = 0.70f;
    mixerControl.engineTorqueNm = 250.0f;
    mixerControl.netCrankTorqueNm = 210.0f;
    mixerControl.fuelFlowGps = 7.8f;
    mixerControl.airFlowGps = 112.0f;
    mixerControl.throttleAirFlowGps = 116.0f;
    mixerControl.manifoldPressureBar = 0.22f;
    mixerControl.exhaustPressureBar = 0.34f;
    mixerControl.intakeTemperatureK = 315.0f;
    mixerControl.exhaustTemperatureK = 790.0f;
    mixerControl.turboRpm = 82000.0f;
    mixerControl.speedMps = 24.0f;
    mixerControl.gear = 3;
    mixerControl.cylinderCount = 6;
    AudioParameters neutralMixer{};
    neutralMixer.masterTrimDb = 0.0f;
    neutralMixer.outputReferenceAmplitude = 0.02f;
    AudioParameters shapedMixer = neutralMixer;
    shapedMixer.busMixer[static_cast<std::size_t>(AudioBus::Tailpipe)].eqGainDb[4] = 12.0f;
    shapedMixer.busMixer[static_cast<std::size_t>(AudioBus::Tailpipe)].highPassHz = 140.0f;
    shapedMixer.masterMixer.lowPassHz = 6500.0f;
    shapedMixer.busMixer[static_cast<std::size_t>(AudioBus::Tailpipe)].tailDamping = 0.75f;
    std::vector<float> neutralAudio(4096 * 2), shapedAudio(4096 * 2);
    ProceduralAudioDSP neutralDsp(48000.0f), shapedDsp(48000.0f);
    neutralDsp.Generate(neutralAudio.data(), 4096, mixerControl, neutralMixer);
    shapedDsp.Generate(shapedAudio.data(), 4096, mixerControl, shapedMixer);
    if (Difference(neutralAudio, shapedAudio) < 0.05) {
        Fail("7-band EQ, HPF/LPF and tail damping do not affect the selected mixer path");
    }

    // 19. Persistent references are component-isolated. Saving an exhaust
    // reference cannot rewrite the already-approved cylinder source.
    const auto libraryRoot = std::filesystem::temp_directory_path() / "Fairlady_v010_reference_smoke";
    std::error_code libraryError;
    std::filesystem::remove_all(libraryRoot, libraryError);
    UserLibrary library;
    if (!library.Initialize(libraryRoot)) Fail("persistent user library could not initialize");
    AudioParameters engineReference{};
    engineReference.engine.harmonicAmplitude[0] = 0.913f;
    engineReference.engine.harmonicPhaseDegrees[3] = 47.0f;
    if (!library.SaveComponent(L"TEST_VEHICLE", ReferenceComponent::EngineSource, engineReference)) {
        Fail("engine source reference could not be sealed");
    }
    AudioParameters exhaustReference{};
    exhaustReference.exhaust.chamber1LengthM = 0.731f;
    exhaustReference.exhaust.chamber2Absorption = 0.684f;
    if (!library.SaveComponent(L"TEST_VEHICLE", ReferenceComponent::Exhaust, exhaustReference)) {
        Fail("exhaust reference could not be sealed");
    }
    AudioParameters mixerReference{};
    mixerReference.busMixer[static_cast<std::size_t>(AudioBus::TurboHousing)].eqGainDb[5] = -7.5f;
    mixerReference.busMixer[static_cast<std::size_t>(AudioBus::TurboHousing)].tailDamping = 0.61f;
    mixerReference.masterMixer.highPassHz = 48.0f;
    mixerReference.masterMixer.lowPassHz = 11800.0f;
    if (!library.SaveComponent(L"TEST_VEHICLE", ReferenceComponent::Mixer, mixerReference)) {
        Fail("mixer reference could not be sealed");
    }
    AudioParameters restored{};
    const auto untouchedIntake = restored.intake.runnerLengthM;
    if (!library.ApplyDefaults(L"TEST_VEHICLE", restored)) Fail("persistent references were not restored");
    if (std::abs(restored.engine.harmonicAmplitude[0] - 0.913f) > 1.0e-6f ||
        std::abs(restored.engine.harmonicPhaseDegrees[3] - 47.0f) > 1.0e-6f) {
        Fail("saving the exhaust damaged the sealed engine source");
    }
    if (std::abs(restored.exhaust.chamber1LengthM - 0.731f) > 1.0e-6f ||
        std::abs(restored.exhaust.chamber2Absorption - 0.684f) > 1.0e-6f) {
        Fail("exhaust reference was not restored independently");
    }
    if (std::abs(restored.intake.runnerLengthM - untouchedIntake) > 1.0e-6f) {
        Fail("an unrelated intake was modified by component references");
    }
    const auto& restoredTurboMix = restored.busMixer[static_cast<std::size_t>(AudioBus::TurboHousing)];
    if (std::abs(restoredTurboMix.eqGainDb[5] + 7.5f) > 1.0e-6f ||
        std::abs(restoredTurboMix.tailDamping - 0.61f) > 1.0e-6f ||
        std::abs(restored.masterMixer.highPassHz - 48.0f) > 1.0e-6f ||
        std::abs(restored.masterMixer.lowPassHz - 11800.0f) > 1.0e-6f) {
        Fail("post-propagation mixer controls were not restored");
    }
    std::filesystem::remove_all(libraryRoot, libraryError);

    std::cout << "PASS"
              << " heavy_kmh=" << heavy.SpeedKmh()
              << " light_kmh=" << light.SpeedKmh()
              << " locked_slip=" << lockedSlip
              << " terminal_kmh=" << terminal.SpeedKmh()
              << " terminal_rpm=" << ts.rpm
              << " boost_bar=" << ts.manifoldPressureBar
              << " turbo_rpm=" << ts.turboRpm
              << " turbo_power_error_W=" << turboPowerError
              << " harmonic_diff=" << harmonicDifference
              << " phase_diff=" << phaseDifference
              << " tail_diff=" << tailDifference
              << "\n";
    return 0;
}
