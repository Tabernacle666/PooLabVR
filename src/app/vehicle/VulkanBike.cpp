#include "VulkanBike.h"
#include "OasisCampus.h"
#include "VrInputMapping.h"
#include "VehicleStreetContact.h"

namespace OASIS {
namespace XL=Oasis::XL500R82;
namespace ATC=BigRed85;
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
void VulkanBike::LocalRotation(std::string_view name,ATC::Quat delta){
    LocalRotation(name,XL::Quat{delta.x,delta.y,delta.z,delta.w});
}
void VulkanBike::LocalOffset(std::string_view name,ATC::Vec delta){
    LocalOffset(name,XL::Vec{delta.x,delta.y,delta.z});
}
void VulkanBike::LocalScale(std::string_view name,ATC::Vec scale){
    auto& node=Find(name);
    auto base=node.restScale;
    if(name.find("_FILAMENT_")!=std::string_view::npos&&std::max({base.x,base.y,base.z})<.002f)base={1,1,1};
    node.scale={base.x*float(scale.x),base.y*float(scale.y),base.z*float(scale.z)};
}
void VulkanBike::RootSpace(std::string_view name,ATC::Pose p,ATC::Vec scale){
    RootPose(name,{{p.position.x,p.position.y,p.position.z},{p.orientation.x,p.orientation.y,p.orientation.z,p.orientation.w}});
    Find(name).scale={float(scale.x),float(scale.y),float(scale.z)};
}
void VulkanBike::Headlamp(std::string_view,ATC::Pose p,int level){atcBeam_=p;atcBeamLevel_=level;}
void VulkanBike::ParkAtSpawn(){
    const auto& pad=Campus::PropPads[bigRed_?Campus::BigRedPad:Campus::BikePad];
    if(bigRed_){atc_={};atc_.x=pad.x;atc_.z=pad.z;atc_.SetEngine(false);}
    else{bike_={};bike_.x=pad.x;bike_.z=pad.z;}
}
void VulkanBike::FinishLoad(){
    steeringNode_=names_.at(bigRed_?"ATC_STEERING":"STEERING");
    if(!bigRed_)headlampNode_=names_.at("HEADLAMP_CLEAR_LENS");
    for(unsigned i=0;i<2;++i){
        const auto name=bigRed_?(i?"ATC_GRIP_R":"ATC_GRIP_L"):(i?"GRIP_R_ANCHOR":"GRIP_L_ANCHOR");
        const auto p=FromMatrix(Matrix(Find(name).rest)*Matrix(nodes_[steeringNode_].rest));
        if(bigRed_)atcBind_.handleGrips[i]={{p.p.x,p.p.y,p.p.z},{p.q.x,p.q.y,p.q.z,p.q.w}};
        else grips_.grips[i]={{p.p.x,p.p.y,p.p.z},{p.q.x,p.q.y,p.q.z,p.q.w}};
    }
    ParkAtSpawn();
    poses_.resize(nodes_.size());
    if(bigRed_)UpdateAtcRig({},0.,0.,atc_.gear);
    else UpdateRig({},0.,0.,bike_.gear);
}
XMMATRIX VulkanBike::Root()const{
    const VehicleLab::VehicleStreetContact::WheelFootprint tires=bigRed_?
        VehicleLab::VehicleStreetContact::WheelFootprint{.6085f,-.6285f,0.f,.84f}:
        VehicleLab::VehicleStreetContact::WheelFootprint{.7025f,-.7025f,0.f,0.f};
    const auto support=VehicleLab::VehicleStreetContact::Sample(0.f,X(),Z(),Yaw(),tires,&curved_,Ground);
    const auto planted=support.Rotation(float(Yaw()))*XMMatrixTranslation(float(X()),support.height,float(Z()));
    if(bigRed_)return planted;
    return XMMatrixTranslation(0,0,.7025f)*XMMatrixRotationX(-float(bike_.pitch))*
        XMMatrixTranslation(0,0,-.7025f)*planted;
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
    PublishNodes();
}
void VulkanBike::PublishNodes(){
    for(size_t i=0;i<nodes_.size();++i){
        const auto& node=nodes_[i];const auto s=node.scale;
        auto transform=XMMatrixScaling(s.x,s.y,s.z)*Matrix(node.live);
        if(node.parent>=0)transform=transform*XMLoadFloat4x4(&poses_[size_t(node.parent)]);
        XMStoreFloat4x4(&poses_[i],transform);
    }
}
ATC::Vehicle VulkanBike::AtcFeedback(double radians)const{
    ATC::Vehicle state;
    state.speedKmh=atc_.speed*3.6;
    state.frontWheelDelta=state.rearAxleDelta=radians;
    state.neutral=atc_.gear==VehicleLab::AtcGear::Neutral;
    state.reverse=atc_.gear==VehicleLab::AtcGear::Reverse;
    state.ignition=rider_.Seated();
    state.lighting=state.headlampOn=state.handLampPowered=headlamp_;
    state.braking=state.ignition&&(atcDemand_.front>.03||atcDemand_.rear>.03);
    return state;
}
void VulkanBike::UpdateAtcRig(const ATC::Inputs& input,double radians,double dt,VehicleLab::AtcGear previous){
    for(auto& node:nodes_){node.live=node.rest;node.scale=node.restScale;}
    RootPose("ATC_ROOT",GltfPose(FromMatrix(Root())));
    const int step=(int(atc_.gear)>int(previous))-(int(atc_.gear)<int(previous));
    atcRig_.ApplyFrame(input,AtcFeedback(radians),
        {-atcDemand_.steering,atcDemand_.throttle,atcDemand_.front,atcDemand_.rear,step,
         atc_.gear==VehicleLab::AtcGear::Reverse},dt,*this);
    PublishNodes();
}
void VulkanBike::LeaveSeat(){
    rider_.ResetSeat();bike_.SetEngine(false);bike_.Park();atc_.SetEngine(false);atc_.speed=0.;
    remainder_=exitTime_=boardTime_=0.;stalled_=false;demand_={};demand_.gear=bike_.gear;
    atcDemand_={};atcDemand_.gear=atc_.gear;
    if(audio_)audio_->Update({});
}
bool VulkanBike::Frame(FrameInput& frame,const Pose& raw,XMFLOAT4X4& tracking,bool enabled,bool curved,bool menu,double dt,bool allowBoard){
    haptic_=0;
    const bool surfaceChanged=curved_!=curved;
    curved_=curved;
    auto parked=[&]{
        if(bigRed_)UpdateAtcRig({},0.,0.,atc_.gear);
        else UpdateRig({},0.,0.,bike_.gear);
    };
    if(!enabled){
        if(!enabled_)return false;
        const bool seated=Occupied();
        if(seated){
            camera_.Park(float(X()),float(Z()),float(Yaw()));
            XMStoreFloat4x4(&tracking,camera_.Beside(Campus::GroundY(float(X()),float(Z()),curved_)));
        }
        LeaveSeat();audio_.reset();enabled_=false;headlamp_=false;ParkAtSpawn();
        return seated;
    }
    if(!enabled_){enabled_=true;parked();}
    if(exitTime_>0.){
        constexpr double duration=.40;
        const float t=float(std::min(1.,(duration-exitTime_+dt)/duration));
        XMStoreFloat4x4(&tracking,Matrix(Blend(FromMatrix(XMLoadFloat4x4(&exitFrom_)),
                                              FromMatrix(XMLoadFloat4x4(&exitTo_)),t*t*(3.f-2.f*t))));
        exitTime_=std::max(0.,exitTime_-dt);
        return true;
    }
    const auto& a=StandardVrActions();
    const bool recenter=frame.Pressed(a.recenter);
    const bool wasMounted=rider_.Occupied(),wasSeated=rider_.Seated(),wasRunning=EngineRunning();
    const float eyeHeight=bigRed_?1.32f:1.51f,eyeZ=bigRed_?-.26f:-.24f;
    const auto ahead=Sub(frame.head.p,TransformPoint({0,eyeHeight,eyeZ},Root()));
    const bool nearSeat=allowBoard&&!menu&&Dot(ahead,ahead)<=VehicleInteraction::ApproachMeters*VehicleInteraction::ApproachMeters;
    std::array<float,2> grip{};
    for(unsigned i=0;i<2;++i)if(frame.PoseState(a.handPose,i).tracked)grip[i]=frame.Analog(a.grab,i);
    const auto event=rider_.Update(frame.focused,nearSeat,grip[0],grip[1],frame.Down(a.vehicleExit,1),frame.targetDisplayTime);
    if(!wasMounted&&!rider_.Occupied()){
        if(surfaceChanged)parked();
        return false;
    }
    if(!rider_.Occupied()){
        camera_.Park(float(X()),float(Z()),float(Yaw()));
        const auto beside=camera_.Beside(Campus::GroundY(float(X()),float(Z()),curved_));
        LeaveSeat();parked();
        if(!wasSeated){tracking=boardFrom_;return true;}
        exitFrom_=tracking;XMStoreFloat4x4(&exitTo_,beside);exitTime_=.40;
        return true;
    }
    if(!wasMounted){boardFrom_=tracking;boardTime_=0.;}
    if(!wasMounted||recenter)camera_.Anchor(raw);
    camera_.UpdateAnchor(&raw,false);
    if(event==VehicleInteraction::Event::Start)stalled_=false;
    if(stalled_&&rider_.Seated()&&
        (std::abs(grip[0]-stalledGrips_[0])>=.12f||std::abs(grip[1]-stalledGrips_[1])>=.12f))stalled_=false;
    boardTime_=std::min(.32,boardTime_+dt);
    const bool driving=rider_.Seated()&&boardTime_>=.32;
    if(bigRed_)atc_.SetEngine(rider_.Running()&&driving);
    else bike_.SetEngine(rider_.Running()&&!stalled_&&driving);
    const auto trackingToVehicle=camera_.Local(eyeHeight,eyeZ);
    XL::Inputs hands;
    hands.focused=frame.focused;hands.mounted=rider_.Occupied();
    hands.calibrate=recenter||!wasMounted;hands.gripSteering=true;
    ATC::Inputs atcHands;
    atcHands.focused=hands.focused;atcHands.mounted=hands.mounted;
    atcHands.calibrate=hands.calibrate;atcHands.triggerDrive=true;
    atcHands.serviceToggle=event==VehicleInteraction::Event::Feature;
    for(unsigned i=0;i<2;++i){
        const auto& pose=frame.PoseState(a.handPose,i);
        hands.hands[i].trackingValid=pose.tracked;hands.hands[i].gripHeld=frame.Down(a.grab,i);
        auto& hand=atcHands.hands[i];
        hand.tracked=pose.tracked;hand.grab=hands.hands[i].gripHeld;hand.onHandlebar=hand.grab;
        if(pose.tracked){
            const auto p=GltfPose(FromMatrix(Matrix(pose.pose)*trackingToVehicle));
            hands.hands[i].grip=p;
            hand.grip={{p.position.x,p.position.y,p.position.z},{p.orientation.x,p.orientation.y,p.orientation.z,p.orientation.w}};
        }
    }
    const bool handsOn=driving&&!menu&&(hands.hands[0].gripHeld||hands.hands[1].gripHeld);
    if(driving&&frame.Pressed(a.gravity,0))headlamp_=!headlamp_;
    const int shift=shift_.Update(frame.Vector(a.turn).x,handsOn);
    const bool rear=driving&&frame.Down(a.vehicleRearBrake,1);
    remainder_+=driving&&rider_.Running()?std::min(dt,.1):0.;
    constexpr double edge=Campus::TerritoryHalf-1.5;
    double radians=0.;
    bool gearChanged{};
    if(bigRed_){
        const auto gesture=atcRig_.ReadDrive(atcHands,AtcFeedback(),atcBind_);
        atcDemand_={-gesture.steering,
            throttle_.Update(frame.Analog(a.vehicleBrake,1),handsOn&&atc_.engineRunning&&atcHands.hands[1].tracked),
            driving&&!menu?frame.Analog(a.vehicleClutch,0):0.,rear?1.:0.,
            VehicleLab::AtcShift(atcDemand_.gear,shift,atc_.speed)};
        const auto previous=atc_.gear;
        while(remainder_>=VehicleLab::AtcDynamics::Tick){
            remainder_-=VehicleLab::AtcDynamics::Tick;
            radians+=atc_.Step(atcDemand_,-edge,edge,-edge,edge);
        }
        gearChanged=previous!=atc_.gear;
        UpdateAtcRig(atcHands,radians,dt,previous);
    }else{
        const auto control=controls_.Update(hands,grips_);
        demand_.gear=VehicleLab::BikeShift(demand_.gear,shift);
        demand_.steering=-control.steeringRad;
        demand_.throttle=throttle_.Update(control.throttle,handsOn&&bike_.engineRunning);
        demand_.frontBrake=driving&&!menu?frame.Analog(a.vehicleBrake,1):0.;demand_.rearBrake=rear?1.:0.;
        const double clutch=driving?frame.Analog(a.vehicleClutch,0):0.;
        if(!wasRunning&&bike_.engineRunning)clutchReady_=bike_.gear==VehicleLab::Gear::Neutral||clutch>=.65;
        if(demand_.gear==VehicleLab::Gear::Neutral||clutch>=.65)clutchReady_=true;
        demand_.clutch=bike_.engineRunning&&!clutchReady_?1.:clutch;
        const auto previous=bike_.gear;
        while(remainder_>=VehicleLab::BikeDynamics::Tick){
            remainder_-=VehicleLab::BikeDynamics::Tick;
            radians+=bike_.Step(demand_,-edge,edge,-edge,edge);
            if(!bike_.engineRunning&&!stalled_){stalled_=true;stalledGrips_=grip;}
        }
        gearChanged=previous!=bike_.gear;
        UpdateRig(hands,radians,dt,previous);
    }
    if((EngineRunning()&&!wasRunning)||gearChanged)haptic_=3u;
    if(EngineRunning()&&!audio_)audio_=std::make_unique<VehicleLab::VehicleEngineAudio>(
        bigRed_?VehicleLab::EngineModel::BigRed250:VehicleLab::EngineModel::XL500R);
    if(audio_){
        const float rpm=EngineRunning()?float(bigRed_?atc_.Rpm():bike_.Rpm()):0.f;
        const auto& tune=bigRed_?atc_.Tuning():bike_.Tuning();
        audio_->Update({rpm,float(bigRed_?atcDemand_.throttle:demand_.throttle),
                         float(bigRed_?atc_.combustionLoad:bike_.combustionLoad),tune.Volume(rpm)});
    }
    const auto posture=camera_.Body(menu?XMFLOAT2{}:frame.Vector(a.move),bigRed_?.79f:.90f,dt,recenter);
    auto transform=trackingToVehicle*posture*Root();
    if(!driving){
        const float t=std::min(rider_.Travel(),float(boardTime_/.32));
        transform=Matrix(Blend(FromMatrix(XMLoadFloat4x4(&boardFrom_)),FromMatrix(transform),t*t*(3.f-2.f*t)));
    }
    XMStoreFloat4x4(&tracking,transform);
    return true;
}
void VulkanBike::Light(XMFLOAT4& origin,XMFLOAT4& direction,double time)const{
    if(!enabled_||(!headlamp_&&(!bigRed_||!atcBeamLevel_)))return;
    const auto mirror=XMMatrixScaling(1,1,-1);
    if(bigRed_){
        if(!atcBeamLevel_)return;
        const auto p=atcBeam_.position;const auto q=atcBeam_.orientation;
        const Pose lamp{{float(p.x),float(p.y),float(-p.z)},
                        {float(-q.x),float(-q.y),float(q.z),float(q.w)}};
        const auto lens=Matrix(lamp)*Root();
        const auto source=TransformPoint({0,0,0},lens);
        const auto axis=Unit(TransformDirection({0,0,1},lens));
        const double rpm=atc_.engineRunning?atc_.Rpm():atc_.Tuning().idleRpm;
        const double voltage=std::clamp(rpm/4000.,0.,1.);
        const double low=atc_.engineRunning?std::clamp((atc_.Tuning().idleRpm-rpm)/140.,0.,1.):0.;
        const double ripple=.55+.45*std::sin(rpm*time*.031+.7*std::sin(time*79.));
        origin={source.x,source.y,source.z,float(atc_.Tuning().headlampPower*voltage*std::sqrt(voltage)*(1.-low*ripple*.85))};
        direction={axis.x,axis.y,axis.z,27.f};
        return;
    }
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
