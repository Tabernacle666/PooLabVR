#pragma once
#include "VehicleBigRedSession.h"
#include "VehicleFourTraxDynamics.h"
#include "EarthSoilAdmission.h"

namespace OASIS::VehicleLab {
class FourTraxSession final {
    const std::vector<SceneNode>& rest_;
    std::vector<SceneNode> poses_;
    std::unordered_map<std::string_view,uint32_t> names_;
    uint32_t root_{};
    ATC::Rig rig_; // shared, forgiving two-hand input calibration only
    ATC::Bind bind_{};
    FourTraxDynamics vehicle_{};
    std::unique_ptr<VehicleMudCollision> mudCollision_;
    AtcCommand command_{};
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
    void SelectPlanetSoil(){
        if(!road_||!ActivePlanetSoil)return;
        if(planetSoil_&&ActivePlanetSoil->Supports(*planetSoil_,Canada::touring?RootPosition():road_->origin))return;
        const auto rel=road_->origin-road_->surface.body.center;
        const bool technical=EarthMatter::Technical(rel,*ActiveEarthAtlas);
        const auto p=technical?road_->surface.RadialContact(road_->origin).value_or(road_->Position()):road_->Position();
        const auto fromLayer=planetSoil_?planetSoil_->key.layer:BridgeTrial::Layer::Planet;
        auto next=technical?ActivePlanetSoil->AcquireChassis(BridgeTrial::enabled||Canada::touring?RootPosition():p,fromLayer):nullptr;
        if(next==planetSoil_)return;
        const double from=planetSoil_?planetYaw_:vehicle_.yaw;
        const double to=next?ChartYaw(*next):vehicle_.yaw;
        if(planetSoil_)planetSoil_->mobility.ReleaseTreads();
        vehicle_.ChangeSoil(next?&next->drive:nullptr,to-from);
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
    static constexpr VehicleStreetContact::WheelFootprint footprint{.619f,-.619f,.84f,.84f};
    VehicleStreetContact GroundSupport()const{
        if(road_)return road_->support;
        return VehicleStreetContact::Sample(terrain_.z,vehicle_.x,vehicle_.z,vehicle_.yaw,footprint,groundContext_,ground_);
    }
    VehicleStreetContact Contact()const{
        const auto& drive=vehicle_.Drive();
        if(!drive.HasBodyPose())return GroundSupport();
        return {float(drive.BodyWorldHeight()),float(drive.BodyPitch()),float(drive.BodyRoll())};
    }
    XMFLOAT3 BodyPosition() const {
        const auto offset=vehicle_.Drive().BodyOffset(vehicle_.yaw);
        return {float(vehicle_.x+offset.x),Contact().height,float(vehicle_.z+offset.y)};
    }
    XMMATRIX BodyTranslation() const {
        const auto p=BodyPosition();return XMMatrixTranslation(p.x,p.y,p.z);
    }
    WorldPoint RootPosition()const{
        if(road_){
            const auto& drive=vehicle_.Drive();
            if(!drive.HasBodyPose())return road_->Position();
            const auto offset=drive.BodyOffset(planetSoil_?planetYaw_:vehicle_.yaw);
            const auto right=planetSoil_?planetSoil_->east:road_->right;
            const auto forward=planetSoil_?planetSoil_->north:road_->forward;
            return road_->origin+road_->up*drive.BodyWorldHeight()+right*offset.x+forward*offset.y;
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
    StickShift shift_;
    ThrottleArm throttle_;
    bool demo_{},running_{};
    int64_t previousTime_{};
    unsigned ticks_{};
    double accumulated_{},frontSpin_{},rearSpin_{};
    VehiclePilotLamp neutralLamp_,reverseLamp_,headLeft_,headRight_,tailLamp_;
    uint32_t headNode_{},headRightNode_{},tailNode_{};
    uint32_t Node(std::string_view name)const{
        const auto it=names_.find(name);if(it==names_.end())Fail("TRX300FW rig node missing");
        return it->second;
    }
    static XMFLOAT4 Quaternion(ATC::Quat q){return {float(q.x),float(q.y),float(q.z),float(q.w)};}
    void Rotate(std::string_view name,ATC::Vec axis,double radians){
        const auto i=Node(name);const auto q=rest_[i].pose.q;
        poses_[i].pose.q=Quaternion(ATC::Quat{q.x,q.y,q.z,q.w}*ATC::Around(axis,radians));
    }
    XMMATRIX RootLocal(uint32_t i)const{
        auto m=XMMatrixIdentity();
        while(i!=root_&&i!=Invalid){const auto& n=poses_[i];
            m=m*(XMMatrixScaling(n.scale.x,n.scale.y,n.scale.z)*Matrix(n.pose));i=n.parent;}
        return m;
    }
    ATC::Vehicle Feedback()const{ATC::Vehicle v;v.speedKmh=vehicle_.speed*3.6;return v;}
    void Apply(const ATC::Inputs&,double frontRadians,double,AtcGear previous,double rearRadians=0.){
        if(road_){
            road_->Sample(vehicle_.yaw,footprint,groundContext_,ground_);
            if(BridgeTrial::enabled&&!vehicle_.Drive().HasBodyPose()){
                const BridgeTrial::Frame chart(road_->surface.body);
                const auto uv=chart.Local(road_->origin-road_->surface.body.center);
                if(BridgeTrial::InCut(uv)&&!BridgeTrial::OnDeck(uv))
                    road_->support.height-=float(BridgeTrial::Drop(uv));
                const BridgeTrial::Frame mountain(road_->surface.body,BridgeTrial::Layer::Hill);
                const auto top=mountain.Local(road_->origin-road_->surface.body.center);
                // Initial parking is on the roof. A mounted quad coming from
                // the road keeps the actual layer acquired by its tyres.
                if(BridgeTrial::Inside(BridgeTrial::Layer::Hill,top)&&
                    (!planetSoil_||planetSoil_->key.layer==BridgeTrial::Layer::Hill))
                    road_->support.height+=float(BridgeTrial::Rise(top));
            }
            // The level work apron replaces the atlas slope before boarding.
            if(KenoMode==KenoPass::Works&&ActivePlanetSoil&&!vehicle_.Drive().HasBodyPose()){
                const auto& road=*road_;
                const auto probe=BridgeTrial::enabled?road.Position():road.origin;
                if(auto floor=ActivePlanetSoil->Floor(probe)){
                    const auto sample=[&](XMFLOAT3 p)->std::optional<float>{
                        const auto at=road.origin+road.right*p.x+road.forward*p.z;
                        const auto h=ActivePlanetSoil->Floor(at+(probe-road.origin)).value_or(*floor);
                        return float(PlanetRoad::Dot3(h-at,road.up));
                    };
                    road_->support=VehicleStreetContact::Sample(0.f,0.,0.,vehicle_.yaw,footprint,&sample,
                        [](const void* context,XMFLOAT3 p){return (*static_cast<const decltype(sample)*>(context))(p);});
                }
            }
        }
        auto& root=poses_[root_].pose;
        const auto p=RootPosition();root.p={float(p.x),float(p.y),float(-p.z)};
        const auto q=FromMatrix(RootRotation()).q;root.q={-q.x,-q.y,q.z,q.w};
        frontSpin_=std::remainder(frontSpin_-frontRadians,2.*FourTraxDynamics::Pi);
        rearSpin_=std::remainder(rearSpin_-rearRadians,2.*FourTraxDynamics::Pi);
        Rotate("TRX_HANDLEBAR",{0,.9419,.3359},-command_.steering);
        const double turn=command_.steering;
        // Ackermann geometry; left and right kingpins turn independently.
        const double tangent=std::tan(turn);
        const double l=-std::atan2(tangent,1.+.42/1.238*tangent),r=-std::atan2(tangent,1.-.42/1.238*tangent);
        Rotate("TRX_STEER_FL",{0,.992546,.121869},l);
        Rotate("TRX_STEER_FR",{0,.992546,.121869},r);
        {
            const auto travel=[&](unsigned i){return float(std::clamp(vehicle_.Drive().SuspensionTravel(i),-.065,.065));};
            for(auto [name,i]:{std::pair{"TRX_SUSP_FL",0u},std::pair{"TRX_SUSP_FR",3u}}){
                const auto node=Node(name);poses_[node].pose.p=rest_[node].pose.p;
                poses_[node].pose.p.y+=travel(i);
            }
            Rotate("TRX_REAR_SWINGARM",{1,0,0},std::clamp(double((travel(1)+travel(2))*.5f/.5f),-.157,.157));
        }
        for(auto n:{"TRX_WHEEL_FL","TRX_WHEEL_FR"})Rotate(n,{1,0,0},frontSpin_);
        for(auto n:{"TRX_WHEEL_RL","TRX_WHEEL_RR"})Rotate(n,{1,0,0},rearSpin_);
        Rotate("TRX_THUMB_THROTTLE",{0,1,0},command_.throttle*.35);
        Rotate("TRX_BRAKE_L",{0,1,0},command_.rear*.35);
        Rotate("TRX_BRAKE_R",{0,1,0},command_.front*.35);
        Rotate("TRX_REAR_BRAKE_PEDAL",{1,0,0},command_.rear*.35);
        Rotate("TRX_SHIFT",{1,0,0},(int(vehicle_.gear)>int(previous)?1:int(vehicle_.gear)<int(previous)?-1:0)*.35);
        Rotate("TRX_IGNITION",{0,1,0},vehicle_.engineRunning?.35:0.);
        if(vehicle_.bladeAttached){
            double angle=vehicle_.BladeCommandRadians();
            if(vehicle_.soilDrive&&vehicle_.bladeAngle<12.99){
                const double lift=vehicle_.soilDrive->plowFloatM;
                const double derivative=1.268*std::cos(angle)+.205*std::sin(angle);
                angle+=std::atan2(lift,std::max(.3,derivative));
            }
            Rotate("TRX_PLOW_LIFT",{1,0,0},angle);
            const auto fair=TransformPoint({0,0,0},RootLocal(Node("TRX_WINCH_FAIRLEAD")));
            const double target=vehicle_.BladeTarget();
            const auto hook=TransformPoint({0,0,0},RootLocal(Node("TRX_WINCH_HOOK")));
            const ATC::Vec span{hook.x-fair.x,hook.y-fair.y,hook.z-fair.z};
            const auto cable=Node("TRX_WINCH_CABLE");
            poses_[cable].pose.p=fair;
            poses_[cable].pose.q=Quaternion(ATC::Between({0,1,0},span.unit()));
            poses_[cable].scale={1.f,float(span.length()),1.f};
            Rotate("TRX_WINCH_DRUM",{1,0,0},(.228219-span.length())/.042);
            const bool moving=std::abs(target-vehicle_.bladeAngle)>.01;
            Rotate("TRX_WINCH_TOGGLE",{1,0,0},moving?(vehicle_.bladeUp?-.21:.21):0.);
        }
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
            rider_.Update(active,walking!=nullptr,
                          left.tracked?frame.Analog(actions.grab,0):0.,
                          right.tracked?frame.Analog(actions.grab,1):0.,
                          frame.Down(actions.shuttle,1),frame.targetDisplayTime);
            if(wasMounted!=rider_.Occupied()){
                if(!rider_.Occupied()){
                    camera_.Park(float(vehicle_.x),float(vehicle_.z),float(vehicle_.yaw));
                    vehicle_.speed=vehicle_.lateralSpeed=vehicle_.yawRate=0.;vehicle_.rearOmega=vehicle_.frontOmega=0.;
                    accumulated_=0.;
                }
                if(raw)camera_.Anchor(*raw);
            }
            vehicle_.SetEngine(rider_.Running());
        }

        const auto seat=camera_.Local(1.38f,-.34f);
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
        const auto before=vehicle_.gear;
        if(!demo_){
            const bool seated=active&&rider_.Seated();
            if(seated&&vehicle_.bladeAttached&&frame.Pressed(actions.gravity,0))vehicle_.ToggleBlade(frame.Analog(actions.primary,0)>.75f);
            const bool handsOn=seated&&(leftGrip||rightGrip);
            const auto gestures=rig_.ReadDrive(hands,Feedback(),bind_);
            const int step=BridgeTrial::enabled?0:shift_.Update(frame.Vector(actions.turn).x,handsOn);
            const bool rear=seated&&frame.Down(actions.vehicleRearBrake,1);
            const double front=seated?frame.Analog(actions.primary,0):0.;
            command_={-gestures.steering,
                      throttle_.Update(frame.Analog(actions.secondary,1),handsOn&&vehicle_.engineRunning&&right.tracked),
                      front,rear?1.:0.,
                      AtcShift(command_.gear,step,vehicle_.speed)};
            if(BridgeTrial::enabled&&handsOn){
                // Use both existing triggers. Brake to walking speed before
                // reversing, and keep the shift stick out of the drive path.
                const bool backing=front>.10&&command_.throttle<.05;
                if(backing&&vehicle_.speed<.15){
                    command_.gear=AtcGear::Reverse;command_.throttle=front;command_.front=0.;
                }else if(command_.throttle>.05){
                    if(vehicle_.speed<-.15){command_.front=command_.throttle;command_.throttle=0.;}
                    else{
                        const double v=vehicle_.speed;
                        const auto gear=vehicle_.gear;
                        const int g=std::clamp(int(gear),int(AtcGear::SuperLow),int(AtcGear::Fourth));
                        constexpr double up[]{0,0,3.1,5.6,8.5,11.5,1.e9};
                        command_.gear=AtcGear(v>up[g]?g+1:v<up[g-1]*.72?g-1:g);
                    }
                }
            }
        }
        accumulated_+=((rider_.Seated()&&rider_.Running())||demo_)?dt:0.;
        double frontRadians=0.,rearRadians=0.;
        bool firstStep=true,steppedOnSoil=false;
        while(accumulated_>=FourTraxDynamics::Tick&&!Complete()){
            accumulated_-=FourTraxDynamics::Tick;
            if(demo_)command_=AtcDemo(Elapsed());
            if(road_&&ActivePlanetSoil){SelectPlanetSoil();if(planetSoil_)EnterChart();}
            const auto previousX=vehicle_.x,previousZ=vehicle_.z;
            const double edge=road_?std::numeric_limits<double>::infinity():terrain_.w-1.5;
            if(!vehicle_.soilDrive&&(firstStep||steppedOnSoil)){
                // Reuse the four samples taken in Apply. Substeps advance on
                // that plane until the next sample or a new region.
                if(road_&&steppedOnSoil)road_->Sample(vehicle_.yaw,footprint,groundContext_,ground_);
                const auto ground=GroundSupport();
                vehicle_.firmDrive.SetRoadPlane(ground.height,ground.pitch,ground.roll,vehicle_.yaw,road_?road_->waterDepth:0.);
            }
            steppedOnSoil=vehicle_.soilDrive!=nullptr;
            firstStep=false;
            vehicle_.Step(command_,terrain_.x-edge,terrain_.x+edge,terrain_.y-edge,terrain_.y+edge);
            if(planetSoil_)ExitChart();
            else if(road_)road_->Move(vehicle_.x-previousX,vehicle_.z-previousZ);
            frontRadians+=vehicle_.frontWheelDelta;
            rearRadians+=vehicle_.rearWheelDelta;
            ++ticks_;
        }
        Apply(hands,frontRadians,dt,before,rearRadians);
        if(mudCollision_)mudCollision_->Update(poses_,false,dt);
        const bool mounted=demo_||rider_.Occupied();
        const auto posture=camera_.Body(!demo_&&mounted&&active&&!EarthFreeRoam()?frame.Vector(actions.move):XMFLOAT2{},
                                        .780f,dt,recenter||!mounted);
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
    static constexpr bool SupportsHandLamp=false;
    FourTraxSession(SceneData& scene,XMFLOAT4 terrain,bool demo,const void* groundContext=nullptr,
                  std::optional<float>(*ground)(const void*,XMFLOAT3)=nullptr)
        :rest_(scene.nodes),poses_(scene.nodes),terrain_(terrain),groundContext_(groundContext),ground_(ground),demo_(demo){
        if(scene.nodeNames.size()!=poses_.size())Fail("TRX300FW rig names");
        for(uint32_t i=0;i<scene.nodeNames.size();++i)names_.emplace(scene.nodeNames[i],i);
        root_=Node("TRX_ROOT");
        vehicle_.SetBlade(!BridgeTrial::enabled&&EarthFreeRoam()&&KenoMode!=KenoPass::Beach);
        const auto mount=Node("TRX_PLOW_MOUNT"),cable=Node("TRX_WINCH_CABLE");
        if(!vehicle_.bladeAttached)std::erase_if(scene.objects,[&](const auto& part){
            auto node=scene.meshes.motions.at(part.mesh).node;
            while(node!=Invalid){
                if(node==mount||node==cable)return true;
                node=scene.nodes.at(node).parent;
            }
            return false;
        });
        for(unsigned i=0;i<2;++i){
            const auto grip=Node(i==0?"TRX_GRIP_L":"TRX_GRIP_R");
            const auto p=FromMatrix(RootLocal(grip));
            bind_.handleGrips[i]={{p.p.x,p.p.y,p.p.z},{p.q.x,p.q.y,p.q.z,p.q.w}};
        }
        neutralLamp_.Prepare(scene,Node("TRX_NEUTRAL_LENS"),{.10f,1.9f,.32f});
        reverseLamp_.Prepare(scene,Node("TRX_REVERSE_LENS"),{2.1f,.05f,.012f});
        headNode_=Node("TRX_HEAD_FILAMENT_-1");headRightNode_=Node("TRX_HEAD_FILAMENT_1");tailNode_=Node("TRX_TAIL_LENS");
        headLeft_.Prepare(scene,headNode_,{7.f,4.7f,2.8f});
        headRight_.Prepare(scene,headRightNode_,{7.f,4.7f,2.8f});
        tailLamp_.Prepare(scene,tailNode_,{2.5f,.03f,.01f});
        vehicle_.x=terrain_.x;vehicle_.z=terrain_.y;
        vehicle_.SetEngine(demo_);camera_.Park(terrain_.x,terrain_.y,0.f);
        Apply({},0.,0.,AtcGear::Neutral);scene.liveNodePoses=&poses_;
    }
    void BindTuning(const BigRedTuning& tune){vehicle_.settings=&tune;}
    void BindSoil(AtcSoilDrive& soil,const SceneData& source){
        soil.setup=FourTraxSoilSetup();vehicle_.soilDrive=&soil;
        mudCollision_=std::make_unique<VehicleMudCollision>(source,soil.MudWorldOrigin());
        mudCollision_->Update(poses_,true);
        soil.SetMudImpactQuery(mudCollision_.get(),&VehicleMudCollision::Query);
        char line[160];std::snprintf(line,sizeof(line),"capacites_fourtrax wheels=4 idle=1150 blade=%s collision_triangles=%zu\r\n",vehicle_.bladeAttached?"attached":"absent",mudCollision_->TriangleCount());DiagnosticLine(line);
    }
    void SwitchSoil(AtcSoilDrive& soil){
        if(vehicle_.soilDrive==&soil)return;
        if(vehicle_.soilDrive)vehicle_.soilDrive->SetMudImpactQuery(nullptr,nullptr);
        vehicle_.ChangeSoil(&soil,0.);
        if(mudCollision_){
            mudCollision_->Rebase(soil.MudWorldOrigin());mudCollision_->Update(poses_,true);
            soil.SetMudImpactQuery(mudCollision_.get(),&VehicleMudCollision::Query);
        }
    }
    BigRedTelemetry Telemetry()const{return {float(vehicle_.Rpm()),int(vehicle_.gear),vehicle_.engineRunning,float(vehicle_.speed),0.f,0.f,float(std::max(command_.front,command_.rear)),vehicle_.engineRunning,rider_.Seated(),vehicle_.misfiring};}
    void LeaveSeat(){
        rider_={};vehicle_.SetEngine(false);vehicle_.speed=vehicle_.lateralSpeed=vehicle_.yawRate=0.;vehicle_.frontOmega=vehicle_.rearOmega=0.;
        command_={};command_.gear=vehicle_.gear;Apply({},0.,0.,vehicle_.gear);
    }
    bool Mounted()const{return rider_.Occupied();}
    bool Seated()const{return rider_.Seated();}
    bool Running()const{return rider_.Running();}
    bool HandLampActive()const{return false;}
    void ToggleHandLamp(){}
    void UpdateHandLamp(const PoseActionState&,FXMMATRIX){}
    XMFLOAT3 SeatPosition()const{return TransformPoint({0.f,1.38f,-.34f},Chassis());}
    uint32_t RoadLamp()const{return headNode_;}
    uint32_t RoadRoot()const{return root_;}
    WorldPoint RoadOrigin()const{return RootPosition();}
    const RiderCamera& ViewAnchor()const{return camera_;}
    double ViewSpeed()const{return vehicle_.speed;}
    WorldPoint WorldSeat()const{
        const auto d=TransformDirection({0.f,1.38f,-.34f},RootRotation());
        return RootPosition()+WorldPoint{d.x,d.y,d.z};
    }
    bool OnTunnelRoad()const{return planetSoil_&&planetSoil_->key.layer==BridgeTrial::Layer::Tunnel;}
    std::array<GrassWheel,4> GrassWheels()const{
        if(OnTunnelRoad())return {};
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
        return {{wheel({-.42f,0.f,.619f},.1016f),wheel({-.42f,0.f,-.619f},.1143f),wheel({.42f,0.f,-.619f},.1143f),wheel({.42f,0.f,.619f},.1016f)}};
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
        if(planetSoil_){planetSoil_->mobility.ReleaseTreads();planetSoil_->drive.ClearContacts();planetSoil_.reset();vehicle_.soilDrive=nullptr;}
        vehicle_.Drive().ClearContacts();
        vehicle_.axlesInitialized=false;vehicle_.speed=vehicle_.lateralSpeed=vehicle_.yawRate=0.;
        vehicle_.SetBlade(vehicle_.bladeAttached);
        vehicle_.rearOmega=vehicle_.frontOmega=0.;
        vehicle_.gear=AtcGear::Neutral;command_={};command_.gear=vehicle_.gear;
        vehicle_.frontWheelDelta=vehicle_.rearWheelDelta=0.;
        vehicle_.shiftClutch=1.;vehicle_.neutralTakeUp=false;
        accumulated_=0.;previousTime_=0;frontSpin_=rearSpin_=0.;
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
        if(planetSoil_){planetSoil_->mobility.ReleaseTreads();planetSoil_->drive.ClearContacts();planetSoil_.reset();vehicle_.soilDrive=nullptr;}
        if(road_){const auto body=road_->surface.body;const auto half=road_->surface.gridHalfOffset;BindSurface(body,half);road_->Locate({x,body.TangentHeight(x,z),z});}
        ++grassRelocation_;
        vehicle_.Drive().ClearContacts();
        vehicle_.axlesInitialized=false;vehicle_.speed=vehicle_.lateralSpeed=vehicle_.yawRate=0.;
        vehicle_.rearOmega=vehicle_.frontOmega=0.;
        vehicle_.x=x; vehicle_.z=z;vehicle_.yaw=yaw;
        vehicle_.gear=AtcGear::Neutral;command_={};command_.gear=vehicle_.gear;
        vehicle_.frontWheelDelta=vehicle_.rearWheelDelta=0.;
        vehicle_.shiftClutch=1.;vehicle_.neutralTakeUp=false;
        accumulated_=0.;previousTime_=0;frontSpin_=rearSpin_=0.;
        camera_.Park(x,z,yaw);
        Apply({},0.,0.,vehicle_.gear);
        if(mudCollision_)mudCollision_->Update(poses_,true);
    }

    void Tick(FrameInput& frame,const Pose* raw,XMFLOAT4X4& transform,const XMFLOAT4X4* walking){Frame(frame,raw,transform,walking);}
    void AppendPilotLamps(RenderScene& scene)const{
        neutralLamp_.Append(scene,rider_.Seated()&&vehicle_.gear==AtcGear::Neutral);
        reverseLamp_.Append(scene,rider_.Seated()&&vehicle_.gear==AtcGear::Reverse);
        headLeft_.Append(scene,vehicle_.engineRunning);headRight_.Append(scene,vehicle_.engineRunning);
        tailLamp_.Append(scene,vehicle_.engineRunning||command_.front>.03||command_.rear>.03);
    }
    void AdjustLight(SceneLight&)const{}
    void AppendMicroLights(RenderScene& scene,const std::vector<XMFLOAT4X4>& world)const{
        if(!vehicle_.engineRunning)return;
        const float level=RoadGeneratorLevel(true,vehicle_.Rpm(),vehicle_.Tuning().idleRpm,Elapsed());
        for(auto node:{headNode_,headRightNode_}){
            const auto& m=world[node];MicroLight light{};
            light.position={m._41,m._42,-m._43};light.range=27.f;light.emitterRadius=.05f;
            light.color={1.f,.60f,.25f};light.power=180.f*level;
            light.direction=Unit(TransformDirection({0.f,0.f,1.f},RootRotation()));
            light.outerCos=.87f;light.innerCos=.96f;light.family=MicroFamily::Vehicle;
            scene.microLights.push_back(light);
        }
        const auto& tail=world[tailNode_];
        scene.microLights.push_back(RoadTailEmitter({tail._41,tail._42,-tail._43},
            Unit(TransformDirection({0.f,0.f,-1.f},RootRotation())),command_.front>.03||command_.rear>.03?1.f:.25f*level));
    }
    TrackingMapping Mapping(){
        return {this,[](void* self,FrameInput& input,const Pose* raw,bool,XMFLOAT4X4& transform){
            return static_cast<FourTraxSession*>(self)->Frame(input,raw,transform);
        },[](void* self,TrackingEvent event){
            auto& session=*static_cast<FourTraxSession*>(self);session.previousTime_=0;session.camera_.ResetTracking(event);
        }};
    }
    void Start(){running_=true;}
    bool Complete()const{return false;}
    double Elapsed()const{return ticks_*FourTraxDynamics::Tick;}
    static constexpr EngineModel SoundModel=EngineModel::FourTrax300;
    EngineTelemetry EngineSound()const{
        return {float(vehicle_.Rpm()),float(command_.throttle),float(vehicle_.combustionLoad),
                vehicle_.Tuning().Volume(float(vehicle_.Rpm())),vehicle_.misfiring};
    }
};
}
