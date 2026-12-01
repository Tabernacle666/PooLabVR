#pragma once
#include "VehicleEngineDsp.h"
#include "PermanentTerrain.h"
#include "VehicleStreetContact.h"
#include "VehicleBikeDynamics.h"
#include "VehicleRiderCamera.h"
#include "VehiclePilotLamp.h"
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
    HandlebarRider rider_;
    RiderCamera camera_;
    StickShift shift_;
    ThrottleArm throttle_;
    uint32_t headlampNode_{Invalid};
    VehiclePilotLamp neutralLamp_, blueLamp_;
    BikeDynamics bike_;
    BikeCommand demand_;
    XMFLOAT4 ground_;
    const StreetProfile* street_{};
    VehicleStreetContact Contact() const {
        return VehicleStreetContact::Sample(street_,ground_.z,bike_.x,bike_.z,bike_.yaw,
                                           {.7025f,-.7025f,0.f,0.f});
    }
    bool demo_, running_{}, headlampOn_{}, clutchReady_{true};
    int64_t previousTime_{};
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
        const auto support=Contact();
        auto& base = poses_[root_].pose;
        base.p = {float(bike_.x),support.height,float(-bike_.z)};
        base.q=support.GltfRotation(float(bike_.yaw));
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
        const bool ignition = Ignition();
        state.neutral = ignition && bike_.gear == Gear::Neutral;
        state.lighting = ignition;
        state.separateHeadlamp = true;
        state.headlampOn = ignition && (demo_ || headlampOn_);
        state.braking = demand_.frontBrake > .03 || demand_.rearBrake > .03;
        rig_.Apply(hands,command,state,dt,*this);
        if (command.shiftStep) {
            char line[128];
            std::snprintf(line,sizeof(line),"bike_shift t=%.3f gear=%d rpm=%.0f kmh=%.2f\r\n",
                          Elapsed(),int(bike_.gear),state.rpm,state.speedKmh);
            DiagnosticLine(line);
        }
    }

    bool Frame(FrameInput& frame, const Pose* raw, XMFLOAT4X4& trackingToWorld, const XMFLOAT4X4* walking = nullptr) {
        const auto& actions = StandardVrActions();
        const bool active = running_ && raw && frame.focused;
        const double dt = active && previousTime_ ?
            std::clamp(double(frame.targetDisplayTime-previousTime_)*1.e-9,0.,.1) : 0.;
        previousTime_ = active ? frame.targetDisplayTime : 0;
        const bool recenter = !demo_ && frame.Pressed(actions.recenter);
        camera_.UpdateAnchor(raw,recenter);

        const auto& left = frame.PoseState(actions.handPose,0);
        const auto& right = frame.PoseState(actions.handPose,1);
        const bool leftGrip = left.tracked && frame.Down(actions.grab,0);
        const bool rightGrip = right.tracked && frame.Down(actions.grab,1);
        const bool wasMounted = rider_.Mounted();
        const bool wasRunning = rider_.EngineRunning();
        if (!demo_) {
            rider_.Update(dt,active,walking!=nullptr,
                          left.tracked?frame.Analog(actions.grab,0):0.,
                          right.tracked?frame.Analog(actions.grab,1):0.);
            if (wasMounted != rider_.Mounted()) {
                if (!rider_.Mounted()) {
                    camera_.Park(float(bike_.x),float(bike_.z),float(bike_.yaw));
                    headlampOn_ = false;
                    bike_.speed=0.;
                }
                if (raw) camera_.Anchor(*raw);
            }
            bike_.SetEngine(rider_.EngineRunning());
        }

        const auto trackingToBike = camera_.Local(1.51f,-.24f);
        const auto vehicleToWorld = Contact().Rotation(float(bike_.yaw)) *
            XMMatrixTranslation(float(bike_.x),Contact().height,float(bike_.z));
        const auto handSpace = rider_.Mounted() ? trackingToBike :
            (walking ? XMLoadFloat4x4(walking) : camera_.Beside(Contact().height)) *
            XMMatrixInverse(nullptr,vehicleToWorld);
        XL::Inputs hands;
        hands.mounted = rider_.Mounted();
        hands.focused = active && !demo_;
        hands.calibrate = recenter || (rider_.Mounted() && !wasMounted);
        hands.gripSteering = true;
        for (uint32_t i=0;i<2;++i) {
            const auto& pose = frame.PoseState(actions.handPose,i);
            hands.hands[i].trackingValid = hands.focused && pose.tracked;
            hands.hands[i].gripHeld = i==0 ? leftGrip : rightGrip;
            if (hands.hands[i].trackingValid)
                hands.hands[i].grip = GltfPose(FromMatrix(Matrix(pose.pose)*handSpace));
        }
        if (!demo_) {
            const bool seated = active && rider_.Seated();
            const bool handsOn = seated && (leftGrip || rightGrip);
            if (seated && frame.Pressed(actions.gravity,0)) headlampOn_ = !headlampOn_;
            const auto gesture = controls_.Update(hands,grips_);
            const int step = shift_.Update(frame.Vector(actions.turn).x,handsOn);
            demand_.gear = BikeShift(demand_.gear,step);
            demand_.steering = -gesture.steeringRad;
            demand_.throttle = throttle_.Update(gesture.throttle,handsOn && bike_.engineRunning);
            demand_.frontBrake = seated ? frame.Analog(actions.secondary,1) : 0.;
            demand_.rearBrake = seated && frame.Down(actions.vehicleRearBrake,1) ? 1. : 0.;
            const double clutch = seated ? frame.Analog(actions.primary,0) : 0.;
            if (!wasRunning && bike_.engineRunning)
                clutchReady_ = bike_.gear == Gear::Neutral || clutch >= .65;
            if (demand_.gear == Gear::Neutral || clutch >= .65) clutchReady_ = true;
            demand_.clutch = bike_.engineRunning && !clutchReady_ ? 1. : clutch;
        }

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
        const bool mounted = demo_ || rider_.Mounted();
        const auto posture = camera_.Body(!demo_ && mounted && active ? frame.Vector(actions.move) : XMFLOAT2{},
                                          .90f,dt,recenter || !mounted);
        const auto transform = mounted ? trackingToBike * posture * Contact().Rotation(float(bike_.yaw)) *
            XMMatrixTranslation(float(bike_.x),Contact().height,float(bike_.z)) : camera_.Beside(Contact().height);
        XMStoreFloat4x4(&trackingToWorld,transform);
        if (raw) frame.head = FromMatrix(Matrix(*raw)*transform);
        frame.trackingRevision = camera_.Revision();
        frame.farClipMeters = float(std::min(double(FarZ),std::hypot(
            std::abs(bike_.x-ground_.x)+ground_.w,std::abs(bike_.z-ground_.y)+ground_.w)+10.));
        return false;
    }

public:
    BikeSession(SceneData& scene, XMFLOAT4 ground, bool demo,const StreetProfile* street=nullptr)
        : restNodes_(scene.nodes), poses_(scene.nodes), ground_(ground), street_(street), demo_(demo) {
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
        bike_.SetEngine(demo_);
        camera_.Park(ground.x,ground.y,0.f);
        neutralLamp_.Prepare(scene,Find("NEUTRAL_PILOT_LAMP_COLORED_LENS"),{.10f,1.9f,.32f});
        blueLamp_.Prepare(scene,Find("HIGH_BEAM_PILOT_LAMP_COLORED_LENS"),{.025f,.25f,2.1f});
        headlampNode_=Find("HEADLAMP_CLEAR_LENS");
        SceneLight beam;
        beam.animationNode=headlampNode_;
        beam.radius=48.f;
        beam.outerCos=.91f;
        beam.innerCos=.97f;
        beam.color={1.f,.86f,.66f};
        beam.power=500.f;
        scene.lights.push_back(beam);
        Apply({},0.,0.,Gear::Neutral);
        scene.liveNodePoses=&poses_;
    }

    void LeaveSeat() {
        rider_={};
        bike_.SetEngine(false);
        bike_.speed=0.;
        demand_={};
        demand_.gear=bike_.gear;
        headlampOn_=false;
        Apply({},0.,0.,bike_.gear);
    }
    float SeatTravel() const {return demo_?1.f:rider_.Travel();}
    bool Mounted() const {return rider_.Mounted();}
    void Relocate(float x,float z) {
        bike_.x=x; bike_.z=z;
        camera_.Park(x,z,0.f);
        Apply({},0.,0.,bike_.gear);
    }
    void Tick(FrameInput& frame,const Pose* raw,XMFLOAT4X4& transform,const XMFLOAT4X4* walking) {
        Frame(frame,raw,transform,walking);
    }
    bool Ignition() const {return demo_ || rider_.Seated();}
    void AppendPilotLamps(RenderScene& scene) const {
        neutralLamp_.Append(scene,Ignition() && bike_.gear==Gear::Neutral);
        blueLamp_.Append(scene,Ignition() && (demo_||headlampOn_));
    }

    TrackingMapping Mapping() {
        return {this,
            [](void* self, FrameInput& input, const Pose* raw, bool, XMFLOAT4X4& transform) {
                return static_cast<BikeSession*>(self)->Frame(input,raw,transform);
            },
            [](void* self, TrackingEvent event) {
                auto& bike=*static_cast<BikeSession*>(self);
                bike.previousTime_=0;
                bike.camera_.ResetTracking(event);
            }};
    }

    void AdjustLight(SceneLight& light) const {
        if (light.animationNode!=headlampNode_) return;
        if (!demo_ && (!rider_.Mounted() || !headlampOn_)) {
            light.power=0.f;
            light.flags=0;
            return;
        }
        const auto direction=Add(light.direction,{0.f,-.07f,0.f});
        XMStoreFloat3(&light.direction,XMVector3Normalize(XMLoadFloat3(&direction)));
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
