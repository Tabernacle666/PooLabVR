// g++ -std=c++20 -O2 tools/test_berco48.cpp src/app/VehicleEngineDsp.cpp -o berco48 && ./berco48 <atlas>
#include "../src/app/Berco48.h"
#include "../src/app/HandlingShovel.h"
#include "../src/app/VehicleFourTraxDynamics.h"
#include "../src/app/VehicleEngineDsp.h"
#include <cassert>
#include <iostream>
using namespace OASIS;
using namespace OASIS::Matter;
using namespace OASIS::VehicleLab;
constexpr double dt=BercoMotor::dt;
static double rms(float throttle){
    VehicleEngineDsp dsp(EngineProfile(EngineModel::GX390));
    double power=0.;
    float block[480];
    for(int i=0;i<130;++i){
        dsp.Render(block,{2200,throttle,throttle,.83f,false,880,0});
        if(i>=30)for(float v:block){assert(std::isfinite(v)&&std::abs(v)<.8f);power+=v*v;}
    }
    return std::sqrt(power/48000.);
}
static void soundEvents(){
    auto difference=[](EngineModel model,EngineTelemetry a,EngineTelemetry b){
        VehicleEngineDsp left(EngineProfile(model)),right(EngineProfile(model));
        const EngineTelemetry base{1500,.15f,.14f,.83f,false,600,0,model==EngineModel::GX390?-1:1};
        float x[400],y[400];
        for(int i=0;i<30;++i){left.Render(x,base);right.Render(y,base);}
        double sum=0.;
        for(int i=0;i<10;++i){
            left.Render(x,a);right.Render(y,b);
            for(int j=0;j<400;++j)sum+=std::abs(x[j]-y[j]);
        }
        return sum/4000.;
    };
    EngineTelemetry a{1500,.15f,.14f,.83f,false,600,0,1},b=a;
    assert(difference(EngineModel::FourTrax300,a,b)==0.);
    b.gear=3;
    assert(difference(EngineModel::FourTrax300,a,b)>.001);
    a.gear=b.gear=-1;
    b.stoneSerial=1;
    assert(difference(EngineModel::GX390,a,b)>.001);
    for(auto drive:{&EngineTelemetry::swivel,&EngineTelemetry::deflector,&EngineTelemetry::hoist}){
        b=a;b.*drive=1.f;
        assert(difference(EngineModel::GX390,a,b)>.001);
        a.*drive=-1.f;
        assert(difference(EngineModel::GX390,a,b)>.001);
        a.*drive=0.f;
    }
}
static void governor(){
    const double light=rms(.10f),heavy=rms(.99f);
    std::cout<<"2200 rpm same fan, RMS "<<light<<" -> "<<heavy<<std::endl;
    assert(heavy>2.*light&&light>.001);
    BercoMotor g;
    double lastPeak=0.;
    for(int pass=0;pass<3;++pass){
        for(int i=0;i<900;++i)g.Step(0.,180.,33.);
        assert(g.misses>0&&std::abs(g.Rpm()-1400.)<100.);
        double peak=0.,rock=0.,lag=0.;
        for(int i=0;i<600;++i){
            g.Step(.135,180.,33.);
            peak=std::max(peak,g.Rpm());rock=std::max(rock,std::abs(g.rock));
            lag=std::max(lag,std::abs(g.crank-g.screw));
        }
        std::cout<<"peak "<<peak<<" rpm, stable "<<g.Rpm()<<", motion "<<rock<<", lag "<<lag<<std::endl;
        assert(peak>2200.&&peak<2350.&&peak!=lastPeak&&rock>.0003&&lag>.1);
        assert(std::abs(g.Rpm()-2200.)<20.);
        lastPeak=peak;
    }
}
static void saturation(){
    BercoMotor g;
    double freeRate=0.,packedRate=0.;
    for(int i=0;i<600;++i)freeRate=g.Step(1.,890.,43.);
    const double reach=g.Jet();
    for(int i=0;i<600;++i)packedRate=g.Step(1.,890.,43.,.12);
    std::cout<<"packed "<<g.Rpm()<<" rpm, flow "<<freeRate<<" -> "<<packedRate<<std::endl;
    assert(g.throttle>.95&&g.Rpm()>1850.&&g.Rpm()<1950.);
    assert(packedRate>0.&&packedRate<freeRate&&g.Jet()<reach);
    for(int i=0;i<600;++i)g.Step(.012,890.,43.);
    assert(std::abs(g.Rpm()-2200.)<25.);
}
static void singleRow(PlanetSurface surface){
    // Freeze passive slumping and flight so that only the cut can change
    // the row. Account for all material before the lip passes the cell.
    EarthSoilAdmission earth(*ActiveEarthAtlas,surface);
    earth.OpenYard();
    auto home=surface.RadialContact(surface.body.center+Yard::Point(0.,-38.));
    assert(home);
    auto r=earth.Acquire(*home);
    FourTraxDynamics q;FourTraxAutomatic driver;
    q.ChangeSoil(&r->drive,0.);
    q.x=64.;q.z=37.;
    Berco48 b;b.Attach();b.raised=false;
    SoilHistory snow{};snow.snowFraction=1.;
    for(int x=634;x<646;++x)r->patch.Deposit({x,410},{.48,snow});
    bool stopped=false,passed=false;
    for(int i=0;i<1100;++i){
        q.implementLoad=b.Step(&earth,r,{q.x,q.z,q.yaw,q.speed,q.lateralSpeed,q.yawRate},q.Drive());
        q.Step(driver.Select(q,{0.,i<155?0.:1.,i<155?1.:0.,i<155?1.:0.}),0,128,0,128);
        double remaining=0.;
        for(int x=634;x<646;++x)remaining+=r->patch.Read({x,410}).thicknessM*.01;
        assert(std::abs(remaining+b.held+r->mobility.AirVolume()-.0576)<1.e-7);
        if(remaining>.01&&remaining<.04&&std::abs(q.speed)<.01)stopped=true;
        const double lip=q.z+q.Drive().BodyOffset(q.yaw).y+.30+1.81*std::cos(b.angle)+.205*std::sin(b.angle);
        if(lip>41.15){
            std::cout<<"row residual "<<remaining*1000.<<" L"<<std::endl;
            assert(remaining<1.e-7);
            passed=true;break;
        }
    }
    assert(stopped&&passed);
}
static void seam(PlanetSurface surface){
    EarthSoilAdmission earth(*ActiveEarthAtlas,surface);
    const auto q=surface.RadialContact(surface.body.center+EarthGeo::Direction(-89.99,0.)*Planet::Radius);
    assert(q);
    auto a=earth.Acquire(*q);
    assert(a);
    Tangent2 u{32.,32.};
    while(a->Owns({u.x+.1,u.y}))u.x+=.1;
    auto to=surface.RadialContact(a->Position({u.x+2.,u.y},0.));
    assert(to);
    auto b=earth.Acquire(*to);
    assert(b&&b!=a);
    auto settle=[&](double volume){
        for(int i=0;i<240;++i){
            earth.Tick(1./72.);earth.SnapshotChanges();
            const double current=a->patch.EditedVolumeDelta()+b->patch.EditedVolumeDelta()+
                a->mobility.MobileVolume()+b->mobility.MobileVolume();
            assert(std::abs(current-volume)<1.e-7);
        }
    };
    SoilHistory h{};h.snowFraction=.62;h.forgivingMudFraction=.38;
    auto t=a->Position({u.x-1.,u.y},a->Ground(u)+1.);
    const bool launched=earth.Launch(t,a->east*6.+a->up*2.,.006,h);
    assert(launched);
    settle(.006);
    assert(std::abs(b->patch.EditedVolumeDelta()-.006)<1.e-7);
    const bool overlap=earth.Launch(a->Position({u.x-.05,u.y},a->Ground(u)+.01),a->up*(-1.),.003,h);
    assert(overlap);
    settle(.009);
    std::cout<<"seam "<<a->patch.EditedVolumeDelta()<<" + "<<b->patch.EditedVolumeDelta()<<" m3"<<std::endl;
    assert(a->patch.EditedVolumeDelta()>0.&&b->patch.EditedVolumeDelta()>.006);
}
static void driveStocks(PlanetSurface surface){
    for(double x:{-12.,12.,-36.,36.}){
        EarthSoilAdmission earth(*ActiveEarthAtlas,surface);
        earth.OpenYard();
        auto home=surface.RadialContact(surface.body.center+Yard::Point(0.,-38.));
        assert(home);
        auto r=earth.Acquire(*home);
        assert(r);
        FourTraxDynamics q;
        q.ChangeSoil(&r->drive,0.);
        q.x=64.+x;q.z=93.;
        Berco48 b;b.Attach();b.raised=false;
        const auto sum=[&]{return r->patch.EditedVolumeDelta()+r->mobility.MobileVolume()+b.held;};
        const auto initial=sum();
        FourTraxAutomatic driver;
        double drag=0.,flight=0.,peak=0.,low=1.e6,travel=0.,wheel=0.;
        int packed=0;
        for(int i=0;i<1100;++i){
            q.implementLoad=b.Step(&earth,r,{q.x,q.z,q.yaw,q.speed,q.lateralSpeed,q.yawRate},q.Drive());
            flight=std::max(flight,r->mobility.AirVolume());
            peak=std::max(peak,b.motor.Rpm());
            q.Step(driver.Select(q,{0.,i<155?0.:.95,i<155?1.:0.,i<155?1.:0.}),0,128,0,128);
            drag=std::max(drag,q.Drive().implementReactionN);
            if(i>800&&b.motor.load>15.){
                low=std::min(low,b.motor.Rpm());
                ++packed;travel+=q.speed*dt;wheel+=q.rearWheelDelta*q.radius;
            }
            earth.Tick(dt);earth.SnapshotChanges();
        }
        assert(std::abs(b.angle)<.16);
        std::cout<<"stock x="<<x<<" peak "<<peak<<" rpm, low "<<low<<", wheel "<<wheel<<", travel "<<travel<<", reaction "<<drag<<" N, z "<<q.z<<", lift "<<b.angle<<std::endl;
        b.Disconnect();
        assert(packed>60&&low>1750.&&low<2000.&&wheel>0.&&travel<1.);
        assert(q.z>94.&&q.z<99.&&drag>1000.&&flight>.001&&peak>2200.);
        assert(std::abs(sum()-initial)<1.e-6);
    }
}
static void mixedIntake(PlanetSurface surface){
    EarthSoilAdmission earth(*ActiveEarthAtlas,surface);
    earth.OpenYard();
    const auto home=surface.RadialContact(surface.body.center+Yard::Point(0.,-38.));
    auto r=earth.Acquire(*home);
    FourTraxDynamics q;
    q.ChangeSoil(&r->drive,0.);q.x=64.;q.z=37.;
    auto& bed=r->patch;
    Berco48 b;b.Attach();b.raised=false;
    const auto step=[&]{
        q.implementLoad=b.Step(&earth,r,{q.x,q.z,q.yaw,q.speed,q.lateralSpeed,q.yawRate},q.Drive());
        q.Step({0.,0.,1.,1.,AtcGear::Neutral},0,128,0,128);
        earth.Tick(dt);earth.SnapshotChanges();
    };
    for(int i=0;i<180;++i)step();
    const double initial=bed.EditedVolumeDelta();
    for(int x=634;x<646;++x)for(int z=389;z<393;++z){
        SoilColumn c{};c.thicknessM=c.coverM=.05;c.layered=c.rooted=true;
        c.cover=x<640?SoilCover::Grass:SoilCover::Moss;
        bed.PlaceStock({x,z},c);
        SoilHistory water{};water.waterFraction=1.;
        bed.Deposit({x,z},{.025,water});
    }
    const auto solid=bed.EditedVolumeDelta(),liquid=bed.WaterDeltaM3();
    assert(solid>initial&&liquid>0.);
    bool jet=false,splash=false;
    for(int i=0;i<720;++i){
        if(i==95)b.raised=true;
        step();
        earth.VisitSpray([&](auto,auto,const SoilHistory& h,double,double,unsigned,unsigned effect){
            if(h.waterFraction>.01&&h.grassFraction>.01&&h.mossFraction>.01){
                jet|=effect==0;splash|=effect==2;
            }
        });
    }
    std::cout<<"mixed turf / moss / water, jet "<<jet<<" impact "<<splash<<std::endl;
    assert(jet&&splash&&!b.stoneSerial&&!b.held);
    assert(std::abs(bed.EditedVolumeDelta()-solid)<1.e-7);
    assert(std::abs(bed.WaterDeltaM3()-liquid)<1.e-7);
}
static void waterAndMoss(PlanetSurface surface){
    EarthSoilAdmission earth(*ActiveEarthAtlas,surface);
    earth.OpenYard();
    auto home=surface.RadialContact(surface.body.center+Yard::Point(0.,-38.));
    auto r=earth.Acquire(*home);assert(r);
    auto& bed=r->patch;
    const auto start=bed.EditedVolumeDelta();
    auto total=[&]{return bed.EditedVolumeDelta()-start+bed.WaterDeltaM3()+r->mobility.MobileVolume();};
    const auto above=[&](Tangent2 p){return r->Position(p,r->soil.Height(p)+1.15);};
    SoilHistory water{},moss{};water.waterFraction=1.;moss.mossFraction=1.;
    const bool wet=earth.Project(above({55.,38.}),r->up*(-1.),water);
    const bool green=earth.Project(above({71.,38.}),r->up*(-1.),moss);
    assert(wet&&green);
    int waterSplash=0,mossSplash=0,rings=0;
    auto effects=[&]{
        earth.VisitSpray([&](auto,auto,const SoilHistory& h,double,double,unsigned,unsigned effect){
            if(effect==2&&h.waterFraction>.99)++waterSplash;
            if(effect==2&&h.mossFraction>.99)++mossSplash;
            if(effect==3)++rings;
        });
    };
    auto step=[&]{earth.Tick(dt);earth.SnapshotChanges();effects();};
    for(int i=0;i<420;++i)step();
    std::cout<<"guns: water "<<bed.WaterDeltaM3()*1000.<<" L moss "<<(bed.EditedVolumeDelta()-start)*1000.
             <<" L, moving "<<bed.WaterMoving()<<std::endl;
    assert(std::abs(total()-.064)<1.e-7&&std::abs(bed.WaterDeltaM3()-.032)<1.e-7);
    assert(waterSplash&&mossSplash&&bed.SurfaceKind({710,380})==2&&bed.WaterDepth({550,380})>0.);
    assert(!bed.WaterMoving());
    HandlingShovel shovel;
    shovel.Input(true,true,true,1);shovel.Input(true,false,false,100000001);
    assert(shovel.Use(earth,above({71.,38.}),r->up*(-1.)));
    assert(shovel.Contents().mossFraction>.99);
    const double load=shovel.Volume();
    assert(shovel.Use(earth,above({65.,37.}),r->north));
    assert(!shovel.Volume()&&r->mobility.AirVolume()>=load-1.e-10);
    double distance=0.;
    for(int i=0;i<360;++i){
        step();
        for(const auto& p:r->mobility.Parcels())distance=std::max(distance,p.p.y-37.);
    }
    assert(distance>3.&&std::abs(total()-.064)<1.e-7);
    std::cout<<"shovel "<<load*1000.<<" L flew "<<distance<<" m"<<std::endl;
    FourTraxDynamics q;q.ChangeSoil(&r->drive,0.);q.x=64.;q.z=64.;
    rings=0;
    auto park=[&]{q.Step({0.,0.,1.,1.,AtcGear::Neutral},0,128,0,128);step();};
    for(int i=0;i<180;++i)park();
    assert(rings>0);
    Berco48 b;b.Attach();b.raised=false;
    double air=0.;
    for(int i=0;i<360;++i){
        q.implementLoad=b.Step(&earth,r,{q.x,q.z,q.yaw,q.speed,q.lateralSpeed,q.yawRate},q.Drive());
        assert(!std::isfinite(q.implementLoad.advanceLimit));
        park();
        air=std::max(air,r->mobility.AirVolume());
        assert(std::abs(total()+b.held-.064)<1.e-6);
    }
    std::cout<<"basin air peak "<<air*1000.<<" L, rpm "<<b.motor.Rpm()<<std::endl;
    assert(air>.001&&!b.stoneSerial);
    b.Disconnect();
    for(int i=0;i<840;++i)step();
    assert(!bed.WaterMoving()&&std::abs(total()-.064)<1.e-6);
}
static void stonesAndDrives(){
    Berco48 b;b.Attach();
    b.Aim(-1.,1.,.1);assert(b.swivelDrive<0.&&b.deflectorDrive>0.);
    b.Aim(1.,-1.,.1);assert(b.swivelDrive>0.&&b.deflectorDrive<0.);
    b.Aim(1.,1.,5.);b.Aim(1.,1.,.1);assert(!b.swivelDrive&&!b.deflectorDrive);
    SoilHistory water{},moss{};water.waterFraction=1.;moss.mossFraction=1.;
    for(auto h:{water,moss,BedHistory(Bed::Fatal),BedHistory(Bed::Forgiving)})
        for(int i=0;i<1000;++i)b.Stones(h,.001);
    assert(!b.stoneSerial);
    for(int i=0;i<1000;++i)b.Stones(BedHistory(Bed::Dry),.001);
    const auto earth=b.stoneSerial;
    for(int i=0;i<1000;++i)b.Stones(BedHistory(Bed::Gravel),.001);
    std::cout<<"stone hits per m3 earth "<<earth<<" gravel "<<b.stoneSerial-earth<<std::endl;
    assert(earth>0&&earth<20&&b.stoneSerial>earth+100);
}
int main(int argc,char** argv){
    assert(argc==2);
    governor();saturation();
    ActiveEarthAtlas=std::make_unique<EarthAtlas>(argv[1]);
    PlanetSurface surface{{{0,-Planet::Radius,0}}};
    soundEvents();stonesAndDrives();waterAndMoss(surface);mixedIntake(surface);
    singleRow(surface);seam(surface);
    driveStocks(surface);
    EarthSoilAdmission earth(*ActiveEarthAtlas,surface);
    earth.OpenYard();
    auto home=surface.RadialContact(surface.body.center+Yard::Point(0.,-38.));
    assert(home);
    auto r=earth.Acquire(*home);assert(r);
    auto& bed=r->patch;
    Berco48 b;
    b.Attach();
    FourTraxDynamics q;
    q.ChangeSoil(&r->drive,0.);
    // Keep the two-material landing zone west of the municipal gravel pile.
    // The old jet landed on its edge and the impact spray included gravel.
    constexpr int centre=440;
    q.x=centre*bed.CellSize();q.z=37.;
    auto step=[&](double t){
        q.implementLoad=b.Step(&earth,r,{q.x,q.z,q.yaw,q.speed,q.lateralSpeed,q.yawRate},q.Drive());
        q.Step({0.,t,t==0.?1.:0.,t==0.?1.:0.,AtcGear::First},0,128,0,128);
        earth.Tick(dt);earth.SnapshotChanges();
    };
    for(int i=0;i<140;++i)step(0.);
    b.raised=false;
    for(int i=0;i<150;++i)step(0.);
    assert(!b.held&&r->mobility.AirVolume()==0.);
    SoilHistory snow{},mud{};
    snow.snowFraction=1.;mud.forgivingMudFraction=1.;
    // Two independent stocks meet at the centreline, mixed only by the auger.
    const int row=int((q.z+2.06)*10.);
    for(int x=centre-6;x<centre+6;++x)for(int z=row-2;z<row+3;++z)
        bed.Deposit({x,z},{.23,x<centre?snow:mud});
    const auto total=[&]{return bed.EditedVolumeDelta()+r->mobility.MobileVolume()+b.held;};
    const auto initial=total();
    double mixed=0.,minimum=1.,maximum=0.;
    int jet=0,clouds=0,landed=0;
    for(int i=0;i<900;++i){
        if(i==130)b.raised=true;
        step(0.);
        if(i%12==0)assert(std::abs(total()-initial)<1.e-7);
        earth.VisitSpray([&](WorldPoint point,WorldPoint,const SoilHistory& h,double,double,unsigned,bool mist){
            const auto at=r->Local(point);
            if(h.snowFraction>.02&&h.forgivingMudFraction>.02){
                assert(std::abs(h.snowFraction+h.forgivingMudFraction-1.)<1.e-7);
                if(mist){++clouds;if(at.x>centre*bed.CellSize()+1.5)++landed;}
                else ++jet;
            }
        });
    }
    for(const auto& [k,c]:bed.Edits()){
        if(k.x<centre+15||k.x>centre+260||k.y<385||k.y>620)continue;
        const auto& h=SoilPatch::ActiveHistory(c);
        if(h.forgivingMudFraction>0.&&h.snowFraction>0.){
            mixed+=c.thicknessM*.01;
            minimum=std::min(minimum,h.snowFraction);maximum=std::max(maximum,h.snowFraction);
        }
    }
    std::cout<<mixed*1000.<<" mixed litres deposited, snow "<<minimum<<".."<<maximum<<", jet/cloud/landing "<<jet<<"/"<<clouds<<"/"<<landed<<", error "<<total()-initial<<std::endl;
    assert(jet&&clouds&&landed&&mixed>.001&&std::abs(total()-initial)<1.e-7);
    assert(!b.held&&!r->mobility.MobileVolume());
    earth.VisitSpray([](auto...){assert(false);});
    b.Aim(-1.,1.,2.);
    assert(b.azimuth<0.&&b.elevation>45.*b.rad);
    b.Disconnect();
    assert(!b.attached);
}
