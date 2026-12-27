#pragma once
#include "VehicleEngineDsp.h"
#include "ATC250ES85Rig.h"
#include "VehicleBigRedDynamics.h"
#include "EarthSoilAdmission.h"
#include "VehicleMudCollision.h"
#include <memory>
#include "Assets.h"
#include "VehicleInteraction.h"
#include "VehicleStreetContact.h"
#include "PlanetRoad.h"
#include "VehicleGrassWheel.h"
#include <limits>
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
    std::unique_ptr<VehicleMudCollision> mudCollision_;
    AtcCommand command_;
    XMFLOAT4 terrain_;
    const void* groundContext_{};
    std::optional<float>(*ground_)(const void*,XMFLOAT3){};
    uint32_t grassRelocation_{};
    std::optional<PlanetRoad> road_;
    std::shared_ptr<EarthSoilAdmission::Region> planetSoil_;
    double planetYaw_{};
    double ChartYaw(const EarthSoilAdmission::Region& region)const{
        const auto h=road_->right*std::sin(vehicle_.yaw)+road_->forward*std::cos(vehicle_.yaw);
        return std::atan2(PlanetRoad::Dot3(h,region.east),PlanetRoad::Dot3(h,region.north));
    }
    void SelectPlanetSoil(bool following){
        if(!road_||!ActivePlanetSoil)return;
        if(planetSoil_&&planetSoil_->Owns(planetSoil_->Local(road_->origin)))return;
        const auto rel=road_->origin-road_->surface.body.center;
        const bool technical=EarthMatter::Technical(rel,*ActiveEarthAtlas);
        const auto p=technical?road_->surface.RadialContact(road_->origin).value_or(road_->Position()):road_->Position();
        auto next=technical?ActivePlanetSoil->Acquire(p,following):nullptr;
        if(next==planetSoil_)return;
        if(planetSoil_){
            if(next)next->TrikeDrive().ContinueFrom(*vehicle_.soilDrive,ChartYaw(*next)-planetYaw_);
            vehicle_.soilDrive->ReleaseTreads();
            vehicle_.soilDrive->ClearContacts();
        }
        vehicle_.soilDrive=next?&next->TrikeDrive():nullptr;
        planetSoil_=std::move(next);
    }
    // Re-express the transported heading and position in the admitted metric
    // chart for the real tyre/soil solver. Convert back after each physics tick.
    void EnterChart(){
        const auto p=planetSoil_->Local(road_->origin);
        vehicle_.x=p.x;vehicle_.z=p.y;
        vehicle_.yaw=ChartYaw(*planetSoil_);
    }
    void ExitChart(){
        planetYaw_=vehicle_.yaw;
        const auto h=planetSoil_->east*std::sin(vehicle_.yaw)+planetSoil_->north*std::cos(vehicle_.yaw);
        road_->Locate(planetSoil_->Position({vehicle_.x,vehicle_.z},0.));
        vehicle_.yaw=std::atan2(PlanetRoad::Dot3(h,road_->right),PlanetRoad::Dot3(h,road_->forward));
    }
    static constexpr VehicleStreetContact::WheelFootprint footprint{.6085f,-.6285f,0.f,.84f};
    VehicleStreetContact Contact() const {
        if(road_&&(!planetSoil_||!vehicle_.soilDrive->HasBodyPose()))return road_->support;
        // The soft-ground solver owns the body pose and vertical inertia.
        // Use the same pose for visual rig, rider, camera and hand space.
        if(vehicle_.soilDrive&&vehicle_.soilDriving&&vehicle_.soilDrive->HasBodyPose())
            return {float(vehicle_.soilDrive->BodyWorldHeight()),float(vehicle_.soilDrive->BodyPitch()),
                    float(vehicle_.soilDrive->BodyRoll())};
        // The chassis rests on the same published surface as a pedestrian,
        // minus the load-dependent penetration of each tire into that soil.
        constexpr float front=.6085f,rear=-.6285f,track=.84f;
        const double fx=std::sin(vehicle_.yaw),fz=std::cos(vehicle_.yaw);
        const auto support=[&](float fore,float side,unsigned i){
            const XMFLOAT3 p{float(vehicle_.x+fx*fore+fz*side),terrain_.z,
                             float(vehicle_.z+fz*fore-fx*side)};
            float y=ground_?ground_(groundContext_,p).value_or(terrain_.z):terrain_.z;
            if(vehicle_.soilDrive&&vehicle_.soilDriving)y-=float(vehicle_.soilDrive->sinkageM[i]);
            return y;
        };
        const float f=support(front,0.f,0),l=support(rear,-track*.5f,1),r=support(rear,track*.5f,2);
        const float back=(l+r)*.5f,wheelbase=front-rear;
        return {std::lerp(back,f,-rear/wheelbase),std::atan2(back-f,wheelbase),std::atan2(r-l,track)};
    }
    XMFLOAT3 BodyPosition() const {
        const auto offset=vehicle_.soilDrive&&vehicle_.soilDriving&&vehicle_.soilDrive->HasBodyPose()
            ?vehicle_.soilDrive->BodyOffset(vehicle_.yaw):Matter::Tangent2{};
        return {float(vehicle_.x+offset.x),Contact().height,float(vehicle_.z+offset.y)};
    }
    XMMATRIX BodyTranslation() const {
        const auto p=BodyPosition();return XMMatrixTranslation(p.x,p.y,p.z);
    }
    WorldPoint RootPosition()const{
        if(road_){
            if(!planetSoil_||!vehicle_.soilDrive->HasBodyPose())return road_->Position();
            const auto d=vehicle_.soilDrive->BodyOffset(planetYaw_);
            return road_->origin+road_->up*vehicle_.soilDrive->BodyWorldHeight()+planetSoil_->east*d.x+planetSoil_->north*d.y;
        }
        const auto p=BodyPosition();return {p.x,p.y,p.z};
    }
    XMMATRIX RootRotation()const{
        const auto rotation=Contact().Rotation(float(vehicle_.yaw));
        return road_?rotation*road_->Basis():rotation;
    }
    XMMATRIX Chassis()const{
        const auto p=RootPosition();
        return RootRotation()*XMMatrixTranslation(float(p.x),float(p.y),float(p.z));
    }
    VehicleInteraction rider_;
    RiderCamera camera_;
    AtcAutomatic automatic_;
    ThrottleArm throttle_,reverseArm_;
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
    int64_t previousTime_{};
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
    ATC::Vehicle Feedback(double frontRadians=0.,double rearRadians=0.,double split=0.) const {
        ATC::Vehicle state;
        state.speedKmh=vehicle_.speed*3.6;
        state.frontWheelDelta=frontRadians;
        state.rearAxleDelta=rearRadians;state.differentialDelta=split;
        state.neutral=vehicle_.gear==AtcGear::Neutral;
        state.reverse=vehicle_.gear==AtcGear::Reverse;
        state.ignition=Ignition();
        state.handLampPowered=(handLamp_&&aimLamp_.has_value())||headlampOn_;
        state.headlampOn=demo_||headlampOn_||(handLamp_&&aimLamp_.has_value());
        state.lighting=demo_||headlampOn_;
        state.braking=Ignition()&&(command_.front>.03||command_.rear>.03);
        return state;
    }
    void Apply(const ATC::Inputs& input,double frontRadians,double dt,AtcGear previous,double rearRadians=0.,double split=0.) {
        if(road_)road_->Sample(vehicle_.yaw,footprint,groundContext_,ground_);
        const auto support=Contact();
        auto& root=poses_[root_].pose;
        if(road_){const auto p=RootPosition();root.p={float(p.x),float(p.y),float(-p.z)};const auto q=FromMatrix(RootRotation()).q;root.q={-q.x,-q.y,q.z,q.w};}
        else{const auto body=BodyPosition();root.p={body.x,body.y,-body.z};root.q=support.GltfRotation(float(vehicle_.yaw));}
        const int gearStep=(int(vehicle_.gear)>int(previous))-(int(vehicle_.gear)<int(previous));
        rig_.ApplyFrame(input,Feedback(frontRadians,rearRadians,split),
            {-command_.steering,command_.throttle,command_.front,command_.rear,gearStep,
             vehicle_.gear==AtcGear::Reverse},dt,*this);
        if(gearStep&&demo_){
            char line[128];
            std::snprintf(line,sizeof(line),"bigred_shift t=%.3f gear=%d rpm=%.0f kmh=%.2f\r\n",
                          Elapsed(),int(vehicle_.gear),vehicle_.Rpm(),vehicle_.speed*3.6);
            DiagnosticLine(line);
        }
    }
    void Simulate(const ATC::Inputs& hands,AtcCommand pedals,bool allowReverse,double dt,bool following){
        const auto before=vehicle_.gear;
        accumulated_+=dt;
        double frontRadians=0.,rearRadians=0.,split=0.;
        while(accumulated_>=AtcDynamics::Tick&&!Complete()){
            accumulated_-=AtcDynamics::Tick;
            if(demo_)command_=AtcDemo(Elapsed());
            if(road_&&ActivePlanetSoil){SelectPlanetSoil(following);if(planetSoil_)EnterChart();}
            const auto previousX=vehicle_.x,previousZ=vehicle_.z;
            const double edge=road_?std::numeric_limits<double>::infinity():terrain_.w-1.5;
            if(!demo_)command_=automatic_.Select(vehicle_,pedals,allowReverse,AtcReduction(vehicle_.gear));
            vehicle_.Step(command_,terrain_.x-edge,terrain_.x+edge,terrain_.y-edge,terrain_.y+edge,road_?road_->waterDepth:0.);
            if(planetSoil_)ExitChart();else if(road_)road_->Move(vehicle_.x-previousX,vehicle_.z-previousZ);
            frontRadians+=vehicle_.frontWheelDelta;
            rearRadians+=vehicle_.rearWheelDelta;
            if(vehicle_.soilDrive)split+=vehicle_.soilDrive->differentialOmega*AtcDynamics::Tick;
            ++ticks_;
        }
        Apply(hands,frontRadians,dt,before,rearRadians,split);
        if(mudCollision_)mudCollision_->Update(poses_,false,dt);
    }
    bool Frame(FrameInput& frame,const Pose* raw,XMFLOAT4X4& trackingToWorld, const XMFLOAT4X4* walking = nullptr) {
        const auto& actions=StandardVrActions();
        const bool active=running_&&raw&&frame.focused;
        const double dt=active&&previousTime_?
            std::clamp(double(frame.targetDisplayTime-previousTime_)*1.e-9,0.,.1):0.;
        previousTime_=active?frame.targetDisplayTime:0;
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
            if(event==VehicleInteraction::Event::Board&&handLamp_){
                headlampOn_=true;handLamp_=false;aimLamp_.reset();
            }
            if(wasMounted!=rider_.Occupied()){
                if(!rider_.Occupied()){
                    camera_.Park(float(vehicle_.x),float(vehicle_.z),float(vehicle_.yaw));
                    vehicle_.speed=0.;
                    accumulated_=0.;
                }
                if(raw)camera_.Anchor(*raw);
            }
            vehicle_.SetEngine(rider_.Running());
        }

        const auto seat=camera_.Local(1.32f,-.26f);
        const auto vehicleToWorld=Chassis();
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
        AtcCommand pedals{};
        bool allowReverse=false;
        if(!demo_){
            const bool seated=active&&rider_.Seated();
            if(seated&&frame.Pressed(actions.gravity,0))headlampOn_=!headlampOn_;
            const bool handsOn=seated&&(leftGrip||rightGrip);
            const auto gestures=rig_.ReadDrive(hands,Feedback(),bind_);
            if(seated&&frame.Pressed(actions.noclip,1))vehicle_.unlocked=!vehicle_.unlocked;
            const bool rear=seated&&frame.Down(actions.vehicleRearBrake,1);
            const double front=seated&&left.tracked?frame.Analog(actions.primary,0):0.;
            const bool driving=handsOn&&vehicle_.engineRunning;
            allowReverse=reverseArm_.Update(front,driving&&left.tracked)>.05;
            pedals={-gestures.steering,throttle_.Update(frame.Analog(actions.secondary,1),driving&&right.tracked),
                    front,rear?1.:0.,vehicle_.gear};
            if(!driving)automatic_={};
        }
        Simulate(hands,pedals,allowReverse,((rider_.Seated()&&rider_.Running())||demo_)?dt:0.,false);
        const bool mounted=demo_||rider_.Occupied();
        const auto posture=camera_.Body(!demo_&&mounted&&active?frame.Vector(actions.move):XMFLOAT2{},
                                        .79f,dt,recenter||!mounted);
        auto transform=mounted?seat*posture*Chassis():camera_.Beside(Contact().height);
        if(road_){
            const auto local=mounted?seat*posture:camera_.Local(1.55f,0.f)*XMMatrixTranslation(-1.f,0.f,0.f);
            const auto rig=local*RootRotation();
            const auto offset=TransformPoint({0,0,0},rig);
            const auto origin=RootPosition()+WorldPoint{offset.x,offset.y,offset.z};
            const XMFLOAT3 rounded{float(origin.x),float(origin.y),float(origin.z)};
            transform=rig;transform.r[3]=XMVectorSet(rounded.x,rounded.y,rounded.z,1.f);
            frame.trackingResidual=origin-WorldPoint{rounded.x,rounded.y,rounded.z};
        }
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
        for(auto& light:scene.lights)
            if(light.animationNode==headlampNode_)ConfigureRoadHeadlamp(light);
        vehicle_.x=terrain_.x;
        vehicle_.z=terrain_.y;
        vehicle_.SetEngine(demo_);
        camera_.Park(terrain_.x,terrain_.y,0.f);
        Apply({},0.,0.,AtcGear::Neutral);
        scene.liveNodePoses=&poses_;
    }
    void BindTuning(const BigRedTuning& tune){vehicle_.settings=&tune;}
    void BindSoil(AtcSoilDrive& soil,const SceneData& source){
        vehicle_.soilDrive=&soil;
        mudCollision_=std::make_unique<VehicleMudCollision>(source,soil.MudWorldOrigin());
        mudCollision_->Update(poses_,true);
        soil.SetMudImpactQuery(mudCollision_.get(),&VehicleMudCollision::Query);
        char line[128];std::snprintf(line,sizeof(line),"capacites_mud vehicle_collision_triangles=%zu\r\n",mudCollision_->TriangleCount());DiagnosticLine(line);
    }
    float Steering()const{return float(command_.steering);}
    const AtcSoilSetup& SnowSetup()const{return vehicle_.soilDrive->setup;}
    SnowWheels TakeSnowAudio(){
        return vehicle_.soilDrive?std::exchange(vehicle_.soilDrive->snowAudio,SnowWheels{}):SnowWheels{};
    }
    std::array<double,3> TyreWork()const{return {vehicle_.speed, std::max(command_.front,command_.rear), vehicle_.rearOmega*vehicle_.radius-vehicle_.speed};}
    BigRedTelemetry Telemetry()const{return {float(vehicle_.Rpm()),int(vehicle_.gear),vehicle_.engineRunning,float(vehicle_.speed),0.f,0.f,float(std::max(command_.front,command_.rear)),headlampOn_,rider_.Seated(),false};}
    void LeaveSeat() {
        automatic_={};throttle_={};reverseArm_={};
        rider_={};
        vehicle_.SetEngine(false);
        vehicle_.speed=0.;
        command_={};
        command_.gear=vehicle_.gear;
        if(handLamp_)headlampOn_=true;
        handLamp_=false;aimLamp_.reset();
        Apply({},0.,0.,vehicle_.gear);
    }
    float SeatTravel() const {return demo_?1.f:rider_.Travel();}
    bool Mounted() const {return rider_.Occupied();}
    bool Seated() const {return rider_.Seated();}
    bool Running() const {return rider_.Running();}
    bool HandLampActive() const {return handLamp_;}
    XMFLOAT3 SeatPosition() const {return TransformPoint({0.f,1.32f,-.26f},Chassis());}
    uint32_t RoadLamp()const{return handLamp_?Invalid:headlampNode_;}
    uint32_t RoadRoot()const{return root_;}
    WorldPoint RoadOrigin()const{return RootPosition();}
    WorldPoint WorldSeat()const{
        const auto d=TransformDirection({0.f,1.32f,-.26f},RootRotation());
        return RootPosition()+WorldPoint{d.x,d.y,d.z};
    }
    std::array<GrassWheel,3> GrassWheels()const{
        const auto rotation=RootRotation();
        const auto origin=RootPosition();
        const auto heading=TransformDirection({0.f,0.f,vehicle_.speed<0.?-1.f:1.f},rotation);
        const auto wheel=[&](XMFLOAT3 local,float halfWidth){
            const auto offset=TransformDirection(local,rotation);
            const auto p=origin+WorldPoint{offset.x,offset.y,offset.z};
            const XMFLOAT3 center{float(p.x),float(p.y),float(p.z)};
            return GrassWheel{center,halfWidth,true,heading,grassRelocation_,
                              p-WorldPoint{center.x,center.y,center.z}};
        };
        return {{wheel({0.f,0.f,.6085f},.10f),wheel({-.42f,0.f,-.6285f},.15f),wheel({.42f,0.f,-.6285f},.15f)}};
    }
    void Follow(AtcCommand pedals,double dt){
        if(!road_||Mounted())return;
        if(!rider_.Running())rider_.StartParked();
        vehicle_.SetEngine(true);
        Simulate({},pedals,false,dt,true);
    }
    void EndFollow(){
        if(!Mounted())RestoreParking(Parking());
    }
    void IdleInteraction(const FrameInput& frame){
        const auto& a=StandardVrActions();
        rider_.Update(frame.focused,false,frame.Analog(a.grab,0),frame.Analog(a.grab,1),false,frame.targetDisplayTime);
        previousTime_=0;
        if(mudCollision_)mudCollision_->Update(poses_);
    }
    void BindSurface(Planet body,double half){road_.emplace();road_->surface={body,half};}
    RoadPose Parking()const{
        if(!road_)return {};
        return {road_->origin-road_->surface.body.center,road_->right,vehicle_.yaw};
    }
    bool RestoreParking(const RoadPose& p){
        if(!road_||!(std::abs(p.radial.Length()-Planet::Radius)<.01)||
           !(std::abs(p.right.Length()-1.)<1.e-6)||!std::isfinite(p.yaw))return false;
        const auto origin=road_->surface.body.center+p.radial;
        const auto up=road_->surface.body.Up(origin);
        if(!(std::abs(PlanetRoad::Dot3(p.right,up))<1.e-6))return false;
        if(planetSoil_){
            vehicle_.soilDrive->ReleaseTreads();
            vehicle_.soilDrive->ClearContacts();vehicle_.soilDrive=nullptr;planetSoil_.reset();
        }
        vehicle_.soilDriving=false;vehicle_.speed=vehicle_.lateralSpeed=vehicle_.yawRate=0.;
        vehicle_.rearOmega=vehicle_.frontOmega=0.;
        vehicle_.gear=AtcGear::Neutral;command_={};
        vehicle_.frontWheelDelta=vehicle_.rearWheelDelta=0.;
        vehicle_.shiftClutch=1.;vehicle_.neutralTakeUp=false;
        accumulated_=0.;previousTime_=0;
        automatic_={};throttle_={};reverseArm_={};
        // Start transport in the saved frame, including at the antipode.
        road_->up=up;
        road_->right=p.right;
        road_->Locate(origin);
        vehicle_.x=vehicle_.z=0.;
        vehicle_.yaw=p.yaw;
        ++grassRelocation_;
        camera_.Park(0.f,0.f,float(p.yaw));
        Apply({},0.,0.,vehicle_.gear);
        return true;
    }
    bool AwaitRider(const RoadPose& parking){
        if(Mounted()||!RestoreParking(parking))return false;
        rider_.StartParked();
        vehicle_.SetEngine(false);
        vehicle_.SetEngine(true);
        Apply({},0.,0.,vehicle_.gear);
        return true;
    }
    void Relocate(float x,float z,float yaw=0.f) {
        if(!Mounted()&&rider_.Running()){rider_.ResetSeat();vehicle_.SetEngine(false);}
        automatic_={};throttle_={};reverseArm_={};
        if(planetSoil_){vehicle_.soilDrive->ReleaseTreads();vehicle_.soilDrive->ClearContacts();vehicle_.soilDrive=nullptr;planetSoil_.reset();}
        if(road_){const auto body=road_->surface.body;const auto half=road_->surface.gridHalfOffset;BindSurface(body,half);road_->Locate({x,body.TangentHeight(x,z),z});}
        ++grassRelocation_;
        if(vehicle_.soilDrive)vehicle_.soilDrive->ClearContacts();
        vehicle_.soilDriving=false;vehicle_.speed=vehicle_.lateralSpeed=vehicle_.yawRate=0.;
        vehicle_.rearOmega=vehicle_.frontOmega=0.;
        vehicle_.x=x; vehicle_.z=z;vehicle_.yaw=yaw;
        vehicle_.gear=AtcGear::Neutral;command_={};command_.gear=vehicle_.gear;
        vehicle_.frontWheelDelta=vehicle_.rearWheelDelta=0.;
        vehicle_.shiftClutch=1.;vehicle_.neutralTakeUp=false;
        accumulated_=0.;previousTime_=0;
        camera_.Park(x,z,yaw);
        Apply({},0.,0.,vehicle_.gear);
        if(mudCollision_)mudCollision_->Update(poses_,true);
    }
    void Tick(FrameInput& frame,const Pose* raw,XMFLOAT4X4& transform,const XMFLOAT4X4* walking) {
        Frame(frame,raw,transform,walking);
    }
    bool Ignition() const {return demo_||rider_.Seated();}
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
        const auto root=Chassis();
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
        return {float(vehicle_.Rpm()), float(command_.throttle), float(vehicle_.combustionLoad),vehicle_.Tuning().Volume(float(vehicle_.Rpm()))};
    }
    const AtcDynamics& State() const{return vehicle_;}
};
} // namespace OASIS::VehicleLab
