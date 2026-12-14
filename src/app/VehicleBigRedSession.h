#pragma once
#include "VehicleEngineDsp.h"
#include "VehicleAcousticDsp.h"
#include "VehicleTireDsp.h"
#include "ATC250ES85Rig.h"
#include "VehicleBigRedDynamics.h"
#include "Assets.h"
#include "VehicleInteraction.h"
#include "VehicleStreetContact.h"
#include "VehicleRiderCamera.h"
#include "VehiclePilotLamp.h"
#include "VehicleLampOptics.h"
#include <unordered_map>
#include <optional>
#include <cctype>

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
    const void* groundContext_{};
    std::optional<float>(*ground_)(const void*,XMFLOAT3){};
    VehicleStreetContact Contact() const {
        return VehicleStreetContact::Sample(terrain_.z,vehicle_.x,vehicle_.z,vehicle_.yaw,
                                           {.6085f,-.6285f,0.f,.84f},groundContext_,ground_);
    }
    VehicleInteraction rider_;
    RiderCamera camera_;
    StickShift shift_;
    ThrottleArm throttle_;
    bool handLamp_{};
    std::optional<Pose> aimLamp_;
    uint32_t headlampNode_{Invalid}, reverseFilament_{Invalid};
    VehiclePilotLamp neutralLamp_, reverseLamp_;
    // Prebuilt material variants: one existing mesh submission per optical part.
    static constexpr unsigned LampSteps=32;
    struct LampPart {
        RenderObject object{};
        std::array<uint32_t,LampSteps+1> material{};
        unsigned channel{}; // 0 front, 1 tail, 2 brake, 3 tail lens
        bool frontLens{};
    };
    std::vector<LampPart> lampParts_;
    uint32_t lowFilament_{Invalid}, highFilament_{Invalid},tailLow_{Invalid},tailHigh_{Invalid};
    bool demo_,running_{},headlampOn_{};
    int64_t previousTime_{}, parkedAudioTime_{};
    unsigned ticks_{};
    double accumulated_{};

    // Park in neutral for an unattended, physically running audio source.
    void ParkForAudio() {
        vehicle_.speed=0.;vehicle_.gear=AtcGear::Neutral;
        command_={};command_.gear=AtcGear::Neutral;
        throttle_={};shift_={};accumulated_=0.;parkedAudioTime_=0;
    }
    void TickParkedAudio(const FrameInput& frame) {
        const auto now=frame.targetDisplayTime;
        const double dt=parkedAudioTime_?std::clamp(double(now-parkedAudioTime_)*1.e-9,0.,.1):0.;
        parkedAudioTime_=now;
        if(!vehicle_.engineRunning)return;
        accumulated_+=dt;
        const double edge=terrain_.w-1.5;
        while(accumulated_>=AtcDynamics::Tick){
            accumulated_-=AtcDynamics::Tick;
            vehicle_.Step(command_,terrain_.x-edge,terrain_.x+edge,terrain_.y-edge,terrain_.y+edge);
        }
    }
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
        // The authored reverse filament starts hidden at 0.001 scale.
        const auto authored=rest_[i].scale;
        const bool hiddenHeadFilament=(i==lowFilament_||i==highFilament_||i==tailLow_||i==tailHigh_)&&
            std::abs(authored.x)<=.0011f&&std::abs(authored.y)<=.0011f&&std::abs(authored.z)<=.0011f;
        const auto bindScale=(i==reverseFilament_||hiddenHeadFilament)?XMFLOAT3{1.f,1.f,1.f}:authored;
        poses_[i].scale={float(bindScale.x*multiplier.x),float(bindScale.y*multiplier.y),
                         float(bindScale.z*multiplier.z)};
    }
    void RootSpace(std::string_view name,ATC::Pose pose,ATC::Vec scale) override {
        const auto i=Node(name);
        if(rest_[i].parent!=root_)Fail("ATC250ES root-space node");
        poses_[i].pose={Vector(pose.position),Quaternion(pose.orientation)};
        poses_[i].scale=Vector(scale);
    }
    float GeneratorLevel() const {
        return RoadGeneratorLevel(vehicle_.engineRunning,vehicle_.Rpm(),vehicle_.Tuning().idleRpm,Elapsed());
    }
    float HeadlampLevel() const {
        if(!vehicle_.engineRunning&&handLamp_)return aimLamp_?.12f:0.f;
        return GeneratorLevel();
    }
    float TailLevel() const {
        return (demo_||headlampOn_)?.25f*GeneratorLevel()*vehicle_.Tuning().tailGain*.01f:0.f;
    }
    float BrakeLevel() const {
        return Ignition()&&(command_.front>.03||command_.rear>.03)?vehicle_.Tuning().brakeGain*.01f:0.f;
    }
    static unsigned MaterialStep(float level){
        return unsigned(std::clamp(std::lround(std::sqrt(std::clamp(level,0.f,2.f)*.5f)*LampSteps),0L,long(LampSteps)));
    }
    void Headlamp(std::string_view,ATC::Pose,int) override {
        // Rig::Glow owns on/off visibility. Keep the authored filament size;
        // output is controlled by the material rather than shrinking geometry.
    }
    bool LampPowered() const {
        return handLamp_?aimLamp_.has_value():(demo_||headlampOn_);
    }
    static std::string Lower(std::string_view name) {
        std::string result(name);
        for(char& c:result)c=char(std::tolower(static_cast<unsigned char>(c)));
        return result;
    }
    void PrepareHeadlamp(SceneData& scene) {
        const auto lampRoot=Node("ATC_HEADLAMP");
        lowFilament_=Node("ATC_HEADLAMP_FILAMENT_LOW");
        highFilament_=Node("ATC_HEADLAMP_FILAMENT_HIGH");
        tailLow_=Node("ATC_TAIL_FILAMENT_LOW");tailHigh_=Node("ATC_TAIL_FILAMENT_HIGH");
        const auto tailRoot=rest_[tailLow_].parent;
        unsigned tailCount=0;
        unsigned filamentCount=0,lensCount=0;
        for(auto it=scene.objects.begin();it!=scene.objects.end();){
            const auto node=scene.meshes.motions.at(it->mesh).node;
            if(node==Invalid){++it;continue;}
            bool inLamp=false,filament=false,inTail=false;
            unsigned channel=0;
            for(auto n=node;n!=Invalid;n=rest_[n].parent){
                if(n==lowFilament_||n==highFilament_)filament=true;
                if(n==tailLow_){filament=true;channel=1;}
                if(n==tailHigh_){filament=true;channel=2;}
                if(n==tailRoot&&tailRoot!=root_)inTail=true;
                if(n==lampRoot){inLamp=true;break;}
            }
            if(!inLamp&&!inTail&&!channel){++it;continue;}
            const auto source=scene.materials.at(it->material);
            const auto name=Lower(scene.nodeNames[node])+" "+Lower(scene.materialNames.at(it->material));
            const auto has=[&](std::string_view token){return name.find(token)!=std::string::npos;};
            // Match only optical surfaces of this detachable headlamp, not the
            // housing, reflector, instrument glass or other vehicle materials.
            const bool lens=!filament&&(inLamp||inTail)&&!has("reflector")&&!has("housing")&&
                !has("bezel")&&!has("bulb")&&
                (has("lens")||has("glass")||has("cabochon")||has("verre")||has("diffuser"));
            if(!filament&&!lens){++it;continue;}
            if(lens&&!inLamp)channel=3;
            LampPart part;
            part.object=*it;part.channel=channel;part.frontLens=lens&&channel==0u;
            if(channel)++tailCount;else if(filament)++filamentCount;else ++lensCount;
            for(unsigned step=0;step<=LampSteps;++step){
                const float t=float(step)/float(LampSteps);
                const auto m=RoadOpticalMaterial(source,2.f*t*t,lens,part.frontLens,channel);
                part.material[step]=uint32_t(scene.materials.size());
                scene.materials.push_back(m);
                scene.materialNames.emplace_back(lens?"Big Red optical glass":"Big Red powered filament");
            }
            lampParts_.push_back(part);
            it=scene.objects.erase(it);
        }
        char line[128];
        std::snprintf(line,sizeof(line),"bigred_headlamp optics filament_parts=%u lens_parts=%u tail_parts=%u\r\n",filamentCount,lensCount,tailCount);
        DiagnosticLine(line);
    }
    ATC::Vehicle Feedback(double radians=0.) const {
        ATC::Vehicle state;
        state.speedKmh=vehicle_.speed*3.6;
        state.frontWheelDelta=state.rearAxleDelta=radians;
        state.neutral=vehicle_.gear==AtcGear::Neutral;
        state.reverse=vehicle_.gear==AtcGear::Reverse;
        state.ignition=Ignition();
        state.handLampPowered=(handLamp_&&aimLamp_.has_value())||headlampOn_;
        state.headlampOn=demo_||headlampOn_||(handLamp_&&aimLamp_.has_value());
        state.lighting=demo_||headlampOn_;
        state.braking=Ignition()&&(command_.front>.03||command_.rear>.03);
        return state;
    }
    void Apply(const ATC::Inputs& input,double radians,double dt,AtcGear previous) {
        const auto support=Contact();
        auto& root=poses_[root_].pose;
        root.p={float(vehicle_.x),support.height,float(-vehicle_.z)};
        root.q=support.GltfRotation(float(vehicle_.yaw));
        const int gearStep=(int(vehicle_.gear)>int(previous))-(int(vehicle_.gear)<int(previous));
        rig_.ApplyFrame(input,Feedback(radians),
            {-RoadSteering(command_.steering,vehicle_.speed),command_.throttle,command_.front,command_.rear,gearStep,
             vehicle_.gear==AtcGear::Reverse},dt,*this);
        if(gearStep&&demo_){
            char line[128];
            std::snprintf(line,sizeof(line),"bigred_shift t=%.3f gear=%d rpm=%.0f kmh=%.2f\r\n",
                          Elapsed(),int(vehicle_.gear),vehicle_.Rpm(),vehicle_.speed*3.6);
            DiagnosticLine(line);
        }
    }
    bool Frame(FrameInput& frame,const Pose* raw,XMFLOAT4X4& trackingToWorld, const XMFLOAT4X4* walking = nullptr) {
        const auto& actions=StandardVrActions();
        const bool active=running_&&raw&&frame.focused;
        const double dt=active&&previousTime_?
            std::clamp(double(frame.targetDisplayTime-previousTime_)*1.e-9,0.,.1):0.;
        previousTime_=active?frame.targetDisplayTime:0;
        parkedAudioTime_=0;
        const bool recenter=!demo_&&frame.Pressed(actions.recenter);
        camera_.UpdateAnchor(raw,recenter);

        const auto& left=frame.PoseState(actions.handPose,0);
        const auto& right=frame.PoseState(actions.handPose,1);
        const bool leftGrip=left.tracked&&frame.Down(actions.grab,0);
        const bool rightGrip=right.tracked&&frame.Down(actions.grab,1);
        const bool wasMounted=rider_.Occupied();
        if(!demo_){
            const auto event=rider_.Update(active,walking!=nullptr,
                          left.tracked?frame.Analog(actions.grab,0):0.,
                          right.tracked?frame.Analog(actions.grab,1):0.,
                          frame.Down(actions.shuttle,1),frame.targetDisplayTime);
            if(event==VehicleInteraction::Event::Start&&!handLamp_)headlampOn_=true;
            if(event==VehicleInteraction::Event::Board&&handLamp_){
                headlampOn_=true;handLamp_=false;aimLamp_.reset();
            }
            if(wasMounted!=rider_.Occupied()){
                if(!rider_.Occupied()){
                    camera_.Park(float(vehicle_.x),float(vehicle_.z),float(vehicle_.yaw));
                    ParkForAudio();
                }
                if(raw)camera_.Anchor(*raw);
            }
            vehicle_.SetEngine(rider_.Running());
        }

        const auto seat=camera_.Local(1.32f,-.26f);
        const auto vehicleToWorld=Contact().Rotation(float(vehicle_.yaw))*
            XMMatrixTranslation(float(vehicle_.x),Contact().height,float(vehicle_.z));
        const auto handSpace=rider_.Occupied()?seat:
            (walking ? XMLoadFloat4x4(walking) : camera_.Beside(Contact().height)) *
            XMMatrixInverse(nullptr,vehicleToWorld);
        ATC::Inputs hands;
        hands.focused=active&&!demo_;
        hands.mounted=rider_.Occupied();
        hands.calibrate=recenter||(rider_.Occupied()&&!wasMounted);
        hands.triggerDrive=true;
        for(uint32_t i=0;i<2;++i){
            const auto& pose=frame.PoseState(actions.handPose,i);
            auto& hand=hands.hands[i];
            hand.tracked=hands.focused&&pose.tracked;
            hand.grab=i==0?leftGrip:rightGrip;
            hand.onHandlebar=hands.mounted&&hand.grab;
            if(hand.tracked){
                const auto p=FromMatrix(Matrix(pose.pose)*handSpace);
                hand.grip={{p.p.x,p.p.y,-p.p.z},{-p.q.x,-p.q.y,p.q.z,p.q.w}};
            }
        }
        const auto before=vehicle_.gear;
        if(!demo_){
            const bool seated=active&&rider_.Seated();
            const bool handsOn=seated&&(leftGrip||rightGrip);
            if(seated&&frame.Pressed(actions.gravity,0))headlampOn_=!headlampOn_;
            const auto gestures=rig_.ReadDrive(hands,Feedback(),bind_);
            const int step=shift_.Update(frame.Vector(actions.turn).x,handsOn);
            const bool rear=seated&&frame.Down(actions.vehicleRearBrake,1);
            const double front=seated?frame.Analog(actions.primary,0):0.;
            command_={-gestures.steering,
                      throttle_.Update(frame.Analog(actions.secondary,1),handsOn&&vehicle_.engineRunning&&right.tracked),
                      front,rear?1.:0.,
                      AtcShift(command_.gear,step,vehicle_.speed)};
        }
        accumulated_+=(rider_.Running()||demo_)?dt:0.;
        double radians=0.;
        while(accumulated_>=AtcDynamics::Tick&&!Complete()){
            accumulated_-=AtcDynamics::Tick;
            if(demo_)command_=AtcDemo(Elapsed());
            const double edge=terrain_.w-1.5;
            radians+=vehicle_.Step(command_,terrain_.x-edge,terrain_.x+edge,terrain_.y-edge,terrain_.y+edge);
            ++ticks_;
        }
        Apply(hands,radians,dt,before);
        const bool mounted=demo_||rider_.Occupied();
        const auto posture=camera_.Body(!demo_&&mounted&&active?frame.Vector(actions.move):XMFLOAT2{},
                                        .79f,dt,recenter||!mounted);
        const auto transform=mounted?seat*posture*Contact().Rotation(float(vehicle_.yaw))*
            XMMatrixTranslation(float(vehicle_.x),Contact().height,float(vehicle_.z)):camera_.Beside(Contact().height);
        XMStoreFloat4x4(&trackingToWorld,transform);
        if(raw)frame.head=FromMatrix(Matrix(*raw)*transform);
        frame.trackingRevision=camera_.Revision();
        frame.farClipMeters=float(std::min(double(FarZ),std::hypot(
            std::abs(vehicle_.x-terrain_.x)+terrain_.w,std::abs(vehicle_.z-terrain_.y)+terrain_.w)+10.));
        return false;
    }

public:
    BigRedSession(SceneData& scene,XMFLOAT4 terrain,bool demo,const void* groundContext=nullptr,
                  std::optional<float>(*ground)(const void*,XMFLOAT3)=nullptr)
        :rest_(scene.nodes),poses_(scene.nodes),terrain_(terrain),groundContext_(groundContext),ground_(ground),demo_(demo) {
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
        reverseFilament_=Node("ATC_REVERSE_FILAMENT_LOW");
        neutralLamp_.Prepare(scene,Node("Pilot lamp NEUTRAL"),{.10f,1.9f,.32f});
        reverseLamp_.Prepare(scene,Node("Pilot lamp REVERSE"),{2.1f,.05f,.012f});
        headlampNode_=Node("ATC_HEADLAMP_BEAM");
        PrepareHeadlamp(scene);
        bool foundBeam=false;
        for(auto& light:scene.lights)
            if(light.animationNode==headlampNode_){ConfigureRoadHeadlamp(light);foundBeam=true;}
        if(!foundBeam){
            SceneLight beam{};beam.animationNode=headlampNode_;ConfigureRoadHeadlamp(beam);
            beam.flags=1u;scene.lights.push_back(beam);
        }
        vehicle_.x=terrain_.x;
        vehicle_.z=terrain_.y;
        vehicle_.SetEngine(demo_);
        camera_.Park(terrain_.x,terrain_.y,0.f);
        Apply({},0.,0.,AtcGear::Neutral);
        scene.liveNodePoses=&poses_;
    }
    void BindTuning(const BigRedTuning& tune){vehicle_.settings=&tune;}
    BigRedTelemetry Telemetry()const{return {float(vehicle_.Rpm()),int(vehicle_.gear),vehicle_.engineRunning,float(vehicle_.speed),0.f,0.f,float(std::max(command_.front,command_.rear)),headlampOn_,rider_.Seated(),false};}
    void LeaveSeat() {
        rider_.ReleaseSeatForAudio();
        ParkForAudio();
        if(handLamp_)headlampOn_=true;
        handLamp_=false;aimLamp_.reset();
        Apply({},0.,0.,vehicle_.gear);
    }
    float SeatTravel() const {return demo_?1.f:rider_.Travel();}
    bool Mounted() const {return rider_.Occupied();}
    bool Seated() const {return rider_.Seated();}
    bool Running() const {return vehicle_.engineRunning;}
    bool HandLampActive() const {return handLamp_;}
    // Initial acoustic geometry in vehicle metres; calibrate against the rig.
    XMFLOAT3 AcousticOrigin() const {return TransformPoint({0.f,.62f,.03f},Contact().Rotation(float(vehicle_.yaw))*XMMatrixTranslation(float(vehicle_.x),Contact().height,float(vehicle_.z)));}
    XMFLOAT3 AcousticForward() const {return {float(std::sin(vehicle_.yaw)),0.f,float(std::cos(vehicle_.yaw))};}
    static constexpr VehicleAirProfile AirProfile(){return {.92f,1.f,.96f,.58f};}
    XMFLOAT3 SeatPosition() const {return TransformPoint({0.f,1.32f,-.26f},Contact().Rotation(float(vehicle_.yaw))*XMMatrixTranslation(float(vehicle_.x),Contact().height,float(vehicle_.z)));}
    void IdleInteraction(const FrameInput& frame){
        const auto& a=StandardVrActions();
        rider_.Update(frame.focused,false,frame.Analog(a.grab,0),frame.Analog(a.grab,1),false,frame.targetDisplayTime);
        previousTime_=0;
        TickParkedAudio(frame);
    }
    void Relocate(float x,float z,float yaw=0.f) {
        vehicle_.x=x; vehicle_.z=z;vehicle_.yaw=yaw;
        camera_.Park(x,z,yaw);
        Apply({},0.,0.,vehicle_.gear);
    }
    void Tick(FrameInput& frame,const Pose* raw,XMFLOAT4X4& transform,const XMFLOAT4X4* walking) {
        Frame(frame,raw,transform,walking);
    }
    bool Ignition() const {return demo_||rider_.Seated()||vehicle_.engineRunning;}
    void AppendPilotLamps(RenderScene& scene) const {
        neutralLamp_.Append(scene,Ignition()&&vehicle_.gear==AtcGear::Neutral);
        reverseLamp_.Append(scene,Ignition()&&vehicle_.gear==AtcGear::Reverse);
        const float level=LampPowered()?HeadlampLevel()*vehicle_.Tuning().headlampPower/360.f:0.f;
        const float tail=TailLevel(),brake=BrakeLevel();
        for(const auto& part:lampParts_){
            auto object=part.object;
            const float brightness=part.channel==1?tail:part.channel==2?brake:part.channel==3?std::max(tail,brake):level;
            object.material=part.material[MaterialStep(part.frontLens?brightness*vehicle_.Tuning().headlampLensGain/1200.f:brightness)];
            scene.objects.push_back(object);
        }
        scene.count=uint32_t(scene.objects.size());
    }

    // Same world-light publication contract as the XL500R. Remove the
    // imported punctual light so the detachable headlamp has only one beam.
    void UseWorldLights(SceneData& scene)const{
        std::erase_if(scene.lights,[&](const SceneLight& l){return l.animationNode==headlampNode_;});
    }
    void AppendWorldLights(RenderScene& scene,const std::vector<XMFLOAT4X4>& world)const{
        const float level=LampPowered()?HeadlampLevel()*vehicle_.Tuning().headlampPower/360.f:0.f;
        if(level<=0.f||headlampNode_>=world.size())return;
        const auto mirror=XMMatrixScaling(1.f,1.f,-1.f);
        const auto lamp=mirror*XMLoadFloat4x4(&world[Node("ATC_HEADLAMP")])*mirror;
        const auto beam=mirror*XMLoadFloat4x4(&world[headlampNode_])*mirror;
        SceneLight light{};light.id=0x640000f0u;
        if(handLamp_&&aimLamp_){
            light.position=TransformPoint({0.f,0.f,.07f},Matrix(*aimLamp_));
            light.direction=Unit(TransformDirection({0.f,0.f,1.f},Matrix(*aimLamp_)));
        }else{
            const auto forward=Unit(TransformDirection({0.f,0.f,1.f},lamp));
            light.position=Add(TransformPoint({0.f,0.f,0.f},beam),Scale(forward,.08f));
            light.direction=Unit(TransformDirection({0.f,-.07f,1.f},lamp));
        }
        ConfigureRoadHeadlamp(light);light.power*=level;light.flags=1u;
        scene.lights.push_back(light);scene.lightCount=uint32_t(scene.lights.size());
    }

    // Publish one red emitter from the actual tail rig. The rear axis is
    // native -Z; a small outward offset avoids starting inside the housing.
    void AppendMicroLights(RenderScene& scene,const std::vector<XMFLOAT4X4>& world)const{
        const float level=std::max(TailLevel(),BrakeLevel());
        if(level<=0.f||tailLow_==Invalid||tailLow_>=world.size()||root_>=world.size())return;
        const auto mirror=XMMatrixScaling(1.f,1.f,-1.f);
        const auto tail=mirror*XMLoadFloat4x4(&world[tailLow_])*mirror;
        const auto body=mirror*XMLoadFloat4x4(&world[root_])*mirror;
        const auto rear=Unit(TransformDirection({0.f,0.f,-1.f},body));
        scene.microLights.push_back(RoadTailEmitter(TransformPoint({0.f,0.f,0.f},tail),rear,level));
    }

    TrackingMapping Mapping() {
        return {this,[](void* self,FrameInput& input,const Pose* raw,bool,XMFLOAT4X4& transform){
            return static_cast<BigRedSession*>(self)->Frame(input,raw,transform);
        },[](void* self,TrackingEvent event){
            auto& session=*static_cast<BigRedSession*>(self);
            session.previousTime_=0;
            session.camera_.ResetTracking(event);
        }};
    }
    void ToggleHandLamp() {
        handLamp_=!handLamp_;
        if(handLamp_){headlampOn_=false;Apply({},0.,0.,vehicle_.gear);}
        if(!handLamp_){
            headlampOn_=false;
            aimLamp_.reset();
            Apply({},0.,0.,vehicle_.gear);
        }
    }
    void UpdateHandLamp(const PoseActionState& aim,FXMMATRIX tracking) {
        if(!handLamp_)return;
        if(!aim.tracked)return;
        aimLamp_=FromMatrix(Matrix(aim.pose)*tracking);
        const auto root=Contact().Rotation(float(vehicle_.yaw))*
            XMMatrixTranslation(float(vehicle_.x),Contact().height,float(vehicle_.z));
        auto lamp=FromMatrix(Matrix(*aimLamp_)*XMMatrixInverse(nullptr,root));
        Apply({},0.,0.,vehicle_.gear);
        RootSpace("ATC_HEADLAMP",{{lamp.p.x,lamp.p.y,-lamp.p.z},
                  {-lamp.q.x,-lamp.q.y,lamp.q.z,lamp.q.w}},{1,1,1});
    }
    void AdjustLight(SceneLight& light) const {
        if(light.animationNode!=headlampNode_)return;
        if(handLamp_&&aimLamp_){
            light.position=TransformPoint({0.f,0.f,.07f},Matrix(*aimLamp_));
            light.direction=TransformDirection({0.f,0.f,1.f},Matrix(*aimLamp_));
        }else if(handLamp_||(!demo_&&!headlampOn_)){
            light.power=0.f;
            light.flags=0;
        }
        light.power*=HeadlampLevel()*vehicle_.Tuning().headlampPower/360.f;
    }
    void EnableNightTestLighting(){headlampOn_=true;handLamp_=false;aimLamp_.reset();Apply({},0.,0.,vehicle_.gear);}
    void Start(){running_=true;}
    bool Complete() const{return demo_&&ticks_>=unsigned(AtcDemoSeconds/AtcDynamics::Tick);}
    double Elapsed() const{return ticks_*AtcDynamics::Tick;}
    static constexpr EngineModel SoundModel = EngineModel::BigRed250;
    EngineTelemetry EngineSound() const {
        return {float(vehicle_.Rpm()), float(command_.throttle), float(vehicle_.overrunLoad>0.?-vehicle_.overrunLoad:vehicle_.combustionLoad),vehicle_.Tuning().Volume(float(vehicle_.Rpm()))};
    }
    bool TiresSolo()const{return vehicle_.Tuning().tireSolo>.5f;}
    template<class Surface> TireTelemetry TireSound(const Pose* listener,Surface surface)const{
        const auto& tune=vehicle_.Tuning();
        TireTelemetry t{};t.enabled=Running()&&listener&&tune.tireEnable>.5f;
        if(!t.enabled)return t;
        const float fx=float(std::sin(vehicle_.yaw)),fz=float(std::cos(vehicle_.yaw));
        const float speed=float(vehicle_.speed);
        const float gain=tune.TireGain(speed*3.6f);
        const auto right=Sub(TransformPoint({1.f,0.f,0.f},Matrix(*listener)),listener->p);
        constexpr std::array<XMFLOAT2,3> footprint{{{.6085f,0.f},{-.6285f,-.42f},{-.6285f,.42f}}};
        for(unsigned i=0;i<3;++i){
            const auto q=footprint[i];
            XMFLOAT3 at{float(vehicle_.x)+fx*q.x+fz*q.y,terrain_.z,float(vehicle_.z)+fz*q.x-fx*q.y};
            t.wheels[i].speed=speed;
            t.wheels[i].rotationsPerSecond=speed/float(2.*AtcDynamics::Pi*AtcDynamics::radius);
            const auto ground=ground_?ground_(groundContext_,at):std::optional<float>{};
            if(!ground)continue;
            at.y=*ground+float(AtcDynamics::radius);
            const auto delta=Sub(at,listener->p);const float distance=std::max(.2f,Length(delta));
            const float pan=std::clamp((delta.x*right.x+delta.y*right.y+delta.z*right.z)/distance,-1.f,1.f);
            const auto material=surface(at);
            const bool asphalt=material==TireSurface::Asphalt,dirt=material==TireSurface::Dirt;
            auto& w=t.wheels[i];
            w={speed,speed/float(2.*AtcDynamics::Pi*AtcDynamics::radius),
                std::clamp(pan*tune.tireStereo*.01f,-1.f,1.f),1.f/(1.f+.32f*distance),material,true};
            w.gain=gain*(i==0?tune.tireFront:tune.tireRear)*.01f*
                (asphalt?tune.tireAsphalt:dirt?tune.tireDirt:100.f)*.01f;
            w.rolling=tune.tireRolling*.01f;
            w.impacts=tune.tireImpact*.01f*(asphalt?tune.tireAsphaltLugs:dirt?tune.tireDirtLugs:100.f)*.01f;
            w.brightness=tune.tireBrightness*.01f;w.decay=tune.tireDecay*.01f;
            w.tone=(asphalt?tune.tireAsphaltTone:dirt?tune.tireDirtTone:100.f)*.01f;
            w.sing=tune.tireSing*.01f*(asphalt?1.f:dirt?tune.tireSingDirt*.01f:.75f);
            w.h2=tune.tireH2*.01f;w.h3=tune.tireH3*.01f;w.upper=tune.tireUpper*.01f;
            w.singSpeed=tune.tireSingSpeed;
        }
        return t;
    }
    const AtcDynamics& State() const{return vehicle_;}
};
} // namespace OASIS::VehicleLab
