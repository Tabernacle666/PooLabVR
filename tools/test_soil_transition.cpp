#include "../src/app/VehicleBigRedDynamics.h"
#include <cassert>
#include <iostream>
using namespace OASIS::Matter;
using namespace OASIS::VehicleLab;
static double Base(const void*,double,double z,double datum){return datum+.02*z;}
int main(){
    const SoilMaterial mat{1500.,800.,.55,.48,450000.,90000.,1.,120000.,.13,20000.,1600.,.55,.12};
    // Finite strip, native ground sloping gently underneath both materials.
    SoilPatch p(.1,100,2.,40);SoilMobility mobility(p,mat);AtcSoilDrive drive(p,mat,0.,0.,10.);
    drive.BindMobility(mobility);drive.SetGroundQuery(nullptr,&Base);
    AtcDynamics a{};a.x=5.;a.z=-3.;a.soilDrive=&drive;
    bool previous=false,entered=false,exited=false;
    double maxHeightJump=0.,maxSpeedJump=0.,maxWheelJump=0.,oldHeight=0.,oldSpeed=0.,oldOmega=0.;
    for(int i=0;i<4800;++i){
        const AtcCommand c{0.,std::min(.5,.5*i/360.),0.,0.,AtcGear::SuperLow};
        a.Step(c,-200.,200.,-200.,200.);mobility.Step(AtcDynamics::Tick);
        assert(a.soilDriving&&drive.HasBodyPose());
        assert(std::abs(p.EditedVolumeDelta()+mobility.MobileVolume())<1e-8);
        const AtcSoilMotion m{a.x,a.z,a.yaw,a.speed,a.lateralSpeed,a.yawRate,a.rearOmega,a.frontOmega};
        const bool touched=drive.Touches(m,0.);
        if(touched!=previous){
            if(touched)entered=true;else if(entered)exited=true;
            std::cout<<"boundary z="<<a.z<<" support="<<drive.BodyWorldHeight()<<" speed="<<a.speed<<" omega="<<a.rearOmega<<'\n';
        }
        if(i>0){maxHeightJump=std::max(maxHeightJump,std::abs(drive.BodyWorldHeight()-oldHeight));
            maxSpeedJump=std::max(maxSpeedJump,std::abs(a.speed-oldSpeed));maxWheelJump=std::max(maxWheelJump,std::abs(a.rearOmega-oldOmega));}
        oldHeight=drive.BodyWorldHeight();oldSpeed=a.speed;oldOmega=a.rearOmega;previous=touched;
    }
    assert(entered&&exited&&a.z>4.);
    assert(std::isfinite(drive.VerticalEnergy())&&drive.BodyWorldHeight()>10.);
    std::cout<<"crossed and left strip: z="<<a.z<<", height="<<drive.BodyWorldHeight()
        <<", max per tick delta y/v/omega="<<maxHeightJump<<'/'<<maxSpeedJump<<'/'<<maxWheelJump<<'\n';
}
