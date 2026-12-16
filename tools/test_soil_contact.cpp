#include "../src/app/SoilContact.h"
#include <cassert>
#include <cmath>
#include <iostream>

using namespace OASIS::Matter;
int main() {
    // Illustrative wet soil, not measured Big Red calibration.
    const SoilMaterial mud{4500., 800., .35, .12, 300000., 90000., 1., 120000., .10};
    SoilHistory gentle{}, harsh{};
    SoilContactState a{}, b{};
    SoilContactResult ga{}, hb{};
    constexpr double dt=1./120., load=800., area=.04;
    for(int i=0;i<120;++i) {
        ga=StepSoilContact(mud,gentle,a,load,area,{-.02,0.},dt);
        hb=StepSoilContact(mud,harsh,b,load,area,{-1.,0.},dt);
        assert(std::hypot(hb.wheelForceN.x,hb.wheelForceN.y)<=hb.shearStrengthPa*area+1e-6);
    }
    assert(gentle.plasticTravelM==0. && ga.wheelForceN.x>0.);
    assert(harsh.plasticTravelM>.5 && hb.sinkageM>ga.sinkageM*2.);
    assert(hb.shearStrengthPa<ga.shearStrengthPa);
    const double history=harsh.plasticTravelM;
    const auto lifted=StepSoilContact(mud,harsh,b,0.,area,{0.,0.},dt);
    assert(lifted.wheelForceN.x==0. && b.elasticM.x==0. && harsh.plasticTravelM==history);
    const auto returnToRut=StepSoilContact(mud,harsh,b,load,area,{0.,0.},dt);
    assert(returnToRut.sinkageM>ga.sinkageM*2.);
    SoilHistory lateral{}; SoilContactState c{};
    const auto sideways=StepSoilContact(mud,lateral,c,load,area,{.3,-.4},dt);
    assert(sideways.wheelForceN.x<0. && sideways.wheelForceN.y>0.);
    assert(std::abs(sideways.wheelForceN.x/sideways.wheelForceN.y+.75)<1e-9);
    SoilHistory heavy{}; SoilContactState d{};
    const auto pressure=StepSoilContact(mud,heavy,d,2.*load,area,{0.,0.},dt);
    assert(pressure.sinkageM>ga.sinkageM);
    std::cout<<"gentle sinkage m="<<ga.sinkageM<<" harsh sinkage m="<<hb.sinkageM
             <<" plastic travel m="<<history<<"; all assertions passed\n";
}
