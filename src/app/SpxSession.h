#pragma once
#include "SpxWater.h"
#include "PlanetRoad.h"
#include "EarthSoilAdmission.h"
#include "VehicleEngineDsp.h"
#include "VehicleRiderCamera.h"
#include "VehicleInteraction.h"
#include "VehicleGrassWheel.h"
#include "Assets.h"
#include <unordered_map>

namespace OASIS::VehicleLab {
class SpxSession final {
    const std::vector<SceneNode>& original;
    std::vector<SceneNode> nodes;
    std::unordered_map<std::string_view,unsigned> ids;
    unsigned root{};
    PlanetRoad road{};
    VehicleInteraction rider;
    RiderCamera camera;
    SpxDynamics spx{};
    double timeLeft{},wake{};
    bool slow{};
    int64_t last{};
    void Rotate(std::string_view name,double pitch,double yaw=0,double roll=0){
        const auto it=ids.find(name);if(it==ids.end())return;
        const auto i=it->second;
        XMStoreFloat4(&nodes[i].pose.q,XMQuaternionMultiply(
            XMQuaternionRotationRollPitchYaw(float(pitch),float(yaw),float(roll)),XMLoadFloat4(&original[i].pose.q)));
    }
    XMMATRIX Rotation()const{
        return XMMatrixRotationRollPitchYaw(float(-spx.pitch),float(spx.yaw),float(spx.roll))*road.Basis();
    }
    static XMFLOAT3 Driver(){return {0,1.284f,-.128f};}
    void Animate(){
        const auto q=FromMatrix(Rotation()).q;
        nodes[root].pose.q={-q.x,-q.y,q.z,q.w};
        Rotate("SPX_HANDLEBAR",0,-.42*spx.steer);
        Rotate("SPX_STEER_NOZZLE",0,-.34*spx.steer);
        Rotate("SPX_THROTTLE",0,-.45*spx.throttle);
        Rotate("SPX_IMPELLER",0,0,spx.phase);
    }
    void WaterStep(SpxDynamics::Helm helm){
        spx.Step([&](double x,double z){
            return SpxColumn(road.surface,road.origin+road.right*x+road.forward*z);
        },true,helm);
        road.Move(spx.x,spx.z);
        spx.x=spx.z=0.;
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
public:
    static constexpr bool SupportsHandLamp=false;
    static constexpr EngineModel SoundModel=EngineModel::Rotax657;
    SpxSession(SceneData& scene,XMFLOAT4,bool,const void*,std::optional<float>(*)(const void*,XMFLOAT3))
        :original(scene.nodes),nodes(original){
        for(unsigned i=0;i<scene.nodeNames.size();++i)ids.emplace(scene.nodeNames[i],i);
        root=ids.at("SPX_ROOT");
        scene.liveNodePoses=&nodes;
    }
    void BindSurface(Planet body,double half){road.surface={body,half};}
    void Relocate(float,float,float){
        const auto berth=MarineSurvey::enabled?MarineSurvey::Site().Radial(0.,MarineSurvey::Berth):KenogamiLaunch::Berth();
        const auto course=MarineSurvey::enabled?MarineSurvey::Site().north:KenogamiLaunch::Course();
        const auto& body=road.surface.body;
        road.up=body.Up(body.center+berth);
        road.right=EarthGeo::LongitudeEast(EarthGeo::Geographic(berth).lon);
        road.Locate(body.center+berth);
        slow=false;spx={};wake=timeLeft=0.;last=0;
        const auto water=SpxColumn(road.surface,road.origin);
        spx.y=water.bed+water.depth-.21;
        spx.yaw=std::atan2(EarthGeo::Dot(course,road.right),EarthGeo::Dot(course,road.forward));
        if(!Mounted())rider.StartParked();
        Animate();
    }
    void Start(){rider.StartParked();}
    WorldPoint RoadOrigin()const{return road.origin+road.up*spx.y;}
    uint32_t RoadRoot()const{return root;}
    uint32_t RoadLamp()const{return Invalid;}
    const RiderCamera& ViewAnchor()const{return camera;}
    double ViewSpeed()const{return spx.Speed();}
    WorldPoint WorldSeat()const{
        const auto p=TransformDirection(Driver(),Rotation());
        return RoadOrigin()+WorldPoint{p.x,p.y,p.z};
    }
    XMFLOAT3 SeatPosition()const{auto p=WorldSeat();return {float(p.x),float(p.y),float(p.z)};}
    bool Mounted()const{return rider.Occupied();}
    bool Seated()const{return rider.Seated();}
    bool Running()const{return rider.Running();}
    bool HandLampActive()const{return false;}
    void ToggleHandLamp(){}
    void UpdateHandLamp(const PoseActionState&,FXMMATRIX){}
    void AdjustLight(SceneLight&)const{}
    void AppendPilotLamps(RenderScene&)const{}
    void LeaveSeat(){
        rider.StartParked();
        spx.vx=spx.vz=spx.turn=spx.throttle=spx.steer=0.;
        spx.rpm=SpxDynamics::idle;
        last=0;
        Animate();
    }
    std::array<GrassWheel,4> GrassWheels()const{return {};}
    EngineTelemetry EngineSound()const{
        return {float(spx.rpm),float(spx.throttle),float(spx.throttle*(.24+.76*spx.pump)),
                1.f,false,float(spx.pump)};
    }
    void IdleInteraction(const FrameInput& f){
        const auto& a=StandardVrActions();
        rider.Update(f.focused,false,f.Analog(a.grab,0),f.Analog(a.grab,1),false,f.targetDisplayTime);last=0;
    }
    TrackingMapping Mapping(){
        return {this,nullptr,[](void* ptr,TrackingEvent e){
            auto& self=*static_cast<SpxSession*>(ptr);self.last=0;self.camera.ResetTracking(e);
        }};
    }
    void Tick(FrameInput& f,const Pose* raw,XMFLOAT4X4& out,const XMFLOAT4X4* walking){
        const auto& a=StandardVrActions();
        const bool active=f.focused&&raw;
        const auto event=rider.Update(active,walking!=nullptr,f.Analog(a.grab,0),f.Analog(a.grab,1),f.Down(a.shuttle,1),f.targetDisplayTime);
        if(event==VehicleInteraction::Event::Board&&raw)camera.Anchor(*raw);
        camera.UpdateAnchor(raw,false);
        const double dt=active&&last?std::clamp(double(f.targetDisplayTime-last)*1.e-9,0.,.08):0.;
        last=active?f.targetDisplayTime:0;
        if(event==VehicleInteraction::Event::Leave)LeaveSeat();
        if(event==VehicleInteraction::Event::Feature)slow=!slow;
        if(active&&Seated()&&Running()){
            const auto input=f.Vector(a.move);
            const double gas=f.Analog(a.secondary,1);
            timeLeft+=dt;
            while(timeLeft>=SpxDynamics::tick){
                WaterStep({input.x,input.y,slow?.32*gas:gas,f.Analog(a.primary,0)});
                timeLeft-=SpxDynamics::tick;
            }
            Animate();
        }
        const auto head=Mounted()?Driver():XMFLOAT3{0,1.60f,-1.95f};
        auto m=camera.Local(head.y,head.z)*Rotation();
        const auto p=TransformPoint({0,0,0},m);
        const auto eye=RoadOrigin()+WorldPoint{p.x,p.y,p.z};
        m.r[3]=XMVectorSet(float(eye.x),float(eye.y),float(eye.z),1.f);
        XMStoreFloat4x4(&out,m);
        f.trackingResidual=eye-WorldPoint{out._41,out._42,out._43};
        if(raw)f.head=FromMatrix(Matrix(*raw)*m);
        f.trackingRevision=camera.Revision();
    }
};
}
