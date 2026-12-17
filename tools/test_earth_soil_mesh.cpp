#include "../src/app/EarthSoilMesh.h"
#include "../src/app/EarthRoadMesh.h"
#include "../src/app/VehicleFourTraxDynamics.h"
#include <cassert>
#include <iostream>
int main(int argc,char** argv){
    using namespace OASIS;
    using namespace Matter;
    assert(argc==3);
    ActiveEarthAtlas=std::make_unique<EarthAtlas>(argv[1]);
    ActiveEarthRoadMask=std::make_unique<EarthRoadMask>(argv[2]);
    PlanetSurface s{{{0.,-Planet::Radius,0.}}};
    EarthSoilAdmission admission(*ActiveEarthAtlas,s);
    WorldPoint point{};bool found=false;
    for(double lat=45.49;lat<45.52&&!found;lat+=.0003)for(double lon=-73.61;lon< -73.57;lon+=.0003){
        const auto rel=EarthGeo::Direction(lat,lon)*Planet::Radius;
        if(!ActiveEarthAtlas->MontrealPark(rel)||!EarthMatter::Technical(rel,*ActiveEarthAtlas))continue;
        auto ground=s.RadialContact(s.body.center+rel);if(!ground)continue;
        auto* r=admission.Admit(*ground);if(!r)continue;
        auto p=r->Local(*ground);
        if(!r->Owns({p.x+1.,p.y})||!r->Owns({p.x-1.,p.y}))continue;
        if(std::abs(r->Ground({p.x+1.,p.y})-r->Ground({p.x-1.,p.y}))>.15){point=*ground;found=true;break;}
    }
    assert(found);
    auto r=admission.Acquire(point);
    auto local=r->Local(point);
    assert(std::abs(r->Ground(local)-s.body.Altitude(point))<1.e-5);
    r->drive.setup=VehicleLab::FourTraxSoilSetup();
    VehicleLab::AtcSoilMotion motion{local.x,local.y,0,0,0,0,0,0};
    r->drive.Resolve(motion,0.,0.,0.,.01);
    assert(r->drive.HasBodyPose());
    assert(std::abs(r->drive.BodyWorldHeight()-r->Ground(local))<2.);
    // Deposit actual snow into the same patch and request publication.
    SoilColumn snow{};snow.thicknessM=.3;snow.history.snowFraction=1.;
    r->patch.Deposit(r->patch.Key(local),snow);
    r->Tick(0.);r->Snapshot();
    assert(!r->Leaves().empty());
    size_t rendered=0;double highestDelta=0.;
    for(const auto& [k,l]:r->Leaves()){
        EarthSoilCut cut(l);
        cut.Detail([&](WorldPoint a,WorldPoint b,WorldPoint c,unsigned kind){
            ++rendered;
            const auto p=r->Local(a);
            highestDelta=std::max(highestDelta,s.body.Altitude(a)-r->Ground(p));
        });
    }
    assert(rendered&&highestDelta>.01);
    assert(ActiveEarthRoadMask->HasVectors()&&ActiveEarthRoadMask->VectorCount()>100000);
    size_t roadTriangles=0,markings=0;
    const auto spawn=s.body.center+EarthGeo::Direction(45.51,-73.65)*Planet::Radius;
    s.LocalTriangles(spawn,150.,[&](WorldPoint a,WorldPoint b,WorldPoint c){
        MontrealRoadTriangles(s.body,a,b,c,[&](WorldPoint x,WorldPoint y,WorldPoint z,float material){
            ++roadTriangles;if(material>23.)++markings;
            assert(material>=23.&&material<=25.);
            assert(std::abs(x.y)<300.&&std::abs(y.y)<300.&&std::abs(z.y)<300.);
        });
    });
    assert(roadTriangles&&markings);
    std::cout<<"roads "<<ActiveEarthRoadMask->VectorCount()<<", local ribbons "<<roadTriangles<<", marks "<<markings<<"\n";
    std::cout<<"Mont Royal exact native slope, real tyre support, deposited columns and 10cm mesh triangles: "<<rendered<<"\n";
}
