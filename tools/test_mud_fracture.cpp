#include "../src/app/SoilMobility.h"
#include <cassert>
#include <iostream>
using namespace OASIS::Matter;
struct Plate {
    MudMesh mesh;
    static bool Query(const void* self,MudVec a,MudVec b,double r,double,double,double,MudImpact& out){
        MudHit h{out.fraction,{}};
        if(!static_cast<const Plate*>(self)->mesh.Sweep(a,b,r,h))return false;
        out={h.fraction,h.normal,{}};return true;
    }
};
int main(){
    constexpr double volume=.0005,density=1600.,energy=100.,e=.12;
    const auto slow=FractureMud(volume,density,energy,.5,e),fast=FractureMud(volume,density,energy,8.,e);
    assert(!slow.split&&fast.split);
    const double mass=volume*density,normalEnergy=.5*mass*8.*8.;
    const double post=.5*mass*(std::pow(8.*e,2)+std::pow(fast.separationMps,2));
    assert(post+fast.workJ<=normalEnergy);
    assert(!FractureMud(volume,density,0.,8.,e).split);
    Plate plate;plate.mesh.Build({{{0,.3,0},{3,.3,0},{0,.3,3}},{{3,.3,3},{0,.3,3},{3,.3,0}}});
    SoilMaterial mat{1500.,800.,.55,.48,450000.,90000.,1.,120000.,.13};
    SoilPatch soil(.1,100,2.);SoilMobility mobility(soil,mat);
    mobility.SetImpactQuery(&plate,&Plate::Query);
    mobility.Move({{{10,10},{11,10},.05}},{1.1,1.1},{0.,0.},15.,800.);
    size_t peak=0;
    for(int i=0;i<480;++i){mobility.Step(1./72.);peak=std::max(peak,mobility.Parcels().size());
        assert(std::abs(soil.EditedVolumeDelta()+mobility.MobileVolume())<1e-10);}
    assert(mobility.FractureCount()>0&&peak>1&&mobility.MobileVolume()==0.);
    std::cout<<"fracture work J="<<fast.workJ<<", post+work J="<<post+fast.workJ<<" of "<<normalEnergy
        <<", impacts="<<mobility.ImpactCount()<<", splits="<<mobility.FractureCount()<<", peak clods="<<peak<<'\n';
}
