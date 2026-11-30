#pragma once
#include "VehicleEngineDsp.h"
#include "PermanentTerrain.h"
#include "VehicleBikeDynamics.h"
#include "VrInputMapping.h"
#include "XL500R82Rig.h"
#include <unordered_map>

namespace OASIS::VehicleLab {

namespace XL = Oasis::XL500R82;

class BikeSession final : private XL::RigSink {
    const std::vector<SceneNode>& restNodes_;
    std::vector<SceneNode> poses_;
    std::unordered_map<std::string_view,uint32_t> index_;
    uint32_t root_{};
    XL::Controls controls_;
    XL::Rig rig_;
    XL::GripRest grips_;
    BikeQuestControls inputControls_;
    BikeDynamics bike_;
    BikeCommand demand_;
    XMFLOAT4 ground_;
    bool demo_, anchored_{}, running_{};
    XMFLOAT3 origin_{};
    float originYaw_{};
    int64_t previousTime_{};
    uint64_t trackingRevision_{};
    unsigned ticks_{};
    double remainder_{};

    uint32_t Find(std::string_view name) const {
        const auto found = index_.find(name);
        if (found == index_.end()) Fail("XL500R rig node missing");
        return found->second;
    }

    static XMFLOAT3 Vector(XL::Vec v) { return {float(v.x),float(v.y),float(v.z)}; }
    static XMFLOAT4 Quaternion(XL::Quat q) { return {float(q.x),float(q.y),float(q.z),float(q.w)}; }
    static XL::Pose GltfPose(const Pose& p) {
        return {{p.p.x,p.p.y,-p.p.z},{-p.q.x,-p.q.y,p.q.z,p.q.w}};
    }

    void LocalRotation(std::string_view name, XL::Quat delta) override {
        const auto i = Find(name);
        const auto& q = restNodes_[i].pose.q;
        poses_[i].pose.q = Quaternion(XL::Quat{q.x,q.y,q.z,q.w} * delta);
    }
    void LocalOffset(std::string_view name, XL::Vec delta) override {
        const auto i = Find(name);
        const auto& p = restNodes_[i].pose.p;
        const auto& q = restNodes_[i].pose.q;
        poses_[i].pose.p = Add(p,Vector(XL::Quat{q.x,q.y,q.z,q.w}.apply(delta)));
    }
    void LocalScale(std::string_view name, XL::Vec scale) override {
        const auto i = Find(name);
        const auto& s = restNodes_[i].scale;
        poses_[i].scale = {float(s.x*scale.x),float(s.y*scale.y),float(s.z*scale.z)};
    }
    void RootPose(std::string_view name, XL::Pose p) override {
        const auto i = Find(name);
        if (restNodes_[i].parent != root_) Fail("XL500R rig root-space node");
        poses_[i].pose = {Vector(p.position),Quaternion(p.orientation)};
    }

    void Apply(const XL::Inputs& hands, double distanceRadians, double dt, Gear previousGear) {
        auto& base = poses_[root_].pose;
        base.p = {float(bike_.x),ground_.z,float(-bike_.z)};
        base.q = Quaternion(XL::Around(XL::AxisUp,-bike_.yaw));
        XL::RideCommand command;
        command.steeringRad = -demand_.steering;
        command.throttle = demand_.throttle;
        command.clutch = demand_.clutch;
        command.frontBrake = demand_.frontBrake;
        command.rearBrake = demand_.rearBrake;
        command.shiftStep = (int(bike_.gear)>int(previousGear))-(int(bike_.gear)<int(previousGear));
        XL::Feedback state;
        state.rearWheelRadiansAdvanced = distanceRadians;
        state.speedKmh = bike_.speed * 3.6;
        state.rpm = bike_.Rpm();
        state.neutral = bike_.gear == Gear::Neutral;
        state.lighting = true;
        state.braking = demand_.frontBrake > .03 || demand_.rearBrake > .03;
        rig_.Apply(hands,command,state,dt,*this);
        if (command.shiftStep) {
            char line[128];
            std::snprintf(line,sizeof(line),"bike_shift t=%.3f gear=%d rpm=%.0f kmh=%.2f\r\n",
                          Elapsed(),int(bike_.gear),state.rpm,state.speedKmh);
            DiagnosticLine(line);
        }
    }

    bool Frame(FrameInput& frame, const Pose* raw, XMFLOAT4X4& trackingToWorld) {
        const auto& actions = StandardVrActions();
        const bool recenter = frame.Pressed(actions.recenter);
        if (raw && (!anchored_ || recenter)) {
            origin_ = raw->p;
            const auto forward = TransformDirection({0,0,1},Matrix(*raw));
            if (std::hypot(forward.x,forward.z) > .01f)
                originYaw_ = std::atan2(forward.x,forward.z);
            anchored_ = true;
            ++trackingRevision_;
        }

        const auto trackingToBike = XMMatrixTranslation(-origin_.x,-origin_.y,-origin_.z)
            * XMMatrixRotationY(-originYaw_) * XMMatrixTranslation(0,1.51f,-.24f);
        XL::Inputs hands;
        hands.mounted = true;
        hands.focused = raw && frame.focused && !demo_;
        hands.calibrate = recenter;
        for (uint32_t i=0;i<2;++i) {
            const auto& pose = frame.PoseState(actions.handPose,i);
            hands.hands[i].trackingValid = hands.focused && pose.tracked;
            if (hands.hands[i].trackingValid)
                hands.hands[i].grip = GltfPose(FromMatrix(Matrix(pose.pose)*trackingToBike));
            hands.hands[i].gripHeld = frame.Down(actions.grab,i);
        }
        const auto leftStick = frame.Vector(actions.move);
        const auto rightStick = frame.Vector(actions.turn);
        const auto gesture = controls_.Update(hands,grips_);
        demand_ = inputControls_.Update({
            hands.focused && hands.hands[0].trackingValid && hands.hands[1].trackingValid,
            -gesture.steeringRad, gesture.throttle, 0.,
            frame.Analog(actions.primary,0),frame.Analog(actions.secondary,1),
            rightStick.y,leftStick.y
        });

        double dt = previousTime_ ? double(frame.targetDisplayTime-previousTime_)*1.e-9 : 0.;
        previousTime_ = running_ && raw && frame.focused ? frame.targetDisplayTime : 0;
        dt = running_ && raw && frame.focused ? std::clamp(dt,0.,.1) : 0.;
        remainder_ += dt;
        double radians = 0.;
        const auto previousGear = bike_.gear;
        while (remainder_ >= BikeDynamics::Tick && !Complete()) {
            remainder_ -= BikeDynamics::Tick;
            if (demo_) demand_ = BikeDemo(Elapsed());
            radians += bike_.Step(demand_,ground_.x-ground_.w+1.5,ground_.x+ground_.w-1.5,
                                  ground_.y-ground_.w+1.5,ground_.y+ground_.w-1.5);
            ++ticks_;
        }
        if (demo_ && dt == 0.) demand_ = BikeDemo(Elapsed());
        Apply(hands,radians,dt,previousGear);
        const auto transform = trackingToBike * XMMatrixRotationY(float(bike_.yaw))
            * XMMatrixTranslation(float(bike_.x),ground_.z,float(bike_.z));
        XMStoreFloat4x4(&trackingToWorld,transform);
        if (raw) frame.head = FromMatrix(Matrix(*raw)*transform);
        frame.trackingRevision = trackingRevision_;
        frame.farClipMeters = float(std::min(double(FarZ),std::hypot(
            std::abs(bike_.x-ground_.x)+ground_.w,std::abs(bike_.z-ground_.y)+ground_.w)+10.));
        return false;
    }

public:
    BikeSession(SceneData& scene, XMFLOAT4 ground, bool demo)
        : restNodes_(scene.nodes), poses_(scene.nodes), ground_(ground), demo_(demo) {
        if (scene.nodeNames.size()!=poses_.size()) Fail("XL500R rig names");
        for(uint32_t i=0;i<scene.nodeNames.size();++i)
            index_.emplace(scene.nodeNames[i],i);
        root_=Find("MOTO_ROOT");
        const auto steering = Find("STEERING");
        if (restNodes_[root_].parent!=Invalid || restNodes_[steering].parent!=root_)
            Fail("XL500R steering hierarchy");
        for (unsigned i=0;i<2;++i) {
            const auto node = Find(i==0 ? "GRIP_L_ANCHOR" : "GRIP_R_ANCHOR");
            if (restNodes_[node].parent!=steering) Fail("XL500R grip hierarchy");
            const auto p = FromMatrix(Matrix(restNodes_[node].pose)*Matrix(restNodes_[steering].pose));
            grips_.grips[i] = {{p.p.x,p.p.y,p.p.z},{p.q.x,p.q.y,p.q.z,p.q.w}};
        }
        bike_.x=ground.x;
        bike_.z=ground.y;
        Apply({},0.,0.,Gear::Neutral);
        scene.liveNodePoses=&poses_;
    }

    TrackingMapping Mapping() {
        return {this,
            [](void* self, FrameInput& input, const Pose* raw, bool, XMFLOAT4X4& transform) {
                return static_cast<BikeSession*>(self)->Frame(input,raw,transform);
            },
            [](void* self, TrackingEvent event) {
                auto& bike=*static_cast<BikeSession*>(self);
                bike.previousTime_=0;
                if (event!=TrackingEvent::ReferenceSpaceRebased) bike.anchored_=false;
            }};
    }

    void Start() {running_=true;}
    bool Complete() const {return demo_ && ticks_>=unsigned(BikeDemoSeconds/BikeDynamics::Tick);}
    double Elapsed() const {return ticks_*BikeDynamics::Tick;}
    static constexpr EngineModel SoundModel = EngineModel::XL500R;
    EngineTelemetry EngineSound() const {
        return {float(bike_.Rpm()), float(demand_.throttle), float(bike_.combustionLoad)};
    }
    const BikeDynamics& State() const {return bike_;}
};
} // namespace OASIS::VehicleLab
