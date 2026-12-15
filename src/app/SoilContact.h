#pragma once
#include <algorithm>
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
struct SoilHistory { double plasticTravelM{}; };
// Transient elastic displacement of a contact with this material element.
// The caller must reset it when the element leaves the contact patch.
struct SoilContactState { Tangent2 elasticM{}; };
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
    if(m.normalYieldPa>0. && p>m.normalYieldPa && dt>0.)
        soil.plasticTravelM+=dt*std::sqrt((p-m.normalYieldPa)/m.bulkDensityKgM3);
    const auto intact = [&](double extra) {
        return std::exp(-(soil.plasticTravelM + extra) / m.remouldingLengthM);
    };
    const double slipSpeed=std::hypot(surfaceSlipMps.x,surfaceSlipMps.y);
    const double effectivePressure=m.drainageSlipMps>0.?
        p*std::lerp(std::clamp(m.undrainedPressureFraction,0.,1.),1.,std::exp(-slipSpeed/m.drainageSlipMps)):p;
    const auto strength = [&](double extra) {
        const double a = intact(extra);
        return std::lerp(m.residualCohesionPa, m.peakCohesionPa, a)
             + effectivePressure * std::lerp(m.residualFrictionTan, m.peakFrictionTan, a);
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
    soil.plasticTravelM += plastic;
    const double factor = -m.shearStiffnessPaPerM * areaM2;
    return {{factor * contact.elasticM.x, factor * contact.elasticM.y},
            p, std::pow(p / bearing, 1. / m.bearingExponent), plastic, limit};
}

} // namespace OASIS::Matter
