#include "EarthArrival.h"
#include "EarthFlight.h"
#include "EarthSoilMesh.h"
#include "VehicleFourTraxDynamics.h"
#include "VehicleInteraction.h"
#include <cassert>
#include <iostream>

using namespace OASIS;
using namespace OASIS::VehicleLab;

int main(int argc,char** argv){
    assert(argc==2);
    ActiveEarthAtlas=std::make_unique<EarthAtlas>(argv[1]);
    const auto& atlas=*ActiveEarthAtlas;
    PlanetSurface surface{};
    auto& body=surface.body;
    body.center={510.,-Planet::Radius+17.,-355.};
    EarthSoilAdmission soil(atlas,surface);
    EarthFlight flight(1.52);
    VehicleInteraction seat;
    flight.SetHalfAngle(std::numbers::pi/4);
    const auto ground=[&](WorldPoint p){return body.Altitude(surface.RadialContact(p).value());};
    const auto land=[&](double lat,double lon,int hz,bool woods=false){
        const auto up=EarthGeo::Direction(lat,lon);
        const auto east=EarthGeo::LongitudeEast(lon);
        const auto north=WorldPoint{east.y*up.z-east.z*up.y,east.z*up.x-east.x*up.z,east.x*up.y-east.y*up.x};
        const auto target=body.center+up*Planet::Radius;
        const double dt=1./hz;
        auto p=flight.AfterTravel(body,body.Surface(target,flight.Fit()+1.),flight.Fit()+1.,dt);
        EarthFlight::Hands hands{{{{-.2,0,.5},0.,true},{{.2,0,.5},0.,true}}};
        auto move=[&]{p=flight.Manipulate(body,p,east,north,hands,dt,ground);};
        move();
        for(auto& h:hands)h.pressure=1.;
        move();
        assert(!flight.WantsLanding(body.Altitude(p)-ground(p)));
        for(auto& h:hands)h.position.z-=.16;
        move();
        assert(flight.WantsLanding(body.Altitude(p)-ground(p)));
        assert(std::abs(body.Altitude(p)-ground(p)-EarthFlight::ArrivalHeight)<1.e-5);
        auto clear=[&](WorldPoint q,double radius){return !woods||(body.Surface(q)-target).Length()>radius+1.;};
        const auto plan=EarthArrival::Plan(body,atlas,p,north,ground,clear);
        assert(plan&&plan->vehicle==ArrivalVehicle::FourTrax);
        assert(clear(plan->site,.55)&&clear(plan->parking,1.35));
        assert(!atlas.At(plan->site-body.center).Water()&&!atlas.At(plan->parking-body.center).Water());
        assert(woods||(body.Surface(plan->site)-target).Length()<1.e-5);
        assert(std::abs(EarthGeo::Dot(body.Up(plan->parking),plan->right))<1.e-7);
        assert(soil.Admit(plan->site));
        seat.StartParked();
        flight.BeginLanding(body,p,plan->site);
        for(int i=0;i<3*hz;++i){
            assert(flight.Landing()&&seat.Running()&&!seat.Occupied());
            const double before=body.Altitude(p);
            p=flight.Descend(body,dt);
            assert(body.Altitude(p)<=before+1.e-7);
            if(i<hz)assert(flight.Pitch()==EarthFlight::Nadir);
        }
        assert(!flight.Active()&&flight.Pitch()==0.&&!flight.Returning());
        assert((p-plan->site-body.Up(plan->site)*1.52).Length()<1.e-6);
        assert((p-plan->parking-body.Up(plan->parking)*1.38).Length()+.34<VehicleInteraction::ApproachMeters);
        seat.Update(true,true,1,1,false,1);assert(!seat.Occupied());
        seat.Update(true,true,0,0,false,2);
        seat.Update(true,true,.2f,0,false,3);
        seat.Update(true,true,0,0,false,4);assert(seat.Running()&&!seat.Occupied());
        seat.Update(true,true,0,0,false,5);
        seat.Update(true,true,1,0,false,6);assert(seat.Running()&&seat.Seated());
        seat.ResetSeat();
        return plan->parking;
    };
    // Select one actual location from each atlas biome. Include a mountain
    // and a shoreline where the middle of the ATV and its tires can disagree.
    std::array<bool,17> visited{};
    for(int lat=-89;lat<=89;++lat)for(int lon=-180;lon<180;++lon){
        const auto rel=EarthGeo::Direction(lat+.23,lon+.37)*Planet::Radius;
        const auto id=atlas.At(rel).biome;
        if(id>=visited.size()||visited[id])continue;
        if(atlas.At(rel).Water()){
            const auto plan=EarthArrival::Plan(body,atlas,body.center+rel,EarthGeo::LongitudeEast(lon+.37),
                ground,[](WorldPoint,double){return true;});
            assert(!plan||(!atlas.At(plan->site-body.center).Water()&&!atlas.At(plan->parking-body.center).Water()));
            visited[id]=true;
            continue;
        }
        const auto parked=land(lat+.23,lon+.37,72);
        assert(atlas.At(parked-body.center).biome==id);
        visited[id]=true;
    }
    for(bool landed:visited)assert(landed);
    land(27.988,86.925,72);
    double sea=-91.62,shore=sea+.027;
    auto ocean=[&](double lon){return atlas.At(EarthGeo::Direction(0,lon)*Planet::Radius).Water();};
    assert(ocean(sea)&&!ocean(shore));
    for(int i=0;i<24;++i){
        const auto mid=(sea+shore)*.5;
        if(ocean(mid))sea=mid;else shore=mid;
    }
    for(auto lon:{sea,shore}){
        const auto target=body.center+EarthGeo::Direction(0,lon)*Planet::Radius;
        const auto plan=EarthArrival::Plan(body,atlas,target,EarthGeo::LongitudeEast(lon),ground,
                                         [](WorldPoint,double){return true;});
        assert(plan&&!atlas.At(plan->parking-body.center).Water()&&!atlas.At(plan->site-body.center).Water());
        assert((plan->parking-plan->site).Length()<1.4);
    }
    land(45.5,-73.6,72);
    land(-3.,-63.,90,true);
    land(90.,0.,120);
    // Beyond the coast search, no submerged landing. Exercise the wet
    // tyres separately by driving into water without using the flight path.
    const auto wet=body.center+EarthGeo::Direction(0.,-140.)*Planet::Radius;
    assert(!EarthArrival::Plan(body,atlas,wet,EarthGeo::LongitudeEast(-140.),ground,
                             [](WorldPoint,double){return true;}));
    auto region=soil.Acquire(wet);
    assert(region);
    auto& drive=region->drive;
    const auto pos=region->Local(wet);
    const auto key=region->patch.Key(pos);
    assert(region->patch.FieldAt(key)==Matter::FieldMaterial::PlanetMud);
    assert(std::abs(region->patch.Read(key).thicknessM-.12)<1.e-6);
    const auto openSea=atlas.At(wet-body.center);
    assert(openSea.Marine()&&openSea.Depth()>1000.f);
    assert(std::abs(region->patch.WaterDepth(key)-atlas.At(region->Radial(
        {2.*(key.x/20)+1.,2.*(key.y/20)+1.})).Depth())<1.e-6);
    assert(std::abs(body.Altitude(*soil.Floor(wet))+openSea.Depth())<1.);
    assert(!soil.ContactLeaf(wet+body.Up(wet)*1.52,1200.));
    drive.setup=FourTraxSoilSetup();
    FourTraxDynamics d;d.soilDrive=&drive;d.x=pos.x;d.z=pos.y;d.speed=2.;d.SetEngine(true);
    unsigned tires=0,rings=0,sprays=0;
    for(int i=0;i<100;++i){
        d.Step({0.,.55,0.,0.,AtcGear::First},0.,64.,0.,64.);
        assert(std::isfinite(d.speed));
        unsigned loaded=0;
        for(auto w:drive.wetContacts)if(w.depth>.139)++loaded;
        tires=std::max(tires,loaded);
        soil.Tick(FourTraxDynamics::Tick);
        for(const auto& w:soil.Wakes())if(w.age==0.){rings+=w.effect==3;sprays+=w.effect==2;}
    }
    std::cout<<"17 biomes, coast, mountain, Montreal, woods, pole, ocean, wet tires="<<tires<<" ripples="<<rings<<" splashes="<<sprays<<std::endl;
    assert(tires==4&&rings>=4&&sprays>=4);
    // The submerged mud may now deform. Its surface remains covered.
    for(const auto& leaf:soil.SnapshotChanges())for(auto h:leaf->height)assert(std::isfinite(h));
    assert(region->patch.WaterDepth(key)>0.);
    soil.Tick(2.);assert(soil.Wakes().empty());
}
