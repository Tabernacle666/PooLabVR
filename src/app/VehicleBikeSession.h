#pragma once
#include "VehicleEngineDsp.h"
#include "CanadaDrive.h"
#include "PlanetRoad.h"
#include "Assets.h"
#include "VehicleInteraction.h"
#include <optional>
#include <cctype>
#include "VehicleStreetContact.h"
#include "VehicleGrassWheel.h"
#include "VehicleBikeDynamics.h"
#include "VehicleRiderCamera.h"
#include "VehiclePilotLamp.h"
#include "VehicleLampOptics.h"
#include "XL500R82Rig.h"
#include <unordered_map>

namespace OASIS::VehicleLab {

namespace XL = Oasis::XL500R82;

class BikeSession final : private XL::RigSink {
    uint32_t grassRelocation_{};
    const std::vector<SceneNode>& restNodes_;
    std::vector<SceneNode> poses_;
    std::unordered_map<std::string_view,uint32_t> index_;
    uint32_t root_{};
    XL::Controls controls_;
    XL::Rig rig_;
    XL::GripRest grips_;
    VehicleInteraction rider_;
    RiderCamera camera_;
    StickShift shift_;
    ThrottleArm throttle_;
    uint32_t headlampNode_{Invalid}, steeringNode_{Invalid};
    VehiclePilotLamp neutralLamp_, blueLamp_;
    BikeDynamics bike_;
    BikeCommand demand_;
    XMFLOAT4 ground_;
    const void* groundContext_{};
    std::optional<float>(*groundHeight_)(const void*,XMFLOAT3){};
    std::optional<PlanetRoad> road_;
    TouringTyre tyres_[2];
    double phase_{};
    void Follow(double dt){
        if(!road_)return;
        road_->Sample(bike_.yaw,{.7025f,-.7025f,0,0},nullptr,nullptr);
        if(dt<=0.)return;
        const auto h=road_->right*std::sin(bike_.yaw)+road_->forward*std::cos(bike_.yaw);
        const auto front=tyres_[0].Step(ActivePlanetSoil,road_->origin+h*.7025,h,bike_.pitch>.035?0.:1000.,
            .11,.34,bike_.speed,bike_.speed*(1.-demand_.frontBrake),phase_,0,dt);
        const auto rear=tyres_[1].Step(ActivePlanetSoil,road_->origin-h*.7025,h,bike_.pitch>.035?2150.:1150.,
            .13,.323,bike_.speed,bike_.wheel*.323,phase_,1,dt);
        road_->support.height+=float((front+rear)*.5);
        road_->support.pitch+=float(std::atan2(rear-front,1.405));
        bike_.speed=std::max(0.,bike_.speed+dt*(9.81*std::sin(road_->support.pitch)-
            (tyres_[0].drag+tyres_[1].drag)/220.));
    }
    VehicleStreetContact Contact() const {
        if(road_)return road_->support;
        return VehicleStreetContact::Sample(ground_.z,bike_.x,bike_.z,bike_.yaw,
            {.7025f,-.7025f,0.f,0.f},groundContext_,groundHeight_);
    }
    XMMATRIX BikeLocal()const{
        const auto support=Contact();
        // Raise the front about the rear tire contact, not the chassis centre.
        auto rot=XMMatrixTranslation(0.f,0.f,.7025f)*XMMatrixRotationX(-float(bike_.pitch))*
            XMMatrixTranslation(0.f,0.f,-.7025f)*support.Rotation(float(bike_.yaw));
        return road_?rot*road_->Basis():rot;
    }
    XMMATRIX Root()const{
        const auto p=RoadOrigin();
        return BikeLocal()*XMMatrixTranslation(float(p.x),float(p.y),float(p.z));
    }
    bool demo_, running_{}, headlampOn_{}, clutchReady_{true}, stalled_{};
    std::array<float,2> stalledGrips_{};
    static constexpr unsigned LampSteps=32;
    struct LampPart {RenderObject object;std::array<uint32_t,LampSteps+1> material{};unsigned channel{};bool frontLens{};};
    std::vector<LampPart> lampParts_;
    uint32_t tailNode_{Invalid};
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
        const auto& s=restNodes_[i].scale;
        const bool optical=name=="HEADLAMP_GLOW"||name=="HEADLAMP_HIGH_FILAMENT_GLOW"||
            name=="TAIL_AND_STOP_GLOW"||name=="TAIL_AND_STOP_HIGH_FILAMENT_GLOW";
        if(optical){const bool hidden=std::abs(s.x)<=.0011f&&std::abs(s.y)<=.0011f&&std::abs(s.z)<=.0011f;
            poses_[i].scale=hidden?XMFLOAT3{1,1,1}:s;return;}
        poses_[i].scale={float(s.x*scale.x),float(s.y*scale.y),float(s.z*scale.z)};
    }
    void RootPose(std::string_view name, XL::Pose p) override {
        const auto i = Find(name);
        if (restNodes_[i].parent != root_) Fail("XL500R rig root-space node");
        poses_[i].pose = {Vector(p.position),Quaternion(p.orientation)};
    }

    float GeneratorLevel()const{
        return RoadGeneratorLevel(bike_.engineRunning,bike_.Rpm(),bike_.Tuning().idleRpm,Elapsed());
    }
    float FrontLevel()const{return (demo_||headlampOn_)?GeneratorLevel()*bike_.Tuning().headlampPower/360.f:0.f;}
    float TailLevel()const{return (demo_||headlampOn_)?.25f*GeneratorLevel()*bike_.Tuning().tailGain*.01f:0.f;}
    float BrakeLevel()const{return Ignition()&&(demand_.frontBrake>.03||demand_.rearBrake>.03)?bike_.Tuning().brakeGain*.01f:0.f;}
    void PrepareOptics(SceneData& scene){
        // Anchor the red surface emitter to the physical lens, not a filament
        // whose authored visibility scale may change.
        for(const auto name:{"TAIL_AND_STOP_RED_LENS","TAIL_AND_STOP_LENS","TAIL_AND_STOP_GLOW"}){
            const auto tail=index_.find(name);
            if(tail!=index_.end()){tailNode_=tail->second;break;}
        }
        // Use known rig names, not unrelated instrument lenses. No geometry
        // copies: existing parts select prebuilt emission variants.
        for(auto it=scene.objects.begin();it!=scene.objects.end();){
            const auto node=scene.meshes.motions.at(it->mesh).node;
            if(node==Invalid){++it;continue;}
            bool frontLens=false,frontFilament=false,tailLens=false,tailFilament=false,brake=false;
            for(auto n=node;n!=Invalid&&n!=root_;n=restNodes_[n].parent){
                const auto& name=scene.nodeNames[n];
                frontLens|=name=="HEADLAMP_CLEAR_LENS";
                frontFilament|=name=="HEADLAMP_GLOW"||name=="HEADLAMP_HIGH_FILAMENT_GLOW";
                brake|=name=="TAIL_AND_STOP_HIGH_FILAMENT_GLOW";
                tailFilament|=name=="TAIL_AND_STOP_GLOW";
                tailLens|=name=="TAIL_AND_STOP_RED_LENS"||name=="TAIL_AND_STOP_LENS";
            }
            if(!frontLens&&!frontFilament&&!tailLens&&!tailFilament&&!brake){++it;continue;}
            LampPart part{};part.object=*it;
            part.channel=(frontLens||frontFilament)?0u:brake?2u:tailFilament?1u:3u;
            part.frontLens=part.channel==0u&&frontLens&&!frontFilament;
            const bool lens=part.frontLens||part.channel==3u;
            const auto source=scene.materials.at(it->material);
            for(unsigned j=0;j<=LampSteps;++j){
                const float x=float(j)/LampSteps;
                const auto m=RoadOpticalMaterial(source,2.f*x*x,lens,part.frontLens,part.channel);
                part.material[j]=uint32_t(scene.materials.size());
                scene.materials.push_back(m);scene.materialNames.emplace_back("XL500R optical variant");
            }
            lampParts_.push_back(part);it=scene.objects.erase(it);
        }
    }
    void Apply(const XL::Inputs& hands, double distanceRadians, double dt, Gear previousGear) {
        const auto pose=GltfPose(FromMatrix(Root()));
        auto& base=poses_[root_].pose;
        base={Vector(pose.position),Quaternion(pose.orientation)};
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
        state.headlampOn = demo_ || headlampOn_;
        state.highBeam = ignition && state.headlampOn;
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
        const bool wasMounted = rider_.Occupied();
        const bool wasRunning = bike_.engineRunning;
        const std::array<float,2> gripTravel{left.tracked?frame.Analog(actions.grab,0):0.f,
                                           right.tracked?frame.Analog(actions.grab,1):0.f};
        if (!demo_) {
            const auto event=rider_.Update(active,walking!=nullptr,
                          left.tracked?frame.Analog(actions.grab,0):0.,
                          right.tracked?frame.Analog(actions.grab,1):0.,
                          frame.Down(actions.shuttle,1),frame.targetDisplayTime);
            if(event==VehicleInteraction::Event::Start)stalled_=false;
            // Either grip can restart after a stall, even while the other is
            // held. Require deliberate analog travel from the stall position.
            if(active&&stalled_&&rider_.Seated()&&
                ((left.tracked&&std::abs(gripTravel[0]-stalledGrips_[0])>=.12f)||
                 (right.tracked&&std::abs(gripTravel[1]-stalledGrips_[1])>=.12f)))stalled_=false;
            if (wasMounted != rider_.Occupied()) {
                if (!rider_.Occupied()) {
                    camera_.Park(float(bike_.x),float(bike_.z),float(bike_.yaw));
                    bike_.Park();remainder_=0.;stalled_=false;
                }
                if (raw) camera_.Anchor(*raw);
            }
            bike_.SetEngine(rider_.Running()&&!stalled_);
        }

        const auto trackingToBike = camera_.Local(1.51f,-.24f);
        const auto vehicleToWorld=Root();
        const auto handSpace = rider_.Occupied() ? trackingToBike :
            (walking ? XMLoadFloat4x4(walking) : camera_.Beside(Contact().height)) *
            XMMatrixInverse(nullptr,vehicleToWorld);
        XL::Inputs hands;
        hands.mounted = rider_.Occupied();
        hands.focused = active && !demo_;
        hands.calibrate = recenter || (rider_.Occupied() && !wasMounted);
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

        remainder_ += (rider_.Running()||demo_)?dt:0.;
        double radians = 0.;
        const auto previousGear = bike_.gear;
        while (remainder_ >= BikeDynamics::Tick && !Complete()) {
            remainder_ -= BikeDynamics::Tick;
            if (demo_) demand_ = BikeDemo(Elapsed());
            if(road_){
                bike_.x=bike_.z=0.;
                const auto advance=bike_.Step(demand_,-1.e8,1.e8,-1.e8,1.e8);
                radians+=advance;phase_+=advance;
                road_->Move(bike_.x,bike_.z);Follow(BikeDynamics::Tick);
            }else radians += bike_.Step(demand_,ground_.x-ground_.w+1.5,ground_.x+ground_.w-1.5,
                                  ground_.y-ground_.w+1.5,ground_.y+ground_.w-1.5);
            if(rider_.Running()&&!bike_.engineRunning&&!stalled_){
                stalled_=true;stalledGrips_=gripTravel;
            }
            ++ticks_;
        }
        if (demo_ && dt == 0.) demand_ = BikeDemo(Elapsed());
        Apply(hands,radians,dt,previousGear);
        const bool mounted = demo_ || rider_.Occupied();
        const auto posture = camera_.Body(!demo_ && mounted && active ? frame.Vector(actions.move) : XMFLOAT2{},
                                          .90f,dt,recenter || !mounted);
        auto transform=mounted?trackingToBike*posture*Root():camera_.Beside(Contact().height);
        if(road_){
            const auto local=mounted?trackingToBike*posture:camera_.Local(1.55f,0.f)*XMMatrixTranslation(-1.f,0.f,0.f);
            transform=local*BikeLocal();
            const auto v=TransformPoint({0,0,0},transform);
            const auto p=RoadOrigin()+WorldPoint{v.x,v.y,v.z};
            transform.r[3]=XMVectorSet(float(p.x),float(p.y),float(p.z),1.f);
            frame.trackingResidual=p-WorldPoint{float(p.x),float(p.y),float(p.z)};
        }
        XMStoreFloat4x4(&trackingToWorld,transform);
        if (raw) frame.head = FromMatrix(Matrix(*raw)*transform);
        frame.trackingRevision = camera_.Revision();
        frame.farClipMeters = float(std::min(double(FarZ),std::hypot(
            std::abs(bike_.x-ground_.x)+ground_.w,std::abs(bike_.z-ground_.y)+ground_.w)+10.));
        return false;
    }

public:
    BikeSession(SceneData& scene,XMFLOAT4 ground,bool demo,const void* context=nullptr,
                std::optional<float>(*height)(const void*,XMFLOAT3)=nullptr)
        :restNodes_(scene.nodes),poses_(scene.nodes),ground_(ground),groundContext_(context),groundHeight_(height),demo_(demo){
        if (scene.nodeNames.size()!=poses_.size()) Fail("XL500R rig names");
        for(uint32_t i=0;i<scene.nodeNames.size();++i)
            index_.emplace(scene.nodeNames[i],i);
        root_=Find("MOTO_ROOT");
        const auto steering = Find("STEERING");
        steeringNode_=steering;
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
        ConfigureRoadHeadlamp(beam);
        bool foundBeam=false;
        for(auto& light:scene.lights)if(light.animationNode==headlampNode_){
            ConfigureRoadHeadlamp(light);foundBeam=true;
        }
        if(!foundBeam)scene.lights.push_back(beam);
        PrepareOptics(scene);
        Apply({},0.,0.,Gear::Neutral);
        scene.liveNodePoses=&poses_;
    }

    void LeaveSeat() {
        rider_={};
        bike_.SetEngine(false);
        bike_.Park();stalled_=false;
        demand_={};
        demand_.gear=bike_.gear;
        Apply({},0.,0.,bike_.gear);
    }
    float SeatTravel() const {return demo_?1.f:rider_.Travel();}
    bool Mounted() const {return rider_.Occupied();}
    bool Seated()const{return rider_.Seated();}
    bool Running()const{return bike_.engineRunning;}
    static constexpr bool SupportsHandLamp=false;
    bool HandLampActive()const{return false;}
    void ToggleHandLamp(){}
    void UpdateHandLamp(const PoseActionState&,FXMMATRIX){}
    XMFLOAT3 SeatPosition()const{return TransformPoint({0.f,1.51f,-.24f},Root());}
    std::array<GrassWheel,3> GrassWheels()const{
        const auto root=Root();
        // Same support coordinates as Contact(); front wheel stops contacting
        // during a wheelie. Widths are approximate physical tyre half-widths.
        const auto heading=TransformDirection({0.f,0.f,bike_.speed<0.?-1.f:1.f},root);
        return {{ {TransformPoint({0.f,0.f,.7025f},root),.055f,bike_.pitch<.035,heading,grassRelocation_},
                   {TransformPoint({0.f,0.f,-.7025f},root),.065f,true,heading,grassRelocation_},{} }};
    }
    void IdleInteraction(const FrameInput& frame){const auto& a=StandardVrActions();rider_.Update(frame.focused,false,frame.Analog(a.grab,0),frame.Analog(a.grab,1),false,frame.targetDisplayTime);previousTime_=0;}
    void BindTuning(const BigRedTuning& t){bike_.settings=&t;}
    std::array<double,3> TyreWork()const{return {bike_.speed, std::max(demand_.frontBrake,demand_.rearBrake), bike_.wheel*.323-bike_.speed};}
    BigRedTelemetry Telemetry()const{return {float(bike_.Rpm()),int(bike_.gear),bike_.engineRunning,float(bike_.speed),float(bike_.pitch),float(demand_.clutch),float(std::max(demand_.frontBrake,demand_.rearBrake)),headlampOn_,rider_.Seated(),bike_.missed>0.};}
    void BindSurface(Planet body,double half){road_.emplace();road_->surface={body,half};}
    uint32_t RoadRoot()const{return root_;}
    uint32_t RoadLamp()const{return headlampNode_;}
    WorldPoint RoadOrigin()const{
        if(road_)return road_->Position();
        return {bike_.x,Contact().height,bike_.z};
    }
    const RiderCamera& ViewAnchor()const{return camera_;}
    double ViewSpeed()const{return bike_.speed;}
    WorldPoint WorldSeat()const{
        const auto v=TransformPoint({0,1.51f,-.24f},BikeLocal());
        return RoadOrigin()+WorldPoint{v.x,v.y,v.z};
    }
    void ParkBike(const RoadPose& p){
        road_->up=p.radial*(1./Planet::Radius);
        road_->right=p.right;
        road_->Locate(road_->surface.body.center+p.radial);
        if(!Mounted())rider_.StartParked();
        ResetBike(0.f,0.f,float(p.yaw));
    }
    void Relocate(float x,float z,float yaw=0.f) {
        if(road_){
            const auto s=road_->surface;BindSurface(s.body,s.gridHalfOffset);
            road_->Locate({x,s.body.TangentHeight(x,z),z});
        }
        ResetBike(x,z,yaw);
    }
    void ResetBike(float x,float z,float yaw){
        ++grassRelocation_;
        bike_.Park();bike_.x=x; bike_.z=z;bike_.yaw=yaw;
        Follow(0.);
        bike_.gear=Gear::Neutral;demand_={};demand_.gear=bike_.gear;
        previousTime_=0;stalled_=false;
        camera_.Park(x,z,yaw);
        Apply({},0.,0.,bike_.gear);
    }
    void Tick(FrameInput& frame,const Pose* raw,XMFLOAT4X4& transform,const XMFLOAT4X4* walking) {
        Frame(frame,raw,transform,walking);
    }
    bool Ignition() const {return demo_ || rider_.Seated();}
    void AppendPilotLamps(RenderScene& scene) const {
        neutralLamp_.Append(scene,Ignition() && bike_.gear==Gear::Neutral);
        blueLamp_.Append(scene,Ignition() && (demo_||headlampOn_));
        for(const auto& part:lampParts_){
            auto object=part.object;
            const float brightness=part.channel==1u?TailLevel():part.channel==2u?BrakeLevel():
                part.channel==3u?std::max(TailLevel(),BrakeLevel()):FrontLevel();
            const float level=part.frontLens?brightness*bike_.Tuning().headlampLensGain/1200.f:brightness;
            const auto step=unsigned(std::clamp(std::lround(std::sqrt(std::clamp(level,0.f,2.f)*.5f)*LampSteps),0L,long(LampSteps)));
            object.material=part.material[step];scene.objects.push_back(object);
        }
        scene.count=uint32_t(scene.objects.size());
    }
    // Resolve the fixed lens position directly in BETA. Use the Big Red
    // optical profile, not the shuttle boost. Do not duplicate the source.
    void UseWorldLights(SceneData& scene)const{
        std::erase_if(scene.lights,[&](const SceneLight& l){return l.animationNode==headlampNode_;});
    }
    void AppendWorldLights(RenderScene& scene,const std::vector<XMFLOAT4X4>& world)const{
        const auto mirror=XMMatrixScaling(1.f,1.f,-1.f);
        const auto body=Root();
        const float front=FrontLevel();
        if(front>0.f&&headlampNode_<world.size()){
            const auto lens=mirror*XMLoadFloat4x4(&world[headlampNode_])*mirror;
            const auto rest=XMMatrixRotationQuaternion(XMLoadFloat4(&restNodes_[steeringNode_].pose.q));
            const auto live=XMMatrixRotationQuaternion(XMLoadFloat4(&poses_[steeringNode_].pose.q));
            const auto steer=mirror*XMMatrixTranspose(rest)*live*mirror;
            const auto forward=Unit(TransformDirection({0.f,0.f,1.f},steer*body));
            SceneLight lamp{};
            lamp.id=0x640010f0u;
            lamp.position=Add(TransformPoint({0,0,0},lens),Scale(forward,.10f));
            lamp.direction=Unit(TransformDirection({0.f,-.07f,1.f},steer*body));
            ConfigureRoadHeadlamp(lamp);
            lamp.power*=front;
            lamp.flags=1u; // same ordinary shadowed spot as the Big Red
            scene.lights.push_back(lamp);
        }
        scene.lightCount=uint32_t(scene.lights.size());
    }
    void AppendMicroLights(RenderScene& scene,const std::vector<XMFLOAT4X4>& world)const{
        const float level=std::max(TailLevel(),BrakeLevel());
        if(level<=0.f||tailNode_==Invalid||tailNode_>=world.size())return;
        const auto mirror=XMMatrixScaling(1.f,1.f,-1.f);
        const auto tail=mirror*XMLoadFloat4x4(&world[tailNode_])*mirror;
        const auto rear=Unit(TransformDirection({0,0,-1},Root()));
        scene.microLights.push_back(RoadTailEmitter(TransformPoint({0.f,0.f,0.f},tail),rear,level));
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
        if(!demo_&&!headlampOn_){light.power=0.f;light.flags=0;return;}
        light.power*=FrontLevel();
        // The lens is a mesh pivot, not a glTF punctual-light axis. Aim
        // along the bike's native +Z, applying the live steering delta
        // in chassis space, then the chassis yaw, pitch and ground tilt.
        const auto mirror=XMMatrixScaling(1.f,1.f,-1.f);
        const auto rest=XMMatrixRotationQuaternion(XMLoadFloat4(&restNodes_[steeringNode_].pose.q));
        const auto live=XMMatrixRotationQuaternion(XMLoadFloat4(&poses_[steeringNode_].pose.q));
        const auto steer=mirror*XMMatrixTranspose(rest)*live*mirror;
        const auto forward=Unit(TransformDirection({0.f,0.f,1.f},steer*Root()));
        light.direction=Unit(TransformDirection({0.f,-.07f,1.f},steer*Root()));
        // Start just outside the lens so the housing cannot occlude its
        // own beam. Graphics already resolved the live lens position.
        light.position=Add(light.position,Scale(forward,.10f));
    }
    void EnableNightTestLighting(){headlampOn_=true;Apply({},0.,0.,bike_.gear);}
    void Start() {running_=true;}
    bool Complete() const {return demo_ && ticks_>=unsigned(BikeDemoSeconds/BikeDynamics::Tick);}
    double Elapsed() const {return ticks_*BikeDynamics::Tick;}
    static constexpr EngineModel SoundModel = EngineModel::XL500R;
    EngineTelemetry EngineSound() const {
        return {float(bike_.Rpm()),float(demand_.throttle),float(bike_.combustionLoad),bike_.Tuning().Volume(float(bike_.Rpm()))};
    }
    const BikeDynamics& State() const {return bike_;}
};
} // namespace OASIS::VehicleLab
