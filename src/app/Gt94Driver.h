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
    unsigned ferryFirst{},ferryEnd{};
    std::array<std::vector<unsigned>,4> speeds;
    void AddMap(SceneData& scene,unsigned root){
        const auto material=G27::Material(scene,false);
        const auto lit=G27::Material(scene,true);
        const auto finish=[&](XMFLOAT4 color){
            const auto m=G27::Material(scene,false);scene.materials[m].colorRoughness=color;return m;
        };
        const auto ivory=finish({.84f,.85f,.76f,.48f}),red=finish({.69f,.04f,.02f,.43f});
        const auto box=[&](unsigned m,XMFLOAT3 size,XMFLOAT3 p){
            const auto id=G27::Part(scene,root,m,size);scene.nodes[id].pose.p=p;return id;
        };
        ferryFirst=unsigned(scene.nodes.size());
        box(material,{13,.32f,29},{0,-.17f,0});
        box(red,{13,1.7f,29},{0,-1.18f,0});
        for(float side:{-6.2f,6.2f}){
            box(ivory,{.35f,.85f,29},{side,.41f,0});
            box(red,{.36f,.1f,29},{side,.87f,0});
            for(int i=-3;i<=3;++i)box(lit,{.22f,.24f,.2f},{side,1.f,4.f*i});
        }
        box(ivory,{2.6f,4.4f,7},{-4.6f,2.2f,1});
        box(material,{3,1,6},{-4.6f,4.8f,1});
        box(ivory,{3.4f,.22f,6.3f},{-4.6f,5.4f,1});
        box(red,{.8f,1.9f,.95f},{-4.6f,6.4f,2});
        ferryEnd=unsigned(scene.nodes.size());
        // Replace the baked 100/400/800 glyphs on the original CRT.
        constexpr unsigned digits[]={0,120,240,320},mask[]={63,6,91,79,102,109,125,7,127,111};
        for(int mode=1;mode<=3;++mode)for(int j=0;j<3;++j){
            const unsigned bits=mask[digits[mode]/(j==0?100:j==1?10:1)%10];
            constexpr int x[]={0,1,1,0,-1,-1,0},y[]={2,1,-1,-2,-1,1,0};
            for(int k=0;k<7;++k)if(bits&(1u<<k))
                speeds[mode].push_back(box(lit,x[k]?XMFLOAT3{.00065f,.0038f,.0003f}:XMFLOAT3{.004f,.00065f,.0003f},
                    {.037f+(j-1)*.006f+x[k]*.002f,.6385f+y[k]*.002f,-.2492f}));
        }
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
    // 'next' is always a checkpoint index, never a portal or a mesh index.
    int next=-1,paused=-1,validated=-1;
    bool shotDue{},shotPending{},saved{},confirmQueued{};
    double settle{},crossTime{},crossFrom{},crossTo{};
    unsigned long long arrivalId{};
    bool Crossing()const{return crossTo>crossFrom;}
    void CancelInspection(){
        validated=next=paused=-1;shotDue=shotPending=saved=confirmQueued=false;
        crossFrom=crossTo=crossTime=0.;++arrivalId;
    }
    void StopAt(int id,CanadaDrive& d){
        const auto& p=Canada::network.checks.at(size_t(id));
        station=p.stop;paused=next=console.structure=id;
        settle=0.;shotDue=true;shotPending=saved=confirmQueued=false;++arrivalId;
        d.speed=wheel=d.steer=0.;held=0;factor=1.;
    }
    void Continue(){
        const auto& points=Canada::network.checks;
        if(paused<0)return;
        const auto& p=points[size_t(paused)];
        if(p.type==Canada::Ferry){crossFrom=station;crossTo=p.exit+12.;crossTime=0.;}
        validated=paused;next=paused+1;paused=-1;confirmQueued=false;
        if(next>=int(points.size())){next=-1;console.state[GT94::Drive]=0;}
    }
    bool Transit(PlanetRoad& road,CanadaDrive& d,double dt){
        if(paused>=0){d.speed=0.;return true;}
        if(!Crossing())return false;
        crossTime+=dt;
        const double t=Canada::Smooth(crossTime/18.);
        const double before=station;
        station=std::lerp(crossFrom,crossTo,t);
        trip.Sample(station-before,dt);
        const auto lane=GT94::RightLane(Canada::Spine(),station);
        const auto& body=road.surface.body;
        road.Locate(body.Surface(body.center+lane.position));
        d.yaw=std::atan2(EarthGeo::Dot(lane.forward,road.right),EarthGeo::Dot(lane.forward,road.forward));
        road.waterDepth=0.;road.support={};d.speed=d.steer=wheel=0.;
        road.support.height=float(lane.position.Length()-Planet::Radius+std::sin(t*3.14159265)*(1.25+.08*std::sin(2.*crossTime)));
        if(t>=1.){crossFrom=crossTo=0.;Place(road,d);}
        return true;
    }
    double station{},remaining{},factor=1.,wheel{},lift{};
    bool exterior=true,onRoute{};
    unsigned held{};
    double previousAngle{},releaseTime{};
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
        held=0;wheel=releaseTime=0.;factor=1.;
    }
    void Reset(const PlanetRoad& road){
        CancelInspection();
        held=0;wheel=lift=releaseTime=0.;
        nav={};console={};console.selected=GT94::MapTile;console.state[GT94::Lights]=Canada::touring?2:1;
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
            if(f.Analog(a.grab,i)<((held&(1u<<i))?.10f:.28f))continue;
            // A missing pose is not a released grip. Re-anchor on reacquisition.
            if(!pose.tracked)continue;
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
        // On some frames both the grip axis and pose disappear together.
        // Re-anchor the hand on its return without snapping the rack to zero.
        if(grip)releaseTime=.12;
        else if(releaseTime>0.)releaseTime=std::max(0.,releaseTime-dt);
        else wheel*=std::exp(-dt*5.);
        held=grip;previousAngle=angle;
    }
    void Place(PlanetRoad& road,CanadaDrive& d){
        const auto& path=Canada::Spine();
        station=std::clamp(station,0.,path.back().station);
        // A rescue over the strait returns to the loading ramp for boarding.
        // Never generate an asphalt deck over a FERRYSEG.
        for(const auto& [start,end]:Canada::network.crossings)
            if(station>=start-4.&&station<end){
                const auto& points=Canada::network.checks;
                auto it=std::find_if(points.begin(),points.end(),[&](const auto& p){return p.type==Canada::Ferry&&p.exit==end;});
                if(it==points.end())station=std::min(path.back().station,end+8.);
                else StopAt(int(it-points.begin()),d);
            }
        const auto lane=GT94::RightLane(path,station);
        const auto& body=road.surface.body;
        road.Locate(body.Surface(body.center+lane.position));
        d.yaw=std::atan2(EarthGeo::Dot(lane.forward,road.right),EarthGeo::Dot(lane.forward,road.forward));
        // Same support triangles as manual steering, including the first
        // contact after rescue and the opposite ferry landing.
        road.Sample(d.yaw,{float(d.Front()),float(d.Rear()),float(d.Track(true)),float(d.Track(false))},nullptr,nullptr,true);
        remaining=path.back().station-station;onRoute=true;
    }
    bool Input(const FrameInput& f,PlanetRoad& road,CanadaDrive& d,G27::Controls& rig,bool back,double dt){
        const auto& a=StandardVrActions();
        auto v=f.Vector(a.move);
        const int previous=console.state[GT94::Drive];
        const bool hat=rig.input.x||rig.input.y;
        const bool click=rig.Edge(G27::OK)&&!hat&&console.selected!=GT94::Rescue;
        const bool blockStick=hat||click||rig.rescue;
        console.wheelPresent=rig.input.device&&!rig.input.pad;
        console.stopped=std::abs(d.speed)<.2;
        const bool wasOpen=console.mapOpen;
        const bool confirm=f.Down(a.vehicleRearBrake,1)&&
            (console.selected!=GT94::Rescue||std::abs(d.speed)<.2);
        if(Crossing()){console.held=confirm||click;return false;}
        if(paused>=0){
            settle+=dt;
            if(back&&!console.PanelOpen()){
                console.optionsOpen=true;console.option=GT94::Console::Structures;
                console.structure=paused;console.neutral=false;return false;
            }
            if(!console.PanelOpen()&&!back&&
               (confirm||click)&&!console.held){
                console.held=true;
                if(saved||(!shotDue&&!shotPending))Continue();
                else confirmQueued=true;
                return false;
            }
            if(saved&&confirmQueued){Continue();return false;}
        }
        if(paused>=0&&!console.PanelOpen()){console.held=confirm||click;return false;}
        const bool rescue=console.Input(blockStick?float(rig.dx):v.x,blockStick?float(rig.dy):v.y,
            confirm||click||rig.rescue,back||rig.Edge(G27::Ignition),dt);
        if(console.switchMode){
            if(console.wheelPresent)rig.ToggleManual(d.speed,6);
            console.switchMode=false;
        }
        console.manual=rig.manual;
        const auto& checks=Canada::network.checks;
        if(console.optionsOpen&&console.option==GT94::Console::Structures&&!checks.empty()){
            const int count=int(checks.size());
            if(console.structure<0){
                const auto it=std::lower_bound(checks.begin(),checks.end(),station-1.,
                    [](const Canada::Checkpoint& p,double s){return p.stop<s;});
                console.structure=it==checks.end()?count-1:int(it-checks.begin());
            }
            console.structure=(console.structure+console.step+count)%count;
            console.step=0;
            if(console.jump&&console.stopped){
                console.jump=console.optionsOpen=false;
                console.selected=GT94::Drive;
                CancelInspection();
                const bool rally=d.rally;
                d={};d.gt=true;d.rally=rally;d.rpm=550.;
                StopAt(console.structure,d);Place(road,d);return true;
            }
        }else{console.jump=false;console.step=0;}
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
            const int prior=validated;
            CancelInspection();
            if(!rescue&&!checks.empty()){
                auto it=std::lower_bound(checks.begin(),checks.end(),station-1.,
                    [](const Canada::Checkpoint& point,double s){return point.stop<s;});
                if(station<checks.front().stop+20.)it=checks.begin();
                if(it!=checks.end()&&int(it-checks.begin())==prior&&std::abs(it->stop-station)<20.)++it;
                if(it==checks.end()){console.state[GT94::Drive]=0;return false;}
                next=int(it-checks.begin());
                if(station>=it->stop-1.){
                    console.selected=GT94::Drive;
                    StopAt(next,d);
                }
            }
            if(rescue){
                const bool rally=d.rally;
                d={};d.gt=true;d.rally=rally;d.rpm=550.;trip={};
            }
            wheel=0.;held=0;factor=1.;
            Place(road,d);
            return true;
        }
        return false;
    }
    bool AutoStep(PlanetRoad& road,CanadaDrive& d,double dt,double brake,AtcSoilDrive& contact){
        const auto& checks=Canada::network.checks;
        const bool inspect=next>=0&&next<int(checks.size());
        const double goal=inspect?checks[size_t(next)].stop:Canada::Spine().back().station;
        const double left=goal-station;
        if(inspect&&console.state[GT94::Drive]&&left<.12){
            StopAt(next,d);Place(road,d);return true;
        }
        const auto command=console.Command(left,brake>.08,std::abs(wheel)>.13);
        factor=command.travelFactor;
        if(command.mechanicalKmh<=0.){d.cruiseTrim=0.;return false;}
        d.drag=0.;d.adhesion=1.;
        d.Cruise(dt,command.mechanicalKmh/3.6,road.support.pitch,&contact);
        const double before=station;
        station+=std::min(std::max(0.,d.speed)*factor,command.EffectiveKmh()/3.6)*dt;
        if(inspect&&station>=goal-.12)StopAt(next,d);
        Place(road,d);
        trip.Sample(station-before,dt);
        if(remaining<=.01){console.state[GT94::Drive]=0;d.speed=0.;factor=1.;}
        return true;
    }
    void ManualTrip(PlanetRoad& road,CanadaDrive& d,double dt){
        const auto loc=Canada::At(road.origin-road.surface.body.center);
        const bool closeToRoute=loc.Distance()<250.;
        if(closeToRoute){
            trip.Sample(onRoute?loc.station-station:0.,dt);
            const bool westbound=onRoute&&loc.station>station&&loc.Distance()<6.&&d.speed>0.;
            station=loc.station;remaining=Canada::Spine().back().station-station;
            if(westbound)for(const auto& [start,end]:Canada::network.crossings){
                if(station<start-14.||station>=end)continue;
                const auto& points=Canada::network.checks;
                auto it=std::find_if(points.begin(),points.end(),[&](const auto& p){return p.type==Canada::Ferry&&p.exit==end;});
                if(it!=points.end()){console.selected=GT94::Drive;StopAt(int(it-points.begin()),d);}
                Place(road,d);d.speed=0.;d.steer=0.;wheel=0.;break;
            }
        }
        onRoute=closeToRoute;
    }
    void Animate(std::vector<SceneNode>& nodes,const PlanetRoad& road,const CanadaDrive& d,double dt){
        const auto& state=console.state;
        for(unsigned i=ferryFirst;i<ferryEnd;++i)visible[i]=Crossing();
        const bool dash=true;
        visible[side]=!console.SidesOpen();visible[roof]=!console.RoofOpen();
        for(unsigned i=0;i<8;++i){
            visible[rollers[i]]=(i>=4)==d.rally;
            XMStoreFloat4(&nodes[rollers[i]].pose.q,XMQuaternionRotationRollPitchYaw(float(d.spin[i%4]),i%4<2?float(-d.steer):0.f,0));
        }
        lift+=std::clamp(double(state[GT94::Lights]>=2)-lift,-dt*3.,dt*3.);
        XMStoreFloat4(&nodes[lids].pose.q,XMQuaternionRotationRollPitchYaw(float((lift-1.)*.61),0,0));
        visible[bulbs]=lift>.96;
        const bool open=console.PanelOpen()||paused>=0;
        visible[mapPanel]=open;
        visible[mapIcon]=visible[cursor]=visible[artwork]=!open;
        for(unsigned i=0;i<7;++i)for(int j=0;j<5;++j)if(states[i][j])visible[states[i][j]]=!open&&state[i]==j;
        constexpr int cells[]={0,1,2,4,5,6,3,7};
        const int cell=cells[console.selected];
        nodes[cursor].pose.p.x=.068f+(float(cell%4)-1.5f)*.062f;
        nodes[cursor].pose.p.y=.628f+(.5f-float(cell/4))*.078f+.029f;
        visible[rpmBar]=visible[cluster]=false;
        for(int j=1;j<=3;++j){
            visible[states[GT94::Drive][j]]=false;
            for(auto id:speeds[j])visible[id]=!open&&state[GT94::Drive]==j;
        }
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
        number(3,4,std::clamp(int(std::round(d.rpm)),0,9999));
        // The GLB digits are in body space. Reuse the speed and distance
        // segments as two adjacent readouts in the upper wheel opening.
        for(unsigned digit=0;digit<12;++digit)for(unsigned j=0;j<7;++j){
            const auto id=segments[digit*7+j];
            if(digit>=7){visible[id]=false;continue;}
            auto& node=nodes[id];
            const bool speed=digit<3;
            const float x=speed?-.603f+.049f*digit:-.410f+.026f*(digit-3);
            const float y=speed?.698f:.718f;
            const float target=speed?-.493f+.041f*digit:-.382f+.026f*(digit-3);
            const float scale=speed?.80f:1.f;
            node.scale={scale,scale,1.f};
            node.pose.p={target-x*scale,.693f-y*scale,0.f};
        }
        const auto forward=road.forward*std::cos(d.yaw)+road.right*std::sin(d.yaw);
        const auto right=road.right*std::cos(d.yaw)-road.forward*std::sin(d.yaw);
        const GT94::RoadView view{road.origin-road.surface.body.center,forward,right,station,std::abs(d.speed)*factor,onRoute};
        if(console.optionsOpen)nav.DrawOptions(console);
        else if(console.mapOpen)nav.Draw(view,console,dt);
        else if(paused>=0){
            nav.screen={};nav.screen[42]=512u;
            const auto& check=Canada::network.checks.at(size_t(paused));
            char line[48]{};
            std::snprintf(line,sizeof line,"%s %03d/137",check.label,paused+1);nav.Text(0,line);
            std::snprintf(line,sizeof line,"KM %.3f",station*.001);nav.Text(1,line);
            nav.Text(2,saved?"PHOTO OK":shotPending||shotDue?"PHOTO...":"ECHEC PHOTO");
            constexpr int kmh[]={0,120,240,320};
            std::snprintf(line,sizeof line,"B MENU  AUTO %d",kmh[state[GT94::Drive]]);nav.Text(3,line);
            nav.Text(4,check.type==Canada::Ferry?"A  TRAVERSER":
                size_t(paused+1)==Canada::network.checks.size()?"A  TERMINER":"A  CONTINUER");
        }
        for(auto id:dots)visible[id]=false;
    }
};
}
