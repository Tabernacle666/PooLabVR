#include "../src/app/SoilWheel.h"
#include <cassert>
#include <cmath>
#include <iostream>
using namespace OASIS::Matter;
int main(){
    const SoilMaterial mud{4500.,800.,.35,.12,300000.,90000.,1.,120000.,.1};
    SoilPatch gentle(.1,100,2.), harsh(.1,100,2.);
    SoilWheelState a{}, b{};
    SoilWheelResult ga{}, hb{};
    double volume=0.;
    for(int i=0;i<120;++i){
        ga=StepSoilWheel(gentle,mud,a,{5.,5.},0.,.2,.2,.02,800.,{0.,0.},.02,1./120.);
        hb=StepSoilWheel(harsh,mud,b,{5.,5.},0.,.2,.2,.02,800.,{0.,0.},1.,1./120.);
        volume+=hb.plasticVolumeM3;
    }
    assert(ga.forceN.x>0. && hb.forceN.x>0.);
    assert(std::abs(ga.mudLoadN-800.)<1e-9);
    assert(ga.plasticVolumeM3==0. && volume>0.);
    // The surface now carries the indentation; sinkageM is only the
    // penetration below that modified surface.
    assert(gentle.SurfaceDelta({49,49})<-.01);
    assert(harsh.SurfaceDelta({49,49})<gentle.SurfaceDelta({49,49})*2.);
    assert(std::abs(harsh.EditedVolumeDelta())<1e-10);
    assert(harsh.SurfaceDelta({49,49})<0.);
    assert(harsh.SurfaceDelta({47,50})>0. || harsh.SurfaceDelta({48,50})>0.);
    const auto edge=StepSoilWheel(harsh,mud,b,{0.,5.},0.,.2,.2,.02,800.,{0.,0.},0.,1./120.);
    assert(std::abs(edge.mudLoadN-400.)<1e-9);
    for(const auto& [key,state]:b.contacts){(void)state;assert(key.x==0);}
    const auto firm=StepSoilWheel(harsh,mud,b,{-1.,5.},0.,.2,.2,.02,800.,{0.,0.},0.,1./120.);
    assert(firm.mudLoadN==0. && b.contacts.empty());
    SoilWheelState lateral{};
    const auto turn=StepSoilWheel(harsh,mud,lateral,{6.,6.},0.,.2,.2,.02,800.,{0.,.5},0.,1./120.);
    assert(turn.forceN.y<0. && turn.forceN.x==0.);
    std::cout<<"gentle sinkage m="<<ga.sinkageM<<", harsh="<<hb.sinkageM
             <<", displaced m3="<<volume<<", net m3="<<harsh.EditedVolumeDelta()<<'\n';
}
