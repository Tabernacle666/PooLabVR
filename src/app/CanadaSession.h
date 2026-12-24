#pragma once
#include "SpxWater.h"
#include "CanadaDrive.h"
#include "G27Cab.h"
#include "Gt94Driver.h"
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
    unsigned ruby=Invalid,ivory=Invalid,tailOn=Invalid,stopOn=Invalid,headOn=Invalid;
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
            if(const auto it=ids.find("GT_BACKREST");it!=ids.end()){
                // Positive seat travel is forward, opposite the GLB Z axis.
                const float travel=std::max(0.f,-.01f*float(driver.console.forwardCm));
                const float tilt=std::min(travel/.80f,.48f);
                const auto hinge=XMVectorSet(0,.410f,.405f,0);
                const auto eye=XMVectorSet(0,.37f,.18f,0);
                const auto rot=XMQuaternionRotationRollPitchYaw(tilt,0,0);
                const auto slide=travel-XMVectorGetZ(XMVectorSubtract(XMVector3Rotate(eye,rot),eye));
                auto& back=nodes[it->second].pose;
                XMStoreFloat4(&back.q,rot);
                XMStoreFloat3(&back.p,XMVectorAdd(XMVectorSubtract(hinge,XMVector3Rotate(hinge,rot)),XMVectorSet(0,0,slide,0)));
            }
            Rotate("STEERING",0,0,physical?-7.854*rig.input.steer:-1.18*driver.wheel);
            // Parent space, +Z towards the driver. Rotate the column arm
            // about its lower joint, then carry the steered hub with it.
            if(const auto it=ids.find("STEERING");it!=ids.end()){
                const auto i=it->second;
                const auto arm=XMVectorSet(0,.16f,.36f,0);
                const auto joint=XMVectorSubtract(XMLoadFloat3(&original[i].pose.p),arm);
                const auto tilt=XMQuaternionRotationRollPitchYaw(-float(driver.console.tiltDeg)*XM_PI/180.f,0,0);
                auto& hub=nodes[i].pose;
                XMStoreFloat3(&hub.p,XMVectorAdd(joint,XMVector3Rotate(arm,tilt)));
                XMStoreFloat4(&hub.q,XMQuaternionMultiply(XMLoadFloat4(&hub.q),tilt));
            }
            display.Show(driver.visible,rig,d.gear,Running());
            blades.Sweep(nodes,wipe);
            for(const auto& side:blades.parts)for(auto id:side)driver.visible[id]=true;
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
        const auto water=SpxColumn(road.surface,road.origin);
        spx.y=water.bed+water.depth-.21;
        spx.yaw=std::atan2(EarthGeo::Dot(departure,road.right),EarthGeo::Dot(departure,road.forward));
        Animate(0.);
    }
    void WaterStep(double helm,double lean,double gas){
        const auto read=[&](double x,double z){
            return SpxColumn(road.surface,road.origin+road.right*x+road.forward*z);
        };
        spx.Step(read,true,{helm,lean,gas});
        road.Move(spx.x,spx.z);spx.x=spx.z=0.;
        wake-=SpxDynamics::tick;
        if(ActivePlanetSoil&&wake<=0.&&spx.pump>.1&&spx.Speed()>1.){
            const double sn=std::sin(spx.yaw),cs=std::cos(spx.yaw);
            const auto stern=road.origin-(road.right*sn+road.forward*cs)*1.2;
            const auto water=SpxColumn(road.surface,stern);
            if(water.depth>0.)ActivePlanetSoil->JetWake(stern+road.up*(water.bed+water.depth+.014),
                road.right*cs-road.forward*sn,spx.Speed(),spx.throttle);
            wake=.055;
        }
    }
    std::shared_ptr<EarthSoilAdmission::Region> gtRegion;
    AtcSoilDrive gtFirm{AtcSoilSetup{}};
    bool gtStarted{};
    void ResetGTContact(){
        if(gtRegion){
            gtRegion->mobility.ReleaseTreads();
            gtRegion->GTDrive().ClearContacts();
            gtRegion.reset();
        }
        gtFirm.ClearContacts();gtStarted=false;d.motion={};
    }
    void GTLandStep(double dt,double steering,double gas,double reverse){
        if(driver.Transit(road,d,dt)){if(gtStarted)ResetGTContact();return;}
        const auto pos=road.Position(),forward=road.forward*std::cos(d.yaw)+road.right*std::sin(d.yaw);
        const auto heading=[&](const auto& region){
            return region?std::atan2(EarthGeo::Dot(forward,region->east),EarthGeo::Dot(forward,region->north)):d.yaw;
        };
        if(ActivePlanetSoil&&(!gtRegion||!ActivePlanetSoil->Supports(*gtRegion,pos))){
            const auto layer=gtRegion?gtRegion->key.layer:BridgeTrial::Layer::Planet;
            auto next=ActivePlanetSoil->AcquireChassis(pos,layer);
            if(next!=gtRegion){
                auto& previous=gtRegion?gtRegion->GTDrive():gtFirm;
                auto& target=next?next->GTDrive():gtFirm;
                target.setup=d.GTSetup();
                target.ContinueFrom(previous,heading(next)-heading(gtRegion));
                previous.ClearContacts();
                if(gtRegion)gtRegion->mobility.ReleaseTreads();
                gtRegion=std::move(next);
            }
        }
        auto& contact=gtRegion?gtRegion->GTDrive():gtFirm;
        contact.setup=d.GTSetup();
        auto& m=d.motion;
        if(!gtStarted){
            m.frontOmega=m.rearOmega=d.speed/d.Radius();
            gtStarted=true;
        }
        m.forwardMps=d.speed;m.yaw=heading(gtRegion);
        if(gtRegion){
            const auto local=gtRegion->Local(road.origin);
            m.x=local.x;m.z=local.y;
        }else{
            road.Sample(d.yaw,{float(d.Front()),float(d.Rear()),float(d.Track(true)),float(d.Track(false))},nullptr,nullptr);
            gtFirm.SetRoadPlane(road.support.height,road.support.pitch,road.support.roll,d.yaw,road.waterDepth);
            m.x=m.z=0.;
        }
        if(driver.AutoStep(road,d,dt,reverse,contact)){
            // The pilot guides the lane. The tyre solver supplies longitudinal speed.
            m.yawRate=m.lateralMps=0.;
            if(!d.speed)ResetGTContact();
            return;
        }
        d.Step(dt,steering,gas,reverse,opened||raised||warning||parking,road.support.pitch,
               physical?&rig:nullptr,&contact);
        if(gtRegion){
            const auto h=gtRegion->east*std::sin(m.yaw)+gtRegion->north*std::cos(m.yaw);
            road.Locate(gtRegion->Position({m.x,m.z},0.));
            d.yaw=std::atan2(EarthGeo::Dot(h,road.right),EarthGeo::Dot(h,road.forward));
        }else{
            road.Move(m.x,m.z);d.yaw=m.yaw;
        }
        road.support={float(contact.BodyWorldHeight()),float(contact.BodyPitch()),float(contact.BodyRoll())};
        const auto before=road.origin;
        driver.ManualTrip(road,d,dt);
        if((road.origin-before).Length()>1.)ResetGTContact();
    }
    void LandStep(double dt,double steering,double gas,double reverse){
        if constexpr(gt){GTLandStep(dt,steering,gas,reverse);return;}
        d.Step(dt,steering,gas,reverse,opened||raised||warning||parking,road.support.pitch,
               physical?&rig:nullptr);
        const double sn=std::sin(d.yaw),cs=std::cos(d.yaw);
        const double turn=d.speed*std::tan(d.steer)/(d.Front()-d.Rear());
        road.Move((sn*d.speed-cs*turn*d.Rear())*dt,(cs*d.speed+sn*turn*d.Rear())*dt);

        road.Sample(d.yaw,{float(d.Front()),float(d.Rear()),float(d.Track(true)),float(d.Track(false))},nullptr,nullptr);
        d.drag=0.;d.adhesion=0.;
        double relief[4]{};
        for(int i=0;i<4;++i){
            const double x=(i%2?1.:-1.)*.5*d.Track(i<2),z=i<2?d.Front():d.Rear();
            const auto hub=road.origin+road.right*(x*cs+z*sn)+road.forward*(z*cs-x*sn);
            const double a=d.yaw+(i<2?d.steer:0.);
            const auto forward=road.right*std::sin(a)+road.forward*std::cos(a);
            const double v=d.speed-turn*x;
            const double load=d.Mass()*9.81*(truck?(i<2?.29:.21):i<2?(bus?.19:.30):(bus?.31:.20));
            constexpr unsigned order[]{0,3,1,2};
            const auto contact=Canada::touring?hub+road.up*road.support.height:hub;
            relief[i]=wheels[i].Step(ActivePlanetSoil,contact,forward,load,truck?(i<2?.257:.58416):bus?(i<2?.27:.52):.175,
                d.Radius(),v,v*(1.-d.brake*.35)+(i>=2?d.slipSpeed:0.),-d.spin[i],order[i],dt);
            if constexpr(truck){
                // Road.Sample gives the original atlas grade. Apply the cut
                // as well as the removable aggregate sampled by TouringTyre.
                const auto& r=wheels[i].region;
                if(r&&BridgeTrial::Road(r->key.layer)){
                    const auto uv=r->Local(hub);
                    relief[i]=r->soil.Height(uv)-r->NativeGround(uv)-wheels[i].sink;
                }
            }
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
    void SeatOffsets(double z,double h,double x,int tiltDeg) requires(gt){
        driver.console.forwardCm=int(std::lround(z*100.));
        driver.console.heightCm=int(std::lround(h*100.));
        driver.console.lateralCm=int(std::lround(x*100.));
        driver.console.tiltDeg=tiltDeg;
    }
    void RestoreCheck(int id,int drive) requires(gt){
        driver.StopAt(id,d);driver.shotDue=false;driver.saved=true;
        driver.console.selected=GT94::Drive;driver.console.state[GT94::Drive]=drive;
        Animate(0.);
    }
    Gt94Driver& Inspection() requires(gt){return driver;}
    GT94::Console& RoadControls() requires(gt){return driver.console;}
    const GT94::Console& Dashboard()const{return driver.console;}
    XMFLOAT2 PadLook()const{return {float(rig.input.lookX),float(rig.input.lookY)};}
    void WheelView(bool& exterior)const{rig.View(exterior,d.speed,true);}
    void Exterior(bool external){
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
            const auto glow=[&](unsigned source,XMFLOAT3 color){
                auto m=scene.materials[source];
                m.emissionMetallic={color.x,color.y,color.z,m.emissionMetallic.w};
                scene.materials.push_back(m);scene.materialNames.emplace_back("GT lens");
                return unsigned(scene.materials.size()-1);
            };
            const auto count=unsigned(scene.materialNames.size());
            for(unsigned i=0;i<count;++i){
                if(scene.materialNames[i]=="Ivoire"){
                    ivory=i;headOn=glow(i,{6.f,4.5f,2.6f});
                }else if(scene.materialNames[i]=="Rubis"){
                    ruby=i;tailOn=glow(i,{1.65f,.018f,.004f});stopOn=glow(i,{5.f,.04f,.006f});
                }
            }
            driver.AddMap(scene,root);
        }
        original=nodes=scene.nodes;
        for(unsigned i=0;i<scene.nodeNames.size();++i)ids.emplace(scene.nodeNames[i],i);
        if constexpr(gt)driver.Bind(ids,nodes.size());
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
    uint32_t LoadMaterial(uint32_t node,uint32_t fallback)const requires(gt){
        if(Running()&&fallback==ruby&&ruby!=Invalid){
            if(d.brake>.05)return stopOn;
            if(lit)return tailOn;
        }
        if(Running()&&lit&&ivory!=Invalid&&fallback==ivory&&node==driver.bulbs)return headOn;
        return fallback;
    }
    uint32_t LoadMaterial(uint32_t node,uint32_t fallback)const requires(truck){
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
        if constexpr(gt)ResetGTContact();
        for(auto& w:wheels)w={};
        Locate({x,road.surface.body.TangentHeight(x,z),z});
        if constexpr(gt){
            if(Canada::touring){
                Locate(road.surface.body.center+Canada::Spawn());
                const auto direction=Canada::Heading();
                d.yaw=std::atan2(EarthGeo::Dot(direction,road.right),EarthGeo::Dot(direction,road.forward));
            }
            driver.Reset(road);
        }
        if constexpr(truck)driver.ClearControls();
        Animate(0.);
    }
    double RouteStation()const requires(gt){return driver.onRoute?driver.station:-1.;}
    void CallGT(WorldPoint here,const Pose& raw,double saved) requires(gt){
        const auto& body=road.surface.body;
        const bool rally=d.rally;
        d={};d.gt=true;d.rally=rally;d.rpm=550.;
        if constexpr(gt)ResetGTContact();
        for(auto& w:wheels)w={};
        driver.CancelInspection();driver.ClearControls();driver.console.optionsOpen=driver.console.mapOpen=false;
        driver.console.held=true;driver.console.structure=-1;
        rig.Reset();physical=parking=false;last=0;timeLeft=0.;
        const auto site=Canada::At(here-body.center);
        if(saved>=0.||site.Distance()<260.){
            driver.station=saved>=0.?saved:site.station;
            driver.Place(road,d);
        }else{
            Locate(here);driver.onRoute=false;
        }
        rider.StartSeated();camera.Anchor(raw);Animate(0.);
    }
    void ParkTruck(WorldPoint p,WorldPoint heading) requires(truck){
        Relocate(float(p.x),float(p.z),0.f);
        Locate(p);
        d.yaw=std::atan2(EarthGeo::Dot(heading,road.right),EarthGeo::Dot(heading,road.forward));
        if(!Mounted())rider.StartParked();
        Animate(0.);
    }
    void ParkAtCut() requires(truck){
        constexpr auto layer=BridgeTrial::Layer::WestCut;
        const auto& body=road.surface.body;
        const BridgeTrial::Frame frame(body,layer);
        const auto p=body.center+frame.Point(BridgeTrial::LocalX(layer,BridgeTrial::TruckS),BridgeTrial::TruckZ);
        ParkTruck(p,frame.east);
        lit=true;
        Animate(0.);
    }
    bool OnTunnelRoad()const requires(truck){
        return wheels[0].region&&wheels[0].region->key.layer==BridgeTrial::Layer::Tunnel;
    }
    WorldPoint RoadOrigin()const{return boat?road.origin+road.up*spx.y:road.Position();}
    uint32_t RoadRoot()const{return root;}
    uint32_t RoadLamp()const{return Invalid;}
    const RiderCamera& ViewAnchor()const{return camera;}
    double ViewSpeed()const{return boat?spx.Speed():d.speed;}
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
                lamp.flags|=0x10000u; // Road beam, shared by the reflective sign material.
                lamp.direction=TransformDirection({0,-.06f,.9982f},rot);
                lamp.position=at(bus?XMFLOAT3{.94f*side,.94f,1.25f}:XMFLOAT3{.50f*side,.61f,2.17f});
                const auto it=ids.find(bus?(i?"HEADLIGHT_R":"HEADLIGHT_L"):(i?"CIVIC_LAMP_HEAD_R":"CIVIC_LAMP_HEAD_L"));
                if(it!=ids.end()&&it->second<world.size()){
                    const auto& m=world[it->second];
                    lamp.position={m._41+.15f*lamp.direction.x,m._42+.15f*lamp.direction.y,-m._43+.15f*lamp.direction.z};
                }
                if constexpr(gt){
                    lamp.position=at({.58f*side,.635f,2.09f});
                    // Aim the two dipped beams down the lane, clear of the bumper.
                    lamp.direction=TransformDirection({.025f*side,-.025f,.999375f},rot);
                    lamp.color={1.f,.84f,.65f};
                    lamp.innerCos=.988f;lamp.outerCos=.945f;
                    lamp.power=125.f;lamp.radius=40.f;
                }
                if(high||(gt&&driver.console.state[GT94::Lights]==3)){
                    lamp.power=gt?620.f:1200.f;lamp.radius=88.f;
                    if constexpr(gt){lamp.innerCos=.997f;lamp.outerCos=.976f;}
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
        if(event==VehicleInteraction::Event::Leave){if constexpr(gt)ResetGTContact();if constexpr(gt||truck)driver.ClearControls();d.speed=0.;spx.vx=spx.vz=0.;}
        if constexpr(gt||truck){
            if(!active||!Seated()){
                if(!Seated())driver.ClearControls();
                rig.Reset();physical=false;
            }
            else{
                const auto previousDevice=rig.input.device;
                rig.Update(G27::Read(),dt,d.speed,d.gear,gt?6:4,gt&&driver.console.selected==GT94::Rescue,gt&&driver.console.PanelOpen(),gt);
                // A background USB probe can outlast the report timeout.
                // Never zero the Quest wheel when an unrelated device disappears.
                if(previousDevice&&previousDevice!=rig.input.device)parking=false;
                if(!rig.input.device)parking=false;
                if(rig.startStop&&event!=VehicleInteraction::Event::Start){
                    rider.ToggleIgnition();
                    d.speed=d.throttle=d.load=0.;d.rpm=Running()?(gt?550.:700.):0.;
                    if constexpr(gt){
                        const bool rally=d.rally;
                        const double yaw=d.yaw,rpm=d.rpm;
                        d={};d.gt=true;d.rally=rally;d.yaw=yaw;d.rpm=rpm;ResetGTContact();
                    }
                    d.diesel.reset();driver.ClearControls();timeLeft=0.;
                }
                if constexpr(gt)if(Running()&&(rig.startStop||event==VehicleInteraction::Event::Start))
                    rig.Automatic();
                if(rig.Edge(G27::Wiper))wipers=!wipers;
                if constexpr(truck)TruckControls();
            }
        }
        if(active&&Seated()){
            const auto input=f.Vector(a.move);
            double gas=f.Analog(a.secondary,1),reverse=f.Analog(a.primary,0);
            const bool gripping=(f.PoseState(a.handPose,0).tracked&&f.Analog(a.grab,0)>=.10f)||
                (f.PoseState(a.handPose,1).tracked&&f.Analog(a.grab,1)>=.10f)||
                (gt&&driver.releaseTime>0.);
            if constexpr(gt){
                if(!f.PoseState(a.handPose,0).tracked)reverse=0.;
                if(!f.PoseState(a.handPose,1).tracked)gas=0.;
            }
            physical=rig.driving&&!rig.input.pad&&!gripping&&gas<.05&&reverse<.05;
            const bool pad=rig.driving&&rig.input.pad&&gas<.05&&reverse<.05&&!gripping;
            if(physical||pad){gas=rig.input.gas;reverse=rig.input.brake;}
            if constexpr(gt){
                driver.Hands(f,camera,dt);
                if(physical||pad)driver.wheel=rig.Steering();
                if(driver.Input(f,road,d,rig,event==VehicleInteraction::Event::Feature,dt)){
                    ResetGTContact();
                    timeLeft=0.;
                }
                if(driver.console.surfaceStep){
                    if(ActivePlanetSoil)ActivePlanetSoil->CycleRoad(driver.console.surfaceStep);
                    driver.console.surfaceStep=0;
                }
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
            if(Running()||(gt&&driver.Crossing())){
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
                        "GT94 source=%s mode=%s gate=%d gear=%d kmh=%.1f rpm=%.0f gas=%.3f brake=%.3f clutchPedal=%.3f lock=%.2f torqueNm=%.1f boostBar=%.2f grade=%.3f lateral_mps=%.3f yaw_rad_s=%.3f wheel=%.3f steer_rad=%.3f hands=%u\r\n",
                        driver.console.state[GT94::Drive]?"crt":physical?"g27":pad?"pad":"quest",
                        rig.manual?"H":rig.hold>0.?"paddle":"auto",rig.input.Gate(),d.gear,d.speed*3.6,d.rpm,
                        d.throttle,d.brake,rig.input.clutch,d.lock,d.torqueNm,d.boost,-std::tan(road.support.pitch),d.motion.lateralMps,d.motion.yawRate,driver.wheel,d.steer,driver.held);
                    DiagnosticLine(line);
                }
            }
            Animate(dt);
        }
        auto head=Driver();
        if(!Mounted())head=boat?XMFLOAT3{0,1.60f,-1.95f}:XMFLOAT3{bus?-1.63f:-1.18f,1.60f,head.z};
        auto m=camera.Local(head.y,head.z)*XMMatrixTranslation(head.x,0,0)*Rotation();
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
