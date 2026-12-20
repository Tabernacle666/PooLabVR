// g++ -std=c++20 -O2 tools/test_urban_pavement.cpp -o urban && ./urban <unpacked earth>
#include "../src/app/MunicipalDynamics.h"
#include <cassert>
#include <iostream>
using namespace OASIS;
using namespace OASIS::VehicleLab;
using F=Matter::FieldMaterial;
using R=EarthSoilAdmission::Region;
using K=Matter::SoilCellKey;
static bool closeEnough(double a,double b){return std::abs(a-b)<1.e-7;}

static void Geometry(const Planet& body){
    using P=WorldPoint;
    const auto area=[](P a,P b,P c){return ((b.x-a.x)*(c.z-a.z)-(b.z-a.z)*(c.x-a.x))*.5;};
    auto check=[&](P a,P b,P c){
        double sum=0.;
        const auto inspect=[&](P x,P y,P z,Pavement::Bed bed){
            const auto q=(x+y+z)*(1./3.);
            assert(Pavement::At(q,body)==bed);
            assert(closeEnough(q.y,ReceptionGrid::UrbanWalkLift(q,body)));
            sum+=area(x,y,z);
        };
        if(!Pavement::Partition(body,a,b,c,inspect))inspect(a,b,c,Pavement::Bed::Native);
        assert(closeEnough(area(a,b,c),sum));
    };
    for(double x=-322.;x<720;x+=50)for(double z=-326.;z<720;z+=50){
        P a{x,0,z},b{x+50,0,z},c{x+50,0,z+50},d{x,0,z+50};
        check(a,b,c);check(a,c,d);
    }
}
static void Layers(R& r,K k,F kind,double thickness){
    auto& p=r.patch;
    assert(p.FieldAt(k)==kind);
    assert(p.SurfaceKind(k)==9);
    auto start=p.EditedVolumeDelta();
    assert(p.Extract(k,1.).thicknessM==0.);
    assert(p.Excavate(k,1.,p.CutPressure(k)*.5).thicknessM==0.);
    assert(!p.HasEditedColumn(k));
    auto bite=p.Excavate(k,.02,4.e6);
    assert(closeEnough(bite.thicknessM,.02)&&p.SurfaceKind(k)==9);
    assert(closeEnough(p.SurfaceRelief(k),-.02));
    auto second=p.Excavate(k,1.,4.e6);
    assert(closeEnough(second.thicknessM,thickness-.02));
    assert(p.SurfaceKind(k)==6&&p.PackedGravel(p.Read(k)));
    assert(closeEnough(p.SurfaceRelief(k),-thickness));
    assert(closeEnough(p.EditedVolumeDelta()-start,-thickness*.01));
    auto base=p.Excavate(k,1.,4.e6);
    assert(closeEnough(base.thicknessM,p.Foundation)&&p.SurfaceKind(k)==10);
    assert(closeEnough(p.SurfaceRelief(k),-thickness-p.Foundation));
    assert(p.Excavate(k,1.,4.e6).thicknessM==0.);
    p.Deposit(k,bite);p.Deposit(k,second);p.Deposit(k,base);
    assert(closeEnough(start,p.EditedVolumeDelta()));
    assert(p.SurfaceKind(k)==6); // fill does not spontaneously re-pave
}
static void Cadence(PlanetSurface surface){
    EarthSoilAdmission earth(*ActiveEarthAtlas,surface);
    auto point=surface.body.center+EarthGeo::Direction(-3.,-60.)*Planet::Radius;
    auto r=earth.Acquire(point);
    assert(r&&!r->patch.IslandTrace()&&!r->patch.WheelSettlement());
    const auto k=r->patch.Key(r->Local(point));
    for(int i=0;i<72;++i){
        r->patch.Deposit(k,{.001,Matter::BedHistory(Matter::Bed::Sand)});
        earth.Tick(1./72.);
        auto changes=earth.SnapshotChanges();
        if(!i)assert(!changes.empty());
    }
    auto stats=earth.TakeTraceStats();
    assert(stats.sampledFrames==24);
    assert(r->patch.PendingSurface());
    earth.Tick(1./72.);earth.SnapshotChanges();
    assert(!r->patch.PendingSurface());
    assert(earth.TakeTraceStats().sampledFrames==1);
}
int main(int argc,char** argv){
    assert(argc==2);
    FirstPlanetReception=true;
    ActiveEarthAtlas=std::make_unique<EarthAtlas>(argv[1]);
    PlanetSurface surface{{{0,-Planet::Radius,160.}}};
    Geometry(surface.body);
    Cadence(surface);
    EarthSoilAdmission earth(*ActiveEarthAtlas,surface);
    auto at=[&](double x,double z){return surface.RadialContact({x,0.,z}).value();};
    auto r=earth.Acquire(at(0.,10.));assert(r);
    auto key=[&](double x,double z){return r->patch.Key(r->Local(at(x,z)));};
    auto& patch=r->patch;
    assert(patch.FieldAt(key(6.1,10.))==F::Gravel);
    assert(patch.FieldAt(key(6.8,10.))==F::Dry);
    assert(patch.FieldAt(key(7.8,10.))==F::Grass);
    Layers(*r,key(4.1,10.),F::Concrete,.16);
    Layers(*r,key(5.,10.),F::Concrete,.16);
    Layers(*r,key(1.,10.),F::Asphalt,.06);
    const auto pile=key(2.,12.);
    patch.Deposit(pile,{.6,Matter::BedHistory(Matter::Bed::Sand)});
    const double initial=patch.EditedVolumeDelta();
    earth.Tick(1./72.);assert(!earth.SnapshotChanges().empty());
    for(int i=0;i<100;++i){earth.Tick(1./72.);earth.SnapshotChanges();}
    assert(patch.Read(pile).thicknessM<.6);
    assert(closeEnough(initial,patch.EditedVolumeDelta()));
    // The crossing and the stockpile are in adjacent charts.
    auto right=r;
    auto left=earth.Acquire(at(-.3,1.));r=left;
    assert(left!=right);
    const auto edge=key(1.,7.96);
    assert(left->patch.InMatterDomain(edge));
    left->patch.Deposit(edge,{.65,Matter::BedHistory(Matter::Bed::Sand)});
    for(int i=0;i<100;++i){earth.Tick(1./72.);earth.SnapshotChanges();}
    assert(right->patch.EditedVolumeDelta()>initial);
    const double beforeDig=initial+.65*.01;
    assert(closeEnough(left->patch.EditedVolumeDelta()+right->patch.EditedVolumeDelta(),beforeDig));
    MunicipalDynamics d;
    const auto pos=r->Local(at(0.,6.));
    d.x=pos.x;d.z=pos.y;
    d.yaw=std::atan2(r->east.z,r->north.z);
    d.height=r->soil.Height(pos);
    auto simulate=[&](MunicipalCommand command,int steps){
        for(int i=0;i<steps;++i){
            d.Step(*r,command,1./120.,&earth);
            earth.Tick(1./120.);
            earth.SnapshotChanges();
        }
    };
    simulate({},30);
    d.Buttons({.seat=true});
    simulate({},230);
    assert(d.supported[0]&&d.supported[1]&&d.seat==1.);
    simulate({.ly=-1,.ry=1},610);
    std::cout<<"rear bucket "<<d.rear.volume<<" m3, teeth "<<d.Teeth().h<<" m"<<std::endl;
    assert(d.rear.volume>0.);
    auto cuts=[](const R& region){
        size_t n=0;
        for(const auto& [k,c]:region.patch.Edits())
            if(c.pavementCutM>=.06&&region.patch.FieldAt(k)==F::Asphalt)++n;
        return n;
    };
    std::cout<<"breached cells "<<cuts(*left)<<" / "<<cuts(*right)<<std::endl;
    assert(cuts(*left)>1);
    simulate({.lx=.7,.ry=-1},310);
    simulate({.rx=1},200);
    simulate({},240);
    assert(d.rear.volume<1.e-8);
    const auto volume=[](const R& region){return region.patch.EditedVolumeDelta()+region.mobility.MobileVolume();};
    assert(closeEnough(volume(*left)+volume(*right),beforeDig));
    const auto count=cuts(*left);
    left.reset();right.reset();r.reset();
    earth.Admit(at(410,410));earth.SnapshotChanges();
    assert(cuts(*earth.Acquire(at(-.3,1.)))==count);
    std::cout<<"Urban pavement OK\n";
}
