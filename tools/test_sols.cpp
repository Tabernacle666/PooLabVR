#include <cassert>
#include <iostream>
#include "../src/app/MunicipalDynamics.h"
#include "../src/app/EarthSoilMesh.h"
using namespace OASIS;
int main(int argc,char** argv){
    Matter::SoilIntervals c;
    assert(c.Cut(1,3,9,9)==2);
    assert(c.Cut(5,7,9,9)==2);
    assert(c.Cut(1,3,9,9)==0);
    assert(c.Space(9,2).floor==1&&c.Space(9,6).floor==5&&c.Space(9,11).floor==9);
    assert(c.Cut(2,6,9,1)==1&&c.air.size()==2);
    assert(c.Cut(2,6,9,1)==1&&c.air.size()==1);
    assert(c.Cut(6,10,9,9)==2&&c.Open(9));
    assert(c.Fill(2,8)==8&&c.air.empty());
    std::cout<<"intervals OK"<<std::endl;
    if(argc<2)return 0;
    ActiveEarthAtlas=std::make_unique<EarthAtlas>(argv[1]);
    PlanetSurface surface{};
    EarthSoilAdmission earth(*ActiveEarthAtlas,surface);
    const auto k=EarthSoilAdmission::Locate({0,Planet::Radius,0});
    auto r=std::make_unique<EarthSoilAdmission::Region>(k,*ActiveEarthAtlas,surface);
    const Matter::Tangent2 p{32.05,32.05};
    auto key=r->patch.Key(p);
    const auto top=r->soil.Height(p);
    assert(r->Owns(p));
    VehicleLab::MunicipalDynamics d;
    d.x=p.x;d.z=p.y;d.height=top;
    d.Cut(*r,{0,0,-4},.61,0,.1,.01,&d.rear,true,false);
    assert(d.rear.volume>0&&r->Lower(p,top-3.95));
    assert(r->soil.Height(p)==top);
    assert(r->Bore(key,top-4,top-1,top,3)>0);
    assert(r->Bore(key,top-4,top-1,top,3)==0);
    auto gap=r->Space(p,top-2);
    assert(gap.floor==top-4&&gap.roof==top-1&&r->Space(p,top+1).floor==top);
    std::vector<std::shared_ptr<const EarthSoilAdmission::Leaf>> changes;
    r->PublishCuts(changes);
    unsigned triangles=0;
    for(auto l:changes)if(l->key.x==16&&l->key.y==16){
        EarthSoilCut mesh(l);
        const bool open=mesh.Interior(0,0,[&](auto,auto,auto){++triangles;});
        assert(!open);
    }
    assert(triangles>=4);
    // Continue from the approach into a flat gallery. Leave the native soil
    // and the independent second chassis above it untouched.
    for(int i=-15;i<=15;++i)for(int j=-15;j<=15;++j)
        r->Bore({key.x+i,key.y+j},top-4,top-1,top,3);
    VehicleLab::AtcSoilDrive approach(VehicleLab::AtcSoilSetup{});
    approach.SetRoadPlane(top-4,0,0,0,0);
    VehicleLab::AtcSoilMotion m{p.x,p.y};
    approach.Resolve(m,0,0,0,1./120.);
    r->drive.ContinueFrom(approach,0);
    const auto initial=r->patch.Edits().size();
    for(int j=0;j<120;++j)r->drive.Resolve(m,0,0,0,1./120.);
    assert(r->patch.Edits().size()==initial);
    assert(std::abs(r->drive.BodyWorldHeight()-(top-4))<.1);
    VehicleLab::AtcSoilMotion other{p.x,p.y};
    r->TrikeDrive().Resolve(other,0,0,0,1./120.);
    assert(r->TrikeDrive().BodyWorldHeight()>top-1);
    std::cout<<"separate chassis above and below OK"<<std::endl;
    std::cout<<"bucket, two levels, mesh OK ("<<triangles<<" triangles)"<<std::endl;
}
