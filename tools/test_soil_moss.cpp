#include "../src/app/SoilWheel.h"
#include <cassert>
#include <iostream>
using namespace OASIS::Matter;
int main(){
    const SoilMaterial mat{1500.,800.,.55,.48,450000.,90000.,1.,120000.,.13,20000.,1600.,.55,.12};
    SoilHistory wide{},narrow{};SoilContactState a{},b{};
    SoilBearing broad{},thin{};SoilContactResult wa{},na{};
    for(int i=0;i<120;++i){
        broad=SolveSoilBearing(mat,wide,913.,.3175,.26,.20);
        thin=SolveSoilBearing(mat,narrow,1200.,.33,.10,.10);
        wa=StepSoilContact(mat,wide,a,913.,broad.contactLengthM*.26,{},1./120.);
        na=StepSoilContact(mat,narrow,b,1200.,thin.contactLengthM*.10,{},1./120.);
    }
    assert(wide.plasticTravelM==0.&&narrow.plasticTravelM>0.);
    assert(broad.pressurePa<mat.normalYieldPa&&na.sinkageM>wa.sinkageM*2.);
    SoilHistory slow{1.},fast{1.};SoilContactState c{},d{};
    SoilContactResult s{},f{};
    // Compare developed contact states, not a one-tick speed multiplier.
    for(int i=0;i<240;++i){
        s=StepSoilContact(mat,slow,c,800.,.05,{-.01,0.},1./120.);
        f=StepSoilContact(mat,fast,d,800.,.05,{-4.,0.},1./120.);
    }
    assert(s.shearStrengthPa>f.shearStrengthPa);
    SoilPatch p(.1,100,2.,1000);assert(p.Read({99,999}).thicknessM==2.&&p.Read({100,999}).thicknessM==0.);
    SoilWheelState wheel{};double bearingVolume=0.;
    for(int i=0;i<120;++i){auto r=StepSoilWheel(p,mat,wheel,{5.,50.},0.,broad.contactLengthM,.26,.02,913.,{},0.,1./120.);bearingVolume+=r.bearingVolumeM3;assert(r.plasticVolumeM3==0.);}
    assert(bearingVolume>0.&&p.SurfaceDelta({49,499})<0.&&std::abs(p.EditedVolumeDelta())<1e-10);
    std::cout<<"wide pressure Pa="<<broad.pressurePa<<", narrow pressure Pa="<<thin.pressurePa
             <<", wide/narrow depth m="<<wa.sinkageM<<'/'<<na.sinkageM
             <<", recovered/fast shear Pa="<<s.shearStrengthPa<<'/'<<f.shearStrengthPa
             <<", static displaced L="<<bearingVolume*1000.<<'\n';
}
