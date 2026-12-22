#pragma once
#include <algorithm>
#include <array>
#include <cmath>

namespace OASIS::Matter {

// Tangent-plane metres, independent of world XYZ and the render origin.
struct Tangent2 { double x{}, y{}; };

// SI units. Bearing modulus is Pa at 1 m of penetration in the power law.
// Parameters are supplied by the soil recipe, not the vehicle or throttle.
struct SoilMaterial {
    double peakCohesionPa, residualCohesionPa;
    double peakFrictionTan, residualFrictionTan;
    double intactBearingPa, remouldedBearingPa, bearingExponent;
    double shearStiffnessPaPerM, remouldingLengthM;
    // Optional load-bearing organic/root mat. Zero means no distinct normal
    // rupture threshold. Values describe the material, never the vehicle.
    double normalYieldPa{}, bulkDensityKgM3{1600.};
    // Saturated soil can lose effective normal stress during rapid shear.
    // Zero scale disables this reduced drainage law.
    double drainageSlipMps{}, undrainedPressureFraction{1.};
};

// Persistent material history, distinct from a particular wheel contact.
struct SoilHistory {
    double plasticTravelM{};
    // Excess pore pressure normalised by current overburden/contact stress.
    // Drainage changes effective friction, never reverses plastic damage.
    double excessPressureRatio{},drainRatePerS{},pressureTimeS{};
    // Fractions by reference (uncompressed) volume of transported solids.
    double grassFraction{},mossFraction{},forgivingMudFraction{};
    double sandFraction{},gravelFraction{},dryEarthFraction{},snowFraction{};
    // Liquid travels in the same packets. It separates from the solids on landing.
    double waterFraction{},ashFraction{};
    SoilHistory Solids()const{
        const double dry=1.-waterFraction;
        if(dry<=1.e-10)return {};
        auto h=*this;
        h.grassFraction/=dry;h.mossFraction/=dry;h.forgivingMudFraction/=dry;
        h.sandFraction/=dry;h.gravelFraction/=dry;h.dryEarthFraction/=dry;h.snowFraction/=dry;
        h.ashFraction/=dry;h.waterFraction=0.;return h;
    }
};
inline std::array<float,3> MatterColor(const SoilHistory& h){
    const double mud=std::max(0.,1.-h.waterFraction-h.ashFraction-h.snowFraction-h.grassFraction-h.mossFraction-
                                    h.sandFraction-h.dryEarthFraction-h.gravelFraction);
    const auto channel=[&](double water,double snow,double grass,double moss,double sand,
                           double earth,double gravel,double dark,double light){
        const double fun=std::min(mud,h.forgivingMudFraction);
        return float(.21*h.ashFraction+water*h.waterFraction+snow*h.snowFraction+grass*h.grassFraction+moss*h.mossFraction+
            sand*h.sandFraction+earth*h.dryEarthFraction+gravel*h.gravelFraction+dark*(mud-fun)+light*fun);
    };
    return {channel(.36,.87,.19,.12,.56,.27,.32,.145,.205),
            channel(.71,.91,.31,.51,.40,.17,.31,.085,.137),
            channel(.97,.94,.065,.045,.23,.085,.30,.045,.078)};
}
inline void DrainSoilHistory(SoilHistory& h,double timeS){
    if(timeS>h.pressureTimeS){
        h.excessPressureRatio*=std::exp(-h.drainRatePerS*(timeS-h.pressureTimeS));
        h.pressureTimeS=timeS;
    }
}
inline SoilHistory MixSoilHistory(SoilHistory a,double va,SoilHistory b,double vb){
    if(va<=0.)return vb>0.?b:SoilHistory{};
    if(vb<=0.)return a;
    const double time=std::max(a.pressureTimeS,b.pressureTimeS);
    DrainSoilHistory(a,time);DrainSoilHistory(b,time);
    const double f=vb/(va+vb);
    const double ratio=std::lerp(a.excessPressureRatio,b.excessPressureRatio,f);
    const double rate=ratio>0.?std::lerp(a.excessPressureRatio*a.drainRatePerS,
        b.excessPressureRatio*b.drainRatePerS,f)/ratio:std::max(a.drainRatePerS,b.drainRatePerS);
    return {std::lerp(a.plasticTravelM,b.plasticTravelM,f),ratio,rate,time,
        std::lerp(a.grassFraction,b.grassFraction,f),std::lerp(a.mossFraction,b.mossFraction,f),
        std::lerp(a.forgivingMudFraction,b.forgivingMudFraction,f),
        std::lerp(a.sandFraction,b.sandFraction,f),std::lerp(a.gravelFraction,b.gravelFraction,f),
        std::lerp(a.dryEarthFraction,b.dryEarthFraction,f),std::lerp(a.snowFraction,b.snowFraction,f),
        std::lerp(a.waterFraction,b.waterFraction,f),std::lerp(a.ashFraction,b.ashFraction,f)};
}
// Transient elastic displacement of a contact with this material element.
// The caller must reset it when the element leaves the contact patch.
struct SoilContactState {
    Tangent2 elasticM{};
    double lugElasticM{},gravelWorkJ{}; // signed longitudinal deflection of engaged tread face
};
struct SoilBearing {
    double contactLengthM{},pressurePa{},sinkageM{};
};
// Couple the normal pressure law to the cylindrical contact chord. A
// broad low-pressure tire and a narrow tire use the same material equation.
inline SoilBearing SolveSoilBearing(const SoilMaterial& m,const SoilHistory& soil,
    double normalN,double radiusM,double widthM,double unloadedLengthM) {
    if(normalN<=0.||radiusM<=0.||widthM<=0.||unloadedLengthM<=0.)return {};
    const double intact=std::exp(-soil.plasticTravelM/m.remouldingLengthM);
    const double bearing=std::lerp(m.remouldedBearingPa,m.intactBearingPa,intact);
    const auto length=[&](double z){return std::max(unloadedLengthM,
        2.*std::sqrt(std::max(0.,z*(2.*radiusM-z))));};
    double lo=0.,hi=radiusM;
    for(int j=0;j<24;++j){const double z=(lo+hi)*.5;
        if(bearing*std::pow(z,m.bearingExponent)*length(z)*widthM<normalN)lo=z;else hi=z;}
    const double z=(lo+hi)*.5,l=length(z),pressure=normalN/(l*widthM);
    return {l,pressure,std::pow(pressure/bearing,1./m.bearingExponent)};
}
struct SoilContactResult {
    Tangent2 wheelForceN{};
    double pressurePa{}, sinkageM{}, plasticSlipM{}, shearStrengthPa{};
    bool rootedSupport{};
};

// Reduced elastoplastic contact law: Bekker-type pressure/sinkage and
// Mohr-Coulomb shear strength with displacement-driven strain softening.
// This is a constitutive response, not a particle or terrain solver.
// surfaceSlipMps is the wheel surface velocity RELATIVE to the soil;
// the returned force acts on the wheel. The caller applies its opposite to soil.
// Inputs require positive material stiffness, exponent and remoulding length.
inline SoilContactResult StepSoilContact(const SoilMaterial& m, SoilHistory& soil,
    SoilContactState& contact, double normalN, double areaM2,
    Tangent2 surfaceSlipMps, double dt) {
    if (normalN <= 0. || areaM2 <= 0.) { contact = {}; return {}; }
    const double p = normalN / areaM2;
    // Overload of a cohesive surface mat remoulds it under normal stress,
    // even without longitudinal slip. Stress/density gives a squared
    // characteristic failure speed. A pressure-safe mat retains strength.
    const double normalPlastic=m.normalYieldPa>0.&&p>m.normalYieldPa&&dt>0.?
        dt*std::sqrt((p-m.normalYieldPa)/m.bulkDensityKgM3):0.;
    soil.plasticTravelM+=normalPlastic;
    const auto intact = [&](double extra) {
        return std::exp(-(soil.plasticTravelM + extra) / m.remouldingLengthM);
    };
    // Reduced drainage law: plastic displacement builds excess pressure,
    // drainage dissipates it over time. Integrate the two competing rates
    // exactly over the step. At large slip their ratio changes smoothly;
    // releasing the throttle cannot restore the destroyed soil structure.
    const double drain=m.drainageSlipMps>0.?m.drainageSlipMps/m.remouldingLengthM:0.;
    const double maxExcess=1.-std::clamp(m.undrainedPressureFraction,0.,1.);
    const auto pressure=[&](double plastic){
        if(drain<=0.)return 0.;
        const double generation=(normalPlastic+plastic)/m.remouldingLengthM;
        const double relaxation=drain*std::max(0.,dt),sum=generation+relaxation;
        if(sum<=0.)return soil.excessPressureRatio;
        return std::lerp(soil.excessPressureRatio,maxExcess*generation/sum,-std::expm1(-sum));
    };
    const auto strength = [&](double extra) {
        const double a = intact(extra);
        return std::lerp(m.residualCohesionPa, m.peakCohesionPa, a)
             + p*(1.-pressure(extra)) * std::lerp(m.residualFrictionTan, m.peakFrictionTan, a);
    };
    const Tangent2 trial{contact.elasticM.x + surfaceSlipMps.x * dt,
                         contact.elasticM.y + surfaceSlipMps.y * dt};
    const double length = std::hypot(trial.x, trial.y);
    double plastic = 0.;
    if (length * m.shearStiffnessPaPerM > strength(0.)) {
        // Return mapping: solve k*(trial-plastic) = softened yield stress.
        double lo = 0., hi = length;
        for (int i=0; i<32; ++i) {
            const double mid = (lo + hi) * .5;
            if ((length - mid) * m.shearStiffnessPaPerM > strength(mid)) lo = mid;
            else hi = mid;
        }
        plastic = hi;
    }
    const double fraction = length > 0. ? (length - plastic) / length : 0.;
    contact.elasticM = {trial.x * fraction, trial.y * fraction};
    const double limit = strength(plastic);
    const double bearing = std::lerp(m.remouldedBearingPa, m.intactBearingPa, intact(plastic));
    soil.excessPressureRatio=pressure(plastic);soil.drainRatePerS=drain;
    soil.plasticTravelM += plastic;
    const double factor = -m.shearStiffnessPaPerM * areaM2;
    return {{factor * contact.elasticM.x, factor * contact.elasticM.y},
            p, std::pow(p / bearing, 1. / m.bearingExponent), plastic, limit};
}

} // namespace OASIS::Matter
