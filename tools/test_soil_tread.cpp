#include "../src/app/SoilMobility.h"
#include <cassert>
#include <iostream>
using namespace OASIS::Matter;
int main(){
    const SoilMaterial mat{1500.,800.,.55,.48,450000.,90000.,1.,120000.,.13,20000.,1600.,.55,.12};
    for(double direction:{-1.,1.}){
        SoilPatch patch(.1,1000,2.);
        SoilMobility mobility(patch,mat);
        TreadFrame f{mobility.RegisterWheel(),{1.,1.},{0.,0.},.3175,0.,0.,.3175,.26,.02,.1,0.,0.,0.};
        const double before=patch.EditedVolumeDelta();
        mobility.CaptureTread({{{0,0},{1,0},.1}},f);
        assert(mobility.Parcels().size()==1&&mobility.AirVolume()==0.);
        const double picked=mobility.MobileVolume();
        assert(picked>0.&&picked<=f.BondArea()*f.depth+1e-12);
        f.phase=direction*1.2;f.omega=direction*.1;
        mobility.AdvanceTread(f);
        assert(mobility.AirVolume()==0.&&mobility.Parcels()[0].wheel==f.wheel);
        f.omega=direction*30.;
        mobility.AdvanceTread(f);
        assert(mobility.Parcels()[0].wheel==0&&mobility.AirVolume()==picked);
        const auto p=mobility.Parcels()[0];
        assert(direction*(p.p.x-f.hub.x)<0.&&direction*p.velocity.x<0.&&p.vertical>0.);
        for(int i=0;i<600;++i){mobility.Step(1./120.);assert(std::abs(patch.EditedVolumeDelta()+mobility.MobileVolume()-before)<1e-10);}
        assert(mobility.MobileVolume()==0.);
        std::cout<<"direction="<<direction<<", carried L="<<picked*1000.<<", release vx="<<p.velocity.x<<", vy="<<p.vertical<<'\n';
    }
}
