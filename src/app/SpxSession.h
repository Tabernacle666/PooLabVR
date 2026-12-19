#pragma once
#include "SpxDynamics.h"
#include "VehicleEngineDsp.h"
#include "VehicleGrassWheel.h"
#include "LocalCoop.h"
#include "EarthSoilAdmission.h"
#include "Assets.h"

namespace OASIS::VehicleLab {
// One flat-only rig. The two listeners and both cameras share this state.
class SpxSession {
    std::vector<SceneNode> rest_,poses_;
    uint32_t root_,bar_,trigger_,nozzle_,impeller_;
    XMFLOAT3 driver_;
    SpxDynamics boat_{};
    WorldPoint origin_{};
    bool seated_{},placed_{};
    int64_t last_{};
    double remainder_{},wake_{};

    XMMATRIX Rotation()const{
        const auto axis=[](WorldPoint a){return XMVectorSet(float(a.x),float(a.y),float(a.z),0.f);};
        const XMMATRIX basis(axis(Yard::East()),axis(Yard::Up()),axis(Yard::North()),XMVectorSet(0,0,0,1));
        return XMMatrixRotationRollPitchYaw(float(-boat_.pitch),float(boat_.yaw),float(boat_.roll))*basis;
    }
    void Rotate(uint32_t id,double angle){
        const auto rest=XMLoadFloat4(&rest_[id].pose.q);
        XMStoreFloat4(&poses_[id].pose.q,XMQuaternionMultiply(XMQuaternionRotationRollPitchYaw(0,float(angle),0),rest));
    }
    void Publish(){
        auto& root=poses_[root_].pose;
        const auto q=FromMatrix(Rotation()).q;
        root.q={-q.x,-q.y,q.z,q.w};
        root.p={float(origin_.x),float(origin_.y),float(-origin_.z)};
        Rotate(bar_,-.42*boat_.steer);
        Rotate(nozzle_,-.34*boat_.steer);
        Rotate(trigger_,-.45*boat_.throttle);
        Rotate(impeller_,boat_.phase);
    }
    void Wake(EarthSoilAdmission& earth,const EarthSoilAdmission::Region& region){
        const double speed=boat_.Speed(),flow=boat_.thrust/3200.;
        if(speed<.15&&flow<.025)return;
        const double sn=std::sin(boat_.yaw),cs=std::cos(boat_.yaw);
        const auto forward=region.east*sn+region.north*cs;
        const auto right=region.east*cs-region.north*sn;
        for(double side:{-.42,.42}){
            const Matter::Tangent2 p{Yard::Mid+boat_.x-.62*sn+side*cs,Yard::Mid+boat_.z-.62*cs-side*sn};
            earth.Ring(region,p,std::clamp(.27+.10*speed,.30,1.1));
        }
        if(flow>.025){
            Matter::SoilHistory water{};water.waterFraction=1.;
            const auto direction=forward*(-std::cos(.34*boat_.steer))-right*std::sin(.34*boat_.steer);
            earth.Scatter(origin_-forward*1.23+region.up*(.199-1.23*boat_.pitch),region.up,direction,water,1.+6.*flow);
        }
    }
public:
    static constexpr auto SoundModel=EngineModel::Rotax657;
    static constexpr bool SupportsHandLamp=false;
    SpxSession(SceneData& scene,XMFLOAT4,bool,const void*,std::optional<float>(*)(const void*,XMFLOAT3))
        :rest_(scene.nodes),poses_(scene.nodes){
        const auto node=[&](std::string_view name){
            for(uint32_t i=0;i<scene.nodeNames.size();++i)
                if(scene.nodeNames[i]==name&&!rest_[i].matrixOnly)return i;
            Fail("PATCH-015 SPX rig node missing");
        };
        root_=node("SPX_ROOT");bar_=node("SPX_HANDLEBAR");trigger_=node("SPX_THROTTLE");
        nozzle_=node("SPX_STEER_NOZZLE");impeller_=node("SPX_IMPELLER");
        driver_=rest_[node("SPX_RIDER_DRIVER")].pose.p;
        driver_.z=-driver_.z;
        scene.liveNodePoses=&poses_;
    }
    void Relocate(float,float,float){
        boat_={};placed_=false;last_=0;remainder_=wake_=0.;
    }
    void TickLocal(FrameInput& frame,const Coop::Command& c,bool riding){
        auto& earth=*ActivePlanetSoil;
        const auto& region=earth.YardRegion();
        const auto sample=[&](double x,double z){
            const Matter::Tangent2 p{Yard::Mid+x,Yard::Mid+z};
            return SpxDynamics::Sample{region.soil.Height(p),region.patch.WaterDepth(region.patch.Key(p))};
        };
        if(!placed_){
            const auto centre=sample(0,0);
            boat_.y=centre.bed+std::max(0.,centre.depth-.22);
            placed_=true;
        }
        seated_=riding;
        const double dt=last_?std::clamp(double(frame.targetDisplayTime-last_)*1.e-9,0.,.05):0.;
        last_=frame.targetDisplayTime;
        remainder_+=dt;
        while(remainder_>=SpxDynamics::tick){
            boat_.Step(sample,riding,c);
            remainder_-=SpxDynamics::tick;
        }
        origin_=region.Position({Yard::Mid+boat_.x,Yard::Mid+boat_.z},boat_.y);
        Publish();
        wake_+=dt;
        if(wake_>=1./24.){wake_=std::fmod(wake_,1./24.);Wake(earth,region);}
        if(!riding)return;
        const auto offset=TransformDirection({driver_.x,driver_.y+.55f+c.Height(),driver_.z+c.Fore()},Rotation());
        const auto eye=origin_+WorldPoint{offset.x,offset.y,offset.z};
        frame.head=FromMatrix(Rotation());
        frame.head.p={float(eye.x),float(eye.y),float(eye.z)};
        frame.headResidual=eye-WorldPoint{frame.head.p.x,frame.head.p.y,frame.head.p.z};
    }
    WorldPoint RoadOrigin()const{return origin_;}
    uint32_t RoadRoot()const{return root_;}
    WorldPoint WorldSeat()const{
        const auto d=TransformDirection({driver_.x,driver_.y+.55f,driver_.z},Rotation());
        return origin_+WorldPoint{d.x,d.y,d.z};
    }
    XMFLOAT3 SeatPosition()const{const auto s=WorldSeat();return {float(s.x),float(s.y),float(s.z)};}
    EngineTelemetry EngineSound()const{
        EngineTelemetry sound{};
        sound.rpm=float(boat_.rpm);
        sound.throttle=float(boat_.throttle);
        sound.combustionLoad=float(boat_.throttle*(.24+.76*boat_.pump));
        sound.jetWet=float(boat_.pump);
        return sound;
    }
    bool Mounted()const{return seated_;}
    bool Seated()const{return seated_;}
    void LeaveSeat(){seated_=false;}
    bool Running()const{return true;}
    void Start(){}
    std::array<GrassWheel,0> GrassWheels()const{return {};}
    // Ground vehicle interface. The SPX has no VR seat or lamps.
    void Tick(FrameInput&,const Pose*,XMFLOAT4X4&,const XMFLOAT4X4*){}
    void IdleInteraction(const FrameInput&){}
    bool HandLampActive()const{return false;}
    void ToggleHandLamp(){}
    void UpdateHandLamp(const PoseActionState&,FXMMATRIX){}
    void AdjustLight(SceneLight&)const{}
    void AppendPilotLamps(RenderScene&)const{}
};
}
