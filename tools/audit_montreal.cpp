// g++ -std=c++20 -O2 -Isrc/core -Isrc/app tools/audit_montreal.cpp -o mtl && ./mtl <earth>
#include "../src/app/EarthSoilAdmission.h"
#include <cstdio>
#include <cassert>
using namespace OASIS;
int main(int argc,char** argv){
    if(argc!=2)return 2;
    FirstPlanetReception=true;
    PlanetComposition=ReceptionComposition::Woods;
    ActiveEarthAtlas=std::make_unique<const EarthAtlas>(argv[1]);
    const Planet body{{-.156918,.582524271-Planet::Radius,160.481}};
    PlanetSurface terrain{body,5000.};
    const auto base=Pavement::Origin(body);
    const auto& ramp=MontrealExit::Exit(body);
    auto at=[&](WorldPoint q){
        return terrain.RadialContact(base+q).value();
    };
    using F=Matter::FieldMaterial;
    unsigned blocked=0,missing=0,fixtures=0;
    double closest=1.e9;
    for(const auto& o:UrbanServices::Layout()){
        using K=UrbanServices::Kind;
        if(o.kind!=K::Lamp&&o.kind!=K::Pole&&o.kind!=K::Hydrant)continue;
        const auto p=at({o.x,0.,o.z});
        ++fixtures;
        closest=std::min(closest,Canada::At(p-body.center).Distance()-Canada::halfWidth);
        if(Pavement::At(p,body)==Pavement::Bed::Asphalt)++blocked;
    }
    EarthSoilAdmission world(*ActiveEarthAtlas,terrain);
    if(!world.InstallPool())return 3;
    auto prev=at(ramp.Point(0.));
    const auto start=Canada::At(prev-body.center);
    double worst=0.,distance=0.;
    for(int i=0;i<=440;++i){
        const auto q=i<400?ramp.Point(i/400.):WorldPoint{0.,0.,double(i-400)};
        const auto p=at(q);
        if(i){
            const double d=(p-prev).Length();
            distance+=d;
            worst=std::max(worst,std::abs(body.Altitude(p)-body.Altitude(prev))/d);
        }
        if(Pavement::At(p,body)!=Pavement::Bed::Asphalt)++missing;
        if(i%10==0){
            auto r=world.Acquire(p);
            if(!r||r->patch.FieldAt(r->patch.Key(r->Local(p)))!=F::Asphalt)++missing;
        }
        prev=p;
    }
    const auto crossing=at({ReceptionGrid::Spacing,0.,-35.520});
    const double delta=body.Altitude(crossing)-Canada::At(crossing-body.center).height;
    printf("%u fixtures, %u obstructions, highway clearance %.3f m. Exit %.2f m + 40 m boulevard, missing %u, grade %.3f%%. Axis offset %.4f m, grade delta at former crossing %.4f m\n",
        fixtures,blocked,closest,distance-40.,missing,worst*100.,start.Distance(),delta);
    return blocked||missing||worst>.06||start.Distance()>.01||std::abs(delta)>.1||closest<0.;
}
