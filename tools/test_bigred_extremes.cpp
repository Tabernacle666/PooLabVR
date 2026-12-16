#include "../src/app/VehicleBigRedDynamics.h"
#include <cassert>
#include <iostream>
using namespace OASIS::Matter;
using namespace OASIS::VehicleLab;
// Expose the response without selecting material parameters to force an outcome.
// No front brake in the full-throttle test. The brake case is independent.
int main(){
    const SoilMaterial mud{1500.,800.,.55,.48,450000.,90000.,1.,120000.,.13,20000.,1600.,.55,.12};
    for(int mode=0;mode<4;++mode){
        SoilPatch patch(.1,100,2.,1000);SoilMobility mobility(patch,mud);
        AtcSoilDrive drive(patch,mud,0.,0.);drive.BindMobility(mobility);
        AtcDynamics atc{};atc.x=5.;atc.z=10.;atc.soilDrive=&drive;
        if(mode==3)atc.engine=6000./RpmPerRadSecond; // pre-rev in neutral
        double peakTorque=0.,peakSlip=0.,shear=0.,peakFrontSlip=0.;
        for(int i=0;i<1440;++i){
            const double throttle=mode==0?std::min(.5,.5*i/360.):1.;
            atc.Step({0.,throttle,mode==2?1.:0.,0.,AtcGear::SuperLow},-100.,200.,-100.,200.);
            mobility.Step(AtcDynamics::Tick);
            peakTorque=std::max(peakTorque,std::abs(atc.transmittedAxleNm));
            peakSlip=std::max(peakSlip,std::abs(atc.rearOmega*AtcDynamics::radius-atc.speed));
            peakFrontSlip=std::max(peakFrontSlip,std::abs(atc.frontOmega*AtcDynamics::radius-atc.speed));
            shear+=drive.shearVolumeM3[1]+drive.shearVolumeM3[2];
            assert(std::abs(atc.transmittedClutchNm)<=atc.Tuning().clutchNm+1e-8);
            assert(std::abs(atc.transmittedAxleNm-atc.transmittedClutchNm*AtcReduction(atc.gear))<1e-8);
            assert(std::abs(patch.EditedVolumeDelta()+mobility.MobileVolume())<1e-8);
        }
        std::cout<<"mode="<<mode<<" travel_m="<<atc.z-10.<<" axle_peak_Nm="<<peakTorque<<" rear_slip_mps="<<peakSlip<<" front_slip_mps="<<peakFrontSlip<<" rear_shear_L="<<shear*1000.<<"\n";
    }
    // Isolated manual clutch impulse: closed versus open, identical revs.
    // This does not invent a manual clutch control on a semi-automatic ATC.
    double crank=6000./RpmPerRadSecond,road=0.,open=crank,openRoad=0.;
    const double ratio=AtcReduction(AtcGear::SuperLow),radius=AtcDynamics::radius;
    const double inertia=.065,axleInertia=2.4;
    CoupleCrank(open,openRoad,ratio,radius,inertia,axleInertia/(radius*radius),0.,AtcDynamics::Tick);
    CoupleCrank(crank,road,ratio,radius,inertia,axleInertia/(radius*radius),29.,AtcDynamics::Tick);
    const double impulse=(open-crank)*inertia;
    assert(openRoad==0.&&road>0.&&impulse>0.);
    assert(std::abs(impulse*ratio-axleInertia*road/radius)<1e-10);
    const double initialEnergy=.5*inertia*open*open;
    const double finalEnergy=.5*inertia*crank*crank+.5*axleInertia*std::pow(road/radius,2);
    assert(finalEnergy<=initialEnergy);
    std::cout<<"closed clutch axle impulse_Nms="<<impulse*ratio<<" crank_rpm_drop="<<(open-crank)*RpmPerRadSecond<<"\n";
}
