#pragma once

#include <array>
#include <cstdint>

namespace fairlady {

enum class FuelMeteringType : std::uint8_t {
    ElectronicFuelInjection,
    Carburetor,
    MechanicalDieselInjection
};

enum class EngineCombustionType : std::uint8_t {
    SparkIgnition,
    DieselDirectInjection,
    DieselIndirectInjection
};

enum class KickdownType : std::uint8_t {
    Optimized,
    ProtectionLimited,
    MechanicalForced
};

enum class ModuleType : std::uint8_t {
    Driver,
    Engine,
    TorqueConverter,
    Transmission,
    TransferCase,
    PropShaft,
    RearDifferential,
    WheelLeft,
    WheelRight,
    Count
};

struct PowertrainConfig {
    bool julyPowertrain = false;  // Z31 0.6.0-r2
    float idleRpm = 850.0f;
    float converterCouplingRpm = 650.0f;
    float converterStallRpm = 2150.0f;
    float redlineRpm = 6500.0f;
    float peakTorqueNm = 344.0f;
    float torquePeakRpmFraction = 0.52f;
    float engineDisplacementL = 2.96f;
    int cylinderCount = 6;
    int gearCount = 4;
    bool turboEnabled = true;
    EngineCombustionType combustionType = EngineCombustionType::SparkIgnition;
    bool transferCaseRequired = false;
    float transferCaseHighRatio = 1.0f;
    int drivenWheelCount = 2;

    // Vehicle load authority. These values are consumed by the same core that feeds audio.
    float vehicleMassKg = 1460.0f;
    // A tire is described by its real unloaded dimensions and its loaded rolling
    // radius. Driveline kinematics use tireRadiusM; the other fields preserve the
    // actual tire/wheel package and speedometer calibration.
    float tireNominalDiameterIn = 24.8f;
    float tireSectionWidthIn = 8.9f;
    float wheelDiameterIn = 16.0f;
    float tireLoadedRadiusFactor = 0.963f;
    float tireRadiusM = 0.303f;
    float speedometerCalibrationRadiusM = 0.303f;
    float tirePressureKpa = 220.0f;
    float tireMassKg = 12.5f;
    float wheelMassKg = 9.0f;
    float wheelInertiaKgM2 = 1.45f;
    float drivelineInertiaKgM2 = 0.42f;
    float engineInertiaKgM2 = 0.34f;
    float rollingResistanceCoefficient = 0.0145f;
    float dragCoefficient = 0.32f;
    float frontalAreaM2 = 1.85f;
    float roadGradePercent = 0.0f;
    float dynoLoadForceN = 0.0f;
    float parasiticLossScale = 1.0f; // unity on all original Fairlady powertrains
    float tractionCoefficient = 0.92f;

    // Driveline.
    float finalDrive = 3.70f;
    float drivelineEfficiency = 0.88f;
    std::array<float, 4> gearRatios{2.785f, 1.545f, 1.000f, 0.694f};

    // Converter and lock-up clutch.
    float converterStallTorqueRatio = 2.10f;
    float converterStallKFactor = 164.0f;
    float converterCouplingKFactor = 252.0f;
    float lockupCapacityNm = 430.0f;
    float lockupApplyRate = 2.8f;
    float lockupReleaseRate = 8.0f;
    float lockupSpeedKmh = 54.0f;

    // Shift maps: low-load and full-load target speeds for 1->2, 2->3, 3->4.
    std::array<float, 3> upshiftLowKmh{18.0f, 34.0f, 56.0f};
    std::array<float, 3> upshiftHighKmh{60.0f, 102.0f, 158.0f};
    float minimumGearHoldSeconds = 1.05f;

    // Turbo shaft energy balance. The shaft speed is integrated from turbine
    // power minus compressor work and bearing losses; it is not a timer or an
    // RPM-following oscillator.
    float turboMaximumRpm = 165000.0f;
    float turboShaftInertiaKgM2 = 2.2e-5f;
    float turboTurbineEfficiency = 0.68f;
    float turboCompressorEfficiency = 0.70f;
    float turboCompressorInducerDiameterM = 0.046f;
    float turboCompressorExducerDiameterM = 0.060f;
    float turboSurgeFlowCoefficient = 0.030f;
    float turboChokeFlowCoefficient = 0.125f;
    float turboBearingLossWatts = 95.0f;
    float turboBearingLossCoeff = 5.5e-6f;
    float wastegateTargetBoostBar = 0.72f;
    float turboCompressorMapMaxBoostBar = 0.94f;
    float wastegateResponseHz = 5.0f;
    float volumetricEfficiency = 0.84f;
    float maximumFuelFlowGps = 18.0f;

    // Mechanical diesel injection: pedal moves the governor/rack, while the air
    // path remains unthrottled. Fuel is limited by available air and the selected
    // full-load smoke AFR. These fields are inactive for spark-ignition presets.
    float dieselIdleFuelGps = 0.75f;
    float dieselFullLoadAfr = 18.0f;
    float dieselCruiseAfr = 42.0f;
    float dieselInjectionPumpResponseHz = 8.0f;
    float dieselGovernorStartRpmFraction = 0.90f;
    float dieselGovernorCutRpmFraction = 1.00f;
    float dieselBoostCompensatorStartBar = 0.05f;
    float dieselBoostFuelAuthority = 0.28f;

    // Driver pedal -> actual intake hardware. The pedal rotates a cable/cam and
    // throttle plate; it never commands torque, RPM, boost or fuel percentage.
    FuelMeteringType fuelMetering = FuelMeteringType::ElectronicFuelInjection;
    float ambientPressureBar = 1.0f;
    float intakeManifoldVolumeM3 = 0.0048f;
    float throttleBoreDiameterM = 0.060f;
    int throttleBoreCount = 1;
    float throttleDischargeCoefficient = 0.82f;
    float throttleClosedAngleDegrees = 3.5f;
    float throttleOpenAngleDegrees = 82.0f;
    float throttleCableCamInitialRatio = 0.16f;
    float throttleCableCamKneePedal = 0.35f;
    float throttleCableCamAfterKneeExponent = 0.90f;
    float idleAirBypassAreaM2 = 2.3e-5f;

    // EFI meters fuel from the air actually entering the cylinders.
    float efiCruiseAfr = 14.7f;
    float efiFullLoadAfr = 12.3f;
    float injectorResponseHz = 16.0f;

    // Four-barrel carburetor. Primary and secondary air paths are separate;
    // fuel comes from idle/progression/main/power circuits plus a finite
    // accelerator-pump shot on positive pedal movement.
    int carbPrimaryBoreCount = 2;
    float carbPrimaryBoreDiameterM = 0.035f;
    int carbSecondaryBoreCount = 2;
    float carbSecondaryBoreDiameterM = 0.051f;
    float carbSecondaryStartPedal = 0.52f;
    float carbSecondaryResponseHz = 3.2f;
    float carbCruiseAfr = 14.4f;
    float carbPowerAfr = 12.8f;
    float carbPowerEnrichmentVacuumBar = -0.18f;
    float carbFuelCircuitResponseHz = 4.2f;
    float acceleratorPumpCapacityCc = 1.05f;
    float acceleratorPumpShotCcPerFullStroke = 0.78f;
    float acceleratorPumpDischargeSeconds = 0.24f;
    float acceleratorPumpRechargeSeconds = 1.4f;
    float gasolineDensityGPerCc = 0.74f;

    // Transmission-specific forced kickdown. MechanicalForced deliberately
    // ignores the torque/power peak and only respects the mechanical redline.
    KickdownType kickdownType = KickdownType::Optimized;
    float kickdownActivationPedal = 0.985f;
    float kickdownReleasePedal = 0.90f;
    float kickdownMaximumRpmFraction = 0.995f;
};

struct PowertrainState {
    bool engineRunning = false;
    bool starterActive = false;
    bool shifting = false;
    bool converterCoupled = false;
    bool converterLocked = false;
    bool kickdownArmed = true;
    int kickdownStage = 0;

    float throttle = 0.0f;
    float brake = 0.0f;
    float rpm = 0.0f;
    float speedMps = 0.0f;
    float accelerationMps2 = 0.0f;
    float engineTorqueNm = 0.0f;
    float netCrankTorqueNm = 0.0f;
    float wheelTorqueNm = 0.0f;
    float powerKw = 0.0f;
    float engineLoad = 0.0f;

    float converterSlip = 0.0f;
    float converterSpeedRatio = 0.0f;
    float converterRatio = 1.0f;
    float converterPumpTorqueNm = 0.0f;
    float converterTurbineTorqueNm = 0.0f;
    float lockupCommand = 0.0f;
    float lockupTorqueNm = 0.0f;
    float shiftTimer = 0.0f;
    float shiftDuration = 0.0f;
    float shiftTorqueFactor = 1.0f;
    float gearTime = 0.0f;
    float upshiftDemandTime = 0.0f;
    float downshiftDemandTime = 0.0f;

    float engineTemperatureC = 22.0f;
    float oilPressureBar = 0.0f;

    // Road-load telemetry.
    float effectiveMassKg = 1460.0f;
    float driveForceN = 0.0f;
    float aeroForceN = 0.0f;
    float rollingForceN = 0.0f;
    float gradeForceN = 0.0f;
    float dynoForceN = 0.0f;
    float brakeForceN = 0.0f;
    float roadLoadForceN = 0.0f;

    // Causal states exposed to the procedural audio graph.
    float fuelDemand = 0.0f;
    float fuelFlowGps = 0.0f;
    float meteredFuelFlowGps = 0.0f;
    float airFlowGps = 0.0f;
    float throttleAirFlowGps = 0.0f;
    float throttlePlateAngleDegrees = 0.0f;
    float throttleEffectiveAreaM2 = 0.0f;
    float manifoldAirMassKg = 0.0f;
    float manifoldPressureBar = 0.0f;
    float compressorOutletPressureBar = 0.0f;
    float targetAfr = 14.7f;
    float actualAfr = 14.7f;
    float carbSecondaryOpening = 0.0f;
    float acceleratorPumpReservoirCc = 0.0f;
    float acceleratorPumpShotRemainingG = 0.0f;
    float acceleratorPumpFuelGps = 0.0f;
    float previousThrottle = 0.0f;
    // Spark-ignition idle-air control and overrun fuel cut. These states let an
    // automatic creep at idle without allowing the engine to feed itself faster
    // and faster at a closed pedal.
    float idleAirValveOpening = 1.0f;
    bool decelFuelCutActive = false;
    bool kickdownSwitchActive = false;
    float exhaustPressureBar = 0.0f;
    float intakeTemperatureK = 298.0f;
    float exhaustTemperatureK = 650.0f;
    float turboSpool = 0.0f;
    float turboRpm = 0.0f;
    float turboAngularAccelerationRadS2 = 0.0f;
    float turbinePowerW = 0.0f;
    float compressorPowerW = 0.0f;
    float turboBearingPowerW = 0.0f;
    float wastegateOpen = 0.0f;
    float compressorPressureRatio = 1.0f;
    float compressorCorrectedFlowKgS = 0.0f;
    float compressorFlowCoefficient = 0.0f;
    float compressorSurgeMargin = 1.0f;
    float compressorChokeMargin = 1.0f;
    float compressorTipSpeedMps = 0.0f;
    float compressorTipMach = 0.0f;
    float pumpRpm = 0.0f;
    float turbineRpm = 0.0f;
    float outputShaftRpm = 0.0f;
    float wheelRpm = 0.0f;
    float combustionLoad = 0.0f;
    float kickdownCooldown = 0.0f;
    float kickdownDemandTime = 0.0f;
    float kickdownRearmTime = 0.0f;

    int gear = 0;
    int pendingGear = 0;
    float indicatedSpeedMps = 0.0f;
};

class PowertrainSimulation {
public:
    PowertrainSimulation();

    void Reset();
    void SetInstalled(ModuleType type, bool installed);
    [[nodiscard]] bool IsInstalled(ModuleType type) const;
    [[nodiscard]] bool HasCompleteDrivetrain() const;
    [[nodiscard]] bool CanStart() const;

    void StartEngine();
    void StopEngine();
    void SetControls(float throttle, float brake);
    void SetCircuits(bool fuel06,bool gearbox06){externalCircuits_=true;fuel06_=fuel06;gearbox06_=gearbox06;}
    void OnShaft(float dt,float rpm,float speed,float pedal);
    void SetCurve(const std::array<float,10>& rpm,const std::array<float,10>& torque){curveRpm_=rpm;curveNm_=torque;}
    void Update(float dtSeconds);

    [[nodiscard]] const PowertrainConfig& Config() const { return config_; }
    [[nodiscard]] PowertrainConfig& Config() { return config_; }
    [[nodiscard]] const PowertrainState& State() const { return state_; }

    [[nodiscard]] float TorqueAtRpm(float rpm) const;
    [[nodiscard]] float PowerAtRpmKw(float rpm) const;
    [[nodiscard]] float SpeedKmh() const { return state_.speedMps * 3.6f; }
    [[nodiscard]] float IndicatedSpeedKmh() const { return state_.indicatedSpeedMps * 3.6f; }
    [[nodiscard]] float BoostBar() const { return state_.manifoldPressureBar; }

private:
    void BeginShift(int targetGear);
    void UpdateShift(float dtSeconds);
    void UpdateTransmissionLogic(float dtSeconds);
    void UpdateGasPath(float dtSeconds);
    void UpdateGasPath06(float dtSeconds);
    void UpdateTransmissionLogic06(float dtSeconds);
    void UpdateShaftKinematics();
    void UpdateConverterAndVehicle(float dtSeconds, float grossEngineTorqueNm, float frictionTorqueNm);
    float PredictedRpmForGear(int gear) const;
    float AvailableWheelForceForGear(int gear) const;

    bool externalCircuits_{},fuel06_{},gearbox06_{};
    PowertrainConfig config_{};
    std::array<float,10> curveRpm_{},curveNm_{};
    PowertrainState state_{};
    std::array<bool, static_cast<std::size_t>(ModuleType::Count)> installed_{};
};

} // namespace fairlady
