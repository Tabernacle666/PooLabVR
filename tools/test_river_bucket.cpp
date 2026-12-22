#include "MunicipalDynamics.h"
#include "MunicipalControls.h"
#include "RiverSheet.h"
#include <cstdio>
#include <set>
#include <stdexcept>
using namespace OASIS;
using namespace OASIS::VehicleLab;
static void Check(bool ok,const char* msg){if(!ok)throw std::runtime_error(msg);}
int main(int argc,char** argv){
    if(argc!=2)return 2;
    MunicipalControls wheel;
    MunicipalControls::Hand l{-.2,0,0,.35,true},h{.2,0,0,.35,true};
    auto steer=[&](double stick=0.){wheel.Update(l,h,stick,stick,.1);};
    steer();l.x+=.14;h.x+=.14;l.y=h.y=.15;steer(1.);
    Check(wheel.steering==0.&&wheel.yaw>1.&&wheel.pitch<0.,"free look");
    h.y-=.01;steer();Check(wheel.steering==0.,"dead band");
    h.y-=.16;steer();double turn=wheel.steering;
    Check(turn>.4&&turn<.8,"clockwise");
    l.grip=0.;h.y=l.y;steer();l.grip=.4;steer();
    Check(wheel.steering==turn,"one hand hold and regrip");
    h.y+=.42;steer();Check(wheel.steering<0.,"counterclockwise");
    l.valid=h.valid=false;steer();Check(!wheel.paired&&wheel.steering==0.,"lost tracking");
    ActiveEarthAtlas=std::make_unique<const EarthAtlas>(argv[1]);
    const auto& atlas=*ActiveEarthAtlas;
    KenoMode=KenoPass::Works;
    const auto& w=KenogamiSurvey::Works();
    PlanetSurface s{Planet{},5000.};
    EarthSoilAdmission a(atlas,s);
    printf("reach %.2f, grade %.3f, datum %.3f\n",w.half*2,w.grade,w.datum);
    Check(!atlas.At(KenogamiSurvey::Player()).Water()&&!atlas.At(KenogamiSurvey::Quad()).Water(),"spawn");
    const auto at=[&](double x,double n){return s.body.center+w.At(x,n);};
    const auto spawn=s.body.center+KenogamiSurvey::Quad();
    a.Admit(*s.RadialContact(spawn));
    auto r=a.Acquire(*s.RadialContact(spawn));
    Check(r&&r->river&&r->river->flow.Works(),"no works");
    auto flow=r->river->state;
    printf("regions %zu\n",a.ResidentRegions());
    auto mid=a.Acquire(at(0.,0.));
    Check(mid->river&&mid->river->state==flow,"river ownership");
    const auto origin=mid->river->Local({0.,0.});
    MunicipalDynamics machine;
    machine.x=origin.x;machine.z=origin.y;
    machine.height=mid->Ground(origin);
    const double before=flow->Balance().storage,bed=mid->patch.EditedVolumeDelta();
    machine.Cut(*mid,{0.,0.,.15},.61,0.,.12,.05,&machine.rear,true,false,&a);
    const double v=machine.rear.volume;
    printf("bucket %.6f L / delta %.6f L\n",v*1000.,(before-flow->Balance().storage)*1000.);
    Check(v>0.&&std::abs(before-flow->Balance().storage-v)<1.e-9,"water debit");
    Check(std::abs(machine.rear.mass-1000.*v)<1.e-9,"mass");
    machine.Shed(a,*mid,{0.,0.,1.},{0.,0.,0.},machine.rear,v);
    for(int i=0;i<144;i++)mid->Tick(1./72.);
    Check(machine.rear.volume==0.&&mid->mobility.Parcels().empty(),"flight");
    Check(std::abs(flow->Balance().storage-before)<1.e-9,"water return");
    Check(std::abs(mid->patch.EditedVolumeDelta()-bed)<1.e-9,"no earth");
    const auto taken=flow->ExchangeWater({0.,0.},-1.e6);
    Check(taken<0.&&flow->At({0.,0.}).water<1.e-10,"limited withdrawal");
    flow->Advance(1.);
    Check(std::abs(flow->Balance().Error())<1.e-8,"balance");
}
