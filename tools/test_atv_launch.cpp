#include "VehicleFourTraxDynamics.h"
#include <iostream>
#include <cassert>
using namespace OASIS::VehicleLab;
using namespace OASIS::Matter;

template<class D> double run(AtcSoilSetup setup,bool wet,double grade,double gas,int seconds,bool follower=false){
    SoilPatch bed(.1,20000,.01);
    bed.ConfigureProceduralField([wet,grade](int64_t,int64_t){
        return wet?FieldMaterial::Water:grade>0.?FieldMaterial::Grass:FieldMaterial::Outcrop;
    },true);
    AtcSoilDrive drive(bed,ReceptionMud,0.,0.);
    drive.setup=setup;
    drive.SetGroundQuery(&grade,[](const void* slope,double,double z,double){
        return *static_cast<const double*>(slope)*(z-10.);
    },true);
    D q;q.soilDrive=&drive;q.x=q.z=10.;
    if constexpr(requires{q.ToggleTransfer();})if(grade>0.)q.ToggleTransfer();
    AtcAutomatic box;
    double finalQuarterStart=0.;
    const int ticks=int(seconds/q.Tick);
    for(int i=0;i<ticks;++i){
        if(i==ticks*3/4)finalQuarterStart=q.z;
        AtcCommand pedals{0.,gas,0.,0.};
        if(follower)pedals=box.FollowPedals(q,pedals,q.Tick);
        const auto c=box.Select(q,pedals,!follower,q.Reduction(q.gear));
        q.Step(c,0.,2000.,0.,2000.,0.);
    }
    const double mean=(q.z-finalQuarterStart)*4./seconds;
    std::cout<<(setup.fourWheel?"FourTrax":"BigRed")<<" wet="<<wet<<" grade="<<grade
             <<" throttle="<<gas<<" distance="<<q.z-10.<<" final_quarter_kmh="<<mean*3.6<<std::endl;
    assert(q.z>10.);
    return mean;
}
template<class D> void speed(AtcSoilSetup setup){
    const double dry=run<D>(setup,false,0.,1.,40);
    const double water=run<D>(setup,true,0.,1.,40);
    std::cout<<"water/dry="<<water/dry<<std::endl;
}
int main(){
    run<FourTraxDynamics>(FourTraxSoilSetup(),false,.10,.35,4);
    run<FourTraxDynamics>(FourTraxSoilSetup(),false,.20,.55,4);
    run<FourTraxDynamics>(FourTraxSoilSetup(),false,.20,1.,4,true);
    speed<FourTraxDynamics>(FourTraxSoilSetup());
    speed<AtcDynamics>({});
}
