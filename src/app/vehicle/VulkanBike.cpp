#include "VulkanBike.h"
#include "OasisCampus.h"
#include "VrInputMapping.h"
#include "VehicleStreetContact.h"

namespace OASIS {
namespace XL=Oasis::XL500R82;
namespace {
XMFLOAT3 Vector(XL::Vec v){return {float(v.x),float(v.y),float(v.z)};}
XMFLOAT4 Quaternion(XL::Quat q){return {float(q.x),float(q.y),float(q.z),float(q.w)};}
XL::Pose GltfPose(const Pose& p){return {{p.p.x,p.p.y,-p.p.z},{-p.q.x,-p.q.y,p.q.z,p.q.w}};}
std::optional<float> Ground(const void* curved,XMFLOAT3 p){return Campus::GroundY(p.x,p.z,*static_cast<const bool*>(curved));}
}
size_t VulkanBike::AddNode(std::string_view name,int parent,Pose rest,XMFLOAT3 scale){
    const auto id=nodes_.size();
    if(!name.empty()){
        nodeNames_.push_back(std::make_unique<std::string>(name));
        names_.emplace(*nodeNames_.back(),id);
    }
    nodes_.push_back({rest,rest,scale,scale});
    return id;
}
VulkanBike::Node& VulkanBike::Find(std::string_view name){return nodes_[names_.at(name)];}
void VulkanBike::LocalRotation(std::string_view name,XL::Quat delta){
    auto& node=Find(name);const auto q=node.rest.q;
    node.live.q=Quaternion(XL::Quat{q.x,q.y,q.z,q.w}*delta);
}
void VulkanBike::LocalOffset(std::string_view name,XL::Vec delta){
    auto& node=Find(name);const auto q=node.rest.q;
    node.live.p=Add(node.rest.p,Vector(XL::Quat{q.x,q.y,q.z,q.w}.apply(delta)));
}
void VulkanBike::LocalScale(std::string_view name,XL::Vec scale){
    auto& node=Find(name);
    const auto base=node.restScale;
    const bool glow=name.ends_with("_GLOW")&&std::max({std::abs(base.x),std::abs(base.y),std::abs(base.z)})<.002f;
    node.scale=glow?Vector(scale):XMFLOAT3{base.x*float(scale.x),base.y*float(scale.y),base.z*float(scale.z)};
}
void VulkanBike::RootPose(std::string_view name,XL::Pose p){Find(name).live={Vector(p.position),Quaternion(p.orientation)};}
void VulkanBike::FinishLoad(){
    headlampNode_=names_.at("HEADLAMP_CLEAR_LENS");steeringNode_=names_.at("STEERING");
    for(unsigned i=0;i<2;++i){
        const auto p=FromMatrix(Matrix(Find(i?"GRIP_R_ANCHOR":"GRIP_L_ANCHOR").rest)*Matrix(Find("STEERING").rest));
        grips_.grips[i]={{p.p.x,p.p.y,p.p.z},{p.q.x,p.q.y,p.q.z,p.q.w}};
    }
    const auto& pad=Campus::PropPads.back();
    bike_.x=pad.x;bike_.z=pad.z;
    poses_.resize(nodes_.size());
    UpdateRig({},0.,0.,bike_.gear);
}
XMMATRIX VulkanBike::Root()const{
    const auto support=VehicleLab::VehicleStreetContact::Sample(0.f,bike_.x,bike_.z,bike_.yaw,
        {.7025f,-.7025f,0.f,0.f},&curved_,Ground);
    return XMMatrixTranslation(0,0,.7025f)*XMMatrixRotationX(-float(bike_.pitch))*
        XMMatrixTranslation(0,0,-.7025f)*support.Rotation(float(bike_.yaw))*
        XMMatrixTranslation(float(bike_.x),support.height,float(bike_.z));
}
void VulkanBike::UpdateRig(const XL::Inputs& hands,double radians,double dt,VehicleLab::Gear previousGear){
    for(auto& node:nodes_){node.live=node.rest;node.scale=node.restScale;}
    RootPose("MOTO_ROOT",GltfPose(FromMatrix(Root())));
    XL::RideCommand command;
    command.steeringRad=-demand_.steering;command.throttle=demand_.throttle;
    command.clutch=demand_.clutch;command.frontBrake=demand_.frontBrake;command.rearBrake=demand_.rearBrake;
    command.shiftStep=(int(bike_.gear)>int(previousGear))-(int(bike_.gear)<int(previousGear));
    XL::Feedback feedback;
    feedback.rearWheelRadiansAdvanced=radians;feedback.speedKmh=bike_.speed*3.6;feedback.rpm=bike_.Rpm();
    feedback.lighting=rider_.Seated();
    feedback.neutral=feedback.lighting&&bike_.gear==VehicleLab::Gear::Neutral;
    feedback.highBeam=feedback.lighting&&headlamp_;
    feedback.separateHeadlamp=true;feedback.headlampOn=feedback.highBeam;
    feedback.braking=demand_.frontBrake>.03||demand_.rearBrake>.03;
    rig_.Apply(hands,command,feedback,dt,*this);
    for(size_t i=0;i<nodes_.size();++i){
        const auto& node=nodes_[i];const auto s=node.scale;
        auto transform=XMMatrixScaling(s.x,s.y,s.z)*Matrix(node.live);
        if(node.parent>=0)transform=transform*XMLoadFloat4x4(&poses_[size_t(node.parent)]);
        XMStoreFloat4x4(&poses_[i],transform);
    }
}
void VulkanBike::LeaveSeat(){
    rider_.ResetSeat();bike_.SetEngine(false);bike_.Park();
    remainder_=0.;stalled_=false;demand_={};demand_.gear=bike_.gear;
    if(audio_)audio_->Update({});
}
bool VulkanBike::Frame(FrameInput& frame,const Pose& raw,XMFLOAT4X4& tracking,bool enabled,bool curved,bool menu,double dt){
    haptic_=0;
    const bool surfaceChanged=curved_!=curved;
    curved_=curved;
    if(!enabled){
        if(!enabled_)return false;
        const bool seated=rider_.Occupied();
        if(seated){
            camera_.Park(float(bike_.x),float(bike_.z),float(bike_.yaw));
            XMStoreFloat4x4(&tracking,camera_.Beside(Campus::GroundY(float(bike_.x),float(bike_.z),curved_)));
        }
        LeaveSeat();audio_.reset();enabled_=false;headlamp_=false;
        const auto& pad=Campus::PropPads.back();
        bike_={};bike_.x=pad.x;bike_.z=pad.z;
        return seated;
    }
    if(!enabled_){enabled_=true;UpdateRig({},0.,0.,bike_.gear);}
    const auto& a=StandardVrActions();
    const bool recenter=frame.Pressed(a.recenter);
    const bool wasMounted=rider_.Occupied(),wasRunning=bike_.engineRunning;
    const auto ahead=Sub(frame.head.p,TransformPoint({0,1.51f,-.24f},Root()));
    const bool nearSeat=!menu&&Dot(ahead,ahead)<=VehicleInteraction::ApproachMeters*VehicleInteraction::ApproachMeters;
    std::array<float,2> grip{};
    for(unsigned i=0;i<2;++i)if(frame.PoseState(a.handPose,i).tracked)grip[i]=frame.Analog(a.grab,i);
    const auto event=rider_.Update(frame.focused,nearSeat,grip[0],grip[1],frame.Down(a.vehicleExit,1),frame.targetDisplayTime);
    if(!wasMounted&&!rider_.Occupied()){
        if(surfaceChanged)UpdateRig({},0.,0.,bike_.gear);
        return false;
    }
    if(!rider_.Occupied()){
        camera_.Park(float(bike_.x),float(bike_.z),float(bike_.yaw));
        LeaveSeat();
        XMStoreFloat4x4(&tracking,camera_.Beside(Campus::GroundY(float(bike_.x),float(bike_.z),curved_)));
        UpdateRig({},0.,0.,bike_.gear);
        return true;
    }
    if(!wasMounted||recenter)camera_.Anchor(raw);
    camera_.UpdateAnchor(&raw,false);
    if(event==VehicleInteraction::Event::Start)stalled_=false;
    if(stalled_&&rider_.Seated()&&
        (std::abs(grip[0]-stalledGrips_[0])>=.12f||std::abs(grip[1]-stalledGrips_[1])>=.12f))stalled_=false;
    bike_.SetEngine(rider_.Running()&&!stalled_);
    const auto trackingToBike=camera_.Local(1.51f,-.24f);
    XL::Inputs hands;
    hands.focused=frame.focused;hands.mounted=rider_.Occupied();
    hands.calibrate=recenter||!wasMounted;hands.gripSteering=true;
    for(unsigned i=0;i<2;++i){
        const auto& pose=frame.PoseState(a.handPose,i);
        hands.hands[i].trackingValid=pose.tracked;hands.hands[i].gripHeld=frame.Down(a.grab,i);
        if(pose.tracked)hands.hands[i].grip=GltfPose(FromMatrix(Matrix(pose.pose)*trackingToBike));
    }
    const bool seated=rider_.Seated(),handsOn=seated&&!menu&&(hands.hands[0].gripHeld||hands.hands[1].gripHeld);
    if(seated&&frame.Pressed(a.gravity,0))headlamp_=!headlamp_;
    const auto control=controls_.Update(hands,grips_);
    demand_.gear=VehicleLab::BikeShift(demand_.gear,shift_.Update(frame.Vector(a.turn).x,handsOn));
    demand_.steering=-control.steeringRad;
    demand_.throttle=throttle_.Update(control.throttle,handsOn&&bike_.engineRunning);
    demand_.frontBrake=seated&&!menu?frame.Analog(a.vehicleBrake,1):0.;
    demand_.rearBrake=seated&&frame.Down(a.vehicleRearBrake,1)?1.:0.;
    const double clutch=seated?frame.Analog(a.vehicleClutch,0):0.;
    if(!wasRunning&&bike_.engineRunning)clutchReady_=bike_.gear==VehicleLab::Gear::Neutral||clutch>=.65;
    if(demand_.gear==VehicleLab::Gear::Neutral||clutch>=.65)clutchReady_=true;
    demand_.clutch=bike_.engineRunning&&!clutchReady_?1.:clutch;

    remainder_+=rider_.Running()?std::min(dt,.1):0.;
    double radians=0.;
    const auto previousGear=bike_.gear;
    constexpr double edge=Campus::TerritoryHalf-1.5;
    while(remainder_>=VehicleLab::BikeDynamics::Tick){
        remainder_-=VehicleLab::BikeDynamics::Tick;
        radians+=bike_.Step(demand_,-edge,edge,-edge,edge);
        if(!bike_.engineRunning&&!stalled_){stalled_=true;stalledGrips_=grip;}
    }
    if((bike_.engineRunning&&!wasRunning)||previousGear!=bike_.gear)haptic_=3u;
    if(bike_.engineRunning&&!audio_)audio_=std::make_unique<VehicleLab::VehicleEngineAudio>(VehicleLab::EngineModel::XL500R);
    if(audio_)audio_->Update({bike_.engineRunning?float(bike_.Rpm()):0.f,float(demand_.throttle),float(bike_.combustionLoad),bike_.Tuning().Volume(float(bike_.Rpm()))});
    UpdateRig(hands,radians,dt,previousGear);
    const auto posture=camera_.Body(menu?XMFLOAT2{}:frame.Vector(a.move),.90f,dt,recenter);
    auto transform=trackingToBike*posture*Root();
    if(!seated)transform=Matrix(Blend(FromMatrix(XMLoadFloat4x4(&tracking)),FromMatrix(transform),rider_.Travel()));
    XMStoreFloat4x4(&tracking,transform);
    return true;
}
void VulkanBike::Light(XMFLOAT4& origin,XMFLOAT4& direction,double time)const{
    if(!enabled_||!headlamp_)return;
    const auto mirror=XMMatrixScaling(1,1,-1);
    const auto lens=mirror*XMLoadFloat4x4(&poses_[headlampNode_])*mirror;
    const auto& steering=nodes_[steeringNode_];
    const auto rest=XMMatrixRotationQuaternion(XMLoadFloat4(&steering.rest.q));
    const auto live=XMMatrixRotationQuaternion(XMLoadFloat4(&steering.live.q));
    const auto body=mirror*XMMatrixTranspose(rest)*live*mirror*Root();
    const auto forward=Unit(TransformDirection({0,0,1},body));
    const auto source=Add(TransformPoint({0,0,0},lens),Scale(forward,.10f));
    const auto axis=Unit(TransformDirection({0,-.07f,1},body));
    // Reuse the generator response around engine idle from the vehicle lab.
    const double rpm=bike_.Rpm(),idle=bike_.Tuning().idleRpm;
    const double voltage=std::clamp((bike_.engineRunning?rpm:idle)/4000.,0.,1.);
    const double belowIdle=bike_.engineRunning?std::clamp((idle-rpm)/140.,0.,1.):0.;
    const double pulse=.55+.45*std::sin(rpm*time*.031+.7*std::sin(time*79.));
    const float level=float(voltage*std::sqrt(voltage)*(1.-belowIdle*pulse*.85));
    origin={source.x,source.y,source.z,bike_.Tuning().headlampPower*level};
    direction={axis.x,axis.y,axis.z,27.f};
}
}
