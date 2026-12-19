// Portable A/B at the two FourTrax reset positions. Arguments are the
// unpacked Earth atlas directory and montreal_roads.mask.
#include "../src/app/EarthSoilAdmission.h"
#include "../src/app/VehicleFourTraxDynamics.h"
#include <cassert>
#include <iostream>

using namespace OASIS;
using namespace VehicleLab;

struct Result {
    size_t versions{},passive{},contactWork{},transfers{};
    double distance{};
};
static Result Run(EarthGeo::Coord site,bool enabled){
    PlanetSurface surface{{{0,-Planet::Radius,0}}};
    EarthSoilAdmission admission(*ActiveEarthAtlas,surface,enabled);
    const auto up=EarthGeo::Direction(site.lat,site.lon);
    const auto right=EarthGeo::LongitudeEast(site.lon);
    const WorldPoint forward{right.y*up.z-right.z*up.y,right.z*up.x-right.x*up.z,right.x*up.y-right.y*up.x};
    const auto origin=surface.RadialContact(surface.body.center+up*Planet::Radius).value();
    auto r=admission.Acquire(origin);
    assert(r);
    const auto p=r->Local(origin);
    FourTraxDynamics d;
    d.ChangeSoil(&r->drive,0.);
    d.x=p.x;d.z=p.y;d.speed=.8;
    d.yaw=std::atan2(EarthGeo::Dot(forward,r->east),EarthGeo::Dot(forward,r->north));
    int ticks=0;
    Result result;
    for(int frame=0;frame<4*72;++frame){
        if(frame==2*72)r->mobility.ReleaseTreads();
        while(frame<2*72&&ticks<(frame+1)*120/72){
            d.Step({0.,.55,0.,0.,AtcGear::First},0.,64.,0.,64.);
            ++ticks;
        }
        admission.Tick(1./72.);
        if(frame<2*72)result.contactWork+=r->mobility.LastWork();
        const auto leaves=admission.SnapshotChanges();
        if(!frame)assert(!leaves.empty());
        result.versions+=leaves.size();
        assert(r->Owns({d.x,d.z}));
    }
    const auto stats=admission.TakeTraceStats();
    assert(result.versions==stats.publishedLeaves);
    result.passive=stats.passiveCells;
    result.transfers=stats.snowTransfers;
    result.distance=std::hypot(d.x-p.x,d.z-p.y);
    assert(std::abs(r->patch.EditedVolumeDelta()+r->mobility.MobileVolume())<1.e-8);
    return result;
}
int main(int argc,char** argv){
    assert(argc==3);
    ActiveEarthAtlas=std::make_unique<EarthAtlas>(argv[1]);
    ActiveEarthRoadMask=std::make_unique<EarthRoadMask>(argv[2]);
    for(auto site:{EarthGeo::Coord{24.,15.},EarthGeo::Coord{-85.,40.}}){
        const auto before=Run(site,false),after=Run(site,true);
        assert(after.versions>0&&after.versions<before.versions);
        if(site.lat<0.){
            assert(before.transfers>0&&after.transfers==0&&after.passive==0);
        }else{
            assert(before.contactWork==after.contactWork&&before.distance==after.distance);
            assert(after.passive<before.passive);
        }
        std::cout<<(site.lat<0.?"Antarctica":"Sahara")<<" leaf versions "<<before.versions<<" -> "<<after.versions
            <<", passive cells "<<before.passive<<" -> "<<after.passive
            <<", snow transfers "<<before.transfers<<" -> "<<after.transfers<<"\n";
    }
}
