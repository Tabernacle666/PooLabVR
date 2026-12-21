#pragma once
#include "CanadaDrive.h"
#include "G27Cab.h"
#include "Gt94Driver.h"
#include "GtRadioCab.h"
#include "PlanetRoad.h"
#include "VehicleEngineDsp.h"
#include "VehicleRiderCamera.h"
#include "VehicleInteraction.h"
#include "VehicleLampOptics.h"
#include "VehicleGrassWheel.h"
#include "Assets.h"
#include <cstdio>
#include <unordered_map>

namespace OASIS { void DiagnosticLine(const char*) noexcept; }
namespace OASIS::VehicleLab {
enum class TourRig { Civic, Frost, Coach, Water, Pomona, F190 };
template<TourRig Kind> class CanadaSession {
    static constexpr bool gt=Kind==TourRig::Pomona;
    Gt94Driver driver;
    GtRadioCab radio;
    XMMATRIX CabinSeat()const{
        const auto h=Driver();
        return camera.Local(0,0)*XMMatrixRotationRollPitchYaw(float(driver.lookPitch),float(driver.lookYaw),0)*
            XMMatrixTranslation(h.x,h.y,h.z);
    }
    float headSide{},headForward{1.f};
    double nextDriveLog{};
    G27::Controls rig;
    G27::Blades blades;
    G27::GearDisplay display;
    bool parking{},high{},physical{};
    unsigned highlight=Invalid,knobs[4]{Invalid,Invalid,Invalid,Invalid};
    void TruckControls(){
        const int click=rig.Select(4);
        if(rig.Edge(G27::Lights)||click==0){lit=!lit;high=false;}
        if(rig.Edge(G27::Beam)){high=!high;lit=true;}
        if(click==1)wipers=!wipers;
        if(click==2&&std::abs(d.speed)<.12)parking=!parking;
        if(click==3)glass=!glass;
    }
    static constexpr bool truck=Kind==TourRig::F190;
    static constexpr bool bus=Kind==TourRig::Coach||truck;
    static constexpr bool boat=Kind==TourRig::Water;
    std::vector<SceneNode> original,nodes;
    std::unordered_map<std::string_view,unsigned> ids;
    unsigned root{};
    PlanetRoad road{};
    CanadaDrive d{};
    TouringTyre wheels[4]{};
    VehicleInteraction rider;
    RiderCamera camera;
    SpxDynamics spx{};
    WorldPoint berth{},departure{};
    double timeLeft{},door{},window{},hood{},arm{},wipe{},wake{};
    bool opened{},glass{},raised{},warning{},wipers{},slow{},lit{};
    int64_t last{};
    void Rotate(std::string_view name,double pitch,double yaw=0,double roll=0){
        const auto it=ids.find(name);if(it==ids.end())return;
        const auto i=it->second;
        XMStoreFloat4(&nodes[i].pose.q,XMQuaternionMultiply(
            XMQuaternionRotationRollPitchYaw(float(pitch),float(yaw),float(roll)),XMLoadFloat4(&original[i].pose.q)));
    }
    void Slide(std::string_view name,float y,float z){
        const auto it=ids.find(name);if(it==ids.end())return;
        const auto i=it->second;
        auto p=original[i].pose.p;p.y+=y;p.z+=z;nodes[i].pose.p=p;
    }
    XMMATRIX Rotation()const{
        return (boat?XMMatrixRotationRollPitchYaw(float(-spx.pitch),float(spx.yaw),float(spx.roll)):
                     road.support.Rotation(float(d.yaw)))*road.Basis();
    }
    XMFLOAT3 Driver()const{
        if(gt)return {-.385f,1.014f,-.268f};
        if(boat)return {0,1.284f,-.128f};
        if(bus)return {-.50f,1.955f,-1.413f};
        return {-.367f,1.105f,-.25f};
    }
    void Animate(double dt){
        const auto q=FromMatrix(Rotation()).q;
        nodes[root].pose.q={-q.x,-q.y,q.z,q.w};
        if(boat){
            Rotate("SPX_HANDLEBAR",0,-.42*spx.steer);
            Rotate("SPX_STEER_NOZZLE",0,-.34*spx.steer);
            Rotate("SPX_THROTTLE",0,-.45*spx.throttle);
            Rotate("SPX_IMPELLER",0,0,spx.phase);
            return;
        }
        if constexpr(gt||truck){
            if(wipers||wipe>0.){
                wipe+=dt*5.6;
                if(wipe>=2.*std::numbers::pi)wipe=wipers?std::fmod(wipe,2.*std::numbers::pi):0.;
            }
        }
        if constexpr(gt){
            driver.Animate(nodes,road,d,dt);
            Rotate("STEERING",0,0,physical?-7.854*rig.input.steer:-1.18*driver.wheel);
            auto& c=radio.control;
            if(!radio.virtualBox)c.box.gear=physical&&rig.manual?rig.gear:(d.gear?d.gear:-1);
            radio.Animate(nodes,driver.visible,dt);
            display.Show(driver.visible,radio.virtualBox?c.box.clutch:rig,d.gear,Running());
            blades.Sweep(nodes,wipe);
            for(const auto& side:blades.parts)for(auto id:side)driver.visible[id]=wipers||wipe>0.||rig.input.device;
            return;
        }
        auto approach=[dt](double& x,bool on){x+=std::clamp(double(on)-x,-dt*1.4,dt*1.4);};
        const double priorHood=hood;
        approach(door,opened);approach(window,glass);approach(hood,raised);approach(arm,warning);
        constexpr const char* rollers[]{"ROLL_FL","ROLL_FR","ROLL_AL","ROLL_AR"};
        constexpr const char* civic[]{"CIVIC_WHEEL_SPIN_FL","CIVIC_WHEEL_SPIN_FR","CIVIC_WHEEL_SPIN_RL","CIVIC_WHEEL_SPIN_RR"};
        for(int i=0;i<4;++i)Rotate(bus?rollers[i]:civic[i],d.spin[i]);
        for(int i=0;i<2;++i){
            const double pivot=truck?.899:.5*d.Track(true);
            const double a=std::atan2(std::tan(d.steer),1.-(i?pivot:-pivot)*std::tan(d.steer)/(d.Front()-d.Rear()));
            Rotate(bus?(i?"KNUCKLE_FR":"KNUCKLE_FL"):(i?"CIVIC_FRONT_STEER_FR":"CIVIC_FRONT_STEER_FL"),0,-a);
        }
        if constexpr(truck){
            const double sweep=.67*(1.-std::cos(wipe));
            Rotate("WIPER_L",0,0,sweep);Rotate("WIPER_R",0,0,-sweep);
            Slide("LIGHTS",0,lit?.019f:0.f);Slide("WIPER",0,wipers?.019f:0.f);
            Slide("PARK",0,parking?.023f:0.f);Slide("AUX",0,glass?.019f:0.f);
            Rotate("DOOR_L",0,-door*67.*FSeries94::pi/180.);
            Rotate("CRANK_L",-window*6.*FSeries94::pi);
            Rotate("GLASS_L",0,0,.138*window);
            Slide("GLASS_L",float(-.558*window),0.f);
            Rotate("TILT_FRONT",-hood*FSeries94::tiltMax);
            if(priorHood!=hood||dt==0.){
                const auto path=FSeries94::restraint(hood);
                for(int link=0;link<32;++link){
                    const auto a=path[link],b=path[link+1];
                    const auto tilt=XMQuaternionRotationAxis(XMVectorSet(1,0,0,0),float(-std::atan2(b.y-a.y,b.z-a.z)));
                    const auto twist=XMQuaternionRotationAxis(XMVectorSet(0,1,0,0),float((link%2)*FSeries94::pi*.5));
                    for(int side=0;side<2;++side){
                        char name[]="CHECK_L_00";
                        name[6]=side?'R':'L';name[8]=char('0'+link/10);name[9]=char('0'+link%10);
                        auto& pose=nodes[ids.at(name)].pose;
                        pose.p={side?.605f:-.605f,float((a.z+b.z)*.5),float(-(a.y+b.y)*.5)};
                        XMStoreFloat4(&pose.q,XMQuaternionMultiply(twist,tilt));
                    }
                }
            }
            XMStoreFloat4(&nodes[ids.at("STEERING")].pose.q,
                XMQuaternionRotationAxis(XMVectorSet(0,.49f,.8717f,0),float(physical?-7.854*rig.input.steer:-21.*d.steer)));
            Rotate("BRAKE",.24*d.brake);Rotate("THROTTLE",.24*d.throttle);
            const int range=!Running()||rig.Neutral()?0:d.gear==0?-1:1;
            Rotate("RANGE",.22*range);
            const auto index=ids.at("RANGE_INDEX");
            nodes[index].pose.p.x=original[index].pose.p.x+.024f*float(range);
            // The bind pose already contains the +126 degree zero mark.
            Rotate("NEEDLE_SPEED",0,0,-4.398*std::min(1.,std::abs(d.speed)*3.6/140.));
            Rotate("NEEDLE_RPM",0,0,-4.398*std::min(1.,d.rpm/3500.));
        }else if(bus){
            Rotate("STEERING",0,-10.*d.steer,-18.*d.steer);
            Rotate("BUS_ENTRY_LEAF_1",0,1.43*door);Rotate("BUS_ENTRY_LEAF_2",0,-1.43*door);
            Rotate("BUS_STOP_ARM",0,-1.57*arm);Rotate("TILT_FRONT",1.08*hood);
            Slide("BUS_DRIVER_WINDOW",0,float(-.385*window));
            Rotate("BRAKE",.24*d.brake);Rotate("THROTTLE",.24*d.throttle);
            Rotate("NEEDLE_SPEED",0,0,-4.398*std::min(1.,std::abs(d.speed)*3.6/140.));
            Rotate("NEEDLE_RPM",0,0,-4.398*std::min(1.,d.rpm/3500.));
            if(auto it=ids.find("RANGE_INDEX");it!=ids.end())
                nodes[it->second].pose.p.x=original[it->second].pose.p.x+.024f*(d.gear?3.f:1.f);
        }else{
            Rotate("CIVIC_STEERING_WHEEL",0,0,-15.*d.steer);
            Rotate("CIVIC_PEDAL_BRAKE",.212*d.brake);
            Rotate("CIVIC_PEDAL_THROTTLE",.240*d.throttle);
            Rotate("CIVIC_PEDAL_CLUTCH",.31*std::min(1.,d.shift/.09));
            Rotate("CIVIC_SHIFTER",d.gear%2?.19:-.19,0,d.gear==0||d.gear==5?.205:d.gear<3?-.205:0.);
            Rotate("CIVIC_WINDOW_CRANK_L",-5.55*window);
            Rotate("CIVIC_WINDOW_CRANK_R",5.55*window);
            Rotate("CIVIC_DOOR_L",0,-1.16*door);Rotate("CIVIC_DOOR_R",0,1.16*door);
            for(auto name:{"CIVIC_WINDOW_L","CIVIC_WINDOW_R"})Slide(name,float(-.38*window),0);
            Rotate("CIVIC_UPPER_HATCH",-.98*hood);Rotate("CIVIC_LOWER_TAILGATE",1.43*hood);
            Rotate("CIVIC_NEEDLE_SPEED",0,0,-.020*std::abs(d.speed)*3.6);
            wipe=wipers?std::fmod(wipe+dt*5.6,6.283185):0.;
            for(auto name:{"CIVIC_WIPER_FRONT_L","CIVIC_WIPER_FRONT_R"})Rotate(name,0,.52*(1.-std::cos(wipe)),-.32*(1.-std::cos(wipe)));
        }
    }
    void Locate(WorldPoint p){
        const auto& body=road.surface.body;
        road.origin=body.Surface(p);
        road.up=body.Up(p);road.right=EarthGeo::LongitudeEast(EarthGeo::Geographic(p-body.center).lon);
        road.Locate(road.origin);
        road.support.height=float(body.Altitude(road.surface.RadialContact(p).value_or(road.origin)));
    }
    void FloatAtBerth(){
        Locate(road.surface.body.center+berth);
        slow=false;spx={};wake=0.;timeLeft=0.;last=0;
        const auto water=SeaBed(berth);
        spx.y=water.bed+water.depth-.21;
        spx.yaw=std::atan2(EarthGeo::Dot(departure,road.right),EarthGeo::Dot(departure,road.forward));
        Animate(0.);
    }
    void WaterStep(double helm,double lean,double gas){
        const auto read=[&](double x,double z){
            return SeaBed(road.origin-road.surface.body.center+road.right*x+road.forward*z);
        };
        spx.Step(read,true,{helm,lean,gas});
        road.Move(spx.x,spx.z);spx.x=spx.z=0.;
        wake-=SpxDynamics::tick;
        if(ActivePlanetSoil&&wake<=0.&&spx.pump>.1&&spx.Speed()>1.){
            const auto back=(road.right*std::sin(spx.yaw)+road.forward*std::cos(spx.yaw))*(-1.);
            Matter::SoilHistory water{};water.waterFraction=1.;
            ActivePlanetSoil->Mist(road.origin+road.up*(spx.y+.21)+back*1.2,back*(2.+3.*spx.throttle)+road.up*1.4,water,.57,.41);
            wake=.055;
        }
    }
    void LandStep(double dt,double steering,double gas,double reverse){
        auto* pedals=physical?&rig:nullptr;
        if constexpr(gt){
            auto& box=radio.control.box;
            if(box.park)driver.console.state[GT94::Drive]=0;
            if(driver.AutoStep(road,d,dt,reverse))return;
            if(radio.virtualBox)pedals=box.Pedals(gas);
        }
        d.Step(dt,steering,gas,reverse,opened||raised||warning||parking||(gt&&radio.control.box.park),road.support.pitch,
               pedals);
        const double sn=std::sin(d.yaw),cs=std::cos(d.yaw);
        const double turn=d.speed*std::tan(d.steer)/(d.Front()-d.Rear());
        road.Move((sn*d.speed-cs*turn*d.Rear())*dt,(cs*d.speed+sn*turn*d.Rear())*dt);
        if constexpr(gt)driver.ManualTrip(road,dt);
        road.Sample(d.yaw,{float(d.Front()),float(d.Rear()),float(d.Track(true)),float(d.Track(false))},nullptr,nullptr);
        d.drag=0.;d.adhesion=0.;
        double relief[4]{};
        for(int i=0;i<4;++i){
            const double x=(i%2?1.:-1.)*.5*d.Track(i<2),z=i<2?d.Front():d.Rear();
            const auto hub=road.origin+road.right*(x*cs+z*sn)+road.forward*(z*cs-x*sn);
            const double a=d.yaw+(i<2?d.steer:0.);
            const auto forward=road.right*std::sin(a)+road.forward*std::cos(a);
            const double v=d.speed-turn*x;
            const double load=d.Mass()*9.81*(gt?(i<2?.24:.26):truck?(i<2?.29:.21):i<2?(bus?.19:.30):(bus?.31:.20));
            constexpr unsigned order[]{0,3,1,2};
            relief[i]=wheels[i].Step(ActivePlanetSoil,hub,forward,load,gt?(i<2?(d.rally?.225:.245):(d.rally?.275:.315)):truck?(i<2?.257:.58416):bus?(i<2?.27:.52):.175,
                d.Radius(),v,v*(1.-d.brake*.35)+(i>=2?d.slipSpeed:0.),-d.spin[i],order[i],dt);
            d.drag+=wheels[i].drag;d.adhesion+=wheels[i].grip*.25;
        }
        const double front=(relief[0]+relief[1])*.5,rear=(relief[2]+relief[3])*.5;
        road.support.height+=float(std::lerp(rear,front,-d.Rear()/(d.Front()-d.Rear())));
        road.support.pitch+=float(std::atan2(rear-front,d.Front()-d.Rear()));
        road.support.roll+=float(std::atan2(relief[1]+relief[3]-relief[0]-relief[2],d.Track(true)+d.Track(false)));
    }
public:
    static constexpr bool SupportsHandLamp=false;
    WorldPoint Heading()const{return road.forward*std::cos(d.yaw)+road.right*std::sin(d.yaw);}
    GT94::Navigator& Navigation() requires(gt){return driver.nav;}
    const GT94::Console& Dashboard()const{return driver.console;}
    void WheelView(bool& exterior)const{rig.View(exterior,d.speed,true);}
    void Exterior(bool external){
        if(driver.exterior!=external)driver.lookYaw=driver.lookPitch=0.;
        driver.exterior=external;
    }
    bool VisiblePart(unsigned node)const requires(gt){
        return node>=driver.visible.size()||driver.visible[node];
    }
    static constexpr EngineModel SoundModel=gt?EngineModel::PomonaV8:boat?EngineModel::Rotax657:bus?EngineModel::FordDiesel66:EngineModel::Civic1500;
    CanadaSession(SceneData& scene,XMFLOAT4,bool,const void*,std::optional<float>(*)(const void*,XMFLOAT3))
    {
        const auto rootName=gt?"GT94_ROOT":boat?"SPX_ROOT":truck?"FORD_F190":bus?"FORD_F256":"CIVIC_CX_1994";
        if constexpr(gt){
            const auto it=std::find(scene.nodeNames.begin(),scene.nodeNames.end(),rootName);
            if(it==scene.nodeNames.end())Fail("Missing GT94 root");
            root=unsigned(it-scene.nodeNames.begin());
            blades.Add(scene,root);
            display.Add(scene,root);
            driver.AddMap(scene,root);
            radio.AddParts(scene,root);
        }
        original=nodes=scene.nodes;
        for(unsigned i=0;i<scene.nodeNames.size();++i)ids.emplace(scene.nodeNames[i],i);
        if constexpr(gt){driver.Bind(ids,nodes.size());radio.hub=ids.at("STEERING");}
        root=ids.at(rootName);
        if constexpr(truck){
            highlight=G27::Material(scene,true);
            unsigned i=0;
            for(auto name:{"LIGHTS","WIPER","PARK","AUX"}){
                if(auto it=ids.find(name);it!=ids.end())knobs[i]=it->second;
                ++i;
            }
        }
        scene.liveNodePoses=&nodes;
    }
    uint32_t LoadMaterial(uint32_t node,uint32_t fallback)const requires(truck||gt){
        if constexpr(gt)return radio.Tint(node,fallback);
        const auto knob=knobs[rig.selection];
        return rig.highlight>0.&&knob!=Invalid&&node<nodes.size()&&
            (node==knob||nodes[node].parent==knob)?highlight:fallback;
    }
    void BindSurface(Planet body,double half){road.surface={body,half};}
    void Moor(WorldPoint p,WorldPoint heading){
        berth=p;departure=heading;FloatAtBerth();
    }
    void Relocate(float x,float z,float){
        if constexpr(boat){if(berth.Length()>0.)FloatAtBerth();return;}
        d={};d.gt=gt;d.bus=bus;d.shortFrame=truck;d.frost=Kind==TourRig::Frost;d.rpm=gt?550.:bus?700.:820.;last=0;timeLeft=0;
        rig.Reset();physical=parking=high=false;
        opened=glass=warning=raised=wipers=lit=false;door=window=hood=arm=wipe=0.;
        for(auto& w:wheels)w={};
        Locate({x,road.surface.body.TangentHeight(x,z),z});
        if constexpr(gt){
            driver.Reset(road);
            driver.exterior=false;
            driver.Place(road,d);
            radio.control={};
            radio.control.box.ratios=CanadaDrive::ratios;
            radio.control.box.clutch.manual=true;
            radio.control.box.clutch.gear=1;
        }
        if constexpr(truck)driver.ClearControls();
        Animate(0.);
    }
    WorldPoint RoadOrigin()const{return boat?road.origin+road.up*spx.y:road.Position();}
    uint32_t RoadRoot()const{return root;}
    uint32_t RoadLamp()const{return Invalid;}
    WorldPoint WorldSeat()const{
        const auto p=TransformDirection(Driver(),Rotation());
        return RoadOrigin()+WorldPoint{p.x,p.y,p.z};
    }
    XMFLOAT3 SeatPosition()const{auto p=WorldSeat();return {float(p.x),float(p.y),float(p.z)};}
    bool Mounted()const{return rider.Occupied();}
    bool Seated()const{return rider.Seated();}
    bool Running()const{return rider.Running();}
    void LeaveSeat(){rig.Reset();physical=false;if constexpr(gt||truck)driver.ClearControls();rider.ResetSeat();d.speed=0.;last=0;}
    void Start(){}
    void StartTour(const Pose& raw) requires(gt){
        camera.Anchor(raw);rider.StartDriving();driver.exterior=false;
    }
    bool RadioOn()const requires(gt){return Seated()&&radio.control.powered;}
    double Station()const requires(gt){return driver.station;}
    double RoadSpeed()const requires(gt){return std::abs(d.speed)*3.6*driver.factor;}
    double Altitude()const requires(gt){return road.support.height;}
    double Grade()const requires(gt){return -100.*std::tan(road.support.pitch);}
    int Gear()const requires(gt){return radio.control.box.gear;}
    double Grip()const requires(gt){return d.adhesion;}
    bool HandLampActive()const{return false;}
    void ToggleHandLamp(){}
    void UpdateHandLamp(const PoseActionState&,FXMMATRIX){}
    void AdjustLight(SceneLight&)const{}
    void AppendPilotLamps(RenderScene&)const{}
    void AppendWorldLights(RenderScene& scene,const std::vector<XMFLOAT4X4>& world)const{
        if(boat||!Running())return;
        const auto rot=Rotation();
        const auto at=[&](XMFLOAT3 v){
            const auto q=TransformDirection(v,rot);
            const auto p=RoadOrigin()+WorldPoint{q.x,q.y,q.z};
            return XMFLOAT3{float(p.x),float(p.y),float(p.z)};
        };
        for(unsigned i=0;i<2;++i){
            const float side=i?1.f:-1.f;
            if(lit){
                SceneLight lamp{};ConfigureRoadHeadlamp(lamp);
                lamp.id=0x640040f0u+uint32_t(Kind)*4096u+i;lamp.flags=1u;
                lamp.direction=TransformDirection({0,-.06f,.9982f},rot);
                lamp.position=at(bus?XMFLOAT3{.94f*side,.94f,1.25f}:XMFLOAT3{.50f*side,.61f,2.17f});
                const auto it=ids.find(bus?(i?"HEADLIGHT_R":"HEADLIGHT_L"):(i?"CIVIC_LAMP_HEAD_R":"CIVIC_LAMP_HEAD_L"));
                if(it!=ids.end()&&it->second<world.size()){
                    const auto& m=world[it->second];
                    lamp.position={m._41+.15f*lamp.direction.x,m._42+.15f*lamp.direction.y,-m._43+.15f*lamp.direction.z};
                }
                if constexpr(gt){
                    lamp.position=at({.58f*side,.635f,2.09f});
                }
                if(high||(gt&&driver.console.state[GT94::Lights]==3)){
                    lamp.power=1200.f;lamp.radius=88.f;
                    lamp.direction=TransformDirection({0,-.015f,.99989f},rot);
                }
                scene.lights.push_back(lamp);
            }
            if(rig.Flash(i?1:-1)){
                G27::Signal(scene,at(truck?XMFLOAT3{side*1.01f,1.02f,1.26f}:XMFLOAT3{side*.8f,.49f,2.10f}),
                            TransformDirection({0,0,1},rot));
                G27::Signal(scene,at(truck?XMFLOAT3{side*.53f,.75f,-6.75f}:XMFLOAT3{side*.78f,.65f,-2.08f}),
                            TransformDirection({0,0,-1},rot));
            }
            if(lit||d.brake>.05||warning){
                const auto tail=at(truck?XMFLOAT3{.475f*side,.754f,-6.75f}:bus?XMFLOAT3{.99f*side,1.22f,-10.f}:XMFLOAT3{.64f*side,.75f,-2.08f});
                scene.microLights.push_back(RoadTailEmitter(tail,TransformDirection({0,0,-1},rot),
                    d.brake>.05||warning?1.f:.26f));
            }
        }
        scene.lightCount=uint32_t(scene.lights.size());
    }
    void IdleInteraction(const FrameInput& f){
        const auto& a=StandardVrActions();
        rider.Update(f.focused,false,f.Analog(a.grab,0),f.Analog(a.grab,1),false,f.targetDisplayTime);last=0;
    }
    TrackingMapping Mapping(){
        return {this,nullptr,[](void* ptr,TrackingEvent e){
            auto& self=*static_cast<CanadaSession*>(ptr);self.last=0;self.camera.ResetTracking(e);
        }};
    }
    void Tick(FrameInput& f,const Pose* raw,XMFLOAT4X4& out,const XMFLOAT4X4* walking){
        const auto& a=StandardVrActions();
        const bool active=f.focused&&raw;
        const auto event=rider.Update(active,walking!=nullptr,f.Analog(a.grab,0),f.Analog(a.grab,1),f.Down(a.shuttle,1),f.targetDisplayTime);
        if(event==VehicleInteraction::Event::Board&&raw)camera.Anchor(*raw);
        camera.UpdateAnchor(raw,false);
        if constexpr(gt||truck)if(!active||event==VehicleInteraction::Event::Board)driver.held=0;
        const double dt=active&&last?std::clamp(double(f.targetDisplayTime-last)*1.e-9,0.,.08):0.;
        last=active?f.targetDisplayTime:0;
        if(event==VehicleInteraction::Event::Leave){if constexpr(gt||truck)driver.ClearControls();d.speed=0.;spx.vx=spx.vz=0.;}
        if constexpr(gt||truck){
            if(!active||!Seated()){
                if(rig.driving)driver.ClearControls();
                rig.Reset();physical=false;
            }
            else{
                const auto previousDevice=rig.input.device;
                rig.Update(G27::Read(),dt,d.speed,d.gear,gt?6:4,gt&&driver.console.selected==GT94::Rescue,gt&&driver.console.mapOpen,gt);
                if(previousDevice&&previousDevice!=rig.input.device){driver.ClearControls();parking=false;}
                if(!rig.input.device)parking=false;
                if(rig.startStop&&event!=VehicleInteraction::Event::Start){
                    rider.ToggleIgnition();
                    d.speed=d.throttle=d.load=0.;d.rpm=Running()?(gt?550.:700.):0.;
                    if constexpr(gt){
                        const bool rally=d.rally;
                        const double yaw=d.yaw,rpm=d.rpm;
                        d={};d.gt=true;d.rally=rally;d.yaw=yaw;d.rpm=rpm;
                    }
                    d.diesel.reset();driver.ClearControls();timeLeft=0.;
                }
                if constexpr(gt)if(Running()&&(rig.startStop||event==VehicleInteraction::Event::Start))
                    rig.Automatic();
                if(rig.Edge(G27::Wiper))wipers=!wipers;
                if constexpr(truck)TruckControls();
            }
        }
        if constexpr(gt)if(!active||!Seated()){
            radio.control.Release();
            if(!Seated())radio.control.powered=false;
        }
        if(active&&Seated()){
            const auto input=f.Vector(a.move);
            double gas=f.Analog(a.secondary,1),reverse=f.Analog(a.primary,0);
            physical=rig.driving&&!rig.input.pad;
            const bool pad=rig.driving&&rig.input.pad&&gas<.05&&reverse<.05&&
                std::max(f.Analog(a.grab,0),f.Analog(a.grab,1))<.1f;
            if(physical||pad){gas=rig.input.gas;reverse=rig.input.brake;}
            if constexpr(gt){
                auto& c=radio.control;
                auto& box=c.box;
                box.speed=d.speed;
                box.shaftRpm=std::abs(d.speed)*60.*CanadaDrive::axle/(2.*std::numbers::pi*d.Radius());
                const auto aim=f.Vector(a.turn);
                if(!driver.exterior){
                    if(std::abs(aim.x)>.21f)driver.lookYaw=std::remainder(driver.lookYaw+1.6*dt*aim.x,2.*std::numbers::pi);
                    if(std::abs(aim.y)>.21f)driver.lookPitch=std::clamp(driver.lookPitch-1.25*dt*aim.y,-1.15,1.15);
                }
                // The left stick belongs to the CRT. Selecting a tile cannot steer the car.
                radio.Read(f,CabinSeat(),dt,!physical&&!pad,0.);
                driver.wheel=physical||pad?rig.Steering():c.turn;
                if(c.held[1]==GtGesture::Main||box.park)driver.console.state[GT94::Drive]=0;
                if(driver.Input(f,road,d,rig,event==VehicleInteraction::Event::Feature)){
                    for(auto& tyre:wheels)tyre={};
                    timeLeft=0.;
                }
                radio.virtualBox=!physical&&!pad&&!driver.console.state[GT94::Drive];
                if(physical||pad)box.park=false;
                lit=driver.console.state[GT94::Lights]>=2;
            }else if constexpr(truck){
                driver.Hands(f,camera,dt);
                if(std::abs(d.speed)<.15){
                    if(event==VehicleInteraction::Event::Feature)opened=!opened;
                    if(f.Pressed(a.gravity,0))raised=!raised;
                }
                if(f.Pressed(a.vehicleRearBrake,1)){
                    if(input.y>.55f)glass=!glass;
                    else lit=!lit;
                }
            }else if(boat){
                if(event==VehicleInteraction::Event::Feature)slow=!slow;
            }else{
                if(std::abs(d.speed)<.15){
                    if(event==VehicleInteraction::Event::Feature)opened=!opened;
                    if(f.Pressed(a.gravity,0))raised=!raised;
                }
                if(f.Pressed(a.vehicleRearBrake,1)){
                    if(input.y<-.55f)lit=!lit;
                    else if(input.y>.55f)glass=!glass;
                    else if(bus){if(std::abs(d.speed)<.15)warning=!warning;}
                    else wipers=!wipers;
                }
            }
            if(Running()){
                timeLeft+=dt;
                while(timeLeft>=SpxDynamics::tick){
                    timeLeft-=SpxDynamics::tick;
                    if(boat)WaterStep(input.x,input.y,reverse>.12f?0.:slow?.32*gas:gas);
                    else LandStep(SpxDynamics::tick,physical||pad?rig.Steering():
                        gt||(truck&&driver.held)?driver.wheel:input.x,gas,reverse);
                }
            }
            if constexpr(gt)if(Running()&&dt>0.){
                nextDriveLog-=dt;
                if(nextDriveLog<=0.){
                    nextDriveLog=1.;
                    char line[360];
                    std::snprintf(line,sizeof line,
                        "GT94 source=%s mode=%s gate=%d gear=%d kmh=%.1f rpm=%.0f gas=%.3f brake=%.3f clutchPedal=%.3f lock=%.2f torqueNm=%.1f boostBar=%.2f grade=%.3f soilN=%.0f grip=%.2f\r\n",
                        driver.console.state[GT94::Drive]?"crt":physical?"g27":pad?"pad":"quest",
                        radio.virtualBox?"vr-H":rig.manual?"H":rig.hold>0.?"paddle":"auto",rig.input.Gate(),d.gear,d.speed*3.6,d.rpm,
                        d.throttle,d.brake,rig.input.clutch,d.lock,d.torqueNm,d.boost,-std::tan(road.support.pitch),d.drag,d.adhesion);
                    DiagnosticLine(line);
                }
            }
            Animate(dt);
            if constexpr(gt)if(!driver.exterior)radio.Fit(f,CabinSeat(),1.18*driver.wheel);
        }
        auto head=Driver();
        if(!Mounted())head=boat?XMFLOAT3{0,1.60f,-1.95f}:XMFLOAT3{bus?-1.63f:-1.18f,1.60f,head.z};
        auto m=camera.Local(head.y,head.z)*XMMatrixTranslation(head.x,0,0)*Rotation();
        if constexpr(gt||truck)if(Mounted()&&!driver.exterior){
            m=camera.Local(0,0)*XMMatrixRotationRollPitchYaw(float(driver.lookPitch),float(driver.lookYaw),0)*
              XMMatrixTranslation(head.x,head.y,head.z)*Rotation();
        }
        const auto p=TransformPoint({0,0,0},m);
        const auto eye=RoadOrigin()+WorldPoint{p.x,p.y,p.z};
        m.r[3]=XMVectorSet(float(eye.x),float(eye.y),float(eye.z),1.f);
        XMStoreFloat4x4(&out,m);
        f.trackingResidual=eye-WorldPoint{out._41,out._42,out._43};
        if(raw)f.head=FromMatrix(Matrix(*raw)*m);
        const auto listener=raw?Matrix(f.head):m;
        const auto nose=TransformDirection({0,0,1},Rotation());
        const auto axis=[&](XMFLOAT3 v){
            const auto w=TransformDirection(v,listener);
            return nose.x*w.x+nose.y*w.y+nose.z*w.z;
        };
        headSide=axis({1,0,0});headForward=axis({0,0,1});
        f.trackingRevision=camera.Revision();
    }
    std::array<GrassWheel,4> GrassWheels()const{
        std::array<GrassWheel,4> out{};
        if(boat)return out;
        const auto rot=Rotation();const auto dir=TransformDirection({0,0,d.speed<0.?-1.f:1.f},rot);
        for(int i=0;i<4;++i){
            const auto v=TransformDirection({float((i%2?.5:-.5)*d.Track(i<2)),0,float(i<2?d.Front():d.Rear())},rot);
            const auto p=RoadOrigin()+WorldPoint{v.x,v.y,v.z};
            const XMFLOAT3 center{float(p.x),float(p.y),float(p.z)};
            out[i]={center,gt?float(i<2?(d.rally?.1125:.1225):(d.rally?.1375:.1575)):truck?(i<2?.1285f:.29208f):bus?.18f:.088f,true,dir,0,p-WorldPoint{center.x,center.y,center.z}};
        }
        return out;
    }
    std::array<double,3> TyreWork()const requires(gt||truck){
        // Physical speed only, never the trip multiplier.
        return {d.speed,d.brake,d.slipSpeed};
    }
    EngineTelemetry EngineSound()const{
        EngineTelemetry t{};
        if(boat){t.rpm=float(spx.rpm);t.throttle=float(spx.throttle);t.jetWet=float(spx.pump);
            t.combustionLoad=float(spx.throttle*(.24+.76*spx.pump));}
        else{t.rpm=float(d.rpm);t.throttle=float(d.throttle);t.combustionLoad=float(d.load);
            t.gear=d.gear;t.fanRpm=float(d.diesel.turboRpm);t.toolLoad=float(std::abs(d.diesel.slip));}
        t.headSide=headSide;t.headForward=headForward;
        if constexpr(!boat){
            t.rollingSpeed=float(std::abs(d.speed));t.steer=float(d.steer);
            t.slipSpeed=float(d.slipSpeed);t.braking=float(d.brake);
        }
        if constexpr(gt||truck)t.exterior=driver.exterior;
        if constexpr(!boat&&!gt)t.aperture=unsigned(glass||opened);
        if constexpr(gt){
            d.Sound(t);t.aperture=unsigned(driver.console.Glass());
        }
        return t;
    }
};
}
