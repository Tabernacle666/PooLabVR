#pragma once
#include "VehicleEngineDsp.h"
#include "ATC250ES85Rig.h"
#include "VehicleBigRedDynamics.h"
#include "PermanentTerrain.h"
#include "VrInputMapping.h"
#include <unordered_map>

namespace OASIS::VehicleLab {

namespace ATC = OASIS::BigRed85;

class BigRedSession final : private ATC::RigSink {
    const std::vector<SceneNode>& rest_;
    std::vector<SceneNode> poses_;
    std::unordered_map<std::string_view,uint32_t> names_;
    uint32_t root_{};
    ATC::Rig rig_;
    ATC::Bind bind_;
    AtcDynamics vehicle_;
    AtcCommand command_;
    XMFLOAT4 terrain_;
    bool demo_,running_{},anchored_{},armed_{};
    XMFLOAT3 origin_{};
    float heading_{};
    int64_t previousTime_{};
    uint64_t revision_{};
    unsigned ticks_{};
    double accumulated_{};

    uint32_t Node(std::string_view name) const {
        const auto it=names_.find(name);
        if(it==names_.end())Fail("ATC250ES rig node missing");
        return it->second;
    }
    static XMFLOAT3 Vector(ATC::Vec v){return {float(v.x),float(v.y),float(v.z)};}
    static XMFLOAT4 Quaternion(ATC::Quat q){return {float(q.x),float(q.y),float(q.z),float(q.w)};}
    void LocalRotation(std::string_view name,ATC::Quat delta) override {
        const auto i=Node(name);
        const auto& q=rest_[i].pose.q;
        poses_[i].pose.q=Quaternion(ATC::Quat{q.x,q.y,q.z,q.w}*delta);
    }
    void LocalOffset(std::string_view name,ATC::Vec offset) override {
        const auto i=Node(name);
        const auto& q=rest_[i].pose.q;
        poses_[i].pose.p=Add(rest_[i].pose.p,Vector(ATC::Quat{q.x,q.y,q.z,q.w}.apply(offset)));
    }
    void LocalScale(std::string_view name,ATC::Vec multiplier) override {
        const auto i=Node(name);
        const auto& s=rest_[i].scale;
        poses_[i].scale={float(s.x*multiplier.x),float(s.y*multiplier.y),float(s.z*multiplier.z)};
    }
    void RootSpace(std::string_view name,ATC::Pose pose,ATC::Vec scale) override {
        const auto i=Node(name);
        if(rest_[i].parent!=root_)Fail("ATC250ES root-space node");
        poses_[i].pose={Vector(pose.position),Quaternion(pose.orientation)};
        poses_[i].scale=Vector(scale);
    }
    void Headlamp(std::string_view,ATC::Pose,int) override {
        // This session leaves low beam on. The GLB spot is parented to the
        // movable ATC_HEADLAMP and follows its live pose through SceneAnimation.
    }
    ATC::Vehicle Feedback(double radians=0.) const {
        ATC::Vehicle state;
        state.speedKmh=vehicle_.speed*3.6;
        state.frontWheelDelta=state.rearAxleDelta=radians;
        state.neutral=vehicle_.gear==AtcGear::Neutral;
        state.reverse=vehicle_.gear==AtcGear::Reverse;
        state.ignition=state.lighting=state.headlampOn=true;
        state.braking=command_.front>.03||command_.rear>.03;
        return state;
    }
    void Apply(const ATC::Inputs& input,double radians,double dt,AtcGear previous) {
        auto& root=poses_[root_].pose;
        root.p={float(vehicle_.x),terrain_.z,float(-vehicle_.z)};
        root.q=Quaternion(ATC::Around(ATC::Up,-vehicle_.yaw));
        const int gearStep=(int(vehicle_.gear)>int(previous))-(int(vehicle_.gear)<int(previous));
        rig_.ApplyFrame(input,Feedback(radians),
            {-command_.steering,command_.throttle,command_.front,command_.rear,gearStep,
             vehicle_.gear==AtcGear::Reverse},dt,*this);
        if(gearStep){
            char line[128];
            std::snprintf(line,sizeof(line),"bigred_shift t=%.3f gear=%d rpm=%.0f kmh=%.2f\r\n",
                          Elapsed(),int(vehicle_.gear),vehicle_.Rpm(),vehicle_.speed*3.6);
            DiagnosticLine(line);
        }
    }
    bool Frame(FrameInput& frame,const Pose* raw,XMFLOAT4X4& trackingToWorld) {
        const auto& actions=StandardVrActions();
        const bool recenter=frame.Pressed(actions.recenter);
        if(raw&&(!anchored_||recenter)){
            origin_=raw->p;
            const auto forward=TransformDirection({0,0,1},Matrix(*raw));
            if(std::hypot(forward.x,forward.z)>.01f)heading_=std::atan2(forward.x,forward.z);
            anchored_=true;
            ++revision_;
        }
        const auto seat=XMMatrixTranslation(-origin_.x,-origin_.y,-origin_.z)*
            XMMatrixRotationY(-heading_)*XMMatrixTranslation(0,1.32f,-.26f);

        ATC::Inputs hands;
        hands.focused=raw&&frame.focused&&!demo_;
        hands.mounted=true;
        hands.calibrate=recenter;
        hands.reverseButton=frame.Down(actions.shuttle,1);
        for(uint32_t i=0;i<2;++i){
            const auto& pose=frame.PoseState(actions.handPose,i);
            auto& hand=hands.hands[i];
            hand.tracked=hands.focused&&pose.tracked;
            hand.onHandlebar=hand.tracked;
            hand.grab=frame.Down(actions.grab,i);
            hand.indexTrigger=frame.Analog(i==0?actions.primary:actions.secondary,i);
            if(hand.tracked){
                const auto p=FromMatrix(Matrix(pose.pose)*seat);
                hand.grip={{p.p.x,p.p.y,-p.p.z},{-p.q.x,-p.q.y,p.q.z,p.q.w}};
            }
        }
        const double stick=frame.Vector(actions.move).y;
        hands.hands[0].stickY=stick;
        const bool valid=hands.hands[0].tracked&&hands.hands[1].tracked;
        auto gestures=rig_.ReadDrive(hands,Feedback(),bind_);
        const auto before=vehicle_.gear;
        if(!demo_){
            if(!valid||recenter)armed_=false;
            if(valid&&std::abs(stick)<.29&&gestures.throttle<=.05)armed_=true;
            command_={-gestures.steering,armed_?gestures.throttle:0.,
                     gestures.frontBrake,gestures.rearBrake,
                     armed_?AtcShift(command_.gear,gestures.shiftStep,gestures.selectReverse,vehicle_.speed):vehicle_.gear};
        }
        const bool advance=running_&&raw&&frame.focused;
        const double dt=advance&&previousTime_?
            std::clamp(double(frame.targetDisplayTime-previousTime_)*1.e-9,0.,.1):0.;
        previousTime_=advance?frame.targetDisplayTime:0;
        accumulated_+=dt;
        double radians=0.;
        while(accumulated_>=AtcDynamics::Tick&&!Complete()){
            accumulated_-=AtcDynamics::Tick;
            if(demo_)command_=AtcDemo(Elapsed());
            const double edge=terrain_.w-1.5;
            radians+=vehicle_.Step(command_,terrain_.x-edge,terrain_.x+edge,terrain_.y-edge,terrain_.y+edge);
            ++ticks_;
        }
        Apply(hands,radians,dt,before);
        const auto transform=seat*XMMatrixRotationY(float(vehicle_.yaw))*
                             XMMatrixTranslation(float(vehicle_.x),terrain_.z,float(vehicle_.z));
        XMStoreFloat4x4(&trackingToWorld,transform);
        if(raw)frame.head=FromMatrix(Matrix(*raw)*transform);
        frame.trackingRevision=revision_;
        frame.farClipMeters=float(std::min(double(FarZ),std::hypot(
            std::abs(vehicle_.x-terrain_.x)+terrain_.w,std::abs(vehicle_.z-terrain_.y)+terrain_.w)+10.));
        return false;
    }

public:
    BigRedSession(SceneData& scene,XMFLOAT4 terrain,bool demo)
        :rest_(scene.nodes),poses_(scene.nodes),terrain_(terrain),demo_(demo) {
        if(scene.nodeNames.size()!=poses_.size())Fail("ATC250ES rig names");
        for(uint32_t i=0;i<scene.nodeNames.size();++i)names_.emplace(scene.nodeNames[i],i);
        root_=Node("ATC_ROOT");
        const auto steering=Node("ATC_STEERING");
        if(rest_[root_].parent!=Invalid||rest_[steering].parent!=root_)Fail("ATC250ES steering hierarchy");
        for(unsigned i=0;i<2;++i){
            const auto grip=Node(i==0?"ATC_GRIP_L":"ATC_GRIP_R");
            if(rest_[grip].parent!=steering)Fail("ATC250ES grip hierarchy");
            const auto p=FromMatrix(Matrix(rest_[grip].pose)*Matrix(rest_[steering].pose));
            bind_.handleGrips[i]={{p.p.x,p.p.y,p.p.z},{p.q.x,p.q.y,p.q.z,p.q.w}};
        }
        const auto beam=Node("ATC_HEADLAMP_BEAM");
        for(auto& light:scene.lights)
            if(light.animationNode==beam)light.radius=45.f;
        vehicle_.x=terrain_.x;
        vehicle_.z=terrain_.y;
        Apply({},0.,0.,AtcGear::Neutral);
        scene.liveNodePoses=&poses_;
    }
    TrackingMapping Mapping() {
        return {this,[](void* self,FrameInput& input,const Pose* raw,bool,XMFLOAT4X4& transform){
            return static_cast<BigRedSession*>(self)->Frame(input,raw,transform);
        },[](void* self,TrackingEvent event){
            auto& session=*static_cast<BigRedSession*>(self);
            session.previousTime_=0;
            if(event!=TrackingEvent::ReferenceSpaceRebased)session.anchored_=false;
        }};
    }
    void Start(){running_=true;}
    bool Complete() const{return demo_&&ticks_>=unsigned(AtcDemoSeconds/AtcDynamics::Tick);}
    double Elapsed() const{return ticks_*AtcDynamics::Tick;}
    static constexpr EngineModel SoundModel = EngineModel::BigRed250;
    EngineTelemetry EngineSound() const {
        return {float(vehicle_.Rpm()), float(command_.throttle), float(vehicle_.combustionLoad)};
    }
    const AtcDynamics& State() const{return vehicle_;}
};
} // namespace OASIS::VehicleLab
