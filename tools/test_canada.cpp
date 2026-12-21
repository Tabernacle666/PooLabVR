// g++ -std=c++20 -O2 tools/test_canada.cpp src/app/VehicleEngineDsp.cpp -o tour && ./tour <earth directory>
#include "../src/app/RouteServices.h"
#include "../src/app/HandlingYardMesh.h"
#include "../src/app/VehicleEngineDsp.h"
#include "../src/app/VehicleFourTraxDynamics.h"
#include "../src/app/VehicleBikeDynamics.h"
#include "../src/app/MunicipalDynamics.h"
#include <cassert>
#include <iostream>
using namespace OASIS;
using namespace OASIS::VehicleLab;
int main(int argc,char** argv){
    assert(argc==2);
    ActiveEarthAtlas=std::make_unique<EarthAtlas>(argv[1]);
    const auto& path=Canada::Spine();
    PlanetSurface surface{{{0,-Planet::Radius,0}}};
    double grade=0.,bridges=0.;
    for(size_t i=1;i<path.size();++i){
        const auto& a=path[i-1];const auto& b=path[i];
        assert(Canada::At(b.p).Paved()&&Canada::At((a.p+b.p)*.5).Paved());
        const double dx=b.station-a.station;
        grade=std::max(grade,std::abs((b.height-a.height)/dx));
        if(Canada::At((a.p+b.p)*.5).bridge)bridges+=dx;
    }
    std::cout<<path.back().station<<" m, bridge spans "<<bridges<<" m, max grade "<<grade<<std::endl;
    assert(path.back().station>4700000.&&bridges>1000.&&grade<.061);
    auto east=EarthGeo::LongitudeEast(-123.202);
    const auto dock=Canada::Dock();
    assert(!Canada::At(dock-east).Paved());
    assert(Canada::At(Yard::Centre()).parking);
    for(double west:{68.,92.,100.,112.,123.}){
        auto p=EarthGeo::Direction(Canada::Latitude(west),-west)*Planet::Radius;
        const auto c=Canada::At(p);
        assert(c.Paved());
        const auto up=surface.body.Up(p+surface.body.center);
        const auto n=EarthGeo::LongitudeEast(-west);
        const auto side=WorldPoint{n.y*up.z-n.z*up.y,n.z*up.x-n.x*up.z,n.x*up.y-n.y*up.x};
        assert(Canada::At(p+side*55.).Verge());
        assert(c.Habitat()==(west==100.?Canada::Zone::Prairie:west==112.?Canada::Zone::Muskeg:
                             west==123.?Canada::Zone::Giant:Canada::Zone::Forest));
        int paint=0;
        Yard::Highway({},p+side*40.,p-side*40.+n*12.,p-side*40.-n*12.,
            [&](WorldPoint,WorldPoint,WorldPoint,float color){if(color==24.f)++paint;});
        assert(paint);
    }
    EarthSoilAdmission earth(*ActiveEarthAtlas,surface);earth.OpenYard();
    using Mat=Matter::FieldMaterial;
    const auto material=[](WorldPoint p){return EarthMatter::RecipeAt(p,*ActiveEarthAtlas);};
    const auto checkGround=[&](WorldPoint p,Mat expected,double loose){
        const auto world=p+surface.body.center;
        const auto r=earth.AcquireGround(world);
        assert(r);
        const auto k=r->patch.Key(r->Local(world));
        assert(r->patch.FieldAt(k)==expected);
        assert(std::abs(r->patch.Read(k).looseM-loose)<.001);
        assert(r->Cover(k)==Matter::FieldKind(expected));
    };
    Canada::Roadside services;
    services.Update(Yard::Centre(),false,false,false);
    assert(!services.boat&&!services.machine&&!services.blower);
    for(double z:{80.,125.}){
        const auto p=Yard::Point(0.,z);
        assert(EarthTerrainClass(p)==26.f&&Matter::IslandMud(material(p)));
        checkGround(p,material(p),0.);
    }
    int winter=0,depots=0;
    for(const auto& l:Canada::Laybys()){
        assert(Canada::At(l.Stand()).layby==&l);
        const auto eye=[&](double x){
            auto p=l.Point(x,18.);
            return Canada::UnitVector(p)*(Planet::Radius+Canada::At(p).height+1.7);
        };
        const auto observe=[&](double x){services.Update(eye(x),true,false,false);};
        services.Update(eye(0.)+Canada::UnitVector(l.p)*105.,true,false,false);
        assert(!services.machine&&!services.blower);
        observe(-101.);
        assert(!services.machine&&!services.blower);
        observe(-99.);
        assert((l.winter?services.blower:services.machine)==&l);
        observe(110.);
        assert((l.winter?services.blower:services.machine)==&l);
        services.Update(eye(180.),true,true,true);
        assert((l.winter?services.blower:services.machine)==&l);
        observe(180.);
        assert(!services.machine&&!services.blower);
        if(l.winter){
            assert(material(l.Stand())==Mat::Road&&material(l.Point(0.,50.))==Mat::PlanetSnow);
            if(!winter++){
                checkGround(l.Stand(),Mat::Road,0.);
                checkGround(l.Point(0.,50.),Mat::PlanetSnow,.60);
            }
        }else{
            assert(material(l.Stand())==Mat::Bedrock);
            assert(material(l.Point(-12.,45.))==Mat::DepotGravel&&material(l.Point(12.,45.))==Mat::DepotSand);
            if(!depots++){
                checkGround(l.Stand(),Mat::Bedrock,0.);
                checkGround(l.Point(-12.,45.),Mat::DepotGravel,2.50);
                checkGround(l.Point(12.,45.),Mat::DepotSand,2.50);
            }
        }
        bool colored=false;
        Yard::Highway({},l.Point(-15.,10.),l.Point(15.,10.),l.Point(15.,65.),
            [&](WorldPoint,WorldPoint,WorldPoint,float color){colored|=color==(l.winter?23.f:14.f);});
        assert(colored);
    }
    std::cout<<winter<<" snow stops, "<<depots<<" aggregate depots"<<std::endl;
    assert(winter&&depots);
    bool inland=false;
    for(const auto& k:path)if(k.water&&k.station>100000.&&k.station<path.back().station-100000.){
        auto b=Canada::WaterNear(Canada::UnitVector(k.p)*(Planet::Radius+k.height+1.7));
        if(b){assert(Canada::Fits(*b)&&(b->p-k.p).Length()<=100.);inland=true;break;}
    }
    assert(inland);
    for(int approach:{112,150,500,2000}){
        services={};
        for(int i=approach;i>=0;i-=2){
            const auto p=dock+east*i;
            services.Update(p,services.boat&&Canada::Roadside::Close(p,services.boat->p,45.),false,false);
        }
        assert(services.boat&&Canada::Fits(*services.boat)&&(services.boat->p-dock).Length()<1.6);
    }
    TouringTyre tyre;
    auto at=surface.body.center+Yard::Point(-18.,-38.);
    auto region=earth.Acquire(*surface.RadialContact(at));
    assert(region&&region->Cover(region->patch.Key(region->Local(at)))==9);
    for(int i=0;i<144;++i){
        const auto offset=i/18.;
        tyre.Step(&earth,at+Yard::North()*offset,Yard::North(),3000.,.175,.288,4.,4.,offset/.288,0,1./72.);
        earth.Tick(1./72.);earth.SnapshotChanges();
    }
    unsigned tracks=0;
    for(auto& [_,l]:region->Leaves())if(l->print)for(auto m:*l->print)tracks+=bool(m.code);
    std::cout<<"parking tire cells "<<tracks<<", leaves "<<region->Leaves().size()<<std::endl;
    assert(tracks>100);
    auto count=[](auto r){
        size_t n=0;
        for(auto& [k,l]:r->Leaves())if(l->print)for(auto m:*l->print)n+=bool(m.code);
        return n;
    };
    const auto run=[&](auto& machine,auto step,const char* name){
        size_t before=count(region);
        const double start=machine.z;
        for(int i=0;i<240;++i){
            step(i);earth.Tick(1./120.);earth.SnapshotChanges();
        }
        std::cout<<name<<" travel "<<machine.z-start<<" m, marks "<<count(region)-before<<std::endl;
        assert(machine.z>start+.5&&count(region)>before);
    };
    AtcDynamics red;red.soilDrive=&region->TrikeDrive();red.SetEngine(true);red.x=58;red.z=26;
    FourTraxDynamics trx;trx.ChangeSoil(&region->drive,0.);trx.SetEngine(true);trx.x=64;trx.z=26;
    run(red,[&](int){red.Step({0.,.65,0.,0.,AtcGear::First},0,128,0,128);},"ATC");
    run(trx,[&](int){trx.Step({0.,.65,0.,0.,AtcGear::First},0,128,0,128);},"TRX");
    MunicipalDynamics tractor;tractor.height=region->soil.Height({tractor.x,tractor.z});
    run(tractor,[&](int){tractor.Step(*region,{.ry=-.5,.forward=1.},1./120.);},"Municipal");
    BikeDynamics xl;xl.SetEngine(true);xl.x=52.;xl.z=26.;
    TouringTyre moto;double spin=0.;
    run(xl,[&](int i){
        spin+=xl.Step({0.,.45,std::max(0.,1.-i/125.),0.,0.,Gear::First},0,128,0,128);
        moto.Step(&earth,region->Position({xl.x,xl.z-.7025},0.),region->north,1150.,.13,.323,
                  xl.speed,xl.wheel*.323,spin,1,1./120.);
    },"XL");
    // Evict one ordinary road chart, cross back and verify its rubber history.
    at=surface.body.center+EarthGeo::Direction(Canada::Latitude(100.),-100.)*Planet::Radius;
    tyre.Step(&earth,at,east,3000.,.175,.288,4.,4.,0.,0,1./72.);
    earth.Tick(1./72.);earth.SnapshotChanges();
    assert(tyre.region);
    auto n=count(tyre.region);assert(n);
    tyre.region.reset();earth.Update(surface.body.center+Yard::Centre());
    assert(count(earth.AcquireGround(at))==n);
    for(bool bus:{false,true}){
        CanadaDrive d;d.bus=bus;
        for(int i=0;i<1800;++i)d.Step(1./120.,0.,1.,0.,false,0.);
        std::cout<<"bus="<<bus<<" speed "<<d.speed<<std::endl;
        assert(d.speed>7.);
        for(int i=0;i<1200;++i)d.Step(1./120.,0.,0.,1.,false,0.);
        assert(d.speed<-1.);
    }
    for(auto kind:{EngineModel::Rotax657,EngineModel::FordDiesel66,EngineModel::Civic1500,EngineModel::XL500R,
        EngineModel::BigRed250,EngineModel::FourTrax300,EngineModel::GX390,EngineModel::Turbo3900}){
        VehicleEngineDsp dsp(EngineProfile(kind));std::array<float,4096> wave{};
        EngineTelemetry t{2400,.7f,.7f};t.jetWet=.9f;dsp.Render(wave,t);
        double sum=0.;for(float v:wave){assert(std::isfinite(v));sum+=v*v;}
        assert(sum>.0001);
    }
    SpxDynamics boat;
    const auto start=services.boat->p;
    const auto water=SeaBed(start);
    assert(water.depth>1.);
    boat.y=water.bed+water.depth-.21;boat.yaw=-.5*std::numbers::pi;
    auto read=[&](double x,double){return SeaBed(start+east*x);};
    for(int i=0;i<120*6000&&read(boat.x,0.).depth>0.;++i)boat.Step(read,true,{0.,0.,1.});
    std::cout<<"strait "<<-boat.x<<" m, speed "<<boat.Speed()<<std::endl;
    assert(-boat.x>40000.&&-boat.x<70000.&&Canada::At(start+east*boat.x).island);
    for(int i=0;i<1200;++i)boat.Step(read,true,{0.,0.,1.});
    std::cout<<"beached speed "<<boat.Speed()<<" pump "<<boat.pump<<std::endl;
    assert(boat.Speed()<.1&&boat.thrust==0.);
}
