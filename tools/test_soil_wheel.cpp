#include "../src/app/SoilWheel.h"
#include <cassert>
#include <cmath>
#include <iostream>
using namespace OASIS::Matter;
int main(){
    // A loaded uphill lug develops force in either drive direction, yields
    // at finite capacity, and produces no bonus on a flat surface.
    {
        const auto m=ForgivingMud;
        const SoilHistory h{};
        double e=0.;
        auto flat=StepLugFace(m,h,2400.,.58,18000.,40000.,.05,.02,.10,0.,0.,1.,.1,e);
        assert(flat.forceN==0.&&flat.plasticM==0.);
        auto f=StepLugFace(m,h,2400.,.58,18000.,40000.,.05,.02,.10,1.,.2,2.,.1,e);
        assert(f.forceN>0.&&f.plasticM>0.&&f.faceAreaM2>0.);
        e=0.;
        auto r=StepLugFace(m,h,2400.,.58,18000.,40000.,.05,.02,.10,-1.,-.2,-2.,.1,e);
        assert(std::abs(f.forceN+r.forceN)<1.e-9&&std::abs(f.plasticM-r.plasticM)<1.e-9);
        e=0.;
        auto wrong=StepLugFace(m,h,2400.,.58,18000.,40000.,.05,.02,.10,1.,.2,-2.,.1,e);
        assert(wrong.forceN==0.&&wrong.plasticM==0.);
    }
    // The field's centimetre film cannot deliver the deep mud's traction.
    // The limit is isotropic and the bare load is routed to the icy base.
    {
        SoilPatch thin(.1,100,.01), deep(.1,100,.10), bare(.1,100,0.);
        thin.ConfigureForgivingField();deep.ConfigureForgivingField();bare.ConfigureForgivingField();
        assert(std::abs(thin.BasalGripLimit({50,50},.01,.02)-.22)<1e-12);
        assert(std::isinf(deep.BasalGripLimit({50,50},.1,.02)));
        assert(std::isinf(thin.BasalGripLimit({-1,50},.01,.02)));
        SoilWheelState state{};
        auto r=StepSoilWheel(thin,ForgivingMud,state,{5.,5.},0.,.2,.2,.02,800.,{0.,3.},0.,.1);
        assert(r.forceN.y<0.&&std::hypot(r.forceN.x,r.forceN.y)<=176.+1e-8);
        r=StepSoilWheel(bare,ForgivingMud,state,{5.,5.},0.,.2,.2,.02,800.,{0.,3.},0.,.1);
        assert(std::abs(r.slipperyFirmLoadN-800.)<1e-8&&r.mudLoadN==0.);
        r=StepSoilWheel(bare,ForgivingMud,state,{-1.,5.},0.,.2,.2,.02,800.,{0.,3.},0.,.1);
        assert(r.slipperyFirmLoadN==0.);
    }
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
