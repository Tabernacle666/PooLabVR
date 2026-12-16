#include "../src/app/VehicleBigRedDynamics.h"
#include <cassert>
#include <iostream>
using namespace OASIS::Matter;
using namespace OASIS::VehicleLab;
int main(){
    // Illustrative saturated material, not calibrated soil or a throttle rule.
    const SoilMaterial mud{1500.,800.,.55,.48,450000.,90000.,1.,120000.,.13,20000.,1600.,.55,.12};
    SoilPatch gentle(.1,100,2.,1000), harsh(.1,100,2.,1000);
    SoilMobility ga(gentle,mud),ha(harsh,mud);
    AtcSoilDrive a(gentle,mud,0.,0.),b(harsh,mud,0.,0.);
    a.BindMobility(ga);b.BindMobility(ha);
    AtcDynamics g{},h{};g.x=h.x=5.;g.z=h.z=10.;g.soilDrive=&a;h.soilDrive=&b;
    double maxSlip=0.,peakAir=0.,frontShear=0.,rearShear=0.;
    for(int i=0;i<1440;++i){
        g.Step({0.,std::min(.50,double(i)*.50/360.),0.,0.,AtcGear::SuperLow},-100.,200.,-100.,200.);
        h.Step({0.,1.,1.,0.,AtcGear::SuperLow},-100.,200.,-100.,200.);
        ga.Step(AtcDynamics::Tick);ha.Step(AtcDynamics::Tick);
        maxSlip=std::max(maxSlip,std::abs(h.rearOmega*AtcDynamics::radius-h.speed));
        peakAir=std::max(peakAir,ha.AirVolume());
        frontShear+=b.shearVolumeM3[0];rearShear+=b.shearVolumeM3[1]+b.shearVolumeM3[2];
        assert(std::abs(h.frontOmega)<1e-9);
        assert(std::abs(harsh.EditedVolumeDelta()+ha.MobileVolume())<1e-9);
        assert(std::abs(gentle.EditedVolumeDelta()+ga.MobileVolume())<1e-9);
    }
    const double gradual=g.z-10.,braked=h.z-10.;
    assert(gradual>std::abs(braked) && maxSlip>2. && rearShear>frontShear && peakAir>0.);
    for(int i=0;i<480;++i){h.Step({},-100.,200.,-100.,200.);ha.Step(AtcDynamics::Tick);}
    const double before=h.z;
    for(int i=0;i<1440;++i){h.Step({0.,std::min(.50,double(i)*.50/360.),0.,0.,AtcGear::Reverse},-100.,200.,-100.,200.);ha.Step(AtcDynamics::Tick);}
    const double recovery=before-h.z;
    // Recovery is an observation, not a prescribed minimum distance.
    assert(std::isfinite(recovery));
    assert(std::abs(harsh.EditedVolumeDelta()+ha.MobileVolume())<1e-9);
    // A separate firm surface uses the same physical tire model, without
    // creating soil edits or resetting inertia at an arbitrary boundary.
    SoilPatch firm(.1,100,2.,1000);AtcSoilDrive dry(firm,mud,0.,0.);
    AtcDynamics withPatch{};withPatch.x=-80.;withPatch.soilDrive=&dry;
    for(int i=0;i<3840;++i){
        withPatch.Step(AtcDemo(i*AtcDynamics::Tick),-200.,200.,-200.,200.);
        assert(withPatch.soilDriving&&dry.HasBodyPose());
        assert(std::isfinite(withPatch.speed)&&std::isfinite(withPatch.yaw));
        assert(firm.Edits().empty());
    }
    assert(std::abs(withPatch.speed)<.01);
    std::cout<<"gentle m="<<gradual<<", front brake + full throttle m="<<braked
             <<", reverse recovery m="<<recovery<<", shear front/rear m3="<<frontShear<<'/'<<rearShear
             <<", max slip m/s="<<maxSlip<<", air peak L="<<peakAir*1000.<<'\n';
}
