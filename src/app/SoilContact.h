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
};

// Persistent material history, distinct from a particular wheel contact.
struct SoilHistory { double plasticTravelM{}; };
// Transient elastic displacement of a contact with this material element.
// The caller must reset it when the element leaves the contact patch.
struct SoilContactState { Tangent2 elasticM{}; };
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
    const auto intact = [&](double extra) {
        return std::exp(-(soil.plasticTravelM + extra) / m.remouldingLengthM);
    };
    const auto strength = [&](double extra) {
        const double a = intact(extra);
        return std::lerp(m.residualCohesionPa, m.peakCohesionPa, a)
             + p * std::lerp(m.residualFrictionTan, m.peakFrictionTan, a);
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
