#pragma once
#include "Gt94Map.h"
#include "G27Cab.h"
#include "CanadaDrive.h"
#include "PlanetRoad.h"
#include "VehicleRiderCamera.h"
#include "Assets.h"
#include <string>
#include <unordered_map>

namespace OASIS::VehicleLab {
struct Gt94Driver {
    GT94::Console console{};
    GT94::Trip trip{};
    GT94::Navigator nav;
    unsigned artwork{},mapPanel{},mapIcon{};
    void AddMap(SceneData& scene,unsigned root){
        const auto material=G27::Material(scene,false);
        // One of the two quads is visible. CRT payloads with low bits 000
        // are unused by powered shuttle displays.
        auto pane=[&](XMFLOAT3 size,XMFLOAT3 pos,unsigned code){
            const auto id=G27::Part(scene,root,material,size,true);
            scene.nodes[id].pose.p=pos;
            auto& o=scene.objects.back();
            o.flags|=ShuttleCrt|NoShadow|NoRayTracing;
            o.cockpitDisplay=code;
            return id;
        };
        mapPanel=pane({.254f,.174f,1.f},{.068f,.628f,-.246f},0x47543940u);
        mapIcon=pane({.052f,.055f,1.f},{.161f,.584f,-.246f},0x47543948u);
    }
    double station{},remaining{},factor=1.,lookYaw{},lookPitch{},wheel{},lift{};
    bool exterior=true,onRoute{};
    unsigned held{};
    double previousAngle{};
    std::vector<bool> visible;
    std::array<unsigned,84> segments{};
    std::array<unsigned,16> dots{};
    std::array<std::array<unsigned,5>,7> states{};
    std::array<unsigned,8> rollers{};
    unsigned side{},roof{},cursor{},rpmBar{},cluster{},lids{},bulbs{};
    void Bind(const std::unordered_map<std::string_view,unsigned>& ids,size_t n){
        visible.assign(n,true);artwork=ids.at("CRT");
        side=ids.at("side");roof=ids.at("t-top");cursor=ids.at("CURSOR");
        rpmBar=ids.at("RPM");cluster=ids.at("CLUSTER");lids=ids.at("LIDS");bulbs=ids.at("BULBS");
        for(unsigned i=0;i<84;++i){
            const unsigned d=i/7;
            const char key[]={'D',char('0'+d/10),char('0'+d%10),char('0'+i%7),0};
            segments[i]=ids.at(key);
        }
        for(unsigned i=0;i<dots.size();++i)dots[i]=ids.at("MAP"+std::to_string(i));
        constexpr unsigned sizes[]={4,4,5,1,4,2,4};
        for(unsigned i=0;i<7;++i)for(unsigned j=0;j<sizes[i];++j){
            const char key[]={'T',char('0'+i),char('0'+j),0};
            states[i][j]=ids.at(key);
        }
        unsigned i=0;
        for(auto key:{"GTFL","GTFR","GTRL","GTRR","RALLYFL","RALLYFR","RALLYRL","RALLYRR"})
            rollers[i++]=ids.at(key);
    }
    void ClearControls(){
        console.state[GT94::Drive]=0;
        held=0;wheel=lookYaw=lookPitch=0.;factor=1.;
    }
    void Reset(const PlanetRoad& road){
        held=0;wheel=lookYaw=lookPitch=lift=0.;
        nav={};console={};console.state[GT94::Lights]=1;
        trip={};factor=1.;
        const auto loc=Canada::At(road.origin-road.surface.body.center);
        station=loc.station;onRoute=loc.Distance()<250.;
        remaining=Canada::Spine().back().station-station;
    }
    void Hands(const FrameInput& f,const RiderCamera& camera,double dt){
        const auto& a=StandardVrActions();
        unsigned grip=0;
        XMFLOAT3 p[2]{};
        for(unsigned i=0;i<2;++i){
            const auto& pose=f.PoseState(a.handPose,i);
            if(!pose.tracked||f.Analog(a.grab,i)<.28f)continue;
            grip|=1u<<i;
            p[i]=TransformPoint(pose.pose.p,camera.Local(0,0));
        }
        // Relative angles. A new grip anywhere re-anchors at the current lock.
        // With one grip the virtual hub is a palm's width inboard of that hand.
        double angle=0.;
        if(grip==3)angle=std::atan2(double(p[0].y-p[1].y),double(p[1].x-p[0].x));
        else if(grip)angle=(grip==1?1.:-1.)*p[grip==1?0:1].y/.17;
        if(grip&&held==grip)
            wheel=std::clamp(wheel+std::remainder(angle-previousAngle,2.*std::numbers::pi)/1.18,-1.,1.);
        if(!grip)wheel*=std::exp(-dt*5.);
        held=grip;previousAngle=angle;
        if(!exterior){
            const auto v=f.Vector(a.turn);
            const auto axis=[](float x){return std::abs(x)>.21f?x:0.f;};
            lookYaw=std::remainder(lookYaw+1.6*dt*axis(v.x),2.*std::numbers::pi);
            lookPitch=std::clamp(lookPitch-1.25*dt*axis(v.y),-1.15,1.15);
        }
    }
    void Place(PlanetRoad& road,CanadaDrive& d){
        const auto& path=Canada::Spine();
        station=std::clamp(station,0.,path.back().station);
        const auto lane=GT94::RightLane(path,station);
        const auto& body=road.surface.body;
        road.Locate(body.Surface(body.center+lane.position));
        d.yaw=std::atan2(EarthGeo::Dot(lane.forward,road.right),EarthGeo::Dot(lane.forward,road.forward));
        road.support.height=float(lane.position.Length()-Planet::Radius);
        const double ahead=std::min(path.back().station,station+3.);
        const double behind=std::max(0.,station-3.);
        const double rise=GT94::RightLane(path,ahead).position.Length()-GT94::RightLane(path,behind).position.Length();
        road.support.pitch=float(-std::atan2(rise,ahead-behind));road.support.roll=0.f;
        remaining=path.back().station-station;onRoute=true;
    }
    bool Input(const FrameInput& f,PlanetRoad& road,CanadaDrive& d,const G27::Controls& rig,bool back){
        const auto& a=StandardVrActions();
        auto v=f.Vector(a.move);
        const int previous=console.state[GT94::Drive];
        const bool hat=rig.input.x||rig.input.y;
        const bool click=rig.Edge(G27::OK)&&!hat&&console.selected!=GT94::Rescue;
        const bool blockStick=hat||click||rig.rescue;
        const bool wasOpen=console.mapOpen;
        // An A press during braking cannot confirm a CRT action. Keep the
        // physical latch until release so it cannot fire as the brake lifts.
        const bool braking=f.Analog(a.primary,0)>.05f||rig.input.brake>.05;
        const bool confirm=f.Down(a.vehicleRearBrake,1)||click||rig.rescue;
        if(braking){console.held=confirm;console.state[GT94::Drive]=0;}
        const bool rescue=console.Input(blockStick?float(rig.dx):v.x,blockStick?float(rig.dy):v.y,
            confirm,back||rig.Edge(G27::Ignition))&&std::abs(d.speed)<.2;
        if(console.mapOpen&&!wasOpen){
            nav.group=GT94::Navigator::Follow;nav.index=0;nav.width=0.;
        }
        if(rig.Edge(G27::Lights))console.state[GT94::Lights]=console.state[GT94::Lights]>=2?1:2;
        if(rig.Edge(G27::Beam))console.state[GT94::Lights]=console.state[GT94::Lights]==3?2:3;
        if(rig.manual||rig.hold>0.||rig.input.brake>.05||
           (rig.driving&&std::abs(rig.Steering())>.13))console.state[GT94::Drive]=0;
        if(f.Pressed(a.gravity,0))console.state[GT94::Lights]=(console.state[GT94::Lights]+1)%4;
        if(std::abs(d.speed)<.2)d.rally=console.state[GT94::Wheels]!=0;
        else console.state[GT94::Wheels]=int(d.rally);
        if(rescue||(!previous&&console.state[GT94::Drive])){
            const auto p=road.origin-road.surface.body.center;
            const auto loc=Canada::At(p);
            if(!rescue&&(loc.Distance()>55.||loc.end>0.)){console.state[GT94::Drive]=0;return false;}
            station=rescue?GT94::NearestStation(Canada::Spine(),p):loc.station;
            if(rescue){
                const bool rally=d.rally;
                d={};d.gt=true;d.rally=rally;d.rpm=550.;trip={};lookYaw=lookPitch=0.;
            }
            wheel=0.;held=0;factor=1.;
            Place(road,d);
            return true;
        }
        return false;
    }
    bool AutoStep(PlanetRoad& road,CanadaDrive& d,double dt,double brake){
        const auto command=console.Command(remaining,brake>.08,std::abs(wheel)>.13);
        factor=command.travelFactor;
        if(command.mechanicalKmh<=0.){d.cruiseTrim=0.;return false;}
        d.drag=0.;d.adhesion=1.;
        d.Cruise(dt,command.mechanicalKmh/3.6,road.support.pitch);
        const double before=station;
        station+=std::max(0.,d.speed)*factor*dt;
        Place(road,d);
        trip.Sample(station-before,dt);
        if(remaining<=.01){console.state[GT94::Drive]=0;d.speed=0.;factor=1.;}
        return true;
    }
    void ManualTrip(const PlanetRoad& road,double dt){
        const auto loc=Canada::At(road.origin-road.surface.body.center);
        const bool closeToRoute=loc.Distance()<250.;
        if(closeToRoute){
            trip.Sample(onRoute?loc.station-station:0.,dt);
            station=loc.station;remaining=Canada::Spine().back().station-station;
        }
        onRoute=closeToRoute;
    }
    void Animate(std::vector<SceneNode>& nodes,const PlanetRoad& road,const CanadaDrive& d,double dt){
        const auto& state=console.state;
        const bool dash=state[GT94::Lights]>0;
        visible[side]=!console.SidesOpen();visible[roof]=!console.RoofOpen();
        for(unsigned i=0;i<8;++i){
            visible[rollers[i]]=(i>=4)==d.rally;
            XMStoreFloat4(&nodes[rollers[i]].pose.q,XMQuaternionRotationRollPitchYaw(float(d.spin[i%4]),i%4<2?float(-d.steer):0.f,0));
        }
        lift+=std::clamp(double(state[GT94::Lights]>=2)-lift,-dt*3.,dt*3.);
        XMStoreFloat4(&nodes[lids].pose.q,XMQuaternionRotationRollPitchYaw(float((lift-1.)*.61),0,0));
        visible[bulbs]=lift>.96;
        const bool open=console.mapOpen;
        visible[mapPanel]=open;
        visible[mapIcon]=visible[cursor]=visible[artwork]=!open;
        for(unsigned i=0;i<7;++i)for(int j=0;j<5;++j)if(states[i][j])visible[states[i][j]]=!open&&state[i]==j;
        constexpr int cells[]={0,1,2,4,5,6,3,7};
        const int cell=cells[console.selected];
        nodes[cursor].pose.p.x=.068f+(float(cell%4)-1.5f)*.062f;
        nodes[cursor].pose.p.y=.628f+(.5f-float(cell/4))*.078f+.029f;
        visible[rpmBar]=visible[cluster]=dash;
        nodes[rpmBar].scale.x=float(std::clamp(d.rpm/8800.,.01,1.));
        nodes[rpmBar].pose.p.x=-.625f+.085f*nodes[rpmBar].scale.x;
        const auto number=[&](int start,int width,int n){
            constexpr unsigned mask[]={63,6,91,79,102,109,125,7,127,111};
            for(int i=start+width-1;i>=start;--i){
                const auto bits=n<0?64u:mask[n%10];
                if(n>=0)n/=10;
                for(int j=0;j<7;++j)visible[segments[i*7+j]]=dash&&((bits>>j)&1u);
            }
        };
        number(0,3,std::min(999,int(std::round(std::abs(d.speed)*factor*3.6))));
        number(3,4,onRoute?int(std::ceil(remaining/1000.)):-1);
        const double eta=trip.Hours(remaining);
        const int minutes=onRoute&&eta<1000.?int(eta*60.):-1;
        number(7,3,minutes<0?-1:minutes/60);number(10,2,minutes<0?-1:minutes%60);
        const auto forward=road.forward*std::cos(d.yaw)+road.right*std::sin(d.yaw);
        const auto right=road.right*std::cos(d.yaw)-road.forward*std::sin(d.yaw);
        const GT94::RoadView view{road.origin-road.surface.body.center,forward,right,station,std::abs(d.speed)*factor,onRoute};
        if(open)nav.Draw(view,console,dt);
        const double range=view.ClusterRange();
        for(unsigned i=0;i<dots.size();++i){
            const double s=station+range*i/16.;
            const auto id=dots[i];
            visible[id]=dash&&onRoute&&s<=Canada::Spine().back().station;
            if(!visible[id])continue;
            const auto delta=view.Lane(s)-view.car;
            auto& p=nodes[id].pose.p;
            p.x=-.195f+float(.068*EarthGeo::Dot(delta,right)/range);
            p.y=.682f+float(.068*EarthGeo::Dot(delta,forward)/range);
            if(p.x<-.266f||p.x>-.105f||p.y<.615f||p.y>.76f)visible[id]=false;
        }
    }
};
}
