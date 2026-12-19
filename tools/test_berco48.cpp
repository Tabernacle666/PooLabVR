// g++ -std=c++20 -O2 tools/test_berco48.cpp src/app/VehicleEngineDsp.cpp -o berco48 && ./berco48 <atlas>
#include "../src/app/Berco48.h"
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
int main(int argc,char** argv){
    assert(argc==2);
    governor();saturation();
    ActiveEarthAtlas=std::make_unique<EarthAtlas>(argv[1]);
    PlanetSurface surface{{{0,-Planet::Radius,0}}};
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
    q.x=64.;q.z=37.;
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
    for(int x=634;x<646;++x)for(int z=row-2;z<row+3;++z)
        bed.Deposit({x,z},{.23,x<640?snow:mud});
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
                if(mist){++clouds;if(at.x>65.5)++landed;}
                else ++jet;
            }
        });
    }
    for(const auto& [k,c]:bed.Edits()){
        if(k.x<655||k.x>900||k.y<385||k.y>620)continue;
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
