#include "../src/app/SoilMobility.h"
#include <cassert>
#include <iostream>
using namespace OASIS::Matter;
struct Fender {
    MudMesh mesh;
    static bool Query(const void* self,MudVec a,MudVec b,double r,double,double,double,MudImpact& out){
        MudHit h{out.fraction,{}};
        if(!static_cast<const Fender*>(self)->mesh.Sweep(a,b,r,h))return false;
        out={h.fraction,h.normal,{}};return true;
    }
};
struct Pinch {
    unsigned calls{};
    static bool Query(const void* self,MudVec,MudVec,double,double,double,double,MudImpact& out){
        ++const_cast<Pinch*>(static_cast<const Pinch*>(self))->calls;
        out={0.,{0.,-1.,0.},{},.02};return true;
    }
};
int main(){
    // Reproduce an already intersecting clod squeezed under a chassis.
    // A single interval must never recurse through epsilon-time impacts.
    {
        Pinch pinch;
        SoilMaterial m{1500.,800.,.55,.48,450000.,90000.,1.,120000.,.13};
        SoilPatch soil(.1,100,2.);SoilMobility mobility(soil,m);
        mobility.SetImpactQuery(&pinch,&Pinch::Query);
        mobility.Move({{{10,10},{11,10},.01}},{1.1,1.1},{0.,0.},8.,800.);
        mobility.Step(1./72.);
        assert(pinch.calls==1);
        assert(mobility.FractureCount()==0);
        assert(std::abs(soil.EditedVolumeDelta()+mobility.MobileVolume())<1e-10);
    }
    const MudTriangle tri{{0,0,0},{1,0,0},{0,0,1}};
    MudHit face;
    assert(SweepMudTriangle({.2,2,.2},{.2,-2,.2},.1,tri,face));
    assert(std::abs(face.fraction-.475)<1e-12&&face.normal.y>0.99);
    MudHit edge;
    assert(SweepMudTriangle({.5,1,-.06},{.5,-1,-.06},.1,tri,edge));
    assert(std::abs(edge.fraction-.46)<1e-12&&edge.normal.z<-.5);
    MudHit vertex;
    assert(SweepMudTriangle({-.06,1,-.06},{-.06,-1,-.06},.1,tri,vertex));
    assert(vertex.normal.x<-.5&&vertex.normal.z<-.5);
    MudHit miss;assert(!SweepMudTriangle({-.2,1,-.2},{-.2,-1,-.2},.1,tri,miss));
    MudHit exiting;assert(!SweepMudTriangle({.2,.1,.2},{.2,1,.2},.1,tri,exiting));
    Fender f;f.mesh.Build({{{0,.25,0},{3,.25,0},{0,.25,3}},{{3,.25,3},{0,.25,3},{3,.25,0}}});
    SoilMaterial mat{1500.,800.,.55,.48,450000.,90000.,1.,120000.,.13};
    SoilPatch soil(.1,100,2.);SoilMobility mobility(soil,mat);
    mobility.SetImpactQuery(&f,&Fender::Query);
    mobility.Move({{{10,10},{11,10},.01}},{1.1,1.1},{0.,0.},8.,800.);
    assert(mobility.AirVolume()>0.);
    double maxHeight=0.;
    for(int i=0;i<480;++i){mobility.Step(1./72.);for(const auto& p:mobility.Parcels())maxHeight=std::max(maxHeight,p.height+p.Radius());
        assert(std::abs(soil.EditedVolumeDelta()+mobility.MobileVolume())<1e-10);}
    assert(mobility.ImpactCount()>0&&mobility.MobileVolume()==0.);
    assert(maxHeight<=.250001);
    std::cout<<"fender impact count="<<mobility.ImpactCount()<<", max top="<<maxHeight<<" m, all volume deposited\n";
}
