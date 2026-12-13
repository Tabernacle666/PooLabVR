#include "VehicleEngineDsp.h"

#include <algorithm>
#include <cmath>

namespace OASIS::VehicleLab {
namespace {

constexpr float Pi = 3.14159265358979323846f;
constexpr float TwoPi = 2.f * Pi;
constexpr float AirSpeed = 346.f;
constexpr float AirDensity = 1.18f;
constexpr float StoichiometricAfr = 14.7f;
constexpr float FuelEnergy = 43.e6f;
constexpr float CombustionEfficiency = .31f;
constexpr float PressureEfficiency = .38f;
constexpr float PressureReference = 5.e6f;
constexpr float ForceReference = 22000.f;

// Bore and displacement from the Honda and Ford specifications. Pipe geometry,
// damping, pulse widths and gains are first-pass acoustic calibration values.
constexpr EngineSoundProfile XL500R{
    {1, {1}, {}, {}, .4977f, .089f, 34.f, 135.f, 365.f, 236.f, .21f, 49.f},
    {.25f, .040f, .0028f, .076f, .046f, .70f},
    {.38f, .036f, .00045f, .065f, .043f, .12f},
    .44f, .043f, {.24f, .089f, .26f}, .11f, .039f, {.17f, .078f, .34f},
    .13f, .031f, 700.f, .12f, 1.0f, 1.5f, 12.f, 8000.f
};
constexpr EngineSoundProfile BigRed250{
    {1, {1}, {}, {}, .246f, .074f, 57.f, 140.f, 362.f, 348.f, .26f, 34.f},
    {.20f, .028f, .0018f, .095f, .031f, .88f},
    {.23f, .026f, .00033f, .078f, .034f, .22f},
    .57f, .034f, {.28f, .112f, .76f}, .14f, .031f, {.22f, .100f, .82f},
    .17f, .024f, 640.f, .15f, .72f, .67f, 17.f, 7800.f
};
constexpr EngineSoundProfile L6_japan{
    {6, {1, 5, 3, 6, 2, 4}, {}, {.15f, .07f, .01f, .02f, .08f, .16f},
     4.9f, .1016f, 40.f, 137.f, 364.f, 172.f, .23f, 178.f},
    {.32f, .043f, .0061f, .14f, .064f, .44f},
    {.24f, .039f, .0016f, .15f, .054f, .16f},
    1.05f, .054f, {.38f, .145f, .27f}, .18f, .049f, {.29f, .128f, .44f},
    1.28f, .054f, 615.f, .080f, 2.7f, 4.5f, 49.f, 4450.f
};

// Include the unequal paths from the two three-cylinder manifolds to the Y-pipe merge.
constexpr EngineSoundProfile Ford300{
    {6, {1, 5, 3, 6, 2, 4}, {}, {.09f, .03f, .06f, .81f, .75f, .87f},
     4.9f, .1016f, 40.f, 137.f, 364.f, 136.f, .34f, 178.f},
    {.39f, .052f, .0076f, .18f, .064f, .55f},
    {.29f, .047f, .0024f, .19f, .054f, .23f},
    1.73f, .054f, {.51f, .176f, .58f}, .27f, .049f, {.38f, .156f, .66f},
    1.72f, .054f, 615.f, .080f, 1.5f, .8f, 63.f, 4200.f
};

// Ford 6.6 L turbo, 110 x 110 mm, 1-5-3-6-2-4, 700 rpm idle.
// CAD-derived 90 mm downpipe, 218 x 787 mm silencer, 98 mm outlet,
// approx. 7.9 m tailpipe. Chamber damping and pulse width are calibration values.
constexpr EngineSoundProfile FordDiesel66{
    {6, {1,5,3,6,2,4}, {}, {.29f,.16f,.04f,.04f,.16f,.29f},
     6.6f,.110f,24.f,130.f,365.f,104.f,.28f,500.f},
    {.33f,.048f,.009f,.16f,.080f,.65f},
    {.25f,.047f,.0034f,.18f,.090f,.16f},
    2.15f,.090f,{.787f,.218f,.48f},.09f,.098f,{.10f,.098f,.08f},
    7.9f,.098f,650.f,.14f,4.1f,1.1f,66.f,2600.f,true
};

float Area(float diameter) {
    return Pi * diameter * diameter * .25f;
}

float Helmholtz(const GasPath& path, float soundSpeed) {
    const float effectiveLength = path.neckLengthM + .85f * path.outletDiameterM;
    return soundSpeed / TwoPi * std::sqrt(Area(path.outletDiameterM) /
                                          (path.volumeM3 * effectiveLength));
}

// Fairlady models characteristic impedance as rho*c/area. This form gives
// the same pressure transmission and reflection coefficients.
float Transmission(float from, float to) {
    return std::clamp(2.f * Area(from) / (Area(from) + Area(to)), .02f, 1.98f);
}

float Reflection(float from, float to) {
    return std::clamp((Area(from) - Area(to)) / (Area(from) + Area(to)), -.98f, .98f);
}

float ChamberFilterStep(const MufflerChamber& chamber,float outlet,float neck,float soundSpeed) {
    const float volume=Area(chamber.diameterM)*chamber.lengthM;
    const float effectiveNeck=neck+.85f*outlet;
    const float frequency=soundSpeed/TwoPi*std::sqrt(Area(outlet)/(volume*effectiveNeck));
    return 1.f-std::exp(-TwoPi*frequency/VehicleEngineDsp::SampleRate);
}

float ChamberRadiation(float input,float absorption,float rate,float& state) {
    state+=rate*(input-state);
    if(std::abs(state)<1.e-20f)state=0.f;
    return std::lerp(input,state,absorption);
}

float Approach(float current, float target, float coefficient) {
    const float next = current + (target - current) * coefficient;
    return next > 1.e-15f ? next : 0.f;
}

float Wrap(float phase) {
    return phase - std::floor(phase);
}

float Unit(float value) {
    return std::isfinite(value) ? std::clamp(value, 0.f, 1.f) : 0.f;
}

} // namespace

const EngineSoundProfile& EngineProfile(EngineModel model) {
    switch (model) {
        case EngineModel::XL500R: return XL500R;
        case EngineModel::BigRed250: return BigRed250;
        case EngineModel::Ford300: return Ford300;
        case EngineModel::FordDiesel66: return FordDiesel66;
        case EngineModel::L6_japan: return L6_japan;
    }
    return XL500R;
}

float VehicleEngineDsp::Delay::Process(float input, float samples, float feedback, float absorption) {
    constexpr unsigned mask = 2047;
    const float index = float(write) - std::clamp(samples, 1.f, 2046.f) + 2048.f;
    const unsigned base = static_cast<unsigned>(index);
    const float left = history[base & mask];
    const float delayed = left + (history[(base + 1) & mask] - left) * (index - float(base));
    if (feedback != 0.f) {
        lowpass += (delayed - lowpass) * (1.f - absorption);
        if (std::abs(lowpass) < 1.e-20f) lowpass = 0.f;
        input += feedback * lowpass;
    }
    history[write] = input;
    write = (write + 1) & mask;
    return delayed;
}

void VehicleEngineDsp::Resonator::Configure(float frequency, float damping) {
    const float angle = TwoPi * std::clamp(frequency, 8.f, SampleRate * .45f) / SampleRate;
    const float decay = std::exp(-angle * damping);
    a1 = 2.f * decay * std::cos(angle);
    a2 = -decay * decay;
    gain = 1.f - decay;
}

float VehicleEngineDsp::Resonator::Process(float input) {
    const float next = gain * input + a1 * y1 + a2 * y2;
    y2 = y1;
    // Keep long silent tails out of the subnormal range.
    y1 = std::abs(next) > 1.e-20f ? next : 0.f;
    return y1;
}

VehicleEngineDsp::Cycle VehicleEngineDsp::BuildCycle(const CylinderSound& engine, float durationScale) {
    const int count = std::clamp(engine.harmonicCount, 1, int(CylinderSound::MaxHarmonics));
    const bool custom = std::any_of(engine.harmonicAmplitude.begin(),
        engine.harmonicAmplitude.begin() + count, [](float value) { return value != 0.f; });
    const float width = std::clamp(engine.combustionDegrees * durationScale / 720.f, .008f, .35f);

    // Tabulate the Fairlady harmonic bank once, including its Gaussian pressure
    // pulse. At the highest lab RPM even the 96th harmonic stays below Nyquist.
    Cycle table{};
    float norm = 0.f;
    for (int h = 1; h <= count; ++h) {
        const float gaussian = TwoPi * float(h) * width * .36f;
        const float amplitude = custom ? engine.harmonicAmplitude[h - 1] : std::exp(-.5f * gaussian * gaussian);
        if (amplitude == 0.f) continue;
        const float offset = custom ? engine.harmonicPhaseDegrees[h - 1] * Pi / 180.f : 0.f;
        const float angleStep = TwoPi * float(h) / float(table.size());
        for (std::size_t i = 0; i < table.size(); ++i)
            table[i] += amplitude * std::cos(float(i) * angleStep + offset);
        norm += std::abs(amplitude);
    }
    if (norm > 1.e-6f)
        for (float& sample : table) sample /= norm;
    return table;
}

float VehicleEngineDsp::Wave(const Cycle& table, float phase) {
    const float index = Wrap(phase) * float(table.size());
    const auto base = static_cast<std::size_t>(index);
    const float left = table[base & (CycleSamples - 1)];
    const float right = table[(base + 1) & (CycleSamples - 1)];
    return left + (right - left) * (index - float(base));
}

VehicleEngineDsp::VehicleEngineDsp(const EngineSoundProfile& profile)
    : profile_(profile),
      pressure_(BuildCycle(profile.engine, 1.f)),
      intakePulse_(BuildCycle(profile.engine, 1.35f)) {
    block_.Configure(profile.engine.blockFrequencyHz, profile.engine.blockDamping);
    plenum_.Configure(Helmholtz(profile.intake, AirSpeed), .2f + .12f * profile.intake.wallLoss);
    const float exhaustSpeed = std::sqrt(1.4f * 287.05f * profile.exhaustTemperatureK);
    manifold_.Configure(Helmholtz(profile.exhaust, exhaustSpeed), .16f + .10f * profile.exhaust.wallLoss);
    turboDuct_.Configure(AirSpeed/(4.f*(profile.inletDuctM+profile.chargeDuctM)),.24f);
    turboDiffuser_.Configure(AirSpeed/(Pi*profile.diffuserM),.25f);
    turboVolute_.Configure(AirSpeed/(Pi*profile.compressorExducerM),.24f);
    turboHousing_.Configure(890.f,.31f);
    converterHousing_.Configure(610.f,.32f);
    gearCase_.Configure(760.f,.28f);
}

void VehicleEngineDsp::Render(std::span<float> out, EngineTelemetry target) {
    const auto& p = profile_;
    const auto& engine = p.engine;
    const float rpm = std::isfinite(target.rpm) ? std::clamp(target.rpm, 0.f, 12000.f) : 0.f;
    const float throttle = Unit(target.throttle);
    // OASIS gives RPM and normalized indicated torque, not air or fuel flow.
    // Estimate the trapped charge from these signals before applying Fairlady's
    // fuel-energy -> cylinder pressure -> piston force conversion.
    const float running = std::clamp((rpm - 100.f) / 350.f, 0.f, 1.f);
    const float braking=running*Unit(-target.combustionLoad);
    const bool physical=p.diesel&&target.fuelFlowGps>=0.f;
    const float charge = running * (p.idleCharge * (1.f - throttle)*(1.f-braking) + .98f * Unit(target.combustionLoad));
    const float cylinderVolume = engine.displacementL * .001f / float(engine.count);
    const float fuelPerFullCharge = cylinderVolume * AirDensity / StoichiometricAfr;
    const float actualFuel=physical?std::max(0.f,target.fuelFlowGps)*.001f/std::max(1.f,rpm/120.f*float(engine.count)):fuelPerFullCharge;
    const float peakPressure = actualFuel * FuelEnergy * CombustionEfficiency *
                               PressureEfficiency / cylinderVolume;
    const float pistonForce = peakPressure * Area(engine.boreM) / ForceReference;
    const float pressureScale = peakPressure / PressureReference;
    const float engineMassScale = 178.f / engine.blockMassKg;

    const float exhaustSpeed = std::sqrt(1.4f * 287.05f * (physical?std::clamp(target.exhaustTemperatureK,300.f,900.f):p.exhaustTemperatureK));
    const float exhaustSamplesM = SampleRate / exhaustSpeed;
    const float intakeSamples = p.intake.runnerLengthM * SampleRate / AirSpeed;
    const float intakeLoss = std::exp(-p.intake.runnerLengthM * p.intake.wallLoss);
    const float intakeDirect = Transmission(p.intake.runnerDiameterM, p.intake.outletDiameterM);
    const float exhaustDirect = Transmission(p.exhaust.runnerDiameterM, p.exhaust.outletDiameterM);
    const float downpipeLoss = std::exp(-p.downpipeM * p.exhaust.wallLoss);
    const float tailLoss = std::exp(-p.tailpipeM * p.exhaust.wallLoss);
    const float firstT = Transmission(p.downpipeDiameterM, p.firstChamber.diameterM);
    const float firstR = Reflection(p.downpipeDiameterM, p.firstChamber.diameterM) * (1.f - p.firstChamber.absorption);
    const float interT = Transmission(p.firstChamber.diameterM, p.interconnectDiameterM);
    const float secondT = Transmission(p.interconnectDiameterM, p.secondChamber.diameterM);
    const float secondR = Reflection(p.interconnectDiameterM, p.secondChamber.diameterM) * (1.f - p.secondChamber.absorption);
    const float tailT = Transmission(p.secondChamber.diameterM, p.tailpipeDiameterM);
    const float firstFilter=ChamberFilterStep(p.firstChamber,p.interconnectDiameterM,p.interconnectM,exhaustSpeed);
    const float secondFilter=ChamberFilterStep(p.secondChamber,p.tailpipeDiameterM,p.tailpipeM,exhaustSpeed);
    const float valveExhaust = engine.exhaustOpenAfterFire / 720.f;
    const float valveIntake = 1.f - engine.intakeOpenBeforeFire / 720.f;
    const float inverseCount = 1.f / float(engine.count);
    std::array<float, CylinderSound::MaxCylinders> exhaustSamples{}, exhaustLoss{}, firePhase{};
    for (std::size_t sequence = 0; sequence < engine.count; ++sequence) {
        const std::size_t cylinder = engine.firingOrder[sequence] - 1;
        const float length = p.exhaust.runnerLengthM + engine.exhaustRunnerTrimM[cylinder];
        exhaustSamples[sequence] = length * exhaustSamplesM;
        exhaustLoss[sequence] = std::exp(-length * p.exhaust.wallLoss);
        firePhase[sequence] = float(sequence) * inverseCount + engine.ignitionTrimDegrees[cylinder] / 720.f;
    }

    if(!p.diesel&&previousThrottle_>.45f&&throttle<.12f&&rpm_>.94f*p.redlineRpm)
        afterfireWindow_=.30f;
    previousThrottle_=throttle;
    const float sourceCharge=physical?running:charge;
    std::array<float,8> lowCoeff{},highCoeff{},bandWeight{};
    if(physical){
        // Recalculate from actual flow once per 10 ms buffer, not per sample.
        const float velocity=std::max(0.f,target.airFlowGps)*.001f/(AirDensity*Area(p.compressorInducerM));
        for(unsigned b=0;b<8;++b){
            const float scale=std::max(.00018f,p.compressorInducerM*.45f*std::pow(.56f,float(b)));
            const float centre=std::clamp(velocity/(TwoPi*scale),45.f,.40f*SampleRate);
            const float lo=std::clamp(.52f*centre,18.f,.38f*SampleRate);
            const float hi=std::clamp(1.85f*centre,lo+8.f,.44f*SampleRate);
            lowCoeff[b]=1.f-std::exp(-TwoPi*lo/SampleRate);
            highCoeff[b]=1.f-std::exp(-TwoPi*hi/SampleRate);
            bandWeight[b]=1.f/std::sqrt(1.f+float(b));
        }
    }
    constexpr float smooth = .00116f; // 18 ms at 48 kHz.
    constexpr float dcPole = .99935f; // Approximately 5 Hz to retain mono-cylinder idle.
    for (float& sample : out) {
        rpm_ = Approach(rpm_, rpm, smooth);
        throttle_ = Approach(throttle_, throttle, smooth);
        charge_ = Approach(charge_, sourceCharge, smooth);
        braking_ = Approach(braking_, braking, smooth);
        gain_ = Approach(gain_, std::clamp(target.gain,0.f,5.f), smooth);
        const float lastPhase=phase_;
        phase_ = Wrap(phase_ + rpm_ / (120.f * SampleRate));

        // Closed throttle still pumps air. Valve events excite the block and
        // the travelling pressure wave still crosses the pipes and chambers.
        const float overrun=(1.f-throttle_)*(1.f-throttle_)*running*
            std::clamp((rpm_-900.f)/(p.redlineRpm-900.f),0.f,1.f);
        if(int(lastPhase*float(engine.count))!=int(phase_*float(engine.count))||phase_<lastPhase){
            pulseSeed_=pulseSeed_*1664525u+1013904223u;
            valveRattle_=.35f+.65f*float((pulseSeed_>>16u)&255u)/255.f;
            if(afterfireWindow_>0.f&&overrun>.20f&&(pulseSeed_>>26u)==0u){
                afterfire_=.85f;
                afterfireWindow_=0.f;
            }
        }
        afterfireWindow_=std::max(0.f,afterfireWindow_-1.f/SampleRate);
        afterfire_*=.981f;
        valveRattle_*=.986f;
        if(physical)physicalPressure_=Approach(physicalPressure_,pressureScale,smooth);
        const float livePressure=physical?physicalPressure_:pressureScale;
        const float livePiston=physical?livePressure*PressureReference*Area(engine.boreM)/ForceReference:pistonForce;
        const float exhaustAmplitude = physical?livePressure*charge_:pressureScale * (charge_+.10f*overrun) * (.62f + .65f * throttle_);
        const float intakeAmplitude = physical?running*.045f*std::clamp(target.airFlowGps/280.f,0.f,1.5f):pressureScale * charge_ * (.20f + .82f * throttle_);
        // Back-driven compression and valve release: reuse the same pipes and
        // resonators, but do not generate the positive combustion excitation.
        // The single-cylinder compression pulse is phased apart from ignition.
        const float compression=std::sqrt(braking_);
        // Fuel-cut compression is driven by trapped air, not combustion pressure.
        const float compressionPressure=physical?
            (101325.f+std::max(0.f,target.boostPa))*41.f/PressureReference:pressureScale;
        const float compressionExhaust=compressionPressure*.42f*compression;
        const float compressionIntake=compressionPressure*.28f*compression;
        float blockForce = 0.f;
        float intake = 0.f;
        float exhaust = 0.f;
        for (std::size_t i = 0; i < engine.count; ++i) {
            const float phase = phase_ - firePhase[i];
            blockForce += Wave(pressure_, phase);
            const float intakeSource = -Wave(intakePulse_, phase - valveIntake) * (intakeAmplitude+compressionIntake);
            intake += intakeRunners_[i].Process(intakeSource, intakeSamples) * intakeLoss;
            const float exhaustSource = Wave(pressure_, phase - valveExhaust) * exhaustAmplitude+
                Wave(intakePulse_,phase-valveExhaust-.08f)*compressionExhaust;
            exhaust += exhaustRunners_[i].Process(exhaustSource, exhaustSamples[i]) * exhaustLoss[i];
        }

        const float blockExcitation=physical?
            livePiston*charge_+compressionPressure*PressureReference*Area(engine.boreM)/ForceReference*.25f*compression:
            pistonForce*(charge_+.045f*overrun+.25f*compression);
        const float blockAir = block_.Process(blockForce * blockExcitation * inverseCount *
                                               engineMassScale) * p.blockGain;
        intake *= inverseCount;
        const float intakeAir = (.45f * intake * intakeDirect + .85f * plenum_.Process(intake)) * p.intakeGain;
        exhaust *= inverseCount * exhaustDirect;
        const float pop=afterfire_*pressureScale;
        float collector = .58f * exhaust + .82f * manifold_.Process(exhaust+pop)+pop;
        if(physical){
            // Turbine extracts energy and smooths the pressure train before the long tailpipe.
            turbineFiltered_+=.11f*(collector-turbineFiltered_);
            collector=std::lerp(collector,turbineFiltered_,.25f+.35f*Unit(boostPa_/70000.f));
        }
        const float first = downpipe_.Process(collector, p.downpipeM * exhaustSamplesM) * downpipeLoss * firstT;
        const float firstEcho = chamber1_.Process(first, 2.f * p.firstChamber.lengthM * exhaustSamplesM,
                                                 firstR, p.firstChamber.absorption);
        const float firstRadiation=ChamberRadiation(.62f*first+.52f*firstEcho,
            p.firstChamber.absorption,firstFilter,chamber1Filtered_);
        const float second = interconnect_.Process(firstRadiation * interT,
                                                   p.interconnectM * exhaustSamplesM) * secondT;
        const float secondEcho = chamber2_.Process(second, 2.f * p.secondChamber.lengthM * exhaustSamplesM,
                                                   secondR, p.secondChamber.absorption);
        const float secondRadiation=ChamberRadiation(.62f*second+.52f*secondEcho,
            p.secondChamber.absorption,secondFilter,chamber2Filtered_);
        const float tail = tailpipe_.Process(secondRadiation * tailT,
                                             p.tailpipeM * exhaustSamplesM) * tailLoss * p.exhaustGain;

        const float valveNoise=float((pulseSeed_>>8u)&127u)/63.5f-1.f;
        const float mechanical=(overrun*.045f+compression*.12f+(p.diesel?running*.025f:0.f))*valveRattle_*(.7f*valveNoise+.3f);
        float rotatingAir=0.f;
        if(physical){
            turboRpm_=Approach(turboRpm_,std::clamp(target.turboRpm,0.f,110000.f),smooth);
            boostPa_=Approach(boostPa_,std::clamp(target.boostPa,0.f,100000.f),smooth);
            airGps_=Approach(airGps_,std::clamp(target.airFlowGps,0.f,400.f),smooth);
            turbineRpm_=Approach(turbineRpm_,std::max(0.f,target.turbineRpm),smooth);
            converterTorque_+=(target.converterTorqueNm-converterTorque_)*smooth;
            transmissionTorque_+=(target.transmissionTorqueNm-transmissionTorque_)*smooth;
            auto sine=[&](float& phase,float hz){
                phase=Wrap(phase+hz/SampleRate);
                // Fade at Nyquist rather than fold blade harmonics into false whistles.
                return std::sin(TwoPi*phase)*std::clamp((.47f*SampleRate-hz)/(.07f*SampleRate),0.f,1.f);
            };
            const float shaftHz=turboRpm_/60.f;
            const float compressorHz=shaftHz*float(p.compressorBlades);
            const float turbineHz=shaftHz*float(p.turbineBlades);
            const float compressor=sine(compressorPhase_,compressorHz),turbine=sine(turbinePhase_,turbineHz);
            const float tip=Pi*p.compressorExducerM*shaftHz/AirSpeed;
            const float flow=std::clamp(airGps_/280.f,0.f,1.5f);
            const float pressure=std::clamp(boostPa_/70000.f,0.f,1.4f);
            const float rotorGate=std::clamp(turboRpm_/18000.f,0.f,1.f);
            float eddies=0.f,leak=0.f;
            // Fairlady: flow velocity sets the eddy spectral centres, tip
            // clearance sets the pressure-driven high-frequency leakage.
            for(unsigned b=0;b<8;++b){
                flowSeed_=flowSeed_*1664525u+1013904223u;
                const float noise=float(flowSeed_>>8u)/8388607.5f-1.f;
                turboLow_[b]+=(noise-turboLow_[b])*lowCoeff[b];
                turboHigh_[b]+=(noise-turboHigh_[b])*highCoeff[b];
                const float band=(turboHigh_[b]-turboLow_[b])*bandWeight[b];
                eddies+=band;if(b>=5)leak+=band;
            }
            const float leakage=leak*pressure*std::clamp(p.tipClearanceM/.00045f,0.f,2.f)*tip*.055f;
            const float blade=(.76f*compressor+.24f*turbine)*pressure*flow*tip*.022f;
            const float tongue=compressor*pressure*flow*(1.f-std::clamp(p.tongueClearanceM/p.diffuserM/.16f,0.f,1.f))*.013f;
            const float source=rotorGate*(eddies*flow*.095f*(1.f+.25f*compressor)+leakage+blade);
            const float inlet=turboInlet_.Process(source,p.inletDuctM*SampleRate/AirSpeed);
            const float diffuser=turboDiffuserDelay_.Process(inlet+blade,.5f*(p.diffuserM-p.compressorExducerM)*SampleRate/AirSpeed);
            const float volute=turboVolute_.Process(.65f*diffuser+.35f*turboDiffuser_.Process(diffuser)+tongue);
            const float duct=turboCharge_.Process(volute,p.chargeDuctM*SampleRate/AirSpeed);
            const float imbalance=sine(shaftPhase_,shaftHz)*std::pow(turboRpm_/100000.f,2.f)*.009f;
            rotatingAir=.8f*turboDuct_.Process(duct)+.25f*duct+turboHousing_.Process(imbalance);
            // Fairlady hydraulic differential source: actual shaft speeds and
            // transmitted torque. No artificial lock-up or gear-shift clip.
            const float pumpHz=rpm_/60.f*float(p.pumpBlades);
            const float converterHz=turbineRpm_/60.f*float(p.converterTurbineBlades);
            const float slip=std::clamp(std::abs(rpm_-turbineRpm_)/std::max(100.f,rpm_),0.f,1.f);
            const float fluid=(sine(pumpPhase_,pumpHz)-sine(converterTurbinePhase_,converterHz))*
                std::clamp(std::abs(converterTorque_)/550.f,0.f,1.5f)*slip*.027f;
            rotatingAir+=converterHousing_.Process(fluid);
            if(target.gear!=0){
                const unsigned gear=unsigned(std::clamp(std::abs(target.gear)-1,0,3));
                const float meshHz=turbineRpm_/60.f*float(p.gearTeeth[gear]);
                const float mesh=sine(gearPhase_,meshHz)*std::clamp(std::abs(transmissionTorque_)/650.f,0.f,1.5f)*
                    (target.shifting?.38f:1.f)*.009f;
                rotatingAir+=gearCase_.Process(mesh);
            }
        }
        const float mix = blockAir + intakeAir + tail + mechanical + rotatingAir;
        dc_ = mix - previous_ + dcPole * dc_;
        if (std::abs(dc_) < 1.e-20f) dc_ = 0.f;
        previous_ = mix;
        sample = .8f * std::tanh(dc_*gain_);
    }
}

} // namespace OASIS::VehicleLab
