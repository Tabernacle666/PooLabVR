#include "PowertrainSimulation.h"

#include <algorithm>
#include <cmath>

namespace fairlady {
namespace {
constexpr float kPi = 3.14159265358979323846f;
constexpr float kTwoPi = 2.0f * kPi;
constexpr float kGravity = 9.80665f;
constexpr float kAirDensity = 1.225f;
constexpr float kCpAir = 1005.0f;
constexpr float kGammaAir = 1.4f;
constexpr float kAmbientTemperatureK = 298.0f;
constexpr float kAirGasConstant = 287.05f;
constexpr float kGasolineStoichAfr = 14.7f;

float Clamp01(float v) {
    return std::clamp(v, 0.0f, 1.0f);
}

float MoveToward(float current, float target, float maxDelta) {
    if (current < target) return std::min(current + maxDelta, target);
    return std::max(current - maxDelta, target);
}

float ExpApproach(float current, float target, float responseHz, float dt) {
    const float a = 1.0f - std::exp(-std::max(0.0f, responseHz) * dt);
    return current + (target - current) * a;
}

float SmoothStep01(float x) {
    x = Clamp01(x);
    return x * x * (3.0f - 2.0f * x);
}

float CrossSection(float diameterM) {
    const float radius = std::max(0.0005f, diameterM) * 0.5f;
    return kPi * radius * radius;
}

float ButterflyOpenFraction(float angleDegrees, float closedDegrees, float openDegrees) {
    const float lo = std::clamp(closedDegrees, 0.0f, 80.0f);
    const float hi = std::clamp(openDegrees, lo + 1.0f, 90.0f);
    const float a = std::clamp(angleDegrees, lo, hi) * kPi / 180.0f;
    const float s0 = std::sin(lo * kPi / 180.0f);
    const float s1 = std::sin(hi * kPi / 180.0f);
    return std::clamp((std::sin(a) - s0) / std::max(0.001f, s1 - s0), 0.0f, 1.0f);
}

float OrificeMassFlowKgS(float upstreamPressurePa, float downstreamPressurePa,
                         float upstreamTemperatureK, float areaM2, float dischargeCoefficient) {
    if (areaM2 <= 0.0f || upstreamPressurePa <= downstreamPressurePa) return 0.0f;
    const float density = upstreamPressurePa / (kAirGasConstant * std::max(220.0f, upstreamTemperatureK));
    const float deltaP = std::max(0.0f, upstreamPressurePa - downstreamPressurePa);
    return std::clamp(dischargeCoefficient, 0.05f, 1.0f) * areaM2 *
           std::sqrt(std::max(0.0f, 2.0f * density * deltaP));
}

float MixtureEfficiency(float afr) {
    if (!std::isfinite(afr) || afr <= 0.0f) return 0.0f;
    if (afr < 9.0f) return std::clamp((afr - 6.0f) / 3.0f, 0.0f, 1.0f);
    if (afr <= 15.2f) return 1.0f;
    if (afr >= 20.0f) return 0.0f;
    return std::clamp((20.0f - afr) / 4.8f, 0.0f, 1.0f);
}
}

PowertrainSimulation::PowertrainSimulation() {
    Reset();
}

void PowertrainSimulation::Reset() {
    installed_.fill(false);
    installed_[static_cast<std::size_t>(ModuleType::Driver)] = true;
    installed_[static_cast<std::size_t>(ModuleType::TorqueConverter)] = true;
    installed_[static_cast<std::size_t>(ModuleType::Transmission)] = true;
    installed_[static_cast<std::size_t>(ModuleType::TransferCase)] = false;
    installed_[static_cast<std::size_t>(ModuleType::PropShaft)] = true;
    installed_[static_cast<std::size_t>(ModuleType::RearDifferential)] = true;
    installed_[static_cast<std::size_t>(ModuleType::WheelLeft)] = true;
    installed_[static_cast<std::size_t>(ModuleType::WheelRight)] = true;
    state_ = {};
    state_.engineTemperatureC = 22.0f;
    state_.manifoldPressureBar = -0.65f;
    state_.compressorOutletPressureBar = 0.0f;
    state_.intakeTemperatureK = 298.0f;
    state_.exhaustTemperatureK = 295.0f;
    const float initialAbsolutePressurePa = std::max(0.20f, config_.ambientPressureBar - 0.65f) * 100000.0f;
    state_.manifoldAirMassKg = initialAbsolutePressurePa *
        std::max(0.0005f, config_.intakeManifoldVolumeM3) /
        (kAirGasConstant * state_.intakeTemperatureK);
    state_.acceleratorPumpReservoirCc = std::max(0.0f, config_.acceleratorPumpCapacityCc);
    state_.previousThrottle = 0.0f;
    state_.idleAirValveOpening = 1.0f;
    state_.decelFuelCutActive = false;
    state_.effectiveMassKg = config_.vehicleMassKg;
    state_.indicatedSpeedMps = 0.0f;
}

void PowertrainSimulation::SetInstalled(ModuleType type, bool installed) {
    installed_[static_cast<std::size_t>(type)] = installed;
    if (type == ModuleType::Engine && !installed) StopEngine();
    if (!HasCompleteDrivetrain()) {
        state_.gear = 0;
        state_.pendingGear = 0;
        state_.converterCoupled = false;
        state_.converterLocked = false;
        state_.lockupCommand = 0.0f;
    }
}

bool PowertrainSimulation::IsInstalled(ModuleType type) const {
    return installed_[static_cast<std::size_t>(type)];
}

bool PowertrainSimulation::HasCompleteDrivetrain() const {
    return IsInstalled(ModuleType::Engine) &&
           IsInstalled(ModuleType::TorqueConverter) &&
           IsInstalled(ModuleType::Transmission) &&
           (!config_.transferCaseRequired || IsInstalled(ModuleType::TransferCase)) &&
           IsInstalled(ModuleType::PropShaft) &&
           IsInstalled(ModuleType::RearDifferential) &&
           IsInstalled(ModuleType::WheelLeft) &&
           IsInstalled(ModuleType::WheelRight);
}

bool PowertrainSimulation::CanStart() const {
    return IsInstalled(ModuleType::Engine);
}

void PowertrainSimulation::StartEngine() {
    if (!CanStart() || state_.engineRunning) return;
    state_.starterActive = true;
    state_.engineRunning = true;
    state_.rpm = std::max(state_.rpm, 180.0f);
}

void PowertrainSimulation::StopEngine() {
    state_.engineRunning = false;
    state_.starterActive = false;
    state_.gear = 0;
    state_.pendingGear = 0;
    state_.shifting = false;
    state_.converterCoupled = false;
    state_.converterLocked = false;
    state_.lockupCommand = 0.0f;
    state_.kickdownDemandTime = 0.0f;
    state_.kickdownStage = 0;
    state_.kickdownArmed = true;
    state_.kickdownSwitchActive = false;
}

void PowertrainSimulation::SetControls(float throttle, float brake) {
    state_.throttle = Clamp01(throttle);
    state_.brake = Clamp01(brake);
}

float PowertrainSimulation::TorqueAtRpm(float rpm) const {
    if(curveRpm_.back()>0){
        const auto& r=curveRpm_;const auto& t=curveNm_;
        if(rpm<=r.front())return t.front();
        for(int i=1;i<10;i++)if(rpm<=r[i])return std::lerp(t[i-1],t[i],(rpm-r[i-1])/(r[i]-r[i-1]));
        return t.back();
    }
    const float x = std::clamp(rpm, 0.0f, config_.redlineRpm) / config_.redlineRpm;
    const float peakFraction = std::clamp(config_.torquePeakRpmFraction, 0.25f, 0.82f);
    const float width = config_.combustionType == EngineCombustionType::SparkIgnition ? 0.33f : 0.29f;
    const float broadPeak = std::exp(-std::pow((x - peakFraction) / width, 2.0f));
    const float lowReference = config_.combustionType == EngineCombustionType::SparkIgnition ? 1300.0f : 900.0f;
    const float lowEnd = std::clamp(rpm / lowReference, 0.20f, 1.0f);
    const float highStart = config_.julyPowertrain ? 5200.0f : config_.redlineRpm * (config_.combustionType == EngineCombustionType::SparkIgnition ? 0.80f : 0.76f);
    // 0.6.0-r2 uses a fixed 5200..6700 rpm torque falloff.
    const float highSpan = config_.julyPowertrain ? 1500.0f : std::max(450.0f, config_.redlineRpm - highStart);
    const float highFalloff = 1.0f - 0.34f * std::pow(std::max(0.0f, (rpm - highStart) / highSpan), 1.4f);
    return config_.peakTorqueNm * (0.56f + 0.44f * broadPeak) * lowEnd * std::max(0.45f, highFalloff);
}

float PowertrainSimulation::PowerAtRpmKw(float rpm) const {
    return TorqueAtRpm(rpm) * rpm * kTwoPi / 60.0f / 1000.0f;
}

float PowertrainSimulation::PredictedRpmForGear(int gear) const {
    if (gear < 1 || gear > std::clamp(config_.gearCount, 1, 4)) return 0.0f;
    const float wheelRps = state_.speedMps / (kTwoPi * std::max(0.05f, config_.tireRadiusM));
    const float transferRatio = config_.transferCaseRequired ? std::max(0.1f, config_.transferCaseHighRatio) : 1.0f;
    return wheelRps * 60.0f * config_.gearRatios[static_cast<std::size_t>(gear - 1)] *
           config_.finalDrive * transferRatio;
}

float PowertrainSimulation::AvailableWheelForceForGear(int gear) const {
    if (gear < 1 || gear > std::clamp(config_.gearCount, 1, 4) || config_.tireRadiusM <= 0.01f) return 0.0f;
    const float predicted = std::clamp(PredictedRpmForGear(gear), config_.idleRpm, config_.redlineRpm);
    const float torque = TorqueAtRpm(predicted) * std::clamp(state_.combustionLoad, 0.08f, 1.0f);
    const float transferRatio = config_.transferCaseRequired ? std::max(0.1f, config_.transferCaseHighRatio) : 1.0f;
    const float ratio = config_.gearRatios[static_cast<std::size_t>(gear - 1)] * config_.finalDrive * transferRatio;
    return torque * ratio * config_.drivelineEfficiency / config_.tireRadiusM;
}

void PowertrainSimulation::BeginShift(int targetGear) {
    if (targetGear < 1 || targetGear > std::clamp(config_.gearCount, 1, 4) || targetGear == state_.gear || state_.shifting) return;
    state_.pendingGear = targetGear;
    const bool downshift = targetGear < state_.gear;
    state_.shiftDuration = downshift ? 0.68f : 0.56f;
    state_.shiftTimer = state_.shiftDuration;
    state_.shifting = true;
    state_.converterLocked = false;
    state_.lockupCommand = 0.0f;
    state_.kickdownCooldown = downshift ? 1.45f : 0.72f;
    state_.kickdownDemandTime = 0.0f;
    state_.upshiftDemandTime = 0.0f;
    state_.downshiftDemandTime = 0.0f;
}

void PowertrainSimulation::UpdateShift(float dtSeconds) {
    if (!state_.shifting) {
        state_.shiftTorqueFactor = 1.0f;
        state_.gearTime += dtSeconds;
        return;
    }

    state_.shiftTimer = std::max(0.0f, state_.shiftTimer - dtSeconds);
    const float progress = 1.0f - state_.shiftTimer / std::max(0.01f, state_.shiftDuration);
    const float valley = std::abs(progress * 2.0f - 1.0f);
    state_.shiftTorqueFactor = 0.22f + 0.78f * SmoothStep01(valley);

    // Swap the ratio after clutch torque has been mostly removed, not at the end of the pause.
    if (progress >= 0.56f && state_.pendingGear > 0 && state_.gear != state_.pendingGear) {
        state_.gear = state_.pendingGear;
        state_.gearTime = 0.0f;
    }

    if (state_.shiftTimer <= 0.0f) {
        state_.gear = state_.pendingGear;
        state_.pendingGear = 0;
        state_.shifting = false;
        state_.shiftTorqueFactor = 1.0f;
        state_.gearTime = 0.0f;
    }
}

// Original 0.6.0-r2 shift map and air/fuel/turbo simulation. Both feed
// the sound through the actual shaft speeds and combustion load.
void PowertrainSimulation::UpdateTransmissionLogic06(float dtSeconds) {
    state_.kickdownCooldown = std::max(0.0f, state_.kickdownCooldown - dtSeconds);

    if (state_.throttle < 0.36f) {
        state_.kickdownRearmTime += dtSeconds;
        if (state_.kickdownRearmTime >= 0.42f) {
            state_.kickdownArmed = true;
            state_.kickdownStage = 0;
        }
    } else {
        state_.kickdownRearmTime = 0.0f;
    }

    if (!HasCompleteDrivetrain() || !state_.engineRunning || state_.rpm <= config_.converterCouplingRpm) {
        state_.gear = 0;
        state_.kickdownDemandTime = 0.0f;
        state_.upshiftDemandTime = 0.0f;
        return;
    }
    if (state_.gear == 0 && !state_.shifting) {
        state_.gear = 1;
        state_.gearTime = 0.0f;
        state_.kickdownCooldown = 0.65f;
        return;
    }
    if (state_.shifting) return;

    const float t = state_.throttle;
    const float speedKmh = SpeedKmh();

    // Deliberate kickdown: one request per throttle press, then rearm below 36%.
    const bool kickdownRequest = t > 0.62f && speedKmh > 18.0f;
    state_.kickdownDemandTime = kickdownRequest ? state_.kickdownDemandTime + dtSeconds : 0.0f;
    if (state_.kickdownArmed && state_.kickdownCooldown <= 0.0f && state_.kickdownDemandTime >= 0.24f) {
        int target = state_.gear;
        if (t > 0.94f && state_.gear >= 3 && PredictedRpmForGear(2) < config_.redlineRpm * 0.95f) {
            target = 2;
            state_.kickdownStage = 2;
        } else if (state_.gear == std::clamp(config_.gearCount, 1, 4) && state_.gear > 2 &&
                   PredictedRpmForGear(state_.gear - 1) < config_.redlineRpm * 0.93f) {
            target = state_.gear - 1;
            state_.kickdownStage = 1;
        } else if (t > 0.90f && state_.gear == 3 && PredictedRpmForGear(2) < config_.redlineRpm * 0.93f) {
            target = 2;
            state_.kickdownStage = 2;
        }
        if (target != state_.gear) {
            state_.kickdownArmed = false;
            BeginShift(target);
            return;
        }
        // A high-throttle launch is not a deferred kickdown request. Consume the latch now
        // so the box does not upshift to third and immediately fall back to second.
        if (state_.gear < 3) {
            state_.kickdownArmed = false;
            state_.kickdownDemandTime = 0.0f;
        }
    }

    if (state_.gearTime < config_.minimumGearHoldSeconds) return;

    // Upshift speed maps are load-aware and require a sustained decision.
    if (state_.gear >= 1 && state_.gear < std::clamp(config_.gearCount, 1, 4)) {
        const std::size_t index = static_cast<std::size_t>(state_.gear - 1);
        const float mapBlend = std::pow(t, 2.15f);
        const float targetSpeed = config_.upshiftLowKmh[index] +
                                  (config_.upshiftHighKmh[index] - config_.upshiftLowKmh[index]) * mapBlend;
        const int nextGear = state_.gear + 1;
        const float predicted = PredictedRpmForGear(nextGear);
        const float nextForce = AvailableWheelForceForGear(nextGear);
        const float required = state_.roadLoadForceN + 120.0f;
        const bool forceMargin = nextForce > required || t < 0.28f;
        const bool request = speedKmh > targetSpeed && predicted > 1050.0f && forceMargin;
        state_.upshiftDemandTime = request ? state_.upshiftDemandTime + dtSeconds : 0.0f;
        const float dwell = t < 0.35f ? 0.52f : 0.30f;
        if (state_.upshiftDemandTime >= dwell) {
            BeginShift(nextGear);
            return;
        }
    }

    // Normal load downshift with wide hysteresis, distinct from kickdown.
    if (state_.gear > 1 && state_.kickdownCooldown <= 0.0f) {
        const std::array<float, 4> baseDown{0.0f, 13.0f, 27.0f, 46.0f};
        const float threshold = baseDown[static_cast<std::size_t>(state_.gear - 1)] + t * 13.0f;
        const bool lugging = state_.rpm < 1080.0f && t > 0.22f;
        const bool request = speedKmh < threshold || lugging;
        state_.downshiftDemandTime = request ? state_.downshiftDemandTime + dtSeconds : 0.0f;
        if (state_.downshiftDemandTime >= 0.44f && PredictedRpmForGear(state_.gear - 1) < config_.redlineRpm * 0.92f) {
            BeginShift(state_.gear - 1);
        }
    }
}

void PowertrainSimulation::UpdateGasPath06(float dtSeconds) {
    const float maxTurboRpm = std::max(10000.0f, config_.turboMaximumRpm);
    const float inertia = std::max(1.0e-7f, config_.turboShaftInertiaKgM2);
    float turboOmega = std::max(0.0f, state_.turboRpm) * kTwoPi / 60.0f;

    if (!state_.engineRunning) {
        state_.fuelDemand = ExpApproach(state_.fuelDemand, 0.0f, 8.0f, dtSeconds);
        state_.fuelFlowGps = ExpApproach(state_.fuelFlowGps, 0.0f, 8.0f, dtSeconds);
        state_.airFlowGps = ExpApproach(state_.airFlowGps, 0.0f, 5.0f, dtSeconds);
        state_.wastegateOpen = ExpApproach(state_.wastegateOpen, 1.0f, 6.0f, dtSeconds);

        state_.turbinePowerW = 0.0f;
        state_.compressorPowerW = 0.0f;
        state_.turboBearingPowerW = config_.turboBearingLossWatts +
            config_.turboBearingLossCoeff * turboOmega * turboOmega;
        const float bearingTorque = state_.turboBearingPowerW / std::max(220.0f, turboOmega);
        state_.turboAngularAccelerationRadS2 = -bearingTorque / inertia;
        turboOmega = std::max(0.0f, turboOmega + state_.turboAngularAccelerationRadS2 * dtSeconds);
        state_.turboRpm = turboOmega * 60.0f / kTwoPi;
        state_.turboSpool = std::clamp(state_.turboRpm / maxTurboRpm, 0.0f, 1.0f);
        state_.compressorPressureRatio = 1.0f;

        state_.manifoldPressureBar = ExpApproach(state_.manifoldPressureBar, -0.65f, 4.0f, dtSeconds);
        state_.exhaustPressureBar = ExpApproach(state_.exhaustPressureBar, 0.0f, 4.0f, dtSeconds);
        state_.intakeTemperatureK = ExpApproach(state_.intakeTemperatureK, kAmbientTemperatureK, 1.5f, dtSeconds);
        state_.exhaustTemperatureK = ExpApproach(state_.exhaustTemperatureK, 295.0f, 1.2f, dtSeconds);
        state_.combustionLoad = 0.0f;
        return;
    }

    const float idleFuel = std::clamp((config_.idleRpm + 90.0f - state_.rpm) / 520.0f, 0.0f, 0.19f);
    const float requestedFuel = std::clamp(state_.throttle + idleFuel, 0.0f, 1.0f);
    state_.fuelDemand = ExpApproach(state_.fuelDemand, requestedFuel,
                                    requestedFuel > state_.fuelDemand ? 11.0f : 6.0f, dtSeconds);

    const float rpmNorm = std::clamp(state_.rpm / config_.redlineRpm, 0.0f, 1.0f);
    const float speedNorm = std::clamp(state_.turboRpm / maxTurboRpm, 0.0f, 1.05f);

    if (!config_.turboEnabled) {
        state_.turboRpm = 0.0f;
        state_.turboSpool = 0.0f;
        state_.turboAngularAccelerationRadS2 = 0.0f;
        state_.turbinePowerW = 0.0f;
        state_.compressorPowerW = 0.0f;
        state_.turboBearingPowerW = 0.0f;
        state_.wastegateOpen = 1.0f;
        const float vacuumBar = -0.68f * std::pow(std::clamp(1.0f - state_.fuelDemand, 0.0f, 1.0f), 1.35f);
        state_.manifoldPressureBar = ExpApproach(state_.manifoldPressureBar, vacuumBar, 5.2f, dtSeconds);
        state_.compressorPressureRatio = 1.0f;
    }

    // Fuel is the driver's direct demand. The command is scaled by the amount of
    // charge this displacement can consume at the current RPM and at the configured
    // compressor-map ceiling. It is never translated directly into RPM or torque.
    // Air remains a separate constrained result and therefore can temporarily limit
    // how much of the demanded fuel is actually burned.
    const float sweptVolumeM3PerSecond = config_.engineDisplacementL * 0.001f *
        std::max(0.0f, state_.rpm) / 120.0f * std::clamp(config_.volumetricEfficiency, 0.35f, 1.25f);
    const float potentialPressureRatio = config_.turboEnabled
        ? 1.0f + std::max(0.0f, config_.turboCompressorMapMaxBoostBar)
        : 1.0f;
    const float potentialAirGps = sweptVolumeM3PerSecond * kAirDensity * potentialPressureRatio * 1000.0f;
    const float potentialFuelGps = std::min(config_.maximumFuelFlowGps,
        potentialAirGps / 14.7f);
    const float idleFuelGps = 0.20f + idleFuel * 0.72f;
    const float pedalFuelFraction = std::pow(std::clamp(state_.fuelDemand, 0.0f, 1.0f), 1.80f);
    const float fuelTargetGps = idleFuelGps + pedalFuelFraction * potentialFuelGps;
    state_.fuelFlowGps = ExpApproach(state_.fuelFlowGps, fuelTargetGps,
                                    fuelTargetGps > state_.fuelFlowGps ? 10.0f : 6.0f, dtSeconds);

    const float compressorFlowWindow = std::clamp(0.42f + 0.58f * rpmNorm, 0.30f, 1.0f);
    const float availableBoostBar = (config_.turboEnabled ? config_.turboCompressorMapMaxBoostBar : 0.0f) *
        std::pow(std::clamp(speedNorm, 0.0f, 1.0f), 2.10f) *
        (0.85f + 0.15f * compressorFlowWindow);
    const float boostDemand = (config_.turboEnabled ? config_.wastegateTargetBoostBar : 0.0f) *
        std::clamp((state_.fuelDemand - 0.18f) / 0.82f, 0.0f, 1.0f);
    const float vacuumBar = -0.68f * std::pow(std::clamp(1.0f - state_.fuelDemand, 0.0f, 1.0f), 1.35f);
    const float compressorManifoldTarget = availableBoostBar *
        std::clamp(0.18f + 0.82f * state_.fuelDemand, 0.0f, 1.0f);
    const float manifoldTarget = !config_.turboEnabled ? vacuumBar :
        (state_.fuelDemand < 0.24f ? vacuumBar : std::max(vacuumBar, compressorManifoldTarget));
    state_.manifoldPressureBar = ExpApproach(state_.manifoldPressureBar, manifoldTarget, 5.2f, dtSeconds);
    state_.compressorPressureRatio = 1.0f + std::max(0.0f, state_.manifoldPressureBar);

    const float intakeDensity = kAirDensity * state_.compressorPressureRatio *
        (kAmbientTemperatureK / std::max(220.0f, state_.intakeTemperatureK));
    const float maximumAirGps = sweptVolumeM3PerSecond * intakeDensity * 1000.0f;
    const float requestedAirGps = state_.fuelFlowGps * 14.7f;
    const float idleAirGps = 4.2f + 0.0026f * state_.rpm;
    const float airTargetGps = std::max(idleAirGps, std::min(requestedAirGps, maximumAirGps));
    state_.airFlowGps = ExpApproach(state_.airFlowGps, airTargetGps,
                                    airTargetGps > state_.airFlowGps ? 8.0f : 5.0f, dtSeconds);

    const float burnableFuelGps = std::min(state_.fuelFlowGps, state_.airFlowGps / 14.7f);
    // Load is referenced to the fuel that the air currently trapped by the engine
    // could support, not to an arbitrary global injector number. This closes the
    // low-RPM load loop and lets vehicle mass be felt at the crankshaft.
    const float fullLoadFuelAtOperatingPoint = std::max(0.20f, maximumAirGps / 14.7f);
    state_.combustionLoad = std::clamp(burnableFuelGps / fullLoadFuelAtOperatingPoint, 0.0f, 1.0f);

    const float compressorHeatingK = std::max(0.0f, state_.manifoldPressureBar) * 72.0f;
    const float intakeTargetK = kAmbientTemperatureK + compressorHeatingK * 0.42f;
    const float exhaustTargetK = 410.0f + 500.0f * state_.combustionLoad +
                                 115.0f * rpmNorm * std::clamp(state_.engineLoad, 0.0f, 1.2f);
    state_.intakeTemperatureK = ExpApproach(state_.intakeTemperatureK, intakeTargetK, 2.8f, dtSeconds);
    state_.exhaustTemperatureK = ExpApproach(state_.exhaustTemperatureK, exhaustTargetK, 2.2f, dtSeconds);

    const float exhaustMassKgS = std::max(0.0f, state_.airFlowGps + burnableFuelGps) * 0.001f;
    const float flowNorm = std::clamp(exhaustMassKgS / 0.27f, 0.0f, 1.6f);
    const float exhaustPressureTarget = 0.03f + flowNorm *
        (0.36f + 0.78f * (1.0f - state_.wastegateOpen));
    state_.exhaustPressureBar = ExpApproach(state_.exhaustPressureBar, exhaustPressureTarget, 6.0f, dtSeconds);

    if (!config_.turboEnabled) {
        state_.turboRpm = 0.0f;
        state_.turboSpool = 0.0f;
        state_.turboAngularAccelerationRadS2 = 0.0f;
        state_.turbinePowerW = 0.0f;
        state_.compressorPowerW = 0.0f;
        state_.turboBearingPowerW = 0.0f;
        state_.wastegateOpen = 1.0f;
        return;
    }

    const float turbinePressureRatio = 1.0f + std::max(0.0f, state_.exhaustPressureBar);
    const float turbineTemperatureDropFactor = 1.0f - std::pow(1.0f / turbinePressureRatio,
        (kGammaAir - 1.0f) / kGammaAir);
    const float turbineSpecificWork = kCpAir * state_.exhaustTemperatureK *
        turbineTemperatureDropFactor * std::clamp(config_.turboTurbineEfficiency, 0.05f, 0.90f);
    const float turbineCapture = 0.16f + 0.84f * std::sqrt(std::clamp(speedNorm, 0.0f, 1.0f));
    const float rawTurbinePowerW = exhaustMassKgS * turbineSpecificWork * turbineCapture;

    const float airMassKgS = std::max(0.0f, state_.airFlowGps) * 0.001f;
    const float compressorTemperatureRise = kAmbientTemperatureK *
        (std::pow(std::max(1.0f, state_.compressorPressureRatio),
                  (kGammaAir - 1.0f) / kGammaAir) - 1.0f);
    state_.compressorPowerW = airMassKgS * kCpAir * compressorTemperatureRise /
        std::clamp(config_.turboCompressorEfficiency, 0.05f, 0.90f);
    state_.turboBearingPowerW = config_.turboBearingLossWatts +
        config_.turboBearingLossCoeff * turboOmega * turboOmega;

    // The wastegate controller asks for the turbine power needed to reach and
    // then hold the shaft speed that corresponds to the requested boost. This
    // gives the turbo a genuine equilibrium instead of letting a normalized
    // spool variable crawl forever toward a hard limit.
    const float mapFactor = config_.turboCompressorMapMaxBoostBar *
        (0.85f + 0.15f * compressorFlowWindow);
    const float desiredSpeedNorm = mapFactor > 0.001f
        ? std::pow(std::clamp(boostDemand / mapFactor, 0.0f, 1.0f), 1.0f / 2.10f)
        : 0.0f;
    const float desiredOmega = desiredSpeedNorm * maxTurboRpm * kTwoPi / 60.0f;
    const float desiredAngularAcceleration = std::clamp((desiredOmega - turboOmega) * 2.0f,
                                                        -3500.0f, 3500.0f);
    const float desiredNetPowerW = desiredAngularAcceleration * inertia * std::max(650.0f, turboOmega);
    const float requiredTurbinePowerW = std::max(0.0f, state_.compressorPowerW +
        state_.turboBearingPowerW + desiredNetPowerW);
    const float requiredFraction = rawTurbinePowerW > 1.0f
        ? std::clamp(requiredTurbinePowerW / rawTurbinePowerW, 0.0f, 1.0f)
        : 1.0f;
    const float wastegateTarget = std::clamp((1.0f - requiredFraction) / 0.90f, 0.0f, 1.0f);
    state_.wastegateOpen = ExpApproach(state_.wastegateOpen, wastegateTarget,
                                      config_.wastegateResponseHz, dtSeconds);
    state_.turbinePowerW = rawTurbinePowerW * (1.0f - 0.90f * state_.wastegateOpen);

    const float netTurboPowerW = state_.turbinePowerW - state_.compressorPowerW - state_.turboBearingPowerW;
    const float shaftTorqueNm = netTurboPowerW / std::max(650.0f, turboOmega);
    state_.turboAngularAccelerationRadS2 = std::clamp(shaftTorqueNm / inertia, -7000.0f, 7000.0f);
    turboOmega = std::max(0.0f, turboOmega + state_.turboAngularAccelerationRadS2 * dtSeconds);
    const float maxOmega = maxTurboRpm * kTwoPi / 60.0f;
    turboOmega = std::min(turboOmega, maxOmega);
    state_.turboRpm = turboOmega * 60.0f / kTwoPi;
    state_.turboSpool = std::clamp(state_.turboRpm / maxTurboRpm, 0.0f, 1.0f);
}

void PowertrainSimulation::UpdateTransmissionLogic(float dtSeconds) {
    state_.kickdownCooldown = std::max(0.0f, state_.kickdownCooldown - dtSeconds);

    const float releasePedal = std::clamp(config_.kickdownReleasePedal, 0.0f,
                                          std::clamp(config_.kickdownActivationPedal - 0.01f, 0.0f, 0.99f));
    if (state_.throttle <= releasePedal) {
        state_.kickdownRearmTime += dtSeconds;
        if (state_.kickdownRearmTime >= 0.20f) {
            state_.kickdownArmed = true;
            state_.kickdownStage = 0;
            state_.kickdownSwitchActive = false;
        }
    } else {
        state_.kickdownRearmTime = 0.0f;
    }

    if (!HasCompleteDrivetrain() || !state_.engineRunning || state_.rpm <= config_.converterCouplingRpm) {
        state_.gear = 0;
        state_.kickdownDemandTime = 0.0f;
        state_.upshiftDemandTime = 0.0f;
        return;
    }
    if (state_.gear == 0 && !state_.shifting) {
        state_.gear = 1;
        state_.gearTime = 0.0f;
        state_.kickdownCooldown = 0.65f;
        return;
    }
    if (state_.shifting) return;

    const float t = state_.throttle;
    const float speedKmh = SpeedKmh();
    const float forcedThreshold = std::clamp(config_.kickdownActivationPedal, 0.50f, 1.0f);
    const float maximumKickdownRpm = config_.redlineRpm *
        std::clamp(config_.kickdownMaximumRpmFraction, 0.80f, 1.01f);

    // A cable, detent or electrical floor switch is a real transmission input.
    // MechanicalForced deliberately ignores the torque/power peak: it selects
    // the lowest mechanically admissible ratio and releases only when the pedal
    // rises below the configured hysteresis point.
    const bool floorSwitch = t >= forcedThreshold && speedKmh > 8.0f;
    if (config_.kickdownType == KickdownType::MechanicalForced) {
        state_.kickdownSwitchActive = floorSwitch;
        state_.kickdownDemandTime = floorSwitch ? state_.kickdownDemandTime + dtSeconds : 0.0f;
        if (floorSwitch && state_.kickdownArmed && state_.kickdownCooldown <= 0.0f &&
            state_.kickdownDemandTime >= 0.08f && state_.gear > 1) {
            int target = state_.gear;
            for (int candidate = 1; candidate < state_.gear; ++candidate) {
                if (PredictedRpmForGear(candidate) <= maximumKickdownRpm) {
                    target = candidate;
                    break;
                }
            }
            if (target != state_.gear) {
                state_.kickdownArmed = false;
                state_.kickdownStage = state_.gear - target;
                BeginShift(target);
                return;
            }
        }
    } else {
        // Optimized and protection-limited modes retain the relaxed two-stage
        // request. ProtectionLimited ignores the power peak but still respects
        // maximum mechanical RPM; Optimized keeps the conservative margins.
        const bool kickdownRequest = t > 0.62f && speedKmh > 18.0f;
        state_.kickdownDemandTime = kickdownRequest ? state_.kickdownDemandTime + dtSeconds : 0.0f;
        if (state_.kickdownArmed && state_.kickdownCooldown <= 0.0f && state_.kickdownDemandTime >= 0.24f) {
            int target = state_.gear;
            const float rpmLimit = config_.kickdownType == KickdownType::ProtectionLimited
                ? maximumKickdownRpm : config_.redlineRpm * 0.95f;
            if (t > 0.94f && state_.gear >= 3 && PredictedRpmForGear(2) < rpmLimit) {
                target = 2;
                state_.kickdownStage = 2;
            } else if (state_.gear == std::clamp(config_.gearCount, 1, 4) && state_.gear > 2 &&
                       PredictedRpmForGear(state_.gear - 1) < rpmLimit) {
                target = state_.gear - 1;
                state_.kickdownStage = 1;
            } else if (t > 0.90f && state_.gear == 3 && PredictedRpmForGear(2) < rpmLimit) {
                target = 2;
                state_.kickdownStage = 2;
            }
            if (target != state_.gear) {
                state_.kickdownArmed = false;
                BeginShift(target);
                return;
            }
            if (state_.gear < 3) {
                state_.kickdownArmed = false;
                state_.kickdownDemandTime = 0.0f;
            }
        }
    }

    if (state_.gearTime < config_.minimumGearHoldSeconds) return;

    // Upshift speed maps are load-aware and require a sustained decision.
    if (state_.gear >= 1 && state_.gear < std::clamp(config_.gearCount, 1, 4)) {
        const std::size_t index = static_cast<std::size_t>(state_.gear - 1);
        const float mapBlend = std::pow(t, 2.15f);
        const float targetSpeed = config_.upshiftLowKmh[index] +
                                  (config_.upshiftHighKmh[index] - config_.upshiftLowKmh[index]) * mapBlend;
        const int nextGear = state_.gear + 1;
        const float predicted = PredictedRpmForGear(nextGear);
        const float nextForce = AvailableWheelForceForGear(nextGear);
        const float required = state_.roadLoadForceN + 120.0f;
        const bool forceMargin = nextForce > required || t < 0.28f;
        const bool forcedHold = config_.kickdownType == KickdownType::MechanicalForced &&
                                state_.kickdownSwitchActive && state_.rpm < config_.redlineRpm * 0.96f;
        const bool request = !forcedHold && speedKmh > targetSpeed && predicted > 1050.0f && forceMargin;
        state_.upshiftDemandTime = request ? state_.upshiftDemandTime + dtSeconds : 0.0f;
        const float dwell = t < 0.35f ? 0.52f : 0.30f;
        if (state_.upshiftDemandTime >= dwell) {
            BeginShift(nextGear);
            return;
        }
    }

    // Normal load downshift with wide hysteresis, distinct from kickdown.
    if (state_.gear > 1 && state_.kickdownCooldown <= 0.0f && !state_.kickdownSwitchActive) {
        const std::array<float, 4> baseDown{0.0f, 13.0f, 27.0f, 46.0f};
        const float threshold = baseDown[static_cast<std::size_t>(state_.gear - 1)] + t * 13.0f;
        const bool lugging = state_.rpm < 1080.0f && t > 0.22f;
        const bool request = speedKmh < threshold || lugging;
        state_.downshiftDemandTime = request ? state_.downshiftDemandTime + dtSeconds : 0.0f;
        if (state_.downshiftDemandTime >= 0.44f && PredictedRpmForGear(state_.gear - 1) < config_.redlineRpm * 0.92f) {
            BeginShift(state_.gear - 1);
        }
    }
}

void PowertrainSimulation::UpdateGasPath(float dtSeconds) {
    const float ambientPressureBar = std::clamp(config_.ambientPressureBar, 0.70f, 1.20f);
    const float ambientPressurePa = ambientPressureBar * 100000.0f;
    const float manifoldVolumeM3 = std::max(0.0005f, config_.intakeManifoldVolumeM3);
    const float maxTurboRpm = std::max(10000.0f, config_.turboMaximumRpm);
    const float turboInertia = std::max(1.0e-7f, config_.turboShaftInertiaKgM2);
    float turboOmega = std::max(0.0f, state_.turboRpm) * kTwoPi / 60.0f;

    if (!state_.engineRunning) {
        state_.fuelDemand = ExpApproach(state_.fuelDemand, 0.0f, 8.0f, dtSeconds);
        state_.fuelFlowGps = ExpApproach(state_.fuelFlowGps, 0.0f, 8.0f, dtSeconds);
        state_.meteredFuelFlowGps = ExpApproach(state_.meteredFuelFlowGps, 0.0f, 8.0f, dtSeconds);
        state_.airFlowGps = ExpApproach(state_.airFlowGps, 0.0f, 5.0f, dtSeconds);
        state_.throttleAirFlowGps = ExpApproach(state_.throttleAirFlowGps, 0.0f, 5.0f, dtSeconds);
        state_.acceleratorPumpFuelGps = 0.0f;
        state_.acceleratorPumpShotRemainingG = 0.0f;
        state_.wastegateOpen = ExpApproach(state_.wastegateOpen, 1.0f, 6.0f, dtSeconds);

        state_.turbinePowerW = 0.0f;
        state_.compressorPowerW = 0.0f;
        state_.turboBearingPowerW = config_.turboEnabled
            ? config_.turboBearingLossWatts + config_.turboBearingLossCoeff * turboOmega * turboOmega
            : 0.0f;
        const float bearingTorque = state_.turboBearingPowerW / std::max(220.0f, turboOmega);
        state_.turboAngularAccelerationRadS2 = config_.turboEnabled ? -bearingTorque / turboInertia : 0.0f;
        turboOmega = config_.turboEnabled
            ? std::max(0.0f, turboOmega + state_.turboAngularAccelerationRadS2 * dtSeconds)
            : 0.0f;
        state_.turboRpm = turboOmega * 60.0f / kTwoPi;
        state_.turboSpool = config_.turboEnabled
            ? std::clamp(state_.turboRpm / maxTurboRpm, 0.0f, 1.0f) : 0.0f;
        state_.compressorPressureRatio = 1.0f;
        state_.compressorOutletPressureBar = 0.0f;
        state_.compressorCorrectedFlowKgS = 0.0f;
        state_.compressorFlowCoefficient = 0.0f;
        state_.compressorSurgeMargin = 1.0f;
        state_.compressorChokeMargin = 1.0f;
        state_.compressorTipSpeedMps = 0.0f;
        state_.compressorTipMach = 0.0f;

        state_.manifoldPressureBar = ExpApproach(state_.manifoldPressureBar, -0.65f, 4.0f, dtSeconds);
        const float manifoldAbsPa = std::max(0.20f, ambientPressureBar + state_.manifoldPressureBar) * 100000.0f;
        state_.manifoldAirMassKg = manifoldAbsPa * manifoldVolumeM3 /
            (kAirGasConstant * std::max(220.0f, state_.intakeTemperatureK));
        state_.exhaustPressureBar = ExpApproach(state_.exhaustPressureBar, 0.0f, 4.0f, dtSeconds);
        state_.intakeTemperatureK = ExpApproach(state_.intakeTemperatureK, kAmbientTemperatureK, 1.5f, dtSeconds);
        state_.exhaustTemperatureK = ExpApproach(state_.exhaustTemperatureK, 295.0f, 1.2f, dtSeconds);
        state_.combustionLoad = 0.0f;
        state_.previousThrottle = state_.throttle;
        return;
    }

    const float rpmNorm = std::clamp(state_.rpm / std::max(1000.0f, config_.redlineRpm), 0.0f, 1.0f);
    const float turboSpeedNorm = config_.turboEnabled
        ? std::clamp(state_.turboRpm / maxTurboRpm, 0.0f, 1.05f) : 0.0f;

    // Compressor outlet pressure is a result of shaft speed and corrected flow.
    // The throttle is downstream, so a slowly opened pedal can leave the manifold
    // in vacuum even while the turbo shaft is already rotating.
    if (config_.turboEnabled) {
        const float correctedFlowWindow = std::clamp(0.34f + 0.46f * rpmNorm +
            0.20f * std::clamp(state_.throttleAirFlowGps / 180.0f, 0.0f, 1.0f), 0.30f, 1.0f);
        const float compressorMapBoostBar = std::max(0.0f, config_.turboCompressorMapMaxBoostBar) *
            std::pow(std::clamp(turboSpeedNorm, 0.0f, 1.0f), 2.08f) * correctedFlowWindow;
        state_.compressorOutletPressureBar = ExpApproach(state_.compressorOutletPressureBar,
            compressorMapBoostBar, 18.0f, dtSeconds);
        state_.compressorPressureRatio = 1.0f + state_.compressorOutletPressureBar / ambientPressureBar;
    } else {
        state_.turboRpm = 0.0f;
        state_.turboSpool = 0.0f;
        state_.turboAngularAccelerationRadS2 = 0.0f;
        state_.turbinePowerW = 0.0f;
        state_.compressorPowerW = 0.0f;
        state_.turboBearingPowerW = 0.0f;
        state_.wastegateOpen = 1.0f;
        state_.compressorOutletPressureBar = 0.0f;
        state_.compressorPressureRatio = 1.0f;
        state_.compressorCorrectedFlowKgS = 0.0f;
        state_.compressorFlowCoefficient = 0.0f;
        state_.compressorSurgeMargin = 1.0f;
        state_.compressorChokeMargin = 1.0f;
        state_.compressorTipSpeedMps = 0.0f;
        state_.compressorTipMach = 0.0f;
    }

    // Pedal travel rotates a cable cam and a butterfly. The nonlinear effective
    // area comes from the cam and plate geometry, not from a power or torque curve.
    const float pedal = Clamp01(state_.throttle);
    const bool mechanicalDiesel = config_.fuelMetering == FuelMeteringType::MechanicalDieselInjection;
    const float camKnee = std::clamp(config_.throttleCableCamKneePedal, 0.10f, 0.85f);
    const float initialCamRatio = std::clamp(config_.throttleCableCamInitialRatio, 0.02f, 1.8f);
    const float kneeAngleFraction = std::clamp(camKnee * initialCamRatio, 0.0f, 0.88f);
    float camFraction = 0.0f;
    if (pedal <= camKnee) {
        camFraction = pedal * initialCamRatio;
    } else {
        const float afterKnee = (pedal - camKnee) / std::max(0.01f, 1.0f - camKnee);
        camFraction = kneeAngleFraction + (1.0f - kneeAngleFraction) *
            std::pow(std::clamp(afterKnee, 0.0f, 1.0f),
                     std::clamp(config_.throttleCableCamAfterKneeExponent, 0.35f, 3.0f));
    }
    camFraction = Clamp01(camFraction);
    state_.throttlePlateAngleDegrees = mechanicalDiesel ? config_.throttleOpenAngleDegrees :
        config_.throttleClosedAngleDegrees +
        (config_.throttleOpenAngleDegrees - config_.throttleClosedAngleDegrees) * camFraction;
    const float primaryOpenFraction = ButterflyOpenFraction(state_.throttlePlateAngleDegrees,
        config_.throttleClosedAngleDegrees, config_.throttleOpenAngleDegrees);

    // EFI idle air is a controlled bypass, not a permanently open hole. At a
    // closed pedal it maintains the configured idle; as driveline back-speed or
    // creep lifts RPM above idle it closes, preventing a self-accelerating loop.
    // Carburetor and diesel presets retain their own physical idle paths.
    if (config_.fuelMetering == FuelMeteringType::ElectronicFuelInjection) {
        float idleValveTarget = 0.0f;
        if (pedal < 0.025f) {
            const float rpmError = config_.idleRpm - state_.rpm;
            idleValveTarget = std::clamp(0.42f + rpmError / 260.0f, 0.0f, 1.0f);
            if (state_.starterActive) idleValveTarget = 1.0f;
        }
        state_.idleAirValveOpening = ExpApproach(state_.idleAirValveOpening,
            idleValveTarget, idleValveTarget > state_.idleAirValveOpening ? 9.0f : 14.0f, dtSeconds);
    } else {
        state_.idleAirValveOpening = 1.0f;
        state_.decelFuelCutActive = false;
    }

    const float idleBypassAreaM2 = std::max(0.0f, config_.idleAirBypassAreaM2) *
        (config_.fuelMetering == FuelMeteringType::ElectronicFuelInjection
            ? state_.idleAirValveOpening : 1.0f);
    float effectiveThrottleAreaM2 = idleBypassAreaM2;
    if (config_.fuelMetering == FuelMeteringType::Carburetor) {
        const float primaryArea = CrossSection(config_.carbPrimaryBoreDiameterM) *
            static_cast<float>(std::max(1, config_.carbPrimaryBoreCount));
        effectiveThrottleAreaM2 += primaryArea * primaryOpenFraction;

        const float secondaryPedal = std::clamp((pedal - config_.carbSecondaryStartPedal) /
            std::max(0.05f, 1.0f - config_.carbSecondaryStartPedal), 0.0f, 1.0f);
        const float airflowAuthority = std::clamp(0.22f + 0.58f * rpmNorm + 0.35f * pedal, 0.0f, 1.0f);
        const float secondaryTarget = SmoothStep01(secondaryPedal) * airflowAuthority;
        state_.carbSecondaryOpening = ExpApproach(state_.carbSecondaryOpening, secondaryTarget,
            config_.carbSecondaryResponseHz, dtSeconds);
        const float secondaryArea = CrossSection(config_.carbSecondaryBoreDiameterM) *
            static_cast<float>(std::max(0, config_.carbSecondaryBoreCount));
        effectiveThrottleAreaM2 += secondaryArea * state_.carbSecondaryOpening;
    } else {
        const float throttleArea = CrossSection(config_.throttleBoreDiameterM) *
            static_cast<float>(std::max(1, config_.throttleBoreCount));
        // Mechanical diesels have no normal load-control throttle plate. The
        // injection rack meters fuel while the intake remains essentially open.
        effectiveThrottleAreaM2 += throttleArea * (mechanicalDiesel ? 1.0f : primaryOpenFraction);
        state_.carbSecondaryOpening = 0.0f;
    }
    state_.throttleEffectiveAreaM2 = effectiveThrottleAreaM2;

    const float upstreamPressurePa = ambientPressurePa +
        std::max(0.0f, state_.compressorOutletPressureBar) * 100000.0f;
    const float intakeTemperatureK = std::max(220.0f, state_.intakeTemperatureK);
    const float currentManifoldPressurePa = std::clamp(
        state_.manifoldAirMassKg * kAirGasConstant * intakeTemperatureK / manifoldVolumeM3,
        ambientPressurePa * 0.15f, upstreamPressurePa);
    const float sweptVolumeM3PerSecond = config_.engineDisplacementL * 0.001f *
        std::max(0.0f, state_.rpm) / 120.0f * std::clamp(config_.volumetricEfficiency, 0.35f, 1.25f);

    // Solve the pressure at which throttle inflow equals engine pumping demand.
    // This avoids a 240 Hz fill/drain oscillation while retaining plenum inertia.
    float pressureLowPa = ambientPressurePa * 0.15f;
    float pressureHighPa = upstreamPressurePa;
    for (int iteration = 0; iteration < 18; ++iteration) {
        const float pressureMidPa = 0.5f * (pressureLowPa + pressureHighPa);
        const float throttleFlowAtMid = OrificeMassFlowKgS(upstreamPressurePa, pressureMidPa,
            intakeTemperatureK, effectiveThrottleAreaM2, config_.throttleDischargeCoefficient);
        const float engineFlowAtMid = sweptVolumeM3PerSecond * pressureMidPa /
            (kAirGasConstant * intakeTemperatureK);
        if (throttleFlowAtMid > engineFlowAtMid) pressureLowPa = pressureMidPa;
        else pressureHighPa = pressureMidPa;
    }
    const float equilibriumPressurePa = 0.5f * (pressureLowPa + pressureHighPa);
    const float equilibriumMassKg = equilibriumPressurePa * manifoldVolumeM3 /
        (kAirGasConstant * intakeTemperatureK);
    const float equilibriumEngineFlowKgS = sweptVolumeM3PerSecond * equilibriumPressurePa /
        (kAirGasConstant * intakeTemperatureK);
    const float pneumaticResponseHz = std::clamp(equilibriumEngineFlowKgS /
        std::max(1.0e-6f, equilibriumMassKg), 1.5f, 65.0f);
    const float manifoldPressurePa = ExpApproach(currentManifoldPressurePa,
        equilibriumPressurePa, pneumaticResponseHz, dtSeconds);
    const float oldManifoldMassKg = state_.manifoldAirMassKg;
    state_.manifoldAirMassKg = manifoldPressurePa * manifoldVolumeM3 /
        (kAirGasConstant * intakeTemperatureK);
    const float engineAirMassFlowKgS = sweptVolumeM3PerSecond * manifoldPressurePa /
        (kAirGasConstant * intakeTemperatureK);
    const float storageFlowKgS = (state_.manifoldAirMassKg - oldManifoldMassKg) /
        std::max(1.0e-5f, dtSeconds);
    const float throttleMassFlowKgS = std::max(0.0f, engineAirMassFlowKgS + storageFlowKgS);

    state_.manifoldPressureBar = manifoldPressurePa / 100000.0f - ambientPressureBar;
    state_.throttleAirFlowGps = throttleMassFlowKgS * 1000.0f;
    state_.airFlowGps = engineAirMassFlowKgS * 1000.0f;

    // Fuel metering branches only after the actual air path has been solved.
    float fuelTargetGps = 0.0f;
    state_.acceleratorPumpFuelGps = 0.0f;
    if (config_.fuelMetering == FuelMeteringType::Carburetor) {
        const float powerEnrichment = SmoothStep01(std::clamp(
            (state_.manifoldPressureBar - config_.carbPowerEnrichmentVacuumBar) / 0.22f, 0.0f, 1.0f)) *
            SmoothStep01(std::clamp((pedal - 0.35f) / 0.55f, 0.0f, 1.0f));
        state_.targetAfr = config_.carbCruiseAfr +
            (config_.carbPowerAfr - config_.carbCruiseAfr) * powerEnrichment;
        fuelTargetGps = state_.airFlowGps / std::max(8.0f, state_.targetAfr);
        fuelTargetGps = std::min(fuelTargetGps, config_.maximumFuelFlowGps);
        state_.meteredFuelFlowGps = ExpApproach(state_.meteredFuelFlowGps, fuelTargetGps,
            fuelTargetGps > state_.meteredFuelFlowGps ? config_.carbFuelCircuitResponseHz : 7.0f, dtSeconds);

        const float positivePedalTravel = std::max(0.0f, pedal - state_.previousThrottle);
        if (positivePedalTravel > 0.0f && state_.acceleratorPumpReservoirCc > 0.0f) {
            const float requestedShotCc = positivePedalTravel *
                std::max(0.0f, config_.acceleratorPumpShotCcPerFullStroke);
            const float deliveredCc = std::min(requestedShotCc, state_.acceleratorPumpReservoirCc);
            state_.acceleratorPumpReservoirCc -= deliveredCc;
            state_.acceleratorPumpShotRemainingG += deliveredCc *
                std::max(0.1f, config_.gasolineDensityGPerCc);
        }
        const float dischargeSeconds = std::max(0.03f, config_.acceleratorPumpDischargeSeconds);
        state_.acceleratorPumpFuelGps = state_.acceleratorPumpShotRemainingG / dischargeSeconds;
        const float dischargedG = std::min(state_.acceleratorPumpShotRemainingG,
            state_.acceleratorPumpFuelGps * dtSeconds);
        state_.acceleratorPumpShotRemainingG -= dischargedG;
        const float rechargeRateCcS = std::max(0.0f, config_.acceleratorPumpCapacityCc) /
            std::max(0.10f, config_.acceleratorPumpRechargeSeconds);
        state_.acceleratorPumpReservoirCc = std::min(std::max(0.0f, config_.acceleratorPumpCapacityCc),
            state_.acceleratorPumpReservoirCc + rechargeRateCcS * dtSeconds);
        state_.fuelFlowGps = state_.meteredFuelFlowGps + state_.acceleratorPumpFuelGps;
    } else if (config_.fuelMetering == FuelMeteringType::MechanicalDieselInjection) {
        // The pedal moves a governor/rack. Fuel is requested by rack position,
        // then physically limited by available air (smoke limit) and by the
        // mechanical high-speed governor. Boost enrichment is a real aneroid
        // input, not a direct pedal-to-torque shortcut.
        const float governorStart = config_.redlineRpm *
            std::clamp(config_.dieselGovernorStartRpmFraction, 0.55f, 0.98f);
        const float governorCut = config_.redlineRpm *
            std::clamp(config_.dieselGovernorCutRpmFraction,
                       config_.dieselGovernorStartRpmFraction + 0.01f, 1.10f);
        const float governor = 1.0f - SmoothStep01(std::clamp(
            (state_.rpm - governorStart) / std::max(50.0f, governorCut - governorStart), 0.0f, 1.0f));
        // The pedal moves the rack. A separate mechanical idle governor only
        // adds rack while RPM is below the idle set point; it does not add torque
        // directly and disappears as soon as idle is recovered.
        const float idleGovernorError = std::clamp(
            (config_.idleRpm - state_.rpm) / std::max(120.0f, config_.idleRpm * 0.45f),
            0.0f, 1.0f);
        const float pedalRack = pedal;
        const float idleGovernorRack = idleGovernorError * 0.34f;
        const float rack = std::clamp(std::max(pedalRack, idleGovernorRack), 0.0f, 1.0f) * governor;
        const float boostAuthority = config_.turboEnabled ? SmoothStep01(std::clamp(
            (state_.manifoldPressureBar - config_.dieselBoostCompensatorStartBar) / 0.65f,
            0.0f, 1.0f)) : 0.0f;
        const float rackFuelGps = config_.dieselIdleFuelGps +
            (config_.maximumFuelFlowGps - config_.dieselIdleFuelGps) * rack *
            (1.0f + config_.dieselBoostFuelAuthority * boostAuthority);
        state_.targetAfr = config_.dieselCruiseAfr +
            (config_.dieselFullLoadAfr - config_.dieselCruiseAfr) * SmoothStep01(rack);
        const float airLimitedFuelGps = state_.airFlowGps /
            std::max(12.0f, config_.dieselFullLoadAfr);
        fuelTargetGps = std::min({config_.maximumFuelFlowGps, rackFuelGps,
                                  std::max(config_.dieselIdleFuelGps, airLimitedFuelGps)});
        state_.meteredFuelFlowGps = ExpApproach(state_.meteredFuelFlowGps, fuelTargetGps,
            config_.dieselInjectionPumpResponseHz, dtSeconds);
        state_.fuelFlowGps = state_.meteredFuelFlowGps;
    } else {
        const float pressureLoad = std::clamp((state_.manifoldPressureBar + 0.35f) / 1.05f, 0.0f, 1.0f);
        const float fullLoadEnrichment = SmoothStep01(std::max(pressureLoad,
            std::clamp((pedal - 0.62f) / 0.38f, 0.0f, 1.0f)));
        state_.targetAfr = config_.efiCruiseAfr +
            (config_.efiFullLoadAfr - config_.efiCruiseAfr) * fullLoadEnrichment;

        // Real EFI overrun behavior: with the pedal shut and the driveline
        // carrying the engine above idle, injectors cut. Hysteresis restores fuel
        // before idle so creep remains available and the engine cannot stall.
        if (!state_.decelFuelCutActive) {
            state_.decelFuelCutActive = pedal < 0.008f && !state_.starterActive &&
                state_.speedMps > 1.2f && state_.rpm > config_.idleRpm + 210.0f;
        } else if (pedal > 0.018f || state_.rpm < config_.idleRpm + 75.0f || state_.speedMps < 0.55f) {
            state_.decelFuelCutActive = false;
        }

        fuelTargetGps = state_.decelFuelCutActive ? 0.0f : std::min(config_.maximumFuelFlowGps,
            state_.airFlowGps / std::max(8.0f, state_.targetAfr));
        state_.meteredFuelFlowGps = ExpApproach(state_.meteredFuelFlowGps, fuelTargetGps,
            state_.decelFuelCutActive ? 42.0f : config_.injectorResponseHz, dtSeconds);
        state_.fuelFlowGps = state_.meteredFuelFlowGps;
    }
    state_.fuelDemand = std::clamp(state_.fuelFlowGps /
        std::max(0.10f, config_.maximumFuelFlowGps), 0.0f, 1.0f);
    state_.actualAfr = state_.fuelFlowGps > 0.001f
        ? state_.airFlowGps / state_.fuelFlowGps : 30.0f;

    const float upstreamDensity = upstreamPressurePa /
        (kAirGasConstant * std::max(220.0f, state_.intakeTemperatureK));
    const float fullLoadAirGps = std::max(0.1f, sweptVolumeM3PerSecond * upstreamDensity * 1000.0f);
    const float airChargeFraction = std::clamp(state_.airFlowGps / fullLoadAirGps, 0.0f, 1.0f);
    if (mechanicalDiesel) {
        // Normalize against the fuel the current RPM and trapped air can actually
        // burn at the configured smoke limit. Comparing idle fuel to the engine's
        // redline fuel capacity made both diesel swaps nearly powerless.
        const float currentAirLimitedFullLoadFuelGps = std::max(
            config_.dieselIdleFuelGps, state_.airFlowGps /
                std::max(12.0f, config_.dieselFullLoadAfr));
        state_.combustionLoad = std::clamp(state_.fuelFlowGps /
            std::max(0.10f, currentAirLimitedFullLoadFuelGps), 0.0f, 1.0f);
    } else {
        state_.combustionLoad = airChargeFraction * MixtureEfficiency(state_.actualAfr);
    }

    const float compressorHeatingK = std::max(0.0f, state_.compressorOutletPressureBar) * 72.0f;
    const float intakeTargetK = kAmbientTemperatureK + compressorHeatingK * 0.42f;
    const float exhaustTargetK = 410.0f + 500.0f * state_.combustionLoad +
                                 115.0f * rpmNorm * std::clamp(state_.engineLoad, 0.0f, 1.2f);
    state_.intakeTemperatureK = ExpApproach(state_.intakeTemperatureK, intakeTargetK, 2.8f, dtSeconds);
    state_.exhaustTemperatureK = ExpApproach(state_.exhaustTemperatureK, exhaustTargetK, 2.2f, dtSeconds);

    const float stoichAfr = mechanicalDiesel ? std::max(14.5f, config_.dieselFullLoadAfr) : kGasolineStoichAfr;
    const float burnedFuelGps = std::min(state_.fuelFlowGps, state_.airFlowGps / stoichAfr);
    const float exhaustMassKgS = std::max(0.0f, state_.airFlowGps + burnedFuelGps) * 0.001f;
    const float flowNorm = std::clamp(exhaustMassKgS / 0.27f, 0.0f, 1.8f);
    const float exhaustPressureTarget = 0.02f + flowNorm *
        (0.34f + 0.82f * (1.0f - state_.wastegateOpen));
    state_.exhaustPressureBar = ExpApproach(state_.exhaustPressureBar, exhaustPressureTarget, 6.0f, dtSeconds);

    if (!config_.turboEnabled) {
        state_.previousThrottle = pedal;
        return;
    }

    const float turbinePressureRatio = 1.0f + std::max(0.0f, state_.exhaustPressureBar);
    const float turbineTemperatureDropFactor = 1.0f - std::pow(1.0f / turbinePressureRatio,
        (kGammaAir - 1.0f) / kGammaAir);
    const float turbineSpecificWork = kCpAir * state_.exhaustTemperatureK *
        turbineTemperatureDropFactor * std::clamp(config_.turboTurbineEfficiency, 0.05f, 0.90f);
    const float turbineCapture = 0.12f + 0.88f * std::sqrt(std::clamp(turboSpeedNorm, 0.0f, 1.0f));
    const float rawTurbinePowerW = exhaustMassKgS * turbineSpecificWork * turbineCapture;

    const float compressorMassKgS = std::max(0.0f, throttleMassFlowKgS);
    const float compressorTemperatureRise = kAmbientTemperatureK *
        (std::pow(std::max(1.0f, state_.compressorPressureRatio),
                  (kGammaAir - 1.0f) / kGammaAir) - 1.0f);
    state_.compressorPowerW = compressorMassKgS * kCpAir * compressorTemperatureRise /
        std::clamp(config_.turboCompressorEfficiency, 0.05f, 0.90f);
    state_.turboBearingPowerW = config_.turboBearingLossWatts +
        config_.turboBearingLossCoeff * turboOmega * turboOmega;

    // The wastegate actuator regulates actual compressor pressure to its fixed
    // spring/control setting. Pedal position is absent from this controller. The
    // feed-forward term asks only for the turbine power needed to balance current
    // compressor work and bearing loss, plus a bounded correction for pressure error.
    const float pressureErrorBar = config_.wastegateTargetBoostBar -
        state_.compressorOutletPressureBar;
    const float desiredShaftPowerW = std::clamp(pressureErrorBar * 30000.0f,
                                                -5000.0f, 5000.0f);
    const float requiredTurbinePowerW = std::max(0.0f, state_.compressorPowerW +
        state_.turboBearingPowerW + desiredShaftPowerW);
    const float requiredTurbineFraction = rawTurbinePowerW > 1.0f
        ? std::clamp(requiredTurbinePowerW / rawTurbinePowerW, 0.0f, 1.0f)
        : 1.0f;
    float wastegateTarget = std::clamp((1.0f - requiredTurbineFraction) / 0.985f, 0.0f, 1.0f);
    if (turboSpeedNorm > 0.985f) {
        wastegateTarget = std::max(wastegateTarget,
            SmoothStep01(std::clamp((turboSpeedNorm - 0.985f) / 0.015f, 0.0f, 1.0f)));
    }
    state_.wastegateOpen = ExpApproach(state_.wastegateOpen, wastegateTarget,
                                      config_.wastegateResponseHz, dtSeconds);
    state_.turbinePowerW = rawTurbinePowerW * (1.0f - 0.985f * state_.wastegateOpen);

    const float netTurboPowerW = state_.turbinePowerW - state_.compressorPowerW - state_.turboBearingPowerW;
    const float oldTurboOmega = turboOmega;
    const float oldShaftEnergyJ = 0.5f * turboInertia * oldTurboOmega * oldTurboOmega;
    const float newShaftEnergyJ = std::max(0.0f, oldShaftEnergyJ + netTurboPowerW * dtSeconds);
    turboOmega = std::sqrt(2.0f * newShaftEnergyJ / turboInertia);
    turboOmega = std::min(turboOmega, maxTurboRpm * kTwoPi / 60.0f);
    state_.turboAngularAccelerationRadS2 =
        (turboOmega - oldTurboOmega) / std::max(1.0e-5f, dtSeconds);
    state_.turboRpm = turboOmega * 60.0f / kTwoPi;
    state_.turboSpool = std::clamp(state_.turboRpm / maxTurboRpm, 0.0f, 1.0f);

    // Compressor-map observables. The same quantities feed the acoustic flow
    // model and the Turbo Flow Lab; no sound parameter is inferred from pedal
    // position. Flow coefficient uses exducer tip speed and inducer area.
    const float inducerAreaM2 = CrossSection(config_.turboCompressorInducerDiameterM);
    const float exducerDiameterM = std::max(config_.turboCompressorInducerDiameterM,
                                            config_.turboCompressorExducerDiameterM);
    const float tipSpeedMps = kPi * exducerDiameterM * state_.turboRpm / 60.0f;
    const float inletDensity = ambientPressurePa /
        (kAirGasConstant * std::max(220.0f, state_.intakeTemperatureK));
    const float compressorVolumeFlowM3S = compressorMassKgS / std::max(0.05f, inletDensity);
    state_.compressorFlowCoefficient = compressorVolumeFlowM3S /
        std::max(1.0e-5f, inducerAreaM2 * std::max(1.0f, tipSpeedMps));
    state_.compressorCorrectedFlowKgS = compressorMassKgS *
        std::sqrt(std::max(0.2f, state_.intakeTemperatureK / 288.15f)) /
        std::max(0.25f, ambientPressureBar);
    state_.compressorTipSpeedMps = tipSpeedMps;
    state_.compressorTipMach = tipSpeedMps /
        std::max(250.0f, std::sqrt(kGammaAir * kAirGasConstant * state_.intakeTemperatureK));
    const float surgePhi = std::max(0.004f, config_.turboSurgeFlowCoefficient);
    const float chokePhi = std::max(surgePhi + 0.01f, config_.turboChokeFlowCoefficient);
    state_.compressorSurgeMargin = std::clamp(
        (state_.compressorFlowCoefficient - surgePhi) / surgePhi, -1.0f, 3.0f);
    state_.compressorChokeMargin = std::clamp(
        (chokePhi - state_.compressorFlowCoefficient) / chokePhi, -1.0f, 1.0f);
    state_.previousThrottle = pedal;
}

void PowertrainSimulation::UpdateShaftKinematics() {
    const float tireRadius = std::max(0.05f, config_.tireRadiusM);
    const float wheelRps = state_.speedMps / (kTwoPi * tireRadius);
    state_.wheelRpm = wheelRps * 60.0f;
    state_.indicatedSpeedMps = state_.speedMps *
        std::max(0.05f, config_.speedometerCalibrationRadiusM) /
        std::max(0.05f, config_.tireRadiusM);
    const float transferRatio = config_.transferCaseRequired ? std::max(0.1f, config_.transferCaseHighRatio) : 1.0f;
    state_.outputShaftRpm = state_.wheelRpm * config_.finalDrive * transferRatio;
    const float ratio = state_.gear > 0 ? config_.gearRatios[static_cast<std::size_t>(state_.gear - 1)] : 0.0f;
    state_.turbineRpm = ratio > 0.0f ? state_.outputShaftRpm * ratio : 0.0f;
    state_.pumpRpm = state_.rpm;
}

void PowertrainSimulation::UpdateConverterAndVehicle(float dtSeconds, float grossEngineTorqueNm, float frictionTorqueNm) {
    const float ratio = state_.gear > 0 ? config_.gearRatios[static_cast<std::size_t>(state_.gear - 1)] : 0.0f;
    state_.converterCoupled = HasCompleteDrivetrain() && state_.rpm > config_.converterCouplingRpm && ratio > 0.0f;

    const bool lockupAllowed = config_.lockupCapacityNm > 1.0f && state_.converterCoupled && !state_.shifting && state_.gear >= 3 &&
                               SpeedKmh() >= config_.lockupSpeedKmh && state_.throttle < 0.48f &&
                               state_.brake < 0.08f && state_.turbineRpm > config_.idleRpm + 80.0f;
    const float lockTarget = lockupAllowed ? 1.0f : 0.0f;
    const float lockRate = lockTarget > state_.lockupCommand ? config_.lockupApplyRate : config_.lockupReleaseRate;
    state_.lockupCommand = ExpApproach(state_.lockupCommand, lockTarget, lockRate, dtSeconds);

    float hydPumpTorque = 0.0f;
    float hydTurbineTorque = 0.0f;
    float lockTorque = 0.0f;
    float speedRatio = 0.0f;

    if (state_.converterCoupled) {
        speedRatio = state_.pumpRpm > 1.0f ? std::clamp(state_.turbineRpm / state_.pumpRpm, 0.0f, 1.12f) : 0.0f;
        const float signedSlip = (state_.pumpRpm - state_.turbineRpm) / std::max(500.0f, state_.pumpRpm);
        const float slipMagnitude = std::clamp(std::abs(signedSlip), 0.0f, 1.0f);
        const float stallScale = std::clamp(config_.converterStallRpm / 2150.0f, 0.65f, 1.55f);
        const float kStall = config_.converterStallKFactor * stallScale;
        const float kFactor = config_.converterCouplingKFactor +
                              (kStall - config_.converterCouplingKFactor) * std::sqrt(slipMagnitude);
        const float capacityTorque = std::pow(std::max(state_.pumpRpm, state_.turbineRpm) /
                                              std::max(80.0f, kFactor), 2.0f);
        // Continuous through the coupling point: no +250 N·m / -1 N·m branch discontinuity.
        hydPumpTorque = std::clamp(capacityTorque * std::tanh(signedSlip * 11.0f), -260.0f, 560.0f);
        const float torqueRatio = hydPumpTorque >= 0.0f
            ? 1.0f + (config_.converterStallTorqueRatio - 1.0f) * std::pow(slipMagnitude, 1.35f)
            : 1.0f;
        hydTurbineTorque = hydPumpTorque * torqueRatio;
        state_.converterRatio = torqueRatio;

        const float speedErrorRpm = state_.pumpRpm - state_.turbineRpm;
        const float capacity = config_.lockupCapacityNm * state_.lockupCommand;
        lockTorque = std::clamp(speedErrorRpm * 4.1f, -capacity, capacity);

        const float availableCrank = grossEngineTorqueNm - frictionTorqueNm;
        const bool clutchWithinCapacity = std::abs(availableCrank) < config_.lockupCapacityNm * 0.96f;
        const bool synchronized = std::abs(speedErrorRpm) < 28.0f;
        state_.converterLocked = lockupAllowed && state_.lockupCommand > 0.96f && synchronized && clutchWithinCapacity;

        if (state_.converterLocked) {
            // In fully locked mode, the clutch is a rigid path. Slip telemetry is derived from
            // pump/turbine RPM and is therefore genuinely near zero instead of cosmetically edited.
            state_.rpm = std::max(config_.idleRpm, state_.turbineRpm);
            state_.pumpRpm = state_.rpm;
            speedRatio = state_.pumpRpm > 1.0f ? state_.turbineRpm / state_.pumpRpm : 1.0f;
            hydPumpTorque = 0.0f;
            hydTurbineTorque = 0.0f;
            lockTorque = std::clamp(availableCrank, -config_.lockupCapacityNm, config_.lockupCapacityNm);
            state_.converterRatio = 1.0f;
        }
    } else {
        state_.converterLocked = false;
        state_.lockupCommand = 0.0f;
        state_.converterRatio = 1.0f;
    }

    state_.converterSpeedRatio = speedRatio;
    state_.lockupTorqueNm = lockTorque;
    state_.converterPumpTorqueNm = hydPumpTorque + lockTorque;
    state_.converterTurbineTorqueNm = hydTurbineTorque + lockTorque;

    const float turbineTorque = state_.converterTurbineTorqueNm * state_.shiftTorqueFactor;
    state_.wheelTorqueNm = state_.converterCoupled
        ? turbineTorque * ratio * config_.finalDrive *
          (config_.transferCaseRequired ? std::max(0.1f, config_.transferCaseHighRatio) : 1.0f) *
          config_.drivelineEfficiency
        : 0.0f;

    const float tireRadius = std::max(0.05f, config_.tireRadiusM);
    state_.driveForceN = state_.wheelTorqueNm / tireRadius;

    // Rotational inertia is reflected into an equivalent translating mass.
    const float wheelMassEquivalent = 4.0f * config_.wheelInertiaKgM2 / (tireRadius * tireRadius);
    const float transferRatio = config_.transferCaseRequired ? std::max(0.1f, config_.transferCaseHighRatio) : 1.0f;
    const float totalFinalRatio = config_.finalDrive * transferRatio;
    float drivelineMassEquivalent = config_.drivelineInertiaKgM2 * totalFinalRatio * totalFinalRatio /
                                    (tireRadius * tireRadius);
    if (ratio > 0.0f) drivelineMassEquivalent += config_.engineInertiaKgM2 * ratio * ratio *
                                                totalFinalRatio * totalFinalRatio /
                                                (tireRadius * tireRadius) * (state_.converterLocked ? 1.0f : 0.18f);
    state_.effectiveMassKg = std::max(100.0f, config_.vehicleMassKg + wheelMassEquivalent + drivelineMassEquivalent);

    state_.aeroForceN = 0.5f * kAirDensity * config_.dragCoefficient * config_.frontalAreaM2 *
                        state_.speedMps * state_.speedMps;
    const float pressureFactor = std::clamp(220.0f / std::max(80.0f, config_.tirePressureKpa), 0.75f, 1.55f);
    const float rollingNominal = config_.vehicleMassKg * kGravity * config_.rollingResistanceCoefficient * pressureFactor;
    state_.rollingForceN = state_.speedMps > 0.08f
        ? rollingNominal
        : std::min(std::abs(state_.driveForceN), rollingNominal);
    const float gradeRadians = std::atan(config_.roadGradePercent / 100.0f);
    state_.gradeForceN = config_.vehicleMassKg * kGravity * std::sin(gradeRadians);
    state_.dynoForceN = std::max(0.0f, config_.dynoLoadForceN);
    state_.brakeForceN = state_.brake * config_.vehicleMassKg * kGravity * 0.92f;
    state_.roadLoadForceN = state_.aeroForceN + state_.rollingForceN + state_.gradeForceN + state_.dynoForceN;

    const float tractionLimit = config_.tractionCoefficient * config_.vehicleMassKg * kGravity;
    const float usableDriveForce = std::clamp(state_.driveForceN, -tractionLimit, tractionLimit);
    const float netForce = usableDriveForce - state_.roadLoadForceN - state_.brakeForceN;
    state_.accelerationMps2 = netForce / state_.effectiveMassKg;
    state_.speedMps = std::max(0.0f, state_.speedMps + state_.accelerationMps2 * dtSeconds);

    // The engine feels the converter reaction. This is the missing reverse path that gives mass weight.
    const float netEngineTorque = grossEngineTorqueNm - frictionTorqueNm - state_.converterPumpTorqueNm;
    state_.netCrankTorqueNm = netEngineTorque;
    if (!state_.converterLocked) {
        const float angularAcceleration = netEngineTorque / std::max(0.05f, config_.engineInertiaKgM2);
        state_.rpm += angularAcceleration * dtSeconds * 60.0f / kTwoPi;
    }

    UpdateShaftKinematics();
    if (state_.converterLocked) {
        state_.rpm = std::max(config_.idleRpm, state_.turbineRpm);
        state_.pumpRpm = state_.rpm;
    }
    state_.converterSlip = state_.converterCoupled && state_.pumpRpm > 1.0f
        ? std::abs(state_.pumpRpm - state_.turbineRpm) / state_.pumpRpm
        : 0.0f;
    if (state_.converterLocked && state_.converterSlip < 0.012f) state_.converterSlip = 0.0f;

    const float available = std::max(35.0f, TorqueAtRpm(std::max(config_.idleRpm, state_.rpm)));
    state_.engineLoad = std::clamp((std::abs(state_.converterPumpTorqueNm) + frictionTorqueNm) / available, 0.0f, 1.18f);
}

// The gearbox owns the shaft. Advance only the intake, fuel and turbo state here.
void PowertrainSimulation::OnShaft(float dt,float rpm,float speed,float pedal){
    state_.rpm=rpm;state_.speedMps=speed;state_.engineRunning=true;SetControls(pedal,0);
    if(externalCircuits_?fuel06_:config_.julyPowertrain){UpdateGasPath06(dt);state_.compressorOutletPressureBar=state_.compressorPressureRatio-1;}
    else UpdateGasPath(dt);
}

void PowertrainSimulation::Update(float dtSeconds) {
    dtSeconds = std::clamp(dtSeconds, 0.0f, 0.05f);
    UpdateShaftKinematics();
    if (externalCircuits_?fuel06_:config_.julyPowertrain) {
        UpdateGasPath06(dtSeconds);
        // Expose the older model's values to the modern instruments.
        state_.actualAfr = state_.fuelFlowGps > 0.f ? state_.airFlowGps / state_.fuelFlowGps : 0.f;
        state_.compressorOutletPressureBar = state_.compressorPressureRatio - 1.f;
    } else {
        UpdateGasPath(dtSeconds);
    }

    if (!state_.engineRunning) {
        state_.rpm = MoveToward(state_.rpm, 0.0f, 900.0f * dtSeconds);
        state_.pumpRpm = state_.rpm;
        state_.engineTorqueNm = 0.0f;
        state_.netCrankTorqueNm = 0.0f;
        state_.wheelTorqueNm = 0.0f;
        state_.powerKw = 0.0f;
        state_.oilPressureBar = MoveToward(state_.oilPressureBar, 0.0f, 3.0f * dtSeconds);
        state_.engineTemperatureC = MoveToward(state_.engineTemperatureC, 22.0f, 1.0f * dtSeconds);
        state_.converterPumpTorqueNm = 0.0f;
        state_.converterTurbineTorqueNm = 0.0f;
        state_.lockupTorqueNm = 0.0f;
        state_.engineLoad = 0.0f;
        return;
    }

    if (state_.starterActive) {
        state_.rpm = MoveToward(state_.rpm, config_.idleRpm, 2250.0f * dtSeconds);
        if (state_.rpm >= config_.idleRpm * 0.92f) state_.starterActive = false;
    }

    if (externalCircuits_?gearbox06_:config_.julyPowertrain) UpdateTransmissionLogic06(dtSeconds);
    else UpdateTransmissionLogic(dtSeconds);
    UpdateShift(dtSeconds);
    UpdateShaftKinematics();

    const float rpmForTorque = std::clamp(state_.rpm, 400.0f, config_.redlineRpm);
    float grossTorque = TorqueAtRpm(rpmForTorque) * std::clamp(state_.combustionLoad, 0.0f, 1.0f);
    const float idleError = config_.idleRpm - state_.rpm;
    const float idleControlTorque = std::clamp(idleError * 0.32f, 0.0f, 92.0f);
    grossTorque += idleControlTorque;
    if (state_.rpm >= config_.redlineRpm) grossTorque *= 0.06f;

    const float frictionTorque = 15.0f + 0.0042f * state_.rpm;
    const float manifoldVacuumBar = std::max(0.0f, -state_.manifoldPressureBar);
    const float pumpingTorque = state_.rpm > config_.idleRpm
        ? (config_.julyPowertrain
            ? (1.0f - state_.throttle) * (6.0f + 0.0046f * state_.rpm)
            : manifoldVacuumBar * (8.0f + 0.0062f * state_.rpm))
        : 0.0f;
    const float totalFriction = (frictionTorque + pumpingTorque) * config_.parasiticLossScale;

    state_.engineTorqueNm = grossTorque - totalFriction;
    state_.powerKw = std::max(0.0f, state_.engineTorqueNm) * state_.rpm * kTwoPi / 60.0f / 1000.0f;

    UpdateConverterAndVehicle(dtSeconds, grossTorque, totalFriction);

    // Stable idle and bounded redline after the torque integration.
    if (state_.rpm < 520.0f) state_.rpm = MoveToward(state_.rpm, config_.idleRpm, 1100.0f * dtSeconds);
    state_.rpm = std::clamp(state_.rpm, 0.0f, config_.redlineRpm + 70.0f);
    state_.pumpRpm = state_.rpm;

    state_.oilPressureBar = 0.9f + 4.0f * std::clamp(state_.rpm / config_.redlineRpm, 0.0f, 1.0f);
    const float heatTarget = 72.0f + 22.0f * std::clamp(state_.combustionLoad * (0.45f + 0.55f * state_.engineLoad), 0.0f, 1.0f);
    state_.engineTemperatureC = MoveToward(state_.engineTemperatureC, heatTarget, 1.8f * dtSeconds);

    if (state_.brake > 0.01f && state_.speedMps < 0.05f) state_.speedMps = 0.0f;
}

} // namespace fairlady
