#include "VehicleEngineDsp.h"
#include "BigRedTuning.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>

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

// SPX 5871. Two alternating firings per crank revolution. Expansion pipe,
// water box, outlet and block response are acoustic estimates.
constexpr EngineSoundProfile Rotax657{
    {2,{1,2},{},{0.f,.025f},.650f,.078f,37.f,89.f,116.f,390.f,.21f,42.f,48},
    {.154f,.038f,.0031f,.070f,.051f,.55f},
    {.173f,.039f,.0012f,.083f,.054f,.27f},
    .42f,.054f,{.34f,.119f,.24f},.23f,.048f,{.31f,.132f,.72f},
    .43f,.049f,545.f,.072f,.69f,1.65f,18.f,7550.f,false,true,360.f
};
// Bore and displacement from the Honda and Ford specifications. Pipe geometry,
// damping, pulse widths and gains are first-pass acoustic calibration values.
constexpr EngineSoundProfile XL500R{
    {1, {1}, {}, {}, .4977f, .089f, 34.f, 135.f, 365.f, 236.f, .21f, 49.f},
    {.25f, .040f, .0028f, .076f, .046f, .70f},
    {.38f, .036f, .00045f, .065f, .043f, .12f},
    .44f, .043f, {.24f, .089f, .26f}, .11f, .039f, {.17f, .078f, .34f},
    .13f, .031f, 700.f, .015f, 1.0f, 1.5f, 12.f, 8000.f
};
constexpr EngineSoundProfile BigRed250{
    {1, {1}, {}, {}, .246f, .074f, 57.f, 140.f, 362.f, 348.f, .26f, 34.f},
    {.20f, .028f, .0018f, .095f, .031f, .88f},
    {.23f, .026f, .00033f, .078f, .034f, .22f},
    .57f, .034f, {.28f, .112f, .76f}, .14f, .031f, {.22f, .100f, .82f},
    .17f, .024f, 640.f, .015f, .72f, .67f, 17.f, 7800.f
};
// PATCH-026 TRX300FW 1994: displacement, carburetor and measured/estimated
// pipe dimensions from trx300fw-1994-dsp.json; separate mono-cylinder voice.
constexpr EngineSoundProfile FourTrax300{
    {1, {1}, {}, {}, .2817f, .074f, 52.f, 137.f, 371.f, 325.f, .27f, 37.f, 48},
    {.22f, .032f, .0032f, .085f, .036f, .82f},
    {.20f, .031f, .00035f, .065f, .031f, .22f},
    .88f, .031f, {.18f, .11f, .70f}, .05f, .031f, {.14f, .10f, .78f},
    .085f, .034f, 640.f, .016f, .74f, .72f, 16.5f, 7200.f
};
// Independent short-exhaust industrial single. SI dimensions other than
// displacement and bore are acoustic estimates for the Berco installation.
// Apply the same three-knot law as Big Red to combustion only. Leave
// the independently synthesized vane, belt and discharge levels unchanged.
constexpr auto GX390Volume=[](){
    BigRedTuning t{};
    t.volumeX1=1400.f;t.volumeY1=300.f;
    t.volumeX2=2200.f;t.volumeY2=155.f;
    t.volumeX3=3600.f;t.volumeY3=115.f;
    return t;
}();
constexpr EngineSoundProfile GX390{
    {1,{1},{},{},.389f,.088f,46.f,133.f,365.f,282.f,.23f,31.f,56},
    {.125f,.031f,.0017f,.062f,.032f,.81f},
    {.105f,.030f,.00029f,.047f,.028f,.21f},
    .15f,.029f,{.136f,.095f,.63f},.043f,.025f,{.113f,.082f,.60f},
    .058f,.023f,676.f,.043f,.62f,1.20f,10.5f,3600.f,true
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

// 3.9 L four-stroke diesel. Short combustion, unequal runners, upright stack.
constexpr EngineSoundProfile Turbo3900{
    {4,{1,3,4,2},{.12f,-.22f,.05f,.18f},{.18f,.02f,.03f,.19f},
     3.9f,.102f,22.f,129.f,352.f,119.f,.25f,318.f},
    {.34f,.048f,.009f,.21f,.066f,.5f},
    {.24f,.044f,.003f,.16f,.06f,.36f},
    .42f,.061f,{.41f,.158f,.54f},.19f,.057f,{.26f,.139f,.48f},
    .86f,.061f,670.f,.11f,2.3f,1.05f,46.f,2350.f,false,false,720.f,true
};

constexpr EngineSoundProfile FordDiesel66{
    {6, {1,5,3,6,2,4}, {}, {.29f,.16f,.04f,.04f,.16f,.29f},
     6.6f,.110f,24.f,130.f,365.f,104.f,.28f,500.f},
    {.33f,.048f,.009f,.16f,.080f,.65f},
    {.25f,.047f,.0034f,.18f,.090f,.16f},
    2.15f,.090f,{.787f,.218f,.48f},.09f,.098f,{.10f,.098f,.08f},
    7.9f,.098f,650.f,.14f,4.1f,1.1f,66.f,2600.f,false,false,720.f,true
};

// Canadian CX D15, four pulses per 720 degrees. Manifold, silencer
// chambers and block resonance are estimates, not measured impulses.
constexpr EngineSoundProfile Civic1500{
    {4,{1,3,4,2},{},{.13f,.04f,.02f,.14f},1.493f,.075f,33.f,137.f,357.f,272.f,.19f,101.f},
    {.245f,.032f,.0032f,.24f,.055f,.58f},
    {.38f,.030f,.0018f,.18f,.045f,.26f},
    1.48f,.048f,{.43f,.135f,.66f},.77f,.044f,{.465f,.176f,.78f},
    .23f,.043f,705.f,.037f,1.13f,.95f,22.f,6800.f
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
        case EngineModel::PomonaV8:throw std::invalid_argument("Use GT94::V8 for the Fairlady signal path");
        case EngineModel::Rotax657: return Rotax657;
        case EngineModel::GX390: return GX390;
        case EngineModel::XL500R: return XL500R;
        case EngineModel::BigRed250: return BigRed250;
        case EngineModel::FourTrax300: return FourTrax300;
        case EngineModel::Turbo3900: return Turbo3900;
        case EngineModel::Civic1500: return Civic1500;
        case EngineModel::FordDiesel66: return FordDiesel66;
        case EngineModel::Ford300: return Ford300;
        case EngineModel::L6_japan: return L6_japan;
    }
    return XL500R;
}

float VehicleEngineDsp::Delay::Process(float input, float samples, float feedback, float absorption) {
    constexpr unsigned mask = 1023;
    const float index = float(write) - std::clamp(samples, 1.f, 1022.f) + 1024.f;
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
      pressure_(BuildCycle(profile.engine, 720.f/profile.cycleDegrees)),
      intakePulse_(BuildCycle(profile.engine, 1.35f*(720.f/profile.cycleDegrees))) {
    block_.Configure(profile.engine.blockFrequencyHz, profile.engine.blockDamping);
    plenum_.Configure(Helmholtz(profile.intake, AirSpeed), .2f + .12f * profile.intake.wallLoss);
    const float exhaustSpeed = std::sqrt(1.4f * 287.05f * profile.exhaustTemperatureK);
    manifold_.Configure(Helmholtz(profile.exhaust, exhaustSpeed), .16f + .10f * profile.exhaust.wallLoss);
}

void VehicleEngineDsp::Reconfigure(const EngineSoundProfile& p,float mechanical,float accessory){
    const auto& a=profile_.engine;
    const auto& b=p.engine;
    // Only changing the source requires new pressure tables. Keep all delays,
    // phases and resonators alive when editing the line or the mixer.
    if(a.combustionDegrees!=b.combustionDegrees||a.harmonicCount!=b.harmonicCount||
       a.harmonicAmplitude!=b.harmonicAmplitude||a.harmonicPhaseDegrees!=b.harmonicPhaseDegrees){
        pressure_=BuildCycle(b,720.f/p.cycleDegrees);
        intakePulse_=BuildCycle(b,1.35f*720.f/p.cycleDegrees);
    }
    profile_=p;mechanical_=mechanical;accessory_=accessory;
    block_.Configure(b.blockFrequencyHz,b.blockDamping);
    plenum_.Configure(Helmholtz(p.intake,AirSpeed),.2f+.12f*p.intake.wallLoss);
    manifold_.Configure(Helmholtz(p.exhaust,std::sqrt(1.4f*287.05f*p.exhaustTemperatureK)),.16f+.10f*p.exhaust.wallLoss);
}

void VehicleEngineDsp::Render(std::span<float> out, EngineTelemetry target,fairlady::wiring::Ports* ports) {
    const auto& p = profile_;
    const auto& engine = p.engine;
    const float rpm = std::isfinite(target.rpm) ? std::clamp(target.rpm, 0.f, 12000.f) : 0.f;
    const float throttle = Unit(target.throttle);
    // OASIS gives RPM and normalized indicated torque, not air or fuel flow.
    // Estimate the trapped charge from these signals before applying Fairlady's
    // fuel-energy -> cylinder pressure -> piston force conversion.
    const float running = std::clamp((rpm - 100.f) / 350.f, 0.f, 1.f);
    const float charge = running * (p.idleCharge * (1.f - throttle) + .98f * Unit(target.combustionLoad));
    const float cylinderVolume = engine.displacementL * .001f / float(engine.count);
    const float fuelPerFullCharge = cylinderVolume * AirDensity / StoichiometricAfr;
    const float peakPressure = fuelPerFullCharge * FuelEnergy * CombustionEfficiency *
                               PressureEfficiency / cylinderVolume;
    const float pistonForce = peakPressure * Area(engine.boreM) / ForceReference;
    const float pressureScale = peakPressure / PressureReference;
    const float engineMassScale = 178.f / engine.blockMassKg;

    const float exhaustSpeed = std::sqrt(1.4f * 287.05f * p.exhaustTemperatureK);
    const float exhaustSamplesM = SampleRate / exhaustSpeed;
    const float intakeSamples = p.intake.runnerLengthM * SampleRate / AirSpeed;
    const float intakeLoss = std::exp(-p.intake.runnerLengthM * p.intake.wallLoss);
    // +3 dB upstream of the limiter, confined to the GX390 combustion path.
    const float motorGain=p.auxiliary?1.41253754f*GX390Volume.Volume(rpm):1.f;
    if(target.gear>=0&&lastGear_>=0&&target.gear!=lastGear_){
        gearHit_=target.gear==1?.082f:.115f;gearPhase_=0.f;
    }
    lastGear_=target.gear;
    if((p.auxiliary||p.diesel)&&rpm>0.f&&toolRunning_&&target.stoneSerial!=lastStone_){
        stoneHit_=.23f;stonePhase_=0.f;
    }
    toolRunning_=rpm>0.f;lastStone_=target.stoneSerial;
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
    const float degrees=p.cycleDegrees;
    const float valveExhaust = engine.exhaustOpenAfterFire / degrees;
    const float valveIntake = 1.f - engine.intakeOpenBeforeFire / degrees;
    const float inverseCount = 1.f / float(engine.count);
    std::array<float, CylinderSound::MaxCylinders> exhaustSamples{}, exhaustLoss{}, firePhase{};
    for (std::size_t sequence = 0; sequence < engine.count; ++sequence) {
        const std::size_t cylinder = engine.firingOrder[sequence] - 1;
        const float length = std::max(.01f,p.exhaust.runnerLengthM + engine.exhaustRunnerTrimM[cylinder]);
        exhaustSamples[sequence] = length * exhaustSamplesM;
        exhaustLoss[sequence] = std::exp(-length * p.exhaust.wallLoss);
        firePhase[sequence] = float(sequence) * inverseCount + engine.ignitionTrimDegrees[cylinder] / degrees;
    }

    if(previousThrottle_>.45f&&throttle<.12f&&rpm_>.94f*p.redlineRpm)
        afterfireWindow_=.30f;
    previousThrottle_=throttle;
    constexpr float smooth = .00116f; // 18 ms at 48 kHz.
    constexpr float dcPole = .99935f; // Approximately 5 Hz to retain mono-cylinder idle.
    if(target.misfire&&!missedPrevious_){
        missedPending_=true;
        if(p.auxiliary)knock_=.085f;
    }
    missedPrevious_=target.misfire;
    if(!running)missedPending_=skipCycle_=false;
    for (float& sample : out) {
        rpm_ = Approach(rpm_, rpm, smooth);
        throttle_ = Approach(throttle_, throttle, smooth);
        charge_ = Approach(charge_, charge, smooth);
        gain_ = Approach(gain_, std::clamp(target.gain,0.f,5.f), smooth);
        const float lastPhase=phase_;
        phase_ = Wrap(phase_ + rpm_ / ((degrees/6.f) * SampleRate));

        if(phase_<lastPhase){
            if(p.auxiliary&&skipCycle_)afterfire_=.08f; // faint exhaust pop on recovery
            skipCycle_=missedPending_;missedPending_=false;
        }
        const float firing=skipCycle_?0.f:1.f;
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
        const float exhaustAmplitude = pressureScale * (charge_+.10f*overrun) * (.62f + .65f * throttle_);
        const float intakeAmplitude = pressureScale * charge_ * (.20f + .82f * throttle_);
        float blockForce = 0.f;
        float intake = 0.f;
        float exhaust = 0.f;
        for (std::size_t i = 0; i < engine.count; ++i) {
            const float phase = phase_ - firePhase[i];
            blockForce += Wave(pressure_, phase)*firing;
            const float intakeSource = -Wave(intakePulse_, phase - valveIntake) * intakeAmplitude;
            intake += intakeRunners_[i].Process(intakeSource, intakeSamples) * intakeLoss;
            const float exhaustSource = Wave(pressure_, phase - valveExhaust) * exhaustAmplitude*firing;
            exhaust += exhaustRunners_[i].Process(exhaustSource, exhaustSamples[i]) * exhaustLoss[i];
        }

        const float blockAir = block_.Process(blockForce * pistonForce * (charge_+.045f*overrun) * inverseCount *
                                               engineMassScale) * p.blockGain;
        intake *= inverseCount;
        const float intakeAir = (.45f * intake * intakeDirect + .85f * plenum_.Process(intake)) * p.intakeGain;
        exhaust *= inverseCount * exhaustDirect;
        const float pop=afterfire_*pressureScale;
        float collector = .58f * exhaust + .82f * manifold_.Process(exhaust+pop)+pop;
        if(ports)collector=ports->Gas(collector);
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
        const float outlet = tailpipe_.Process(secondRadiation * tailT,
                                             p.tailpipeM * exhaustSamplesM) * tailLoss;
        if(ports)ports->Outlet(outlet);
        const float tail=outlet*p.exhaustGain;

        const float valveNoise=float((pulseSeed_>>8u)&127u)/63.5f-1.f;
        const float mechanical=overrun*valveRattle_*(.7f*valveNoise+.3f)*.045f;
        float engineVoice=blockAir+intakeAir+tail+mechanical*mechanical_;
        float implement=0.f;
        if(p.diesel){
            airSeed_=airSeed_*1664525u+1013904223u;
            const float noise=float(airSeed_>>8)/8388608.f-1.f;
            boost_=Approach(boost_,Unit(target.combustionLoad)*Unit(rpm_/2050.f),.00006f);
            bladeLoad_=Approach(bladeLoad_,Unit(target.toolLoad),smooth);
            const float turbineHz=engine.count==6?target.fanRpm/60.f:590.f+1760.f*boost_;
            turboPhase_=Wrap(turboPhase_+turbineHz/SampleRate);
            pumpPhase_=Wrap(pumpPhase_+rpm_*9.f/(60.f*SampleRate));
            const float injector=std::exp(-39.f*Wrap(phase_*float(engine.count)));
            implement=running*(.045f*injector*noise*(1.f+charge_)+
                boost_*(.014f*std::sin(TwoPi*turboPhase_)+.009f*noise)+
                bladeLoad_*(.025f*std::sin(TwoPi*pumpPhase_)+.017f*noise));
            if(stoneHit_>.0001f){
                stonePhase_+=TwoPi*147.f/SampleRate;
                implement+=stoneHit_*(.38f*std::sin(stonePhase_)+.29f*noise);
                stoneHit_*=.99915f;
            }
        }
        if(p.waterJet){
            // Three swept vanes in PATCH-015, direct drive. Phase-lock
            // blade pass to the crank. Aeration breaks up the water sheet
            // as the intake uncovers, leaving mechanical whine on land.
            jetWet_=Approach(jetWet_,Unit(target.jetWet),smooth);
            const float speed=Unit(rpm_/p.redlineRpm);
            const float air=4.f*jetWet_*(1.f-jetWet_);
            airSeed_=airSeed_*1664525u+1013904223u;
            const float white=float(airSeed_>>8u)*(2.f/16777216.f)-1.f;
            jetLow_+=.032f*(white-jetLow_);
            jetHigh_+=.39f*(white-jetHigh_);
            const float blade=TwoPi*3.f*phase_;
            const float tone=std::sin(blade)+.31f*std::sin(2.f*blade);
            const float wash=jetWet_*(.7f*jetLow_+.3f*jetHigh_)+air*(jetHigh_-jetLow_);
            implement=speed*speed*((.032f+.060f*jetWet_)*tone+
                (.18f+.26f*throttle_)*wash*(1.f+.29f*tone));
        }
        if(p.auxiliary){
            fanRpm_=Approach(fanRpm_,target.fanRpm,smooth);
            bladeLoad_=Approach(bladeLoad_,Unit(target.toolLoad),smooth);
            fanPhase_=Wrap(fanPhase_+fanRpm_/(60.f*SampleRate));
            const float vane=std::sin(4.f*TwoPi*fanPhase_);
            const float belt=std::sin(12.f*TwoPi*fanPhase_);
            airSeed_=airSeed_*1664525u+1013904223u;
            const float white=float(airSeed_>>8u)/8388608.f-1.f;
            airSlow_=Approach(airSlow_,white,.025f);
            airFast_=Approach(airFast_,white,.21f);
            const float wind=airFast_-airSlow_;
            const float speed=fanRpm_/880.f;
            const float blower=(.015f+.024f*bladeLoad_)*(vane+.26f*belt)+
                (.024f+.17f*bladeLoad_)*wind*(1.f+.39f*vane);
            knock_*=.996f;
            implement=blower*speed*speed+knock_*(belt+.3f*white);
            implement+=.018f*std::sin(TwoPi*fanPhase_*3.f)*speed*(.55f+bladeLoad_);
            // Cone, deflector and hoist have independent commutator whine,
            // direction-dependent gearing and short spin-up / coast-down.
            const auto servo=[&](unsigned index,float movement,float upHz,float downHz,float gain){
                auto& s=servos_[index];
                const float duty=Unit(std::abs(movement));
                s.level=Approach(s.level,duty>0.f?.52f+.48f*duty:0.f,.00125f);
                if(s.level<.0001f)return 0.f;
                const float tone=(movement>0.f?upHz:downHz)*(.86f+.14f*duty);
                s.hz=Approach(s.hz,duty>0.f?tone:0.f,.00086f);
                s.phase=Wrap(s.phase+s.hz/SampleRate);
                const float a=TwoPi*s.phase;
                return gain*s.level*((movement>0.f?1.08f:.91f)*std::sin(a)+
                    .37f*std::sin(a*float(index+2))+.18f*white);
            };
            implement+=servo(0,target.swivel,376.f,413.f,.048f)+
                       servo(1,target.deflector,584.f,653.f,.040f)+
                       servo(2,target.hoist,233.f,278.f,.054f);
            if(stoneHit_>.0001f){
                const float hz=940.f+float((lastStone_*137u)%410u);
                stonePhase_+=TwoPi*hz/SampleRate;
                implement+=stoneHit_*(.7f*std::sin(stonePhase_)+.42f*std::sin(stonePhase_*1.73f)+.58f*white);
                stoneHit_*=.9989f;
            }
        }
        if(gearHit_>.0001f){
            gearPhase_+=TwoPi*(170.f+gearHit_*420.f)/SampleRate;
            implement+=gearHit_*(std::sin(gearPhase_)+.35f*std::sin(gearPhase_*3.62f));
            gearHit_*=.99875f;
        }
        if(ports){
            namespace w=fairlady::wiring;
            w::Frame pins{};
            pins[w::Block]=blockAir;pins[w::Intake]=intakeAir;pins[w::Tail]=tail;
            pins[w::Valve]=mechanical*mechanical_;pins[w::Implement]=implement;
            ports->Route(pins);
            engineVoice=pins[w::Block]+pins[w::Intake]+pins[w::Tail]+pins[w::Valve];
            implement=pins[w::Implement];
        }
        if(p.auxiliary){
            gxGain_=Approach(gxGain_,motorGain,smooth);
            // Full intake and falling RPM bring out the low resonances of
            // the single cylinder. Do not low-pass the snow leaving the chute.
            const float strain=Unit((2200.f-rpm_)/300.f)*Unit((throttle_-.72f)/.24f);
            gxBody_+=.034f*(engineVoice-gxBody_);
            engineVoice=gxGain_*std::lerp(engineVoice,gxBody_*1.25f,.62f*strain);
        }
        const float mix = engineVoice + implement*accessory_;
        dc_ = mix - previous_ + dcPole * dc_;
        if (std::abs(dc_) < 1.e-20f) dc_ = 0.f;
        previous_ = mix;
        sample = .8f * std::tanh(dc_*gain_);
    }
}

} // namespace OASIS::VehicleLab

// Lab-only controls. Absolute factors from the immutable profile, keeping
// phase, resonator states and delay lines when a slider moves.
void OASIS::VehicleLab::VehicleEngineDsp::Tune(const EngineSoundProfile& p,
                                              const std::array<float,7>& f) {
    profile_.blockGain = p.blockGain*f[0];
    profile_.intakeGain = p.intakeGain*f[1];
    profile_.exhaustGain = p.exhaustGain*f[2];
    block_.Configure(p.engine.blockFrequencyHz*f[3],p.engine.blockDamping);
    profile_.intake.runnerLengthM = p.intake.runnerLengthM*f[4];
    profile_.downpipeM = p.downpipeM*f[5];
    profile_.firstChamber.absorption = std::min(.99f,p.firstChamber.absorption*f[6]);
    profile_.secondChamber.absorption = std::min(.99f,p.secondChamber.absorption*f[6]);
}
