#include "Bank.h"
#include <stdexcept>
#include "../oasis/BigRedTuning.h"
#include "../oasis/V8.h"
#include "../oasis/VehicleCabin.h"

namespace fairlady {
using namespace OASIS::VehicleLab;

// The dyno supplies RPM and load. These are bench fixtures, not vehicle physics
// for a boat, a snowblower or an ATV. Sound profiles come from OASIS itself.
static void ConfigureBench(const Recipe& r, PowertrainConfig& c, AudioParameters& p) {
    const bool gt = GranTurismo(r.preset);
    if (gt) {
        c.cylinderCount = 8;
        c.engineDisplacementL = 3.5f;
        c.redlineRpm = 8800.f;
        c.wastegateTargetBoostBar = .72f;
    } else {
        const auto& profile = EngineProfile(r.model);
        c.cylinderCount = int(profile.engine.count);
        c.engineDisplacementL = profile.engine.displacementL;
        c.redlineRpm = profile.redlineRpm;
        c.turboEnabled = profile.diesel;
        if (profile.diesel) {
            c.fuelMetering = FuelMeteringType::MechanicalDieselInjection;
            c.combustionType = EngineCombustionType::DieselDirectInjection;
        }
    }
    // Scale friction and bypass to the swept volume of small bench engines.
    if(c.engineDisplacementL < 1.f) {
        const float scale=c.engineDisplacementL/2.96f;
        c.parasiticLossScale=scale;
        c.idleAirBypassAreaM2*=scale;
        c.throttleBoreDiameterM*=std::sqrt(scale);
        c.intakeManifoldVolumeM3*=scale;
    }
    c.vehicleMassKg = r.massKg;
    c.peakTorqueNm = r.torqueNm;
    c.finalDrive = r.finalDrive;
    c.idleRpm = r.idle;
    c.converterCouplingRpm = r.idle * .75f;
    c.converterStallRpm = std::clamp(c.redlineRpm * .46f, r.idle + 200.f, 3500.f);
    c.engineInertiaKgM2 = std::clamp(.12f*c.engineDisplacementL, .06f, .95f);
    const float k = c.converterStallRpm / std::sqrt(c.peakTorqueNm*.7f);
    c.converterStallKFactor = k;
    c.converterCouplingKFactor = 1.55f*k;
    for(int i=0;i<3;++i){
        const float kmh = c.redlineRpm * .377f * c.tireRadiusM / (r.finalDrive*c.gearRatios[i]);
        c.upshiftHighKmh[i] = .85f*kmh;
        c.upshiftLowKmh[i] = .42f*kmh;
    }
    p.masterTrimDb = 0;
    p.busTrimDb.fill(0);
    p.busEnabled.fill(true);
    p.monitorStage = WaveStage::FinalMix;
}

AudioControlFrame Capture(const PowertrainSimulation& simulation_) {
    const auto& ps = simulation_.State();
    AudioControlFrame audioControl{};
    audioControl.engineRunning = ps.engineRunning;
    audioControl.starterActive = ps.starterActive;
    audioControl.shifting = ps.shifting;
    audioControl.converterCoupled = ps.converterCoupled;
    audioControl.converterLocked = ps.converterLocked;
    audioControl.rpm = ps.rpm;
    audioControl.throttle = ps.throttle;
    audioControl.combustionLoad = ps.combustionLoad;
    audioControl.engineLoad = ps.engineLoad;
    audioControl.engineTorqueNm = ps.engineTorqueNm;
    audioControl.netCrankTorqueNm = ps.netCrankTorqueNm;
    audioControl.fuelFlowGps = ps.fuelFlowGps;
    audioControl.airFlowGps = ps.airFlowGps;
    audioControl.throttleAirFlowGps = ps.throttleAirFlowGps;
    audioControl.manifoldPressureBar = ps.manifoldPressureBar;
    audioControl.compressorOutletPressureBar = ps.compressorOutletPressureBar;
    audioControl.exhaustPressureBar = ps.exhaustPressureBar;
    audioControl.intakeTemperatureK = ps.intakeTemperatureK;
    audioControl.exhaustTemperatureK = ps.exhaustTemperatureK;
    audioControl.turboRpm = ps.turboRpm;
    audioControl.compressorCorrectedFlowKgS = ps.compressorCorrectedFlowKgS;
    audioControl.compressorFlowCoefficient = ps.compressorFlowCoefficient;
    audioControl.compressorSurgeMargin = ps.compressorSurgeMargin;
    audioControl.compressorChokeMargin = ps.compressorChokeMargin;
    audioControl.compressorTipSpeedMps = ps.compressorTipSpeedMps;
    audioControl.compressorTipMach = ps.compressorTipMach;
    audioControl.pumpRpm = ps.pumpRpm;
    audioControl.turbineRpm = ps.turbineRpm;
    audioControl.outputShaftRpm = ps.outputShaftRpm;
    audioControl.transmissionInputTorqueNm = ps.converterTurbineTorqueNm;
    audioControl.converterSlip = ps.converterSlip;
    audioControl.lockupCommand = ps.lockupCommand;
    audioControl.lockupTorqueNm = ps.lockupTorqueNm;
    audioControl.speedMps = ps.speedMps;
    audioControl.gear = ps.gear;
    audioControl.cylinderCount = simulation_.Config().cylinderCount;
    return audioControl;
}

void BuildFactoryPreset(VehiclePreset preset, PowertrainConfig& config,
                                      AudioParameters& audioParams) {
    config = PowertrainConfig{};
    audioParams = AudioParameters{};

    if (Devil(preset)) {
        BuildFactoryPreset(VehiclePreset::Z31July,config,audioParams);
        auto& p=audioParams;
        auto& e=p.engine;
        p.masterTrimDb=0;
        p.monitorStage=WaveStage::FinalMix;
        e.bankAngleDegrees=90;
        e.blockModalFrequencyHz=148;
        e.blockDampingRatio=.23f;
        if(preset==VehiclePreset::Viper||preset==VehiclePreset::Gallardo){
            const bool l=preset==VehiclePreset::Gallardo;
            p.pipes=l?devil::gallardo:devil::viper;
            config.cylinderCount=10;
            config.julyPowertrain=false;
            config.turboEnabled=false;
            config.engineDisplacementL=e.displacementL=l?4.961f:8.f;
            config.idleRpm=l?950.f:700.f;
            config.redlineRpm=l?8150.f:5650.f;
            config.peakTorqueNm=l?510.f:630.f;
            config.maximumFuelFlowGps=56.f;
            config.throttleBoreDiameterM=l?.086f:.094f;
            config.idleAirBypassAreaM2*=e.displacementL/2.96f;
            config.intakeManifoldVolumeM3=p.intake.plenumVolumeM3=l?.0036f:.008f;
            config.finalDrive=l?4.1f:3.07f;
            config.engineInertiaKgM2=l?.35f:.56f;
            config.converterCouplingRpm=config.idleRpm*.75f;
            config.converterStallRpm=l?3200.f:2250.f;
            config.converterStallKFactor=config.converterStallRpm/std::sqrt(config.peakTorqueNm*.7f);
            config.converterCouplingKFactor=1.55f*config.converterStallKFactor;
            for(int i=0;i<3;i++){
                const float limit=config.redlineRpm*.377f*config.tireRadiusM/(config.finalDrive*config.gearRatios[i]);
                config.upshiftLowKmh[i]=.38f*limit;
                config.upshiftHighKmh[i]=.92f*limit;
            }
            p.exhaust.turbinePressureTransmissionAtFullLoad=1;
            p.exhaust.runnerLengthM=l?.41f:.50f;
            p.intake.runnerLengthM=l?.23f:.37f;
            e.boreM=l?.0825f:.1016f;
            if(l){
                e.firingOrder={1,6,5,10,2,7,3,8,4,9,11,12};
                e.cylinderBank={0,0,0,0,0,1,1,1,1,1,0,1};
                e.blockModalFrequencyHz=235;
                e.blockDampingRatio=.24f;
            } else {
                e.firingOrder={1,10,9,4,3,6,5,8,7,2,11,12};
                for(int i=1;i<10;i+=2)e.ignitionPhaseTrimDegrees[i]=-18;
            }
        } else if(preset==VehiclePreset::Devil6){
            p.pipes=devil::v6;
            e.bankAngleDegrees=60;
            e.blockModalFrequencyHz=177;
            e.blockDampingRatio=.25f;
        } else if(preset==VehiclePreset::Devil4){
            config.cylinderCount=4;
            config.engineDisplacementL=e.displacementL=1.48f;
            config.peakTorqueNm=172;
            e.firingOrder={1,3,2,4,5,6,7,8,9,10,11,12};
        } else {
            config.cylinderCount=8;
            e.firingOrder=devil::crossPlane;
            p.isolated=preset==VehiclePreset::Cobra;
        }
        p.cylinders=config.cylinderCount;
        return;
    }
    if (preset == VehiclePreset::Z31July) {
        // Fairlady_v0.6.0-r2, ApplyPreset(Fairlady300ZX). The common audio
        // parameters still have the original defaults. No 0.10.1 overrides.
        config.julyPowertrain = true;
        config.speedometerCalibrationRadiusM = config.tireRadiusM = 0.315f;
        audioParams.engine.firingOrder = {1,2,3,4,5,6,7,8,9,10,11,12};
        return;
    }
    if (Oasis(preset)) {
        ConfigureBench(Entry(preset), config, audioParams);
        return;
    }
    if (preset == VehiclePreset::Fairlady300ZX || preset == VehiclePreset::Z31Eight) {
        // This single change reproduces Z31-8-cylindres.flac.
        if (preset == VehiclePreset::Z31Eight) config.cylinderCount = 8;
        config.fuelMetering = FuelMeteringType::ElectronicFuelInjection;
        config.combustionType = EngineCombustionType::SparkIgnition;
        config.intakeManifoldVolumeM3 = 0.0048f;
        config.throttleBoreCount = 1;
        config.throttleBoreDiameterM = 0.060f;
        config.throttleCableCamInitialRatio = 0.16f;
        config.throttleCableCamKneePedal = 0.35f;
        config.throttleCableCamAfterKneeExponent = 0.90f;
        config.idleAirBypassAreaM2 = 2.3e-5f;
        config.efiCruiseAfr = 14.7f;
        config.efiFullLoadAfr = 12.3f;
        config.injectorResponseHz = 16.0f;
        config.kickdownType = KickdownType::Optimized;
        audioParams.engine.firingOrder = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12};
        audioParams.turbo.compressorInletDiameterM = 0.060f;
        audioParams.turbo.compressorInducerDiameterM = config.turboCompressorInducerDiameterM;
        audioParams.turbo.compressorExducerDiameterM = config.turboCompressorExducerDiameterM;
        audioParams.turbo.surgeFlowCoefficient = config.turboSurgeFlowCoefficient;
        audioParams.turbo.chokeFlowCoefficient = config.turboChokeFlowCoefficient;
        audioParams.turbo.ductModalFrequencyHz = 2850.0f;
        audioParams.turbo.ductDampingRatio = 0.46f;
        audioParams.turbo.ductRadiationEfficiency = 0.030f;
        audioParams.turbo.bladeFlowModulationDepth = 0.16f;
        return;
    }

    // Shared K10 chassis and driveline. Engine presets below replace only the
    // actual engine/induction configuration and its causal wave source.
    config.converterCouplingRpm = 560.0f;
    config.converterStallRpm = 1780.0f;
    config.gearCount = 3;
    config.transferCaseRequired = true;
    config.transferCaseHighRatio = 1.0f;
    config.drivenWheelCount = 4;
    config.vehicleMassKg = 1910.0f;
    config.tirePressureKpa = 205.0f;
    config.drivelineInertiaKgM2 = 0.92f;
    config.rollingResistanceCoefficient = 0.0205f;
    config.dragCoefficient = 0.55f;
    config.frontalAreaM2 = 2.90f;
    config.tractionCoefficient = 0.80f;
    config.finalDrive = 3.73f;
    config.drivelineEfficiency = 0.82f;
    config.gearRatios = {2.52f, 1.52f, 1.00f, 1.00f};
    config.converterStallTorqueRatio = 2.05f;
    config.converterStallKFactor = 178.0f;
    config.converterCouplingKFactor = 265.0f;
    config.lockupCapacityNm = 0.0f;
    config.lockupSpeedKmh = 999.0f;
    config.minimumGearHoldSeconds = 1.20f;
    config.kickdownType = KickdownType::MechanicalForced;
    config.kickdownActivationPedal = 0.985f;
    config.kickdownReleasePedal = 0.90f;
    config.kickdownMaximumRpmFraction = 0.995f;
    config.tireNominalDiameterIn = 31.0f;
    config.tireSectionWidthIn = 10.50f;
    config.wheelDiameterIn = 15.0f;
    config.tireLoadedRadiusFactor = 0.960f;
    config.tireRadiusM = config.tireNominalDiameterIn * 0.0254f * 0.5f * config.tireLoadedRadiusFactor;
    config.speedometerCalibrationRadiusM = config.tireRadiusM;
    config.tireMassKg = 20.0f;
    config.wheelMassKg = 12.0f;
    config.wheelInertiaKgM2 = 2.75f;

    audioParams.masterTrimDb = 12.0f;
    audioParams.busTrimDb.fill(0.0f);
    audioParams.busEnabled = {true, true, true, false, false, false, false};
    audioParams.converter.housingRadiationEfficiency = 0.0f;
    audioParams.transmission.caseRadiationEfficiency = 0.0f;
    audioParams.transmission.drivingToothCount = {16, 23, 31, 31};

    if (preset == VehiclePreset::ChevyK10_1978) {
        config.idleRpm = 650.0f;
        config.redlineRpm = 4400.0f;
        config.peakTorqueNm = 352.5f;
        config.torquePeakRpmFraction = 0.55f;
        config.engineDisplacementL = 5.735f;
        config.cylinderCount = 8;
        config.turboEnabled = false;
        config.combustionType = EngineCombustionType::SparkIgnition;
        config.fuelMetering = FuelMeteringType::Carburetor;
        config.intakeManifoldVolumeM3 = 0.0082f;
        config.throttleCableCamInitialRatio = 0.57f;
        config.throttleCableCamKneePedal = 0.45f;
        config.throttleCableCamAfterKneeExponent = 0.85f;
        config.throttleDischargeCoefficient = 0.80f;
        config.idleAirBypassAreaM2 = 2.4e-5f;
        config.carbPrimaryBoreCount = 2;
        config.carbPrimaryBoreDiameterM = 0.035f;
        config.carbSecondaryBoreCount = 2;
        config.carbSecondaryBoreDiameterM = 0.051f;
        config.carbSecondaryStartPedal = 0.52f;
        config.carbSecondaryResponseHz = 3.0f;
        config.carbCruiseAfr = 14.4f;
        config.carbPowerAfr = 12.8f;
        config.carbPowerEnrichmentVacuumBar = -0.18f;
        config.carbFuelCircuitResponseHz = 4.0f;
        config.acceleratorPumpCapacityCc = 1.05f;
        config.acceleratorPumpShotCcPerFullStroke = 0.78f;
        config.acceleratorPumpDischargeSeconds = 0.24f;
        config.acceleratorPumpRechargeSeconds = 1.4f;
        config.engineInertiaKgM2 = 0.62f;
        config.upshiftLowKmh = {20.0f, 43.0f, 999.0f};
        config.upshiftHighKmh = {55.0f, 96.0f, 999.0f};
        config.volumetricEfficiency = 0.76f;
        config.maximumFuelFlowGps = 24.0f;
        config.turboMaximumRpm = 0.0f;
        config.wastegateTargetBoostBar = 0.0f;
        config.turboCompressorMapMaxBoostBar = 0.0f;

        audioParams.engine.waveform = CylinderWaveform::HarmonicBank;
        audioParams.engine.displacementL = 5.735f;
        audioParams.engine.boreM = 0.1016f;
        audioParams.engine.bankAngleDegrees = 90.0f;
        audioParams.engine.blockMassKg = 285.0f;
        audioParams.engine.blockModalFrequencyHz = 148.0f;
        audioParams.engine.blockDampingRatio = 0.23f;
        audioParams.engine.blockRadiationEfficiency = 0.042f;
        audioParams.engine.peakCylinderPressurePa = 5.8e6f;
        audioParams.engine.combustionDurationDegrees = 82.0f;
        audioParams.engine.firingOrder = {1, 8, 4, 3, 6, 5, 7, 2, 9, 10, 11, 12};
        audioParams.engine.cylinderBank = {0, 1, 0, 1, 0, 1, 0, 1, 0, 1, 0, 1};
        audioParams.intake.runnerLengthM = 0.31f;
        audioParams.intake.runnerDiameterM = 0.044f;
        audioParams.intake.plenumVolumeM3 = 0.0082f;
        audioParams.intake.plenumNeckLengthM = 0.12f;
        audioParams.intake.mouthDiameterM = 0.105f;
        audioParams.intake.radiationEfficiency = 0.070f;
        audioParams.exhaust.runnerLengthM = 0.38f;
        audioParams.exhaust.runnerDiameterM = 0.041f;
        audioParams.exhaust.manifoldVolumeM3 = 0.0068f;
        audioParams.exhaust.manifoldOutletDiameterM = 0.058f;
        audioParams.exhaust.turbinePressureTransmissionAtFullLoad = 1.0f;
        audioParams.exhaust.downpipeLengthM = 1.10f;
        audioParams.exhaust.downpipeDiameterM = 0.060f;
        audioParams.exhaust.chamber1LengthM = 0.48f;
        audioParams.exhaust.chamber1DiameterM = 0.27f;
        audioParams.exhaust.chamber1Absorption = 0.42f;
        audioParams.exhaust.interconnectLengthM = 0.30f;
        audioParams.exhaust.interconnectDiameterM = 0.050f;
        audioParams.exhaust.chamber2LengthM = 0.42f;
        audioParams.exhaust.chamber2DiameterM = 0.25f;
        audioParams.exhaust.chamber2Absorption = 0.50f;
        audioParams.exhaust.tailpipeLengthM = 0.75f;
        audioParams.exhaust.tailpipeDiameterM = 0.057f;
        audioParams.exhaust.tailpipeRadiationEfficiency = 0.082f;
        audioParams.turbo.ductRadiationEfficiency = 0.0f;
        audioParams.turbo.housingRadiationEfficiency = 0.0f;
        return;
    }

    // Common mechanical diesel rack/governor path.
    config.fuelMetering = FuelMeteringType::MechanicalDieselInjection;
    config.dieselIdleFuelGps = 0.72f;
    config.dieselFullLoadAfr = 18.0f;
    config.dieselCruiseAfr = 42.0f;
    config.dieselInjectionPumpResponseHz = 8.0f;
    config.dieselGovernorStartRpmFraction = 0.90f;
    config.dieselGovernorCutRpmFraction = 1.00f;
    config.dieselBoostCompensatorStartBar = 0.05f;
    config.dieselBoostFuelAuthority = 0.30f;
    config.intakeManifoldVolumeM3 = 0.010f;
    config.idleAirBypassAreaM2 = 0.0f;
    config.throttleCableCamInitialRatio = 1.0f;
    config.throttleCableCamKneePedal = 1.0f;
    config.throttleCableCamAfterKneeExponent = 1.0f;

    if (preset == VehiclePreset::ChevyK10_6BT59) {
        config.idleRpm = 750.0f;
        config.redlineRpm = 2800.0f;
        config.peakTorqueNm = 542.0f;
        config.torquePeakRpmFraction = 0.57f;
        config.engineDisplacementL = 5.9f;
        config.cylinderCount = 6;
        config.turboEnabled = true;
        config.combustionType = EngineCombustionType::DieselDirectInjection;
        config.engineInertiaKgM2 = 0.95f;
        config.volumetricEfficiency = 0.82f;
        config.maximumFuelFlowGps = 15.5f;
        config.upshiftLowKmh = {15.0f, 33.0f, 999.0f};
        config.upshiftHighKmh = {38.0f, 72.0f, 999.0f};
        config.turboMaximumRpm = 112000.0f;
        config.turboShaftInertiaKgM2 = 7.8e-5f;
        config.turboTurbineEfficiency = 0.66f;
        config.turboCompressorEfficiency = 0.68f;
        config.turboCompressorInducerDiameterM = 0.060f;
        config.turboCompressorExducerDiameterM = 0.082f;
        config.turboSurgeFlowCoefficient = 0.026f;
        config.turboChokeFlowCoefficient = 0.115f;
        config.wastegateTargetBoostBar = 0.72f;
        config.turboCompressorMapMaxBoostBar = 0.95f;
        config.turboBearingLossWatts = 150.0f;

        audioParams.engine.waveform = CylinderWaveform::DieselDirectPulse;
        audioParams.engine.harmonicCount = 24;
        audioParams.engine.displacementL = 5.9f;
        audioParams.engine.boreM = 0.102f;
        audioParams.engine.bankAngleDegrees = 0.0f;
        audioParams.engine.blockMassKg = 465.0f;
        audioParams.engine.blockModalFrequencyHz = 108.0f;
        audioParams.engine.blockDampingRatio = 0.28f;
        audioParams.engine.blockRadiationEfficiency = 0.052f;
        audioParams.engine.peakCylinderPressurePa = 11.5e6f;
        audioParams.engine.combustionDurationDegrees = 44.0f;
        audioParams.engine.dieselIgnitionDelayDegrees = 7.0f;
        audioParams.engine.dieselInjectionDurationDegrees = 26.0f;
        audioParams.engine.firingOrder = {1, 5, 3, 6, 2, 4, 7, 8, 9, 10, 11, 12};
        audioParams.engine.cylinderBank.fill(0);
        audioParams.intake.runnerLengthM = 0.46f;
        audioParams.intake.runnerDiameterM = 0.050f;
        audioParams.intake.plenumVolumeM3 = 0.011f;
        audioParams.intake.plenumNeckLengthM = 0.18f;
        audioParams.intake.mouthDiameterM = 0.115f;
        audioParams.intake.radiationEfficiency = 0.075f;
        audioParams.exhaust.runnerLengthM = 0.32f;
        audioParams.exhaust.runnerDiameterM = 0.044f;
        audioParams.exhaust.manifoldVolumeM3 = 0.0085f;
        audioParams.exhaust.manifoldOutletDiameterM = 0.070f;
        audioParams.exhaust.downpipeLengthM = 1.25f;
        audioParams.exhaust.downpipeDiameterM = 0.076f;
        audioParams.exhaust.turbinePressureTransmissionAtFullLoad = 0.54f;
        audioParams.turbo.compressorBladeCount = 7;
        audioParams.turbo.compressorSplitterBladeCount = 7;
        audioParams.turbo.turbineBladeCount = 11;
        audioParams.turbo.compressorInletDiameterM = 0.105f;
        audioParams.turbo.compressorInducerDiameterM = config.turboCompressorInducerDiameterM;
        audioParams.turbo.compressorExducerDiameterM = config.turboCompressorExducerDiameterM;
        audioParams.turbo.compressorTipClearanceM = 0.00035f;
        audioParams.turbo.diffuserOuterDiameterM = 0.135f;
        audioParams.turbo.diffuserPassageWidthM = 0.012f;
        audioParams.turbo.voluteOutletDiameterM = 0.075f;
        audioParams.turbo.voluteTongueClearanceM = 0.009f;
        audioParams.turbo.inletDuctLengthM = 0.58f;
        audioParams.turbo.inletDuctDiameterM = 0.105f;
        audioParams.turbo.chargePipeLengthM = 0.95f;
        audioParams.turbo.chargePipeDiameterM = 0.076f;
        audioParams.turbo.intercoolerVolumeM3 = 0.010f;
        audioParams.turbo.intercoolerHydraulicDiameterM = 0.0065f;
        audioParams.turbo.intercoolerLoss = 0.52f;
        audioParams.turbo.postIntercoolerLengthM = 0.68f;
        audioParams.turbo.postIntercoolerDiameterM = 0.076f;
        audioParams.turbo.surgeFlowCoefficient = config.turboSurgeFlowCoefficient;
        audioParams.turbo.chokeFlowCoefficient = config.turboChokeFlowCoefficient;
        audioParams.turbo.ductRadiationEfficiency = 0.045f;
        audioParams.turbo.housingRadiationEfficiency = 0.0f;
        return;
    }

    // GM 6.2 IDI V8: naturally aspirated by default, with the turbo module absent.
    config.idleRpm = 650.0f;
    config.redlineRpm = 3600.0f;
    config.peakTorqueNm = 325.0f;
    config.torquePeakRpmFraction = 0.56f;
    config.engineDisplacementL = 6.2f;
    config.cylinderCount = 8;
    config.turboEnabled = false;
    config.combustionType = EngineCombustionType::DieselIndirectInjection;
    config.engineInertiaKgM2 = 0.78f;
    config.volumetricEfficiency = 0.78f;
    config.maximumFuelFlowGps = 13.5f;
    config.upshiftLowKmh = {18.0f, 40.0f, 999.0f};
    config.upshiftHighKmh = {48.0f, 86.0f, 999.0f};
    config.turboMaximumRpm = 0.0f;
    config.wastegateTargetBoostBar = 0.0f;
    config.turboCompressorMapMaxBoostBar = 0.0f;

    audioParams.engine.waveform = CylinderWaveform::DieselIndirectPulse;
    audioParams.engine.harmonicCount = 24;
    audioParams.engine.displacementL = 6.2f;
    audioParams.engine.boreM = 0.0984f;
    audioParams.engine.bankAngleDegrees = 90.0f;
    audioParams.engine.blockMassKg = 360.0f;
    audioParams.engine.blockModalFrequencyHz = 132.0f;
    audioParams.engine.blockDampingRatio = 0.30f;
    audioParams.engine.blockRadiationEfficiency = 0.050f;
    audioParams.engine.peakCylinderPressurePa = 9.2e6f;
    audioParams.engine.combustionDurationDegrees = 58.0f;
    audioParams.engine.dieselIgnitionDelayDegrees = 10.0f;
    audioParams.engine.dieselInjectionDurationDegrees = 30.0f;
    audioParams.engine.dieselPrechamberTransferDegrees = 38.0f;
    audioParams.engine.firingOrder = {1, 8, 7, 2, 6, 5, 4, 3, 9, 10, 11, 12};
    audioParams.engine.cylinderBank = {0, 1, 0, 1, 0, 1, 0, 1, 0, 1, 0, 1};
    audioParams.intake.runnerLengthM = 0.39f;
    audioParams.intake.runnerDiameterM = 0.046f;
    audioParams.intake.plenumVolumeM3 = 0.010f;
    audioParams.intake.plenumNeckLengthM = 0.16f;
    audioParams.intake.mouthDiameterM = 0.110f;
    audioParams.intake.radiationEfficiency = 0.072f;
    audioParams.exhaust.runnerLengthM = 0.36f;
    audioParams.exhaust.runnerDiameterM = 0.043f;
    audioParams.exhaust.manifoldVolumeM3 = 0.0074f;
    audioParams.exhaust.manifoldOutletDiameterM = 0.064f;
    audioParams.exhaust.turbinePressureTransmissionAtFullLoad = 1.0f;
    audioParams.turbo.ductRadiationEfficiency = 0.0f;
    audioParams.turbo.housingRadiationEfficiency = 0.0f;
}

VoiceDesign VoiceDesign::From(VehiclePreset id){
    Kernel k=GranTurismo(id)?(id==VehiclePreset::GT94?Kernel::Twin:Kernel::Sport):
        Oasis(id)?Kernel::Mono:July(id)?Kernel::July:Kernel::Classic;
    switch(id){
        case VehiclePreset::Berco:return {k,Response::Fan};
        case VehiclePreset::BigRed:return {k,Response::ThreeWheel};
        case VehiclePreset::FourTrax:return {k,Response::FourWheel};
        case VehiclePreset::XL500R:return {k,Response::Motorcycle};
        case VehiclePreset::Ford300:return {k,Response::Truck};
        case VehiclePreset::Backhoe:return {k,Response::Hydraulic};
        default:return {k,Response::Flat};
    }
}
struct BankVoice::State {
    VoiceDesign design;
    EngineSoundProfile factory{};
    std::unique_ptr<ProceduralAudioDSP> original;
    std::unique_ptr<VehicleEngineDsp> engine;
    std::unique_ptr<OASIS::GT94::V8> v8;
    std::unique_ptr<OASIS::GT94::Fairlady<8>> archive;
    std::unique_ptr<VehicleCabin> cabin;
    static constexpr int block = 1024;
    std::array<EngineStems,block> stems{};
    std::array<float,block> mono{};
    State(VoiceDesign spec,const EngineSoundProfile* profile):design(spec){
        switch(spec.kernel){
            case Kernel::Classic:case Kernel::July:
                original=std::make_unique<ProceduralAudioDSP>(48000.f,spec.kernel==Kernel::July?TurboModel::Housing06:TurboModel::Flow10);
                break;
            case Kernel::Twin:case Kernel::Sport:
                if(spec.kernel==Kernel::Twin)archive=std::make_unique<OASIS::GT94::Fairlady<8>>();
                else v8=std::make_unique<OASIS::GT94::V8>();
                cabin=std::make_unique<VehicleCabin>(EngineModel::PomonaV8,bool(v8));
                break;
            case Kernel::Mono:
                factory=*profile;
                engine=std::make_unique<VehicleEngineDsp>(factory);
                break;
            default:throw std::invalid_argument("Unknown bank DSP");
        }
    }
};
BankVoice::BankVoice(VehiclePreset id):state(std::make_unique<State>(VoiceDesign::From(id),
    Oasis(id)&&!GranTurismo(id)?&EngineProfile(Entry(id).model):nullptr)){}
BankVoice::BankVoice(VoiceDesign spec,const Native& native):state(std::make_unique<State>(spec,&native.engine)){}
BankVoice::~BankVoice()=default;

void BankVoice::Render(float* stereo, std::size_t frames, const AudioControlFrame& f,
                       const AudioParameters& p, AudioMeters& meters, float* monitor,const Native* native,wiring::Ports* ports) {
    auto& s=*state;
    if (s.original) {
        s.original->Generate(stereo,frames,f,p,&meters,monitor,ports);
        return;
    }
    meters={};
    EngineTelemetry t;
    t.rpm=f.engineRunning?f.rpm:0;
    t.throttle=f.throttle;
    t.combustionLoad=f.combustionLoad;
    t.gear=f.gear;
    t.turbineRpm=f.turbineRpm;
    t.lock=f.lockupCommand;
    t.rollingSpeed=f.speedMps;
    t.fanRpm=f.turboRpm;
    t.toolLoad=f.engineLoad;
    t.jetWet=f.combustionLoad;
    // Preserve the session gain curves before the OASIS soft limiter.
    switch(s.design.response) {
        case Response::Fan: t.fanRpm=t.rpm/5.f; break;
        case Response::ThreeWheel: t.gain=FactoryBigRed.Volume(t.rpm);t.gear=-1;break;
        case Response::FourWheel: {
            BigRedTuning tuning;
            tuning.volumeX1=1150.f;tuning.volumeX3=7200.f;
            t.gain=tuning.Volume(t.rpm);
            break;
        }
        case Response::Motorcycle: t.gain=FactoryBike.Volume(t.rpm);t.gear=-1;break;
        case Response::Truck:
            t.gain=1.f+.5f*std::clamp((1500.f-t.rpm)/750.f,0.f,1.f)*(1.f-t.throttle);
            t.gear=-1;
            break;
        case Response::Hydraulic:
            t.gain=.77f;
            t.throttle=t.combustionLoad=std::clamp(std::max(t.toolLoad,(t.rpm-800.f)/1400.f),0.f,1.f);
            t.gear=-1;
            break;
        default: break;
    }
    std::array<float,7> factor{};
    for(int i=0;i<7;++i)factor[i]=std::pow(10.f,p.busTrimDb[i]/20.f);
    if(native){
        if(s.engine){
            s.engine->Reconfigure(native->engine,native->mechanical,native->accessory);
            t.jetWet*=native->jet;t.toolLoad*=native->tool;
            if(s.design.response==Response::Fan){
                t.fanRpm=t.rpm/native->fan;t.swivel=native->swivel;t.deflector=native->deflector;t.hoist=native->hoist;
            }
        }else{
            if(s.v8)s.v8->SetLab(p);
            if(s.archive)s.archive->SetLab(p);
            t.exterior=native->outside;t.aperture=native->opening;t.cabin=native->cabin;
            t.headSide=std::sin(native->yaw*.01745329252f);t.headForward=std::cos(native->yaw*.01745329252f);
            t.contact=native->grip;t.pavement=native->pavement;
            for(int i=0;i<7;i++)if(!p.busEnabled[i])factor[i]=0;
        }
    }
    if(s.cabin) {
        t.airGps=f.airFlowGps;
        t.fuelGps=f.fuelFlowGps;
        t.afr=t.fuelGps>.01f?t.airGps/t.fuelGps:14.7f;
        t.manifoldBar=f.manifoldPressureBar;
        t.boostBar=std::max(0.f,f.compressorOutletPressureBar);
        t.exhaustBar=f.exhaustPressureBar;
        t.intakeK=f.intakeTemperatureK;
        t.exhaustK=f.exhaustTemperatureK;
        t.compressorKgS=f.compressorCorrectedFlowKgS;
        t.tipMach=f.compressorTipMach;
        t.surgeMargin=f.compressorSurgeMargin;
        t.chokeMargin=f.compressorChokeMargin;
        t.mix={factor[0],factor[1],factor[3],factor[2],factor[4],factor[5],factor[6],native?native->body:1.f};
    } else if(!native)s.engine->Tune(s.factory,factor);
    const float gain=p.muted||!f.engineRunning?0.f:std::pow(10.f,p.masterTrimDb/20.f);
    double sum=0;
    for(std::size_t base=0;base<frames;base+=State::block) {
        const auto count=std::min<std::size_t>(State::block,frames-base);
        if(s.v8) s.v8->Render(std::span(s.stems).first(count),t,ports);
        else if(s.archive) s.archive->Render(std::span(s.stems).first(count),t,ports);
        else s.engine->Render(std::span(s.mono).first(count),t,ports);
        for(std::size_t i=0;i<count;++i) {
            auto pair=s.cabin?s.cabin->Tick(t,0,s.stems[i],ports):std::array<float,2>{s.mono[i],s.mono[i]};
            for(int ch=0;ch<2;++ch) {
                const float y=std::clamp(gain*pair[ch],-1.f,1.f);
                stereo[2*(base+i)+ch]=y;
                meters.masterPeak=std::max(meters.masterPeak,std::abs(y));
                sum+=double(y)*y;
            }
            if(monitor)monitor[base+i]=.5f*(stereo[2*(base+i)]+stereo[2*(base+i)+1]);
        }
    }
    if(frames)meters.masterRms=float(std::sqrt(sum/(2.*frames)));
}
} // namespace fairlady
