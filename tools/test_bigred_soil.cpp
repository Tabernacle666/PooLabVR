#include "../src/app/VehicleBigRedSoil.h"
#include <cassert>
#include <iostream>
using namespace OASIS::Matter;
using namespace OASIS::VehicleLab;
int main(){
    // On the exposed basal layer the same chassis retains more lateral
    // momentum than on ordinary firm ground, without a fake yaw impulse.
    {
        SoilPatch ice(.1,100,0.), ordinary(.1,100,0.);
        ice.ConfigureForgivingField();
        AtcSoilDrive a(ice,ForgivingMud,0.,0.), b(ordinary,ForgivingMud,0.,0.);
        AtcSoilMotion x{5.,5.},y=x;
        x.lateralMps=y.lateralMps=2.;
        for(int i=0;i<30;++i){a.Resolve(x,0.,0.,0.,1./120.);b.Resolve(y,0.,0.,0.,1./120.);}
        assert(std::abs(x.lateralMps)>std::abs(y.lateralMps));
    }
    const SoilMaterial mud{4500.,800.,.35,.12,300000.,90000.,1.,120000.,.1};
    SoilPatch p(.1,100,2.);
    AtcSoilDrive drive(p,mud,1000.,2000.);
    AtcSoilMotion m{1005.,2005.};
    assert(drive.Touches(m,0.));
    // Apply an angular impulse to the shared driven axle, not the chassis.
    m.rearOmega=10.;
    const double initialOmega=m.rearOmega;
    for(int i=0;i<120;++i)drive.Resolve(m,0.,0.,0.,1./120.);
    assert(m.rearOmega<initialOmega);
    assert(p.Edits().size()>0 && std::abs(p.EditedVolumeDelta())<1e-9);
    // Column sampling is discrete; check lateral drift remains sub-mm.
    assert(std::abs(m.x-1005.)<.001 && std::abs(m.yaw)<.001);
    assert(m.z>=2005.);
    // Same material model works in reverse and for laterally moving tires.
    AtcSoilMotion reverse{1007.,2005.};reverse.rearOmega=-10.;
    drive.ClearContacts();
    for(int i=0;i<120;++i)drive.Resolve(reverse,0.,0.,0.,1./120.);
    assert(reverse.rearOmega>-10. && reverse.z<=2005.);
    AtcSoilMotion turn{1003.,2005.};turn.forwardMps=1.;turn.rearOmega=turn.frontOmega=1./drive.setup.wheelRadiusM;
    drive.ClearContacts();
    for(int i=0;i<60;++i)drive.Resolve(turn,.35,0.,0.,1./120.);
    assert(turn.yaw>0. && turn.x>1003.);
    AtcSoilMotion firm{980.,1980.};assert(!drive.Touches(firm,0.));
    std::cout<<"axle omega="<<m.rearOmega<<", travel="<<m.z-2005.
        <<", turn yaw="<<turn.yaw<<", net volume="<<p.EditedVolumeDelta()<<'\n';
}
