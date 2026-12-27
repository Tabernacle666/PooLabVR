#include "VehicleFourTraxDynamics.h"
#include <cassert>
#include <iostream>
using namespace OASIS::VehicleLab;
using namespace OASIS::Matter;

template<class D> void exercise(AtcSoilSetup s,double height){
    SoilPatch bed(.1,600,.6);
    bed.ConfigureProceduralField([](int64_t,int64_t){return FieldMaterial::PlanetSnow;});
    bed.SetPlanetTrace(FieldMaterial::PlanetSnow);
    AtcSoilDrive drive(bed,ReceptionMud,0.,0.);
    drive.setup=s;
    // Start uphill on a 10% grade. Drops use level ground.
    if(height==0.)drive.SetGroundQuery(nullptr,[](const void*,double,double z,double){return .10*(z-10.);},true);
    D q;
    if(height>0.){
        AtcSoilMotion m{10.,10.};
        AtcSoilDrive high(s);
        high.SetRoadPlane(height,0.,0.,0.,0.);
        high.Resolve(m,0.,0.,0.,q.Tick);
        drive.ContinueFrom(high,0.);
        for(int i=0;i<360;++i)drive.Resolve(m,0.,0.,0.,q.Tick);
    }else{
        q.soilDrive=&drive;
        q.x=q.z=10.;
        AtcAutomatic box;
        for(int i=0;i<480;++i){
            auto c=box.Select(q,{0.,1.,0.,0.},true,q.Reduction(q.gear));
            q.Step(c,0.,60.,0.,60.,0.);
        }
    }
    double rut=0.;
    for(const auto& [key,c]:bed.Edits())rut=std::max(rut,-bed.SurfaceDelta(key));
    assert(std::abs(bed.EditedVolumeDelta())<1.e-9);
    if(height==0.)assert(q.z>10.);
    if(height==15.)assert(rut>.20);
    else assert(rut>0.&&rut<=.20+1.e-9);
    std::cout<<(s.fourWheel?"FourTrax":"BigRed")<<" height="<<height<<" rut="<<rut<<" z="<<q.z<<" volume="<<bed.EditedVolumeDelta()<<std::endl;
}
int main(){
    for(double height:{0.,1.,15.}){
        exercise<AtcDynamics>({},height);
        exercise<FourTraxDynamics>(FourTraxSoilSetup(),height);
    }
}
