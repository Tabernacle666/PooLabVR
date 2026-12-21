#pragma once
#include "VehicleEngineDsp.h"
#include "VehicleTruckDynamics.h"
#include "Assets.h"
#include "VehicleInteraction.h"
#include "BigRedTuning.h"
#include <optional>
#include "VehicleStreetContact.h"
#include "VrInputMapping.h"
#include <unordered_map>

namespace OASIS::VehicleLab {

class TruckSession final : private Ford::Sink {
    const std::vector<SceneNode>& rest_;
    std::vector<SceneNode> poses_;
    std::vector<XMFLOAT4X4> bindWorld_;
    std::vector<float> weights_;
    std::vector<float> aimLength_;
    std::unordered_map<std::string_view,uint32_t> names_;
    uint32_t root_{};
    Ford::Rig rig_;
    Ford::Controls command_;
    TruckDynamics truck_;
    XMFLOAT4 terrain_;
    const void* groundContext_{};
    std::optional<float>(*groundHeight_)(const void*,XMFLOAT3){};
    VehicleInteraction rider_;
    VehicleStreetContact Contact() const {
        return VehicleStreetContact::Sample(terrain_.z,truck_.x,truck_.z,truck_.yaw,
            {0.f,-float(Ford::wheelbaseM),float(Ford::trackM),float(Ford::trackM)},groundContext_,groundHeight_);
    }
    XMMATRIX Root()const{
        const auto support=Contact();
        return support.Rotation(float(truck_.yaw))*XMMatrixTranslation(float(truck_.x),support.height,float(truck_.z));
    }
    bool demo_,running_{},anchored_{},wheelReady_{},shiftReady_{};
    XMFLOAT3 origin_{};
    float heading_{};
    double handAngle_{},steering_{},accumulated_{};
    int64_t time_{};
    uint64_t revision_{};
    unsigned ticks_{};

    uint32_t Node(std::string_view name) const {
        const auto it=names_.find(name);
        if(it==names_.end())Fail("F150 rig node missing");
        return it->second;
    }
    static XMFLOAT3 Vec(Ford::Vec3 v){return {float(v.x),float(v.y),float(v.z)};}
    static XMVECTOR Axis(Ford::Vec3 v){const auto p=Vec(v);return XMVector3Normalize(XMLoadFloat3(&p));}

    void rotate(std::string_view name,Ford::Vec3 axis,double angle) override {
        const auto i=Node(name);
        const auto q=XMQuaternionRotationNormal(Axis(axis),float(angle));
        XMStoreFloat4(&poses_[i].pose.q,XMQuaternionMultiply(q,XMLoadFloat4(&rest_[i].pose.q)));
    }
    void move(std::string_view name,Ford::Vec3 delta) override {
        const auto i=Node(name);
        poses_[i].pose.p=Add(rest_[i].pose.p,Vec(delta));
    }
    void aim(std::string_view name,Ford::Vec3 a,Ford::Vec3 b,bool stretch) override {
        const auto i=Node(name);
        const auto parent=rest_[i].parent;
        const XMMATRIX parentBind=parent==Invalid?XMMatrixIdentity():XMLoadFloat4x4(&bindWorld_[parent]);
        const auto bind=XMLoadFloat4x4(&bindWorld_[i]);
        const auto old=XMVector3Normalize(bind.r[1]);
        const auto delta=b-a;
        const float length=float(Ford::detail::length(delta));
        if(length<.00001f)return;
        const auto direction=Axis(delta);
        const auto cross=XMVector3Cross(old,direction);
        const auto cosine=std::clamp(XMVectorGetX(XMVector3Dot(old,direction)),-1.f,1.f);
        const auto perpendicular=cosine<-.9999f?
            XMVector3Normalize(XMVector3Orthogonal(old)):XMVector3Normalize(cross);
        const auto rotation=cosine>.999999f?XMMatrixIdentity():
            XMMatrixRotationNormal(perpendicular,std::acos(cosine));
        auto world=bind;
        world.r[3]=XMVectorSet(0,0,0,1);
        world=world*rotation;
        if(aimLength_[i]==0.f)aimLength_[i]=length;
        if(stretch)world.r[1]=XMVectorScale(world.r[1],length/aimLength_[i]);
        world.r[3]=XMVectorSet(float(a.x),float(a.y),float(a.z),1);
        XMVECTOR scale,q,t;
        if(!XMMatrixDecompose(&scale,&q,&t,world*XMMatrixInverse(nullptr,parentBind)))
            Fail("F150 rig aim");
        XMStoreFloat3(&poses_[i].scale,scale);
        XMStoreFloat4(&poses_[i].pose.q,q);
        XMStoreFloat3(&poses_[i].pose.p,t);
    }
    void morph(std::string_view name,unsigned target,double value) override {
        const auto& node=rest_[Node(name)];
        if(target>=node.weightCount||size_t(node.weightStart)+target>=weights_.size())Fail("F150 suspension morph");
        weights_[node.weightStart+target]=float(value);
    }
    void shift(double across,double fore) override {
        const auto i=Node("F150_SHIFTER");
        const auto q=XMQuaternionMultiply(
            XMQuaternionRotationNormal(XMVectorSet(-1,0,0,0),float(fore)),
            XMQuaternionRotationNormal(XMVectorSet(0,0,-1,0),float(across)));
        XMStoreFloat4(&poses_[i].pose.q,XMQuaternionMultiply(q,XMLoadFloat4(&rest_[i].pose.q)));
    }
    void Apply(double dt) {
        const auto support=Contact();
        auto& base=poses_[root_].pose;
        base.p={float(truck_.x),support.height,float(-truck_.z)};
        base.q=support.GltfRotation(float(truck_.yaw));
        auto effective=command_;
        effective.steeringWheelRadians=truck_.effectiveSteering*(1.55*2.*Ford::pi)/.42;
        rig_.update(*this,effective,truck_.Speeds(command_),dt);
    }
    bool Frame(FrameInput& frame,const Pose* raw,XMFLOAT4X4& trackingToWorld,const XMFLOAT4X4* walking=nullptr) {
        const auto& actions=StandardVrActions();
        const bool recenter=frame.Pressed(actions.recenter);
        const auto left=frame.PoseState(actions.handPose,0);
        const auto right=frame.PoseState(actions.handPose,1);
        const bool active=running_&&raw&&frame.focused;
        const bool wasMounted=rider_.Occupied();
        if(!demo_){
            const auto event=rider_.Update(active,walking!=nullptr,
                left.tracked?frame.Analog(actions.grab,0):0.f,
                right.tracked?frame.Analog(actions.grab,1):0.f,
                frame.Down(actions.shuttle,1),frame.targetDisplayTime);
            if(event==VehicleInteraction::Event::Start)truck_.engine=TruckDynamics::Idle;
            if(wasMounted&&!rider_.Occupied()){
                Park();
                const auto exitPose=XMMatrixTranslation(-1.8f,1.55f,-1.31f)*Root();
                if(raw)XMStoreFloat4x4(&trackingToWorld,
                    XMMatrixTranslation(-raw->p.x,-raw->p.y,-raw->p.z)*XMMatrixRotationY(-heading_)*exitPose);
                anchored_=false;
                return false;
            }
            if(!rider_.Occupied())return false;
        }
        if(raw&&(!anchored_||recenter||(!wasMounted&&rider_.Occupied()))){
            origin_=raw->p;
            const auto forward=TransformDirection({0,0,1},Matrix(*raw));
            if(std::hypot(forward.x,forward.z)>.01f)heading_=std::atan2(forward.x,forward.z);
            anchored_=true;
            wheelReady_=shiftReady_=false;
            steering_=0.;
            ++revision_;
        }
        const auto seat=XMMatrixTranslation(-origin_.x,-origin_.y,-origin_.z)*
            XMMatrixRotationY(-heading_)*XMMatrixTranslation(-.58f,1.32f,-1.31f);
        const auto span=TransformDirection(Sub(right.pose.p,left.pose.p),seat);
        const bool valid=active&&(demo_||rider_.Seated())&&left.tracked&&right.tracked&&std::hypot(span.x,span.y)>.12f;
        if(!demo_){
            const auto accelerator=frame.Vector(actions.turn).y;
            const auto selector=frame.Vector(actions.move).y;
            if(!valid){
                wheelReady_=shiftReady_=false;
                command_.throttle=0.;
                command_.clutch=1.;
                command_.brake=.45;
            }else{
                const auto angle=std::atan2(double(-span.y),double(span.x));
                if(wheelReady_){
                    steering_=Clamp(steering_+std::remainder(angle-handAngle_,2.*Ford::pi)*3.,-9.73,9.73);
                    command_.throttle=rider_.Running()?Clamp(accelerator,0.,1.):0.;
                }else if(std::abs(accelerator)<.22&&std::abs(selector)<.25)wheelReady_=true;
                handAngle_=angle;
                command_.clutch=Clamp(frame.Analog(actions.primary,0),0.,1.);
                command_.brake=Clamp(frame.Analog(actions.secondary,1),0.,1.);
                if(std::abs(selector)<.25)shiftReady_=wheelReady_;
                else if(std::abs(selector)>.65&&shiftReady_){
                    shiftReady_=false;
                    if(command_.clutch>.70){
                        const int requested=int(command_.gear)+(selector>0.?1:-1);
                        const bool reverseChange=requested==-1||command_.gear==Ford::Gear::Reverse;
                        if(requested>=-1&&requested<=5&&(!reverseChange||std::abs(truck_.speed)<.5/3.6))
                            command_.gear=static_cast<Ford::Gear>(requested);
                    }
                }
            }
            command_.steeringWheelRadians=steering_;
        }
        const bool advance=active&&(demo_||rider_.Running());
        const double dt=advance&&time_?std::clamp(double(frame.targetDisplayTime-time_)*1.e-9,0.,.1):0.;
        time_=advance?frame.targetDisplayTime:0;
        accumulated_+=dt;
        while(accumulated_>=TruckTick&&!Complete()){
            accumulated_-=TruckTick;
            if(demo_)command_=TruckDemo(Elapsed());
            const double edge=terrain_.w-2.5;
            truck_.Step(command_,terrain_.x-edge,terrain_.x+edge,terrain_.y-edge,terrain_.y+edge);
            Apply(TruckTick);
            ++ticks_;
        }
        if(!advance){
            truck_.effectiveSteering=TruckDynamics::RoadAngle(command_.steeringWheelRadians,truck_.speed);
            Apply(0.);
        }
        const auto world=seat*Root();
        XMStoreFloat4x4(&trackingToWorld,world);
        if(raw)frame.head=FromMatrix(Matrix(*raw)*world);
        frame.trackingRevision=revision_;
        return false;
    }
public:
    TruckSession(SceneData& scene,XMFLOAT4 terrain,bool demo,const void* context=nullptr,
                 std::optional<float>(*height)(const void*,XMFLOAT3)=nullptr)
        :rest_(scene.nodes),poses_(scene.nodes),bindWorld_(rest_.size()),
         weights_(scene.weights),aimLength_(rest_.size()),terrain_(terrain),
         groundContext_(context),groundHeight_(height),demo_(demo) {
        if(scene.nodeNames.size()!=rest_.size())Fail("F150 rig names");
        for(uint32_t i=0;i<scene.nodeNames.size();++i)names_.emplace(scene.nodeNames[i],i);
        root_=Node("F150_1994_CHASSIS_4X2");
        for(const auto i:scene.nodeOrder){
            const auto& node=rest_[i];
            auto local=node.matrixOnly?XMLoadFloat4x4(&node.matrix):
                XMMatrixScaling(node.scale.x,node.scale.y,node.scale.z)*Matrix(node.pose);
            if(node.parent!=Invalid)local=local*XMLoadFloat4x4(&bindWorld_[node.parent]);
            XMStoreFloat4x4(&bindWorld_[i],local);
        }
        truck_.x=terrain_.x;truck_.z=terrain_.y;
        if(!demo_)truck_.engine=0.;
        Apply(0.);
        scene.liveNodePoses=&poses_;
        scene.liveMorphWeights=&weights_;
    }
    void Relocate(float x,float z) {
        truck_.x=x;truck_.z=z;
        Apply(0.);
    }
    void Park() {
        truck_.speed=0.;
        truck_.engine=demo_?TruckDynamics::Idle:0.;
        truck_.combustionLoad=0.;
        truck_.effectiveSteering=0.;
        time_=0;accumulated_=0.;steering_=0.;wheelReady_=shiftReady_=false;
        truck_.gear=Ford::Gear::Neutral;
        command_={};
        Apply(0.);
    }
    bool Mounted()const{return rider_.Occupied();}
    bool Seated()const{return rider_.Seated();}
    bool Running()const{return demo_||rider_.Running();}
    void LeaveSeat(){rider_.ResetSeat();Park();anchored_=false;}
    XMFLOAT3 SeatPosition()const{return TransformPoint({-.58f,1.32f,-1.31f},Root());}
    static constexpr bool SupportsHandLamp=false;
    bool HandLampActive()const{return false;}
    void ToggleHandLamp(){}
    void UpdateHandLamp(const PoseActionState&,FXMMATRIX){}
    void AppendPilotLamps(RenderScene&)const{}
    void AdjustLight(SceneLight&)const{}
    void IdleInteraction(const FrameInput& frame){
        const auto& actions=StandardVrActions();
        rider_.Update(frame.focused,false,frame.Analog(actions.grab,0),frame.Analog(actions.grab,1),false,frame.targetDisplayTime);
        time_=0;
    }
    BigRedTelemetry Telemetry()const{
        return {float(truck_.Rpm()),int(truck_.gear)+1,Running(),float(truck_.speed),0.f,
            float(command_.clutch),float(command_.brake),false,Seated(),false};
    }
    void Tick(FrameInput& frame,const Pose* raw,XMFLOAT4X4& transform,const XMFLOAT4X4* walking) {
        Frame(frame,raw,transform,walking);
    }
    TrackingMapping Mapping(){
        return {this,[](void* p,FrameInput& input,const Pose* raw,bool,XMFLOAT4X4& m){
            return static_cast<TruckSession*>(p)->Frame(input,raw,m);
        },[](void* p,TrackingEvent event){
            auto& session=*static_cast<TruckSession*>(p);
            session.time_=0;
            if(event!=TrackingEvent::ReferenceSpaceRebased)session.anchored_=false;
        }};
    }
    void Start(){running_=true;}
    bool Complete() const{return demo_&&ticks_>=unsigned(TruckDemoSeconds/TruckTick);}
    double Elapsed() const{return ticks_*TruckTick;}
    static constexpr EngineModel SoundModel = EngineModel::Ford300;
    EngineTelemetry EngineSound() const {
        // Ford-only idle reinforcement; retain the original six-cylinder profile and full-load level.
        const float rpm=float(truck_.Rpm());
        const float idleGain=1.f+.5f*std::clamp((1500.f-rpm)/750.f,0.f,1.f)*(1.f-float(command_.throttle));
        return {rpm,float(command_.throttle),float(truck_.combustionLoad),idleGain};
    }
    const TruckDynamics& State() const{return truck_;}
};

} // namespace OASIS::VehicleLab
