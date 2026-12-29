#include "VrInputMapping.h"
#include "XR.h"
#include "EarthTourWindows.h"
#include "EarthPanorama.h"
#include <cstring>
#include "SessionLaunch.h"
#include "BuildingCampus.h"
#include "OrbitTool.h"
#include "ShuttlePilot.h"
#include "BetaVehicleManager.h"
#include "LocalProfile.h"
#include "AppSession.h"
#include <cstdio>
#include <fstream>
#include <filesystem>
#include <algorithm>
#include <cmath>
#include <cstdlib>
namespace OASIS {
namespace { VrInputActions standardVrActions;constexpr std::array<float,4> stanceOffsets{-1.15f,-.72f,-.36f,0.f}; }
const VrInputActions& StandardVrActions() noexcept{return standardVrActions;}
void DeclareStandardVrInputActions(InputSystem& input){VrInputActions a;a.navigationSet=input.RegisterActionSet("navigation","Navigation");a.interactionSet=input.RegisterActionSet("interaction","Interaction");a.trackingSet=input.RegisterActionSet("tracking","Tracking");a.move=input.RegisterAction(a.navigationSet,"navigation.move","Move",InputActionType::Vector2);a.turn=input.RegisterAction(a.navigationSet,"navigation.turn","Turn",InputActionType::Vector2);a.recenter=input.RegisterAction(a.navigationSet,"navigation.recenter","Recenter",InputActionType::Boolean);a.heightUp=input.RegisterAction(a.navigationSet,"navigation.height_up","Height up",InputActionType::Boolean);a.heightDown=input.RegisterAction(a.navigationSet,"navigation.height_down","Height down",InputActionType::Boolean);a.grab=input.RegisterAction(a.interactionSet,"interaction.grab","Grab",InputActionType::Float);a.primary=input.RegisterAction(a.interactionSet,"interaction.primary","Primary",InputActionType::Float);a.secondary=input.RegisterAction(a.interactionSet,"interaction.secondary","Secondary",InputActionType::Float);a.touch=input.RegisterAction(a.interactionSet,"interaction.touch","Touch",InputActionType::Boolean);a.physical=input.RegisterAction(a.interactionSet,"interaction.physical","Physical hand",InputActionType::Boolean);a.proximity=input.RegisterAction(a.interactionSet,"interaction.proximity","Proximity",InputActionType::Boolean);a.equipRightTool=input.RegisterAction(a.interactionSet,"interaction.mode","Cycle right-hand tool",InputActionType::Boolean);a.shuttle=input.RegisterAction(a.interactionSet,"interaction.shuttle","Board or leave shuttle",InputActionType::Boolean);a.capture=input.RegisterAction(a.interactionSet,"interaction.capture","Capture",InputActionType::Boolean);a.next=input.RegisterAction(a.interactionSet,"interaction.next","Capture (legacy)",InputActionType::Boolean);a.quit=input.RegisterAction(a.interactionSet,"interaction.quit","Quit",InputActionType::Boolean);a.feedback=input.RegisterAction(a.interactionSet,"interaction.feedback","Feedback",InputActionType::Haptic);a.handPose=input.RegisterAction(a.trackingSet,"tracking.hand_pose","Hand pose",InputActionType::Pose);a.aimPose=input.RegisterAction(a.trackingSet,"tracking.aim_pose","Aim pose",InputActionType::Pose);a.shuttleMixReset=input.RegisterAction(a.interactionSet,"interaction.shuttle_mix_reset","Reset shuttle mixer setting",InputActionType::Boolean);
    a.gravity=input.RegisterAction(a.navigationSet,"navigation.gravity","Gravity / BETA posture",InputActionType::Boolean);
    a.noclip=input.RegisterAction(a.navigationSet,"navigation.noclip","BETA developer noclip",InputActionType::Boolean);
    a.vehicleRearBrake=input.RegisterAction(a.interactionSet,"vehicle.rear_brake","Vehicle rear brake",InputActionType::Boolean);
    a.shuttleSet=input.RegisterActionSet("shuttle","Shuttle");
    a.shuttleOptions=input.RegisterAction(a.shuttleSet,"shuttle.options","Shuttle option stick",InputActionType::Vector2);
    a.shuttleOptionsPage=input.RegisterAction(a.shuttleSet,"shuttle.options_page","Shuttle option page",InputActionType::Boolean);
    a.shuttleSystems=input.RegisterAction(a.shuttleSet,"shuttle.systems","Shuttle systems stick",InputActionType::Vector2);
    a.shuttleCalibrate=input.RegisterAction(a.shuttleSet,"shuttle.calibrate","Shuttle calibrate",InputActionType::Boolean);
    a.shuttleBrake=input.RegisterAction(a.shuttleSet,"shuttle.brake","Shuttle brakes",InputActionType::Float);
    standardVrActions=a;}
namespace {
void ReanchorTracking(XMFLOAT4X4& trackingToWorld,const Pose& raw,
                      XMFLOAT3 head,float unitsPerMeter){
    const auto orientation=FromMatrix(XMLoadFloat4x4(&trackingToWorld)).q;
    const auto rotate=XMMatrixRotationQuaternion(XMLoadFloat4(&orientation));
    XMStoreFloat4x4(&trackingToWorld,
        XMMatrixTranslation(-raw.p.x,-raw.p.y,-raw.p.z)*
        XMMatrixScaling(unitsPerMeter,unitsPerMeter,unitsPerMeter)*rotate*
        XMMatrixTranslation(head.x,head.y,head.z));
}
}
void StandardVrInput::Anchor(const Pose& p,bool stage,XMFLOAT4X4& trackingToWorld){
    const auto forward=Sub(Transform({0,0,1},p),p.p);const float yaw=std::atan2(forward.x,forward.z);
    if(initialPosePending_){
        const auto targetForward=Sub(Transform({0,0,1},initialPose_),initialPose_.p);
        const float targetYaw=std::atan2(targetForward.x,targetForward.z);
        XMStoreFloat4x4(&trackingToWorld,XMMatrixTranslation(-p.p.x,-p.p.y,-p.p.z)*XMMatrixRotationY(targetYaw-yaw)*XMMatrixTranslation(initialPose_.p.x,initialPose_.p.y,initialPose_.p.z));
        if(spectacleEnabled_){
            spectacle_.Locate(initialPose_.p);
            if(spectacle_.Inside())ReanchorTracking(trackingToWorld,p,initialPose_.p,spectacle_.UnitsPerMeter());
        }
        initialPosePending_=false;
    }else if(spectacleEnabled_&&hasLastHead_){
        XMStoreFloat4x4(&trackingToWorld,XMMatrixRotationY(-yaw));
        ReanchorTracking(trackingToWorld,p,lastHead_,spectacle_.UnitsPerMeter());
    }else{
        const float y=(stage?0.0f:1.72f-p.p.y)+heightOffset_+stanceOffsets[stance_];
        XMStoreFloat4x4(&trackingToWorld,XMMatrixTranslation(-p.p.x,y,-p.p.z)*XMMatrixRotationY(-yaw));
        if(spectacleEnabled_){
            const auto head=FromMatrix(Matrix(p)*XMLoadFloat4x4(&trackingToWorld)).p;
            spectacle_.Locate(head);
            if(spectacle_.Inside())ReanchorTracking(trackingToWorld,p,head,spectacle_.UnitsPerMeter());
        }
    }
    anchored_=true;anchorPending_=false;++trackingRevision_;locomotionTime_=0;
}
static WorldPoint PoseForwardRay(const Pose& pose){
    const auto v=TransformDirection({0,0,1},Matrix(pose));
    return {v.x,v.y,v.z};
}

double StandardVrInput::EarthFloor(WorldPoint point)const{
    const auto& body=building_->Territory().Body();
    if(const auto floor=building_->LocalMatterFloor(point))return body.Altitude(*floor);
    if(Lean::state.reach.load())return 0.; // flight datum in empty space
    const PlanetSurface surface{body,TerritorialCatalog::Side*.5};
    if(const auto ground=surface.RadialContact(point))return body.Altitude(*ground);
    return ActiveEarthAtlas->At(point-body.center).height;
}

void StandardVrInput::PrepareArrival(){
    const auto& body=building_->Territory().Body();
    const auto head=solarPassage_.WorldHead();
    if(!earthFlight_.WantsLanding(body.Altitude(head)-EarthFloor(head)))return;
    if(Lean::state.reach.load()){
        const auto target=building_->LocalMatterFloor(head);
        if(!target){earthFlight_.CancelArrival();return;}
        building_->ResetVrBody();
        earthFlight_.BeginLanding(body,head,*target);
        return;
    }
    const auto up=body.Up(head);
    solarPassage_.FollowUp({float(up.x),float(up.y),float(up.z)});
    const auto f=TransformDirection({0,0,1},XMMatrixRotationY(earthFlight_.Heading())*solarPassage_.RigRotation());
    const auto ground=[this](WorldPoint p){return EarthFloor(p);};
    const auto clear=[this](WorldPoint p,double r){return vehicles_&&vehicles_->ArrivalClear(*building_,p,r);};
    const auto arrival=EarthArrival::Plan(body,*ActiveEarthAtlas,head,{f.x,f.y,f.z},ground,clear,
        [&](EarthArrival& plan){return vehicles_->ParkPartner(body,plan,ground,clear);});
    if(!arrival||!vehicles_->AwaitArrival(body,*arrival)){
        earthFlight_.ReleaseTourView();
        earthFlight_.CancelArrival();
        DiagnosticLine("earth_arrival=unavailable\r\n");
        return;
    }
    if(ActivePlanetSoil)ActivePlanetSoil->Admit(arrival->site);
    building_->ResetVrBody();
    earthFlight_.BeginLanding(body,head,arrival->site);
    DiagnosticLine(arrival->secondRight.Length()>0.?
        "earth_arrival=begin seconds=3 vehicle=fourtrax+bigred idle=1\r\n":
        "earth_arrival=begin seconds=3 vehicle=fourtrax idle=1\r\n");
}

void StandardVrInput::EnableTourPad(bool enabled,const std::filesystem::path& folder){
    tourEnabled_=enabled;
    if(!enabled)return;
    cameraFolder_=folder;
    for(const auto& category:Tour::groups)for(int i=0;i<category.Count();++i){
        const auto key=Tour::Key(category.places[i]);
        std::ifstream file(cameraFolder_/(key+".view"));
        if(auto value=Tour::Camera::Decode(file))cameras_[key]=*value;
    }
    (void)Tour::Itinerary();
}

void StandardVrInput::AdjustTour(double elapsed){
    const auto& body=building_->Territory().Body();
    const double angle=earthFlight_.HalfAngle()*elapsed/EarthFlight::ArrivalSeconds;
    solarPassage_.RebaseHeading(float(axes_.yaw*angle));
    earthFlight_.TourPitch(std::clamp(earthFlight_.Pitch()-axes_.tilt*angle,
        -EarthFlight::Nadir,EarthFlight::Nadir),true);
    const auto basis=XMMatrixRotationY(earthFlight_.Heading())*solarPassage_.RigRotation();
    const auto r=TransformDirection({1,0,0},basis);
    const auto f=TransformDirection({0,0,1},basis);
    solarPassage_.SetWorldHead(Tour::Translate(body,EarthHead(),{r.x,r.y,r.z},{f.x,f.y,f.z},
        axes_,elapsed,earthFlight_,[this](WorldPoint point){return EarthFloor(point);}));
}

bool StandardVrInput::SwitchLeanSurface(){
    auto& s=Lean::state;
    if(!s.SwitchPending()||!building_||!anchored_||earthFlight_.Landing())return false;
    const int old=s.active.load(),next=s.wanted.load();
    if(next==old)return false;
    const auto head=solarPassage_.WorldHead();
    const auto& body=building_->Territory().Body();
    const auto previous=s.reach.load();
    const auto nextReach=(*s.catalog.load())[next]->hydro;
    const bool adjust=(old==0||next==0||previous||nextReach)&&!EarthInHand()&&!(vehicles_&&vehicles_->Mounted());
    const double before=adjust?EarthFloor(head):0.;
    if(!s.Activate(next))return false;
    reachPending_=nextReach&&(!previous||previous->hydro!=nextReach)&&
                  (EarthInHand()||(vehicles_&&vehicles_->Mounted())||!nextReach->At(head-body.center,false));
    if(!nextReach&&selection_.reach.title){
        selection_.reach={};tour_.active=false;advanceTour_=false;
    }
    if(adjust&&!reachPending_){
        const auto after=EarthFloor(head);
        solarPassage_.SetWorldHead(head+body.Up(head)*(after-before));
        if(previous||nextReach)building_->ResetVrBody();
    }
    if(!old||!next)++s.vegetation;
    ++trackingRevision_;
    return true;
}

bool StandardVrInput::ReadTourPad(const Pose& raw){
    const auto pad=Tour::PadEdges(axes_);
    if(Lean::state.enabled){
        if(pad&XINPUT_GAMEPAD_RIGHT_SHOULDER)Lean::state.Cycle(1);
        if(pad&XINPUT_GAMEPAD_LEFT_SHOULDER)Lean::state.Cycle(-1);
        if((pad&XINPUT_GAMEPAD_X)&&orbit_)orbit_->ToggleLeanPage();
    }
    const int x=int(bool(pad&XINPUT_GAMEPAD_DPAD_RIGHT))-int(bool(pad&XINPUT_GAMEPAD_DPAD_LEFT));
    const int y=int(bool(pad&XINPUT_GAMEPAD_DPAD_UP))-int(bool(pad&XINPUT_GAMEPAD_DPAD_DOWN));
    if(const auto* entry=Lean::state.reach.load()){
        if(!reachPending_&&!x&&!y)return false;
        reachPending_=false;photoRequested_=advanceTour_=false;photoState_=PhotoState::None;
        const auto* h=entry->hydro;
        selection_.reach={L"Chute Ouiatchouan","VAL JALBERT","RIVIERE OUIATCHOUAN",h->lat,h->lon,h->diameter};
        StartVisit(raw);
        return true;
    }
    const bool settled=tour_.active&&!tour_.Moving();
    if(tour_.active&&selection_.Auto()&&(pad&XINPUT_GAMEPAD_Y)){
        playback_.paused=!playback_.paused;
        playback_.elapsed=0.;advanceTour_=false;
    }
    if(settled&&selection_.Site()&&(axes_.Active()||(pad&XINPUT_GAMEPAD_A))){
        playback_.paused=true;
        advanceTour_=false;
        if(pad&XINPUT_GAMEPAD_A){photoRequested_=true;photoState_=PhotoState::Pending;}
        else if(photoState_==PhotoState::Saved)photoState_=PhotoState::None;
    }
    const bool advance=advanceTour_&&settled&&selection_.Auto()&&!playback_.paused;
    advanceTour_=false;
    if(!x&&!y&&!advance)return false;
    photoRequested_=false;photoState_=PhotoState::None;
    selection_.Step(x?x:1,y);
    playback_={};
    if(selection_.Auto()&&!y&&!selection_.slot)playback_.paused=true;
    StartVisit(raw);
    return true;
}

void StandardVrInput::StartVisit(const Pose& raw){
    const auto* site=selection_.Site();
    const auto& body=building_->Territory().Body();
    const auto head=solarPassage_.WorldHead();
    const auto found=site?cameras_.find(Tour::Key(*site)):cameras_.end();
    Tour::Camera view{};
    if(selection_.reach.title){
        const auto target=EarthGeo::Direction(site->lat,site->lon);
        const double ground=EarthFloor(body.center+target*Planet::Radius);
        view={target,EarthGeo::Direction(site->lat+90.,site->lon),
              ground+earthFlight_.TourClearance(site->widthMetres),EarthFlight::Nadir};
    }else if(site)view=found!=cameras_.end()?found->second:Tour::Panorama(body,earthFlight_,*site,
        [this](WorldPoint p){return EarthFloor(p);});
    const auto target=site?view.up:body.Up(head);
    const double floor=site?EarthFloor(body.center+target*Planet::Radius):0.;
    if(!EarthInHand())solarPassage_.RebaseHeading(earthFlight_.CenterOn(PoseForwardRay(raw)));
    tour_.Start(body,head,earthFlight_,target,EarthGeo::LongitudeEast(site?site->lon:0.),
                floor,site?site->widthMetres:0.,EarthFloor(head));
    Tour::Narration::Say(L""); // purge any previous announcement
    if(site){
        const auto tangent=XMMatrixRotationY(earthFlight_.Heading())*solarPassage_.RigRotation();
        const auto right=TransformDirection({1,0,0},tangent);
        const auto forward=TransformDirection({0,0,1},tangent);
        tour_.Restore(view.forward,view.pitch,std::max(earthFlight_.EyeHeight(),view.altitude-floor),
            {right.x,right.y,right.z},{forward.x,forward.y,forward.z});
    }
    if(!tour_.Moving()){
        solarPassage_.SetWorldHead(tour_.Advance(body,earthFlight_,0.));
        Tour::Narration::Say(selection_.Category().spoken);
    }
    char line[320];
    std::snprintf(line,sizeof(line),"earth_tour group=%d slot=%d site=%s lat=%.6f lon=%.6f floor_m=%.2f camera_agl_m=%.2f\r\n",
        selection_.group+1,selection_.slot,site?site->title:"COSMOS",site?site->lat:0.,site?site->lon:0.,
        floor,site?std::max(earthFlight_.EyeHeight(),view.altitude-floor):earthFlight_.Fit());
    DiagnosticLine(line);
}

void StandardVrInput::PlaceTourSign(XRFrame& frame)const{
    auto& sign=frame.tourSign;
    sign={};
    if(selection_.reach.title||!tour_.active||tour_.Moving())return;
    const auto& category=selection_.Category();
    const auto* site=selection_.Site();
    char header[33];
    std::snprintf(header,sizeof(header),"%d  %s  %d",selection_.group+1,category.title,selection_.slot);
    if(selection_.Auto())std::snprintf(header,sizeof(header),"AUTO %d SUR %d  %s",selection_.slot,Tour::Total,
        playback_.paused?"PAUSE  Y SUITE":"Y PAUSE");
    const char* detail=site?site->region:"GAUCHE   LIEUX   DROITE";
    if(photoState_==PhotoState::Pending)detail="ENREGISTREMENT";
    if(photoState_==PhotoState::Saved)detail="VUE ET PNG ENREGISTRES";
    if(photoState_==PhotoState::Failed)detail="ECHEC  A POUR REESSAYER";
    const char* rows[]={header,site?site->title:"COSMOS",detail};
    for(unsigned i=0;i<3;++i){
        const auto n=std::min<size_t>(32,std::strlen(rows[i]));
        auto* row=reinterpret_cast<unsigned char*>(sign.lines.data()+2*i);
        std::memcpy(row+(32-n)/2,rows[i],n);
    }
    // Same orbital basis as the gloves, independent of head rotation.
    const auto view=XMMatrixRotationX(float(earthFlight_.Pitch()))*XMMatrixRotationY(earthFlight_.Heading())*solarPassage_.RigRotation();
    const float depth=float(PedestrianEyeHeight);
    const float extent=float(earthFlight_.GloveSide(depth));
    const auto offset=TransformDirection({0,-extent*.5f,depth},view);
    sign.origin=EarthHead()+WorldPoint{offset.x,offset.y,offset.z};
    auto model=XMMatrixScaling(extent,extent,extent)*view;
    model.r[3]=XMVectorSet(float(sign.origin.x),float(sign.origin.y),float(sign.origin.z),1.f);
    XMStoreFloat4x4(&sign.model,model);
    sign.visible=true;
}

void StandardVrInput::MoveEarthView(const FrameInput& input,double elapsed){
    const auto& a=StandardVrActions();
    const auto local=XMMatrixRotationY(-earthFlight_.Heading())*XMMatrixRotationX(-earthFlight_.NeutralPitch());
    EarthFlight::Hands hands{};
    for(unsigned i=0;i<2;++i){
        const auto& grip=input.PoseState(a.handPose,i);
        const auto p=TransformDirection(grip.pose.p,local);
        hands[i]={{p.x,p.y,p.z},input.Analog(a.grab,i),grip.tracked};
    }
    const auto tangent=XMMatrixRotationY(earthFlight_.Heading())*solarPassage_.RigRotation();
    const auto r=TransformDirection({1,0,0},tangent);
    const auto n=TransformDirection({0,0,1},tangent);
    const auto next=earthFlight_.Manipulate(building_->Territory().Body(),solarPassage_.WorldHead(),
        {r.x,r.y,r.z},{n.x,n.y,n.z},hands,elapsed,[this](WorldPoint p){return EarthFloor(p);},Lean::state.reach.load()!=nullptr);
    if(earthFlight_.HoldingGlobe()){
        tour_.active=false;
        earthFlight_.ReleaseTourView();
    }
    solarPassage_.SetWorldHead(next);
    solarPassage_.RebaseHeading(float(earthFlight_.Twist()));
    if(input.Vector(a.move).y>0.){
        const auto& body=building_->Territory().Body();
        earthFlight_.ResumeDescent(body.Altitude(next)-EarthFloor(next));
    }
    if(!EarthInHand()){
        building_->ResetVrBody();
        tour_.active=false;
        DiagnosticLine("earth_flight=return forward=down\r\n");
    }
}

void StandardVrInput::PlaceEarthGloves(std::array<std::optional<Pose>,HandCount>& gloves,
                                        std::array<RelativePoint,HandCount>& low)const{
    // Virtual hands use the same centred frame as the orbital controls.
    const auto view=XMMatrixRotationX(float(earthFlight_.Pitch()))*XMMatrixRotationY(earthFlight_.Heading())*solarPassage_.RigRotation();
    constexpr float depth=.38f;
    for(unsigned i=0;i<2;++i){
        const double weight=earthFlight_.Reach(i);
        if(!gloves[i]||weight==0.)continue;
        const float x=float(earthFlight_.GloveSide(depth))*(i?1.f:-1.f);
        const auto offset=earthFlight_.GripAxis()*x;
        const auto d=TransformDirection({float(offset.x),-.06f+float(offset.y),depth+float(offset.z)},view);
        const auto target=solarPassage_.WorldHead()+WorldPoint{d.x,d.y,d.z};
        auto& pos=gloves[i]->p;
        const auto real=WorldPoint{pos.x,pos.y,pos.z}+WorldPoint{low[i].x,low[i].y,low[i].z};
        const auto split=SplitPosition(real+(target-real)*weight);
        pos={split.high.x,split.high.y,split.high.z};
        low[i]=split.low;
    }
}

VrTravel StandardVrInput::Locomotion(const FrameInput& input,const Pose& raw,FXMMATRIX transform,XMFLOAT2 turn,
                                      std::optional<double> earthFloor){
    if(!locomotionEnabled_&&!heightAdjustEnabled_){locomotionTime_=0;locomotionFocused_=false;return {};}
    double dt=locomotionTime_?double(input.targetDisplayTime-locomotionTime_)*1e-9:0;locomotionTime_=input.targetDisplayTime;
    bool advance=input.focused&&locomotionFocused_&&dt>0&&dt<=.25;locomotionFocused_=input.focused;
    if(!advance)return {};
    const bool spaceFlight=!tubeInside_&&solarSystem_&&!solarPassage_.Inside();
    const bool freeFlight=spaceFlight||(!tubeInside_&&
        (building_&&!buildingGravity_&&(solarSystem_?solarPassage_.Sphere()==0u:spectacle_.Inside())));
    XMFLOAT3 shift{};float yaw{},pitch{};
    if(locomotionEnabled_){
        Pose reference=FromMatrix(Matrix(raw)*transform);
        if(locomotion_.reference==LocomotionSettings::Reference::LeftHand||locomotion_.reference==LocomotionSettings::Reference::RightHand){
            uint32_t hand=locomotion_.reference==LocomotionSettings::Reference::LeftHand?0u:1u;
            const auto& pose=input.PoseState(StandardVrActions().handPose,hand);if(pose.tracked)reference=FromMatrix(Matrix(pose.pose)*transform);
        }
        const bool worldReference=locomotion_.reference==LocomotionSettings::Reference::World;
        if(worldReference&&freeFlight)reference=FromMatrix(transform);
        const auto basis=Matrix(reference);
        auto forward=TransformDirection({0.f,0.f,1.f},basis);
        auto right=TransformDirection({1.f,0.f,0.f},basis);
        if(!freeFlight){
            if(worldReference)forward=tubeInside_?Unit(Sub(OrganicCenter(tubeZ_-3.),OrganicCenter(tubeZ_))):XMFLOAT3{0.f,0.f,1.f};
            const XMFLOAT3 up=solarSystem_&&building_&&!tubeInside_?
                building_->WalkUp(solarPassage_.WorldHead()):XMFLOAT3{0,1,0};
            const auto horizontal=[&](XMFLOAT3 v){return Sub(v,Scale(up,Dot(v,up)));};
            forward=horizontal(forward);
            if(Length(forward)<.001f)forward=horizontal(TransformDirection({0.f,0.f,1.f},transform));
            if(Length(forward)<.001f)forward=horizontal(std::abs(up.x)<.9f?XMFLOAT3{1,0,0}:XMFLOAT3{0,0,1});
            forward=Unit(forward);
            XMStoreFloat3(&right,XMVector3Cross(XMLoadFloat3(&up),XMLoadFloat3(&forward)));
        }
        const auto move=solarEntryBrake_?XMFLOAT2{}:input.Vector(StandardVrActions().move);
        const float grip=std::clamp(input.Analog(StandardVrActions().grab,0u),0.f,1.f);
        const float fastGrip=std::clamp(input.Analog(StandardVrActions().grab,1u),0.f,1.f);
        if(earthFloor){
            const auto head=solarPassage_.WorldHead();
            const auto& body=building_->Territory().Body();
            const auto motion=earthFlight_.Travel(body.Altitude(head)-*earthFloor,
                move.x,move.y,grip,fastGrip,dt);
            if(motion.radial){
                if(earthFlight_.Pitch()==0.)earthFlight_.CenterOn(PoseForwardRay(raw));
                right=TransformDirection({1,0,0},XMMatrixRotationY(earthFlight_.Heading())*solarPassage_.RigRotation());
            }
            const auto d=motion.Displacement(body.Up(head),{forward.x,forward.y,forward.z},{right.x,right.y,right.z});
            shift={float(d.x),float(d.y),float(d.z)};
        }else{
            const float speed=EarthFreeRoam()?(10.f+90.f*grip)/3.6f:
                locomotion_.speed*(solarSystem_?1.f+19.f*grip:1.f);
            shift=Scale(Add(Scale(right,move.x),Scale(forward,move.y)),speed*float(dt));
        }
        // Independent benchmark input: use the ordinary focused locomotion
        // step, not the LOD/PRISM branch or an absolute camera trajectory.
        if(benchmarkForward_&&!freeFlight){
            const double step=benchmarkMetersPerSecond_*dt;
            shift.x=0.f;shift.z=float(step);
            benchmarkCommanded_+=step;
        }
        yaw=turn.x*locomotion_.yawSpeed*float(dt);
        if(earthFloor)yaw*=earthFlight_.TurnGain();
        if(spaceFlight)pitch=-turn.y*locomotion_.yawSpeed*float(dt);
    }
    float dy=0.f;
    if(heightAdjustEnabled_){
        const int direction=int(input.Down(StandardVrActions().heightUp,0))-
                            int(input.Down(StandardVrActions().heightDown,0));
        dy=locomotion_.heightSpeed*float(direction)*float(dt);
        if(!spectacleEnabled_&&!solarSystem_){
            const float height=std::clamp(heightOffset_+dy,locomotion_.heightMin,locomotion_.heightMax);
            dy=height-heightOffset_;
            heightOffset_=height;
        }
    }
    const float stanceAxis=locomotionEnabled_&&!freeFlight&&!betaPostureEnabled_?turn.y:0.f;
    const int direction=stanceAxis>.6f?1:stanceAxis<-.6f?-1:0;
    if(direction&&input.targetDisplayTime>=nextStanceStep_){
        const int next=std::clamp(stance_+direction,0,int(stanceOffsets.size())-1);
        if(next!=stance_){dy+=stanceOffsets[next]-stanceOffsets[stance_];stance_=next;nextStanceStep_=input.targetDisplayTime+250000000;}
    }
    if(solarSystem_&&building_&&!tubeInside_&&!spaceFlight)shift=Add(shift,Scale(building_->WalkUp(solarPassage_.WorldHead()),dy));
    else shift.y+=dy;
    return {shift,yaw,pitch};
}
void StandardVrInput::SolarFrame(FrameInput& input,const Pose* raw,XMFLOAT4X4& trackingToWorld,
                                XMFLOAT2 turn,bool recenter,bool boardShuttle,int liftStep){
    input.solarTime=(solarOrigin_||(raw&&input.focused))?
        SolarElapsed(input.targetDisplayTime,solarOrigin_):0.;
    if(lodTour_)prismElapsed_=prismOrigin_?QpcSeconds(QpcCounter()-prismOrigin_):-1.;
    if(sessionTour_){
        if(prismTour_){
            prismElapsed_=prismOrigin_?QpcSeconds(QpcCounter()-prismOrigin_):0.;
            input.solarTime=8.;
        }else if(sessionTourFixed_)input.solarTime=sessionTourElapsed_;
        if(raw){
            // Wall-clock trajectory: a slow engine must not slow the route.
            if(!sessionTourFixed_&&!prismTour_){
                if(sessionTourOrigin_<0.&&sessionTourStarted_&&lastSolarTime_>=0.)
                    sessionTourOrigin_=lastSolarTime_;
                if(sessionTourOrigin_>=0.)
                    sessionTourElapsed_=std::clamp(input.solarTime-sessionTourOrigin_,0.,sessionTourDuration_);
            }
            sessionTourStarted_=false;
            const auto pose=prismTour_?PrismPose(prismElapsed_):sessionTourFixed_?SessionTourPose(sessionTourElapsed_,input.solarTime):
                SessionForwardTourPose(sessionTourElapsed_,input.solarTime,sessionTourDuration_);
            solarPassage_.Scripted(pose,*raw,input,!anchored_);
            if(!anchored_||input.crossingCount)++trackingRevision_;
            anchored_=true;
            lastSolarRaw_=*raw;
        }
        if(anchored_)solarPassage_.Publish(lastSolarRaw_,input,trackingToWorld);
        input.trackingRevision=trackingRevision_;
        lastSolarTime_=input.solarTime;
        return;
    }
    solarRecenterPending_|=recenter;
    const bool aboard=shuttle_&&shuttle_->Active();
    if(raw&&betaPostureEnabled_&&shuttle_&&(shuttleSeatTransition_||shuttleReturn_)){
        if(shuttleReturn_){
            if(shuttleCancel_)solarPassage_.SetTrackingToFrame(XMLoadFloat4x4(&shuttleBoardFrom_),*raw,shuttleBoardOrigin_);
            else shuttle_->ExitTo(solarPassage_);
            shuttleReturn_=shuttleCancel_=false;
        }else if(aboard){
            const auto from=FromMatrix(XMLoadFloat4x4(&shuttleBoardFrom_));
            WorldPoint target{};
            const auto to=FromMatrix(shuttle_->SeatTracking(input.solarTime,target));
            const float t=shuttle_->SeatTravel();
            const auto origin=shuttleBoardOrigin_+(target-shuttleBoardOrigin_)*t;
            solarPassage_.SetTrackingToFrame(Matrix(Blend(from,to,t)),*raw,origin);
            shuttleSeatTransition_=!shuttle_->SeatReached();
        }
        solarPassage_.Publish(*raw,input,trackingToWorld);
        if(aboard){shuttle_->Publish(XMLoadFloat4x4(&trackingToWorld),input);shuttle_->WriteCondensation(input);}
        else input.shuttleCondensationCount=0u;
        lastSolarRaw_=*raw;lastSolarTime_=input.solarTime;
        anchored_=true;trackingContinuous_=input.focused;
        initialPosePending_=anchorPending_=solarRecenterPending_=false;
        locomotionTime_=input.targetDisplayTime;locomotionFocused_=input.focused;
        input.trackingRevision=trackingRevision_;
        return;
    }
    if(raw&&aboard&&anchored_&&!boardShuttle&&input.focused&&
       shuttle_->ApplyCockpitCalibration(solarPassage_,lastSolarRaw_,*raw)){
        // Calibration is an intentional tracking discontinuity. Publish
        // immediately; do not integrate the raw head delta a second time.
        solarPassage_.Publish(*raw,input,trackingToWorld);
        shuttle_->Publish(XMLoadFloat4x4(&trackingToWorld),input);
        shuttle_->WriteCondensation(input);
        lastSolarRaw_=*raw;lastSolarTime_=input.solarTime;
        locomotionTime_=input.targetDisplayTime;locomotionFocused_=input.focused;
        trackingContinuous_=input.focused;
        initialPosePending_=anchorPending_=solarRecenterPending_=false;
        input.trackingRevision=++trackingRevision_;
        return;
    }
    const auto move=input.Vector(StandardVrActions().move);
    if(move.x==0.f&&move.y==0.f)solarEntryBrake_=false;
    const bool earth=EarthFreeRoam()&&building_&&!buildingGravity_&&!aboard&&!benchmarkForward_&&!lodTour_;
    if(!earth){tour_.active=false;earthFlight_.Reset();}
    bool framed=false;
    if(raw){
        const double elapsed=input.solarTime-lastSolarTime_;
        const bool starting=!anchored_||initialPosePending_;
        const bool continuous=input.focused&&!starting&&!boardShuttle&&!anchorPending_&&!solarRecenterPending_&&trackingContinuous_&&
            elapsed>0.&&elapsed<=.25;
        // The first valid stereo FOV arrives after the initial tracking anchor.
        if(input.focused&&!starting&&globeStartPending_&&EarthFreeRoam()&&building_&&!aboard&&
           !benchmarkForward_&&!lodTour_&&earthFlight_.Fit()>0.){
            globeStartPending_=false;
            if(Lean::state.reach.load())reachPending_=true;
            buildingGravity_=false;
            building_->ResetVrBody();
            const auto& body=building_->Territory().Body();
            // Earth's mean obliquity (NASA Earth Fact Sheet). Show the north
            // pole towards the viewer, with geographic north up on screen.
            const auto up=EarthGeo::Direction(23.44,0.);
            solarPassage_.SetWorldHead(earthFlight_.OpenGlobe(body,body.center+up*Planet::Radius));
            solarPassage_.FollowUp({float(up.x),float(up.y),float(up.z)});
            earthFlight_.CenterOn(PoseForwardRay(*raw));
            const auto east=EarthGeo::LongitudeEast(0.);
            const auto local=TransformDirection({float(east.x),float(east.y),float(east.z)},
                XMMatrixTranspose(solarPassage_.RigRotation()));
            solarPassage_.RebaseHeading(std::atan2(-local.z,local.x)-earthFlight_.Heading());
            if(orbit_)orbit_->Suspend();
            framed=true;
            ++trackingRevision_;
        }else if(continuous&&earth&&tour_.Moving()){
            const auto& body=building_->Territory().Body();
            const double before=body.Altitude(solarPassage_.WorldHead());
            const auto next=tour_.Advance(body,earthFlight_,elapsed);
            solarPassage_.SetWorldHead(next);
            solarPassage_.RebaseHeading(float(tour_.YawStep()));
            if(tour_.TakeZoomIn(body.Altitude(next)<before))Tour::Narration::Say(selection_.Site()->spoken);
            if(!tour_.Moving()){
                if(!selection_.Site())Tour::Narration::Say(selection_.Category().spoken);
                else{
                    const auto coord=EarthGeo::Geographic(next-body.center);
                    char info[256];
                    std::snprintf(info,sizeof(info),"earth_tour_arrival site=%s camera_lat=%.7f camera_lon=%.7f pitch_deg=%.2f agl_m=%.2f\r\n",
                        selection_.Site()->title,coord.lat,coord.lon,earthFlight_.Pitch()/EarthGeo::Rad,
                        body.Altitude(next)-EarthFloor(next));
                    DiagnosticLine(info);
                }
            }
            locomotionTime_=input.targetDisplayTime;
        }else if(continuous&&earthFlight_.Landing()){
            // The route owns locomotion. OpenXR still applies the live head
            // orientation and the stereo eye offsets on the descending rig.
            const auto& body=building_->Territory().Body();
            solarPassage_.SetWorldHead(earthFlight_.Descend(body,elapsed));
            locomotionTime_=input.targetDisplayTime;
            if(!earthFlight_.Landing()){
                building_->ResetVrBody();
                buildingGravity_=true;betaPosture_=0;betaPostureOffset_=0.f;
                respawnGripLock_=landingRelease_=true;
                ++trackingRevision_;
                DiagnosticLine("earth_arrival=landed\r\n");
            }
        }else if(continuous&&EarthInHand()){
            if(tour_.active&&selection_.Site()&&axes_.Active())AdjustTour(elapsed);
            else MoveEarthView(input,elapsed);
            if(tour_.active&&playback_.Tick(selection_,elapsed))advanceTour_=true;
            solarPassage_.Advance({},Sub(raw->p,lastSolarRaw_.p),lastSolarTime_,input,false,true,
                                  earthFlight_.ViewPitch(),earthFlight_.Heading());
            locomotionTime_=input.targetDisplayTime;
        }else if(continuous){
            std::optional<double> earthFloor;
            if(earth)earthFloor=EarthFloor(solarPassage_.WorldHead());
            auto travel=aboard?shuttle_->Advance(elapsed,solarPassage_,lastSolarRaw_):
                Locomotion(input,*raw,solarPassage_.TrackingToFrame(*raw),turn,earthFloor);
            if(lodTour_&&!aboard){
                // Only the horizontal command is scripted. All tracking,
                // rotation, gravity and collision use the normal V03 path.
                const double dt=prismElapsed_>=0.?std::clamp(LodDuration-prismElapsed_+elapsed,0.,elapsed):0.;
                const float distance=LodWalkMetersPerSecond*float(dt);
                travel.meters.x=0.f;travel.meters.z=distance;
                lodDistance_+=distance;
            }
            if(aboard){locomotionTime_=input.targetDisplayTime;locomotionFocused_=input.focused;}
            const auto beforeTurn=solarPassage_.RigRotation();
            solarPassage_.Advance(travel,Sub(raw->p,lastSolarRaw_.p),lastSolarTime_,input,aboard,!aboard&&building_,
                                  earthFlight_.ViewPitch(),earthFlight_.Heading());
            if(building_&&!aboard&&solarPassage_.Sphere()==0u){
                if(input.crossingCount)building_->ResetVrBody();
                if(liftStep)building_->RequestVrLift(solarPassage_.LocalHead(),liftStep);
                const auto turnDelta=XMMatrixTranspose(beforeTurn)*solarPassage_.RigRotation();
                if(betaPostureEnabled_){
                    constexpr std::array<float,3> offsets{0.f,-.72f,-1.20f};
                    const float goal=buildingGravity_?offsets[betaPosture_]:0.f;
                    const float step=2.5f*float(elapsed);
                    const float candidate=betaPostureOffset_+std::clamp(goal-betaPostureOffset_,-step,step);
                    // Rising under a desk/ceiling is blocked. Descending is
                    // always possible; body reference remains at nominal eye height.
                    if(candidate<=betaPostureOffset_||!buildingGravity_||
                       building_->CanVrHeight(solarPassage_.LocalHead(),1.65f+candidate))
                        betaPostureOffset_=candidate;
                }
                const auto corrected=building_->MoveTrackedBody(solarPassage_.WorldHead(),travel.meters,elapsed,
                    buildingGravity_,turnDelta,betaPostureEnabled_?1.65f+betaPostureOffset_:1.65f);
                solarPassage_.SetWorldHead(corrected);
                if(earthFloor){
                    const auto& body=building_->Territory().Body();
                    const double previousPitch=earthFlight_.Pitch();
                    solarPassage_.SetWorldHead(earthFlight_.AfterTravel(body,corrected,
                        body.Altitude(corrected)-*earthFloor,elapsed));
                    solarPassage_.RebaseHeading(earthFlight_.FrameAscent(PoseForwardRay(*raw),previousPitch));
                    if(EarthInHand()){
                        framed=true;
                        building_->ResetVrBody();
                        if(orbit_)orbit_->Suspend();
                    }
                }
            }
            if(aboard)shuttle_->Crossed({input.crossings.data(),input.crossingCount});
            trackingRevision_+=input.crossingCount;
        }else{
            const bool revision=starting||boardShuttle||anchorPending_||solarRecenterPending_||
                trackingContinuous_!=input.focused||(input.focused&&(elapsed<=0.||elapsed>.25));
            earthFlight_.Interrupt();
            if(boardShuttle||starting){
                earthFlight_.Reset();
                betaPosture_=0;betaPostureOffset_=0.f;
                if(building_)building_->ResetVrBody();
                const auto spawn=boardShuttle?shuttle_->ParkingPose(input.solarTime):
                    initialPosePending_?initialPose_:SolarOasisApproach(input.solarTime);
                solarPassage_.Start(spawn,*raw,input.solarTime);
            }else{
                const auto before=solarPassage_.LocalHead();
                // Recentring in orbit must preserve the transported tangent
                // even at the poles. The ground recenter resets world yaw.
                const bool orbitCenter=EarthInHand()&&(solarRecenterPending_||anchorPending_);
                if(!orbitCenter||!anchorPending_)
                    solarPassage_.Resume(lastSolarRaw_,*raw,input,solarRecenterPending_&&!orbitCenter,
                                         !aboard,anchorPending_,earthFlight_.ViewPitch(),earthFlight_.Heading());
                if(orbitCenter){
                    solarPassage_.RebaseHeading(earthFlight_.CenterOn(PoseForwardRay(*raw)));
                    framed=true;
                }else if(earth&&(solarRecenterPending_||anchorPending_))
                    earthFlight_.CenterOn(PoseForwardRay(*raw));
                if(solarRecenterPending_){
                    const auto after=solarPassage_.LocalHead();
                    char line[320];std::snprintf(line,sizeof(line),"pedestrian_recenter xr=%llu before=%.3f,%.3f,%.3f after=%.3f,%.3f,%.3f\r\n",
                        static_cast<unsigned long long>(input.frameId),before.x,before.y,before.z,after.x,after.y,after.z);DiagnosticLine(line);
                }
                if(aboard){
                    if(anchorPending_)shuttle_->Reanchor(lastSolarRaw_,*raw);
                    shuttle_->Crossed({input.crossings.data(),input.crossingCount});
                }
            }
            if(building_&&!aboard&&!EarthInHand()&&solarPassage_.Sphere()==0u&&!building_->VrBodyReference())
                solarPassage_.SetWorldHead(building_->MoveTrackedBody(solarPassage_.WorldHead(),{},0.,
                    buildingGravity_,XMMatrixIdentity()));
            anchored_=true;initialPosePending_=anchorPending_=solarRecenterPending_=false;
            locomotionTime_=input.targetDisplayTime;locomotionFocused_=input.focused;
            if(revision)++trackingRevision_;
        }
        if(continuous&&earth&&earthFlight_.Returning()&&vehicles_){
            PrepareArrival();
            if(earthFlight_.Landing())
                solarPassage_.RebaseHeading(earthFlight_.CenterOn(PoseForwardRay(*raw)));
        }
        lastSolarRaw_=*raw;
    }
    if(input.crossingCount)
        solarEntryBrake_=input.crossings[input.crossingCount-1u].entering;
    if(anchored_){
        input.shuttleCondensationCount=0u;
        if(!aboard&&building_)solarPassage_.FollowUp(building_->WalkUp(solarPassage_.WorldHead()));
        solarPassage_.Publish(lastSolarRaw_,input,trackingToWorld,
            !aboard&&betaPostureEnabled_?betaPostureOffset_:0.f,earthFlight_.ViewPitch(),earthFlight_.Heading());
        if(framed){
            const auto up=building_->Territory().Body().Up(solarPassage_.WorldHead());
            const double chord=(PoseForwardRay(input.head)+up).Length();
            const double error=2.*std::asin(std::min(1.,chord*.5))/EarthGeo::Rad;
            char message[160];
            std::snprintf(message,sizeof(message),"earth_flight=orbit fit_m=%.1f release_m=%.1f center_error_deg=%.5f\r\n",
                          earthFlight_.Fit(),earthFlight_.Exit(),error);
            DiagnosticLine(message);
        }
        if(aboard){shuttle_->Publish(XMLoadFloat4x4(&trackingToWorld),input);shuttle_->WriteCondensation(input);}
    }
    if(const auto* entry=Lean::state.reach.load();entry&&anchored_&&building_){
        const auto sample=entry->hydro->At(solarPassage_.WorldHead()-building_->Territory().Body().center,entry->observed);
        Lean::state.bankDecimetres=sample?int(std::lround(sample->distance*10.)):INT32_MIN;
    }
    trackingContinuous_=raw&&input.focused;
    lastSolarTime_=input.solarTime;
    input.trackingRevision=trackingRevision_;
}
void StandardVrInput::EnterTube(FrameInput& input,const Pose& raw,XMFLOAT3 body,XMFLOAT4X4& tracking){
    const auto map=XMLoadFloat4x4(&tubePortalTransform_);
    const auto rig=XMLoadFloat4x4(&tracking)*map;
    XMStoreFloat4x4(&tubeTracking_,rig);tracking=tubeTracking_;
    tubeBody_=TransformPoint(body,map);tubeZ_=tubeBody_.z;
    tubeRawPivot_=TransformPoint(tubeBody_,XMMatrixInverse(nullptr,rig));
    tubeLastRaw_=raw;tubeInside_=true;input.organicTubeMode=2;
    input.head=FromMatrix(Matrix(raw)*rig);input.trackingRevision=++trackingRevision_;
    if(orbit_)orbit_->SetOrganicContext(true);
    DiagnosticLine("organic_tube=entry direction=-Z wave=+Z\r\n");
}
void StandardVrInput::TubeFrame(FrameInput& input,const Pose* raw,XMFLOAT4X4& tracking){
    input.solarTime=SolarElapsed(input.targetDisplayTime,solarOrigin_);
    input.insideSphere=0u;input.controlContext=ControlContext::Pedestrian;
    if(tubeExitPending_&&raw){
        tubeInside_=tubeExitPending_=false;input.organicTubeMode=1;
        if(orbit_)orbit_->SetOrganicContext(false);
        betaPosture_=0;betaPostureOffset_=0;building_->ResetVrBody();
        SetInitialPose(tubeRespawn_);
        SolarFrame(input,raw,tracking,{},false,false,0);
        DiagnosticLine("organic_tube=exit respawn=BetaSpawn\r\n");return;
    }
    const bool toolOwnsStick=orbit_&&orbit_->ReadInput(input);
    if(toolOwnsStick)input.controlContext=ControlContext::PedestrianTool;
    if(raw){
        auto rig=XMLoadFloat4x4(&tubeTracking_);
        if(anchorPending_){
            const auto head=TransformPoint(tubeLastRaw_.p,rig);
            const auto delta=Sub(head,TransformPoint(raw->p,rig));
            rig=rig*XMMatrixTranslation(delta.x,delta.y,delta.z);
            tubeRawPivot_=TransformPoint(tubeBody_,XMMatrixInverse(nullptr,rig));
            anchorPending_=false;locomotionTime_=0;++trackingRevision_;
        }
        auto travel=Locomotion(input,*raw,rig,toolOwnsStick?XMFLOAT2{}:input.Vector(StandardVrActions().turn));
        const auto derivative=OrganicDerivative(tubeZ_);
        const double dz=(travel.meters.x*derivative.x+travel.meters.y*derivative.y+travel.meters.z)/double(derivative.x*derivative.x+derivative.y*derivative.y+1.f);
        const auto old=OrganicBasis(tubeZ_),next=OrganicBasis(tubeZ_+dz);
        const auto bend=XMMatrixTranspose(old)*next;
        auto offset=TransformDirection(Sub(tubeBody_,OrganicCenter(tubeZ_)),bend);
        offset=Add(offset,Sub(travel.meters,{float(dz)*derivative.x,float(dz)*derivative.y,float(dz)}));
        const float distance=Length(offset);
        if(distance>1.5f)offset={offset.x*1.5f/distance,offset.y*1.5f/distance,offset.z*1.5f/distance};
        tubeZ_+=dz;tubeBody_=Add(OrganicCenter(tubeZ_),offset);
        rig.r[3]=XMVectorSet(0,0,0,1);
        rig=rig*XMMatrixRotationY(travel.yaw)*bend;
        const auto pivot=TransformPoint(tubeRawPivot_,rig);
        const auto t=Sub(tubeBody_,pivot);
        rig=rig*XMMatrixTranslation(t.x,t.y,t.z);
        XMStoreFloat4x4(&tubeTracking_,rig);tubeLastRaw_=*raw;
    }else{locomotionTime_=0;locomotionFocused_=false;}
    tracking=tubeTracking_;input.head=FromMatrix(Matrix(tubeLastRaw_)*XMLoadFloat4x4(&tracking));
    input.trackingRevision=trackingRevision_;
}
bool StandardVrInput::OfficePcFrame(FrameInput& input,const Pose* raw,XMFLOAT4X4& tracking,bool allow){
    const auto& a=StandardVrActions();
    const bool left=input.Down(a.grab,0),right=input.Down(a.grab,1);
    if(!left&&!right)pc_.waitRelease=false;
    if(!pc_.station){
        if(!allow||!raw||!input.focused||(!left&&!right)||pc_.waitRelease)return false;
        const auto walking=solarPassage_.TrackingToFrame(lastSolarRaw_)*XMMatrixTranslation(0,betaPostureOffset_,0);
        const auto head=TransformPoint(raw->p,walking);
        pc_.station=building_->NearbyPc(head);
        if(!pc_.station){
            if(input.Pressed(a.grab,0)||input.Pressed(a.grab,1))
                DiagnosticLine("PC01 proximity: no resident CRT in current room within 2m\r\n");
            return false;
        }
        const auto& pc=*pc_.station;
        pc_.standingRig=FromMatrix(walking);
        const auto gaze=TransformDirection({0,0,1},Matrix(*raw));
        const float yaw=std::atan2(pc.forward.x,pc.forward.z)-std::atan2(gaze.x,gaze.z);
        pc_.seatedRig=FromMatrix(XMMatrixTranslation(-raw->p.x,-raw->p.y,-raw->p.z)*
            XMMatrixRotationY(yaw)*XMMatrixTranslation(pc.eye.x,pc.eye.y,pc.eye.z));
        pc_.lastTime=input.targetDisplayTime;pc_.travel=0.f;
        betaPosture_=0;betaPostureOffset_=0.f;building_->ResetVrBody();
        if(orbit_)orbit_->Suspend();
        climbing_.ClearPreview();++trackingRevision_;
        DiagnosticLine("PC01 seat begin\r\n");
    }
    const auto& pc=*pc_.station;
    const XMFLOAT3 lateral{pc.forward.z,0,-pc.forward.x};
    if(raw&&input.focused){
        const float dt=float(std::clamp(double(input.targetDisplayTime-pc_.lastTime)*1.e-9,0.,.075));
        pc_.lastTime=input.targetDisplayTime;
        const auto& hand=input.PoseState(a.handPose,1);
        // Grip is a logical attachment. The static mouse model cannot
        // require the user to physically reach its world position.
        pc_.mouseHeld=right&&!pc_.returning;
        if(pc_.mouseHeld){
            if(hand.tracked){
                // Relative motion in tracking space excludes the artificial
                // seat travel entirely. Any comfortable hand position works.
                if(pc_.lastMouse){
                    const auto delta=TransformDirection(Sub(hand.pose.p,*pc_.lastMouse),Matrix(pc_.seatedRig));
                    const float x=Dot(delta,lateral),z=Dot(delta,pc.forward);
                    input.officePc.dx=x*1600.f;
                    input.officePc.dy=-z*1600.f;
                    pc_.mouseSlide.x=std::clamp(pc_.mouseSlide.x+x,-.095f,.095f);
                    pc_.mouseSlide.y=std::clamp(pc_.mouseSlide.y+z,-.075f,.075f);
                }
                pc_.lastMouse=hand.pose.p;
            }else pc_.lastMouse.reset();
        }else pc_.lastMouse.reset();
        if(!left&&!pc_.mouseHeld&&!pc_.returning){
            pc_.returning=true;
            DiagnosticLine("PC01 seat return\r\n");
        }
        pc_.travel=std::clamp(pc_.travel+(pc_.returning?-dt:dt)*(4.f/9.f),0.f,1.f);
    }else pc_.lastTime=input.targetDisplayTime;
    const float t=pc_.travel*pc_.travel*(3.f-2.f*pc_.travel);
    const auto rig=Matrix(Blend(pc_.standingRig,pc_.seatedRig,t));
    const Pose& h=raw?*raw:lastSolarRaw_;
    solarPassage_.SetTrackingToFrame(rig,h);
    input.solarTime=SolarElapsed(input.targetDisplayTime,solarOrigin_);
    solarPassage_.Publish(h,input,tracking);
    lastSolarRaw_=h;lastSolarTime_=input.solarTime;
    anchored_=true;trackingContinuous_=raw&&input.focused;
    initialPosePending_=anchorPending_=solarRecenterPending_=false;
    locomotionTime_=input.targetDisplayTime;locomotionFocused_=input.focused;
    input.controlContext=ControlContext::OfficePc;input.trackingRevision=trackingRevision_;
    input.officePc.building=pc.building;input.officePc.host=pc.host;
    input.officePc.travel=pc_.travel;input.officePc.awake=pc_.mouseHeld;input.officePc.returning=pc_.returning;
    input.officePc.mouseOffset=Add(Scale(lateral,pc_.mouseSlide.x),Scale(pc.forward,pc_.mouseSlide.y));
    input.officePc.mouseGrip=Add(pc.mouse,input.officePc.mouseOffset);
    input.officePc.leftButton=pc_.mouseHeld&&input.Down(a.vehicleRearBrake,1);
    input.officePc.rightButton=pc_.mouseHeld&&input.Down(a.shuttle,1);
    // Consume the right controller's A/B aliases before tools see them.
    for(const auto action:{a.vehicleRearBrake,a.shuttle,a.equipRightTool}){
        auto& state=input.State(action);state.pressed[1]=state.down[1]=false;state.scalar[1]=0.f;
    }
    if(pc_.returning&&pc_.travel<=0.f){
        pc_={};pc_.waitRelease=true;building_->ResetVrBody();++trackingRevision_;
        DiagnosticLine("PC01 seat end\r\n");
    }
    return true;
}

void StandardVrInput::PauseFrame(FrameInput& input,const Pose* raw,XMFLOAT4X4& trackingToWorld){
    // Keep the physical rig fixed. The runtime still late-locates both eyes.
    const auto now=input.targetDisplayTime;
    const auto previous=pauseLastDisplay_?pauseLastDisplay_:locomotionTime_;
    if(solarOrigin_&&previous&&now>previous)solarOrigin_+=now-previous;
    pauseLastDisplay_=now;pauseResumeGuard_=true;
    input.pauseFrame=true;input.controlContext=ControlContext::PedestrianTool;
    input.solarTime=std::max(0.,lastSolarTime_);input.insideSphere=0u;
    input.sceneUnitsPerMeter=1.f;input.farClipMeters=OasisWorldFarMeters;
    input.trackingRevision=trackingRevision_;
    const auto tracking=XMLoadFloat4x4(&trackingToWorld);
    if(raw){
        input.head=FromMatrix(Matrix(*raw)*tracking);
        if(solarSystem_){
            // Store the physical movement while the body simulation is suspended.
            solarPassage_.Resume(lastSolarRaw_,*raw,input,false,true,false,earthFlight_.ViewPitch(),earthFlight_.Heading());
            solarPassage_.Publish(*raw,input,trackingToWorld,betaPostureOffset_,earthFlight_.ViewPitch(),earthFlight_.Heading());
            lastSolarRaw_=*raw;
        }
    }else if(anchored_)input.head=FromMatrix(Matrix(lastSolarRaw_)*tracking);
    locomotionTime_=buildingTime_=now;locomotionFocused_=false;trackingContinuous_=false;
}

bool StandardVrInput::Frame(FrameInput& input,const Pose* raw,bool stage,XMFLOAT4X4& trackingToWorld){
    climbingOwnsFrame_=false;climbingLanded_=false;
    climbing_.BeginCameraFrame();
    if(orbit_&&orbit_->PauseOpen()){
        orbit_->ReadPauseInput(input);
        PauseFrame(input,raw,trackingToWorld);
        return false;
    }
    if(pauseLastDisplay_)pauseLastDisplay_=0;
    if(pauseResumeGuard_){
        // A/B/X/Y, grip and stick aliases must never trigger gameplay on closing.
        const auto& a=StandardVrActions();
        const auto stick=input.State(a.turn).vector[1];
        const bool neutral=std::hypot(stick.x,stick.y)<=.28f;
        const bool released=!input.Down(a.shuttle,1)&&!input.Down(a.vehicleRearBrake,1)&&
            !input.Down(a.gravity,0)&&!input.Down(a.capture,0)&&!input.Down(a.quit,0)&&
            input.Analog(a.grab,0)<.25f&&input.Analog(a.grab,1)<.25f;
        if(neutral&&released)pauseResumeGuard_=false;
        else{
            for(const auto id:{a.turn,a.shuttle,a.vehicleRearBrake,a.equipRightTool,a.noclip,
                               a.gravity,a.capture,a.next,a.quit,a.grab,a.primary,a.secondary}){
                auto& state=input.State(id);state.vector={};state.scalar={};state.down={};state.pressed={};
            }
        }
    }
    // Menu is handled after XR input mapping; apply the request at the
    // beginning of the next valid frame before any seat/climbing owns the rig.
    const bool visit=tourEnabled_&&raw&&input.focused&&anchored_&&building_&&!globeStartPending_&&
        !respawnPending_&&!globeRequested_&&earthFlight_.Fit()>0.&&ReadTourPad(*raw);
    if((respawnPending_||globeRequested_||visit)&&raw&&input.focused){
        if(!visit){advanceTour_=photoRequested_=false;axes_={};}
        if(!visit&&tour_.active){
            tour_.active=false;
            Tour::Narration::Say(L"");
        }
        if(shuttle_)shuttle_->ReleaseForRespawn();
        if(vehicles_)vehicles_->ReleaseForRespawn(globeRequested_||visit);
        pc_={};pc_.waitRelease=true;
        climbing_.ReleaseForRespawn();
        shuttleSeatTransition_=shuttleReturn_=shuttleCancel_=false;
        tubeInside_=tubeExitPending_=false;
        betaPosture_=0;betaPostureOffset_=0.f;buildingGravity_=true;
        if(building_)building_->ResetVrBody();
        if(orbit_){orbit_->Suspend();orbit_->SetOrganicContext(false);}
        const bool globe=globeRequested_;
        if(visit){
            buildingGravity_=landingRelease_=false;
            ++trackingRevision_;
        }else if(globe){
            earthFlight_.Reset();
            globeStartPending_=true;globeRequested_=false;
            landingRelease_=false;buildingGravity_=false;
        }else SetInitialPose(*respawnPending_);
        respawnPending_.reset();
        respawnGripLock_=true;
        input.organicTubeMode=tubeEnabled_?1u:0u;
        if(tubeEnabled_){
            input.organicPortalCenter=tubePortal_;input.organicPortalToTube=tubePortalTransform_;
            input.organicPortalYaw=tubePortalYaw_;
            input.organicTubeTime=float(double(input.targetDisplayTime-tubeEpoch_)*1.e-9);
        }
        input.controlContext=ControlContext::Pedestrian;input.crossingCount=0;
        SolarFrame(input,raw,trackingToWorld,{},false,false,0);
        if(!visit)DiagnosticLine("beta_menu=respawn master_spawn\\r\\n");
        return false;
    }
    if(tubeEnabled_){
        if(!tubeEpoch_)tubeEpoch_=input.targetDisplayTime;
        input.organicTubeMode=tubeInside_?2u:1u;
        input.organicPortalCenter=tubePortal_;input.organicPortalToTube=tubePortalTransform_;
        input.organicPortalYaw=tubePortalYaw_;
        input.organicTubeTime=float(double(input.targetDisplayTime-tubeEpoch_)*1.e-9);
        if(tubeInside_){climbing_.ClearPreview();TubeFrame(input,raw,trackingToWorld);return false;}
    }
    if(chokepoint_){
        // Fixed world pose for visibility, residence and VIEW-space stereo.
        // Wall-clock translation cannot be altered by physical head or controllers.
        input.solarTime=8.;input.crossingCount=0;
        const double walk=chokepointOrigin_?std::clamp(QpcSeconds(QpcCounter()-chokepointOrigin_)-BenchWarmupSeconds,0.,ChokepointMeasureSeconds):0.;
        benchmarkCommanded_=walk*(ChokepointWalkKmh/3.6);
        auto pose=chokepointStart_;pose.p.z+=float(benchmarkCommanded_);
        if(raw){lastSolarRaw_=*raw;if(!anchored_)++trackingRevision_;anchored_=true;}
        if(anchored_){solarPassage_.Scripted(pose,lastSolarRaw_,input,false);solarPassage_.Publish(lastSolarRaw_,input,trackingToWorld);input.head=pose;}
        input.trackingRevision=trackingRevision_;
        return false;
    }
    // Both hands are still in tracking space here. Resolve the grab before
    // locomotion can use this frame's thumbstick for turning or stance.
    const auto& controls=StandardVrActions();
    bool aboard=false,boardShuttle=false;
    if(landingRelease_){
        const auto move=input.Vector(controls.move);
        if(move.x==0.f&&move.y==0.f)landingRelease_=false;
        else input.State(controls.move).vector={};
    }
    if(EarthInHand()){
        if(Lean::state.enabled&&input.focused&&input.Pressed(controls.equipRightTool,1u)&&
           !input.Pressed(controls.noclip,1u)){
            Lean::state.Cycle(1);
            if(orbit_)orbit_->ShowLeanPage();
        }
        input.controlContext=ControlContext::Pedestrian;
        input.crossingCount=0;
        SolarFrame(input,raw,trackingToWorld,{},!earthFlight_.Landing()&&input.Pressed(controls.recenter),false,0);
        return false;
    }
    if(respawnGripLock_&&input.Analog(controls.grab,0)<.05f&&input.Analog(controls.grab,1)<.05f)respawnGripLock_=false;
    if(betaPostureEnabled_&&solarSystem_&&building_&&
       (pc_.station||((!vehicles_||!vehicles_->Mounted())&&(!shuttle_||!shuttle_->Active())&&!climbing_.Active()))){
        const bool allow=anchored_&&!respawnGripLock_&&!vehicleInteractionBlocked_&&!anchorPending_&&!initialPosePending_&&
            !shuttleSeatTransition_&&!shuttleReturn_;
        if(OfficePcFrame(input,raw,trackingToWorld,allow))return false;
    }
    if(betaPostureEnabled_&&vehicles_&&solarSystem_&&(!shuttle_||!shuttle_->Active())){
        const auto walking=solarPassage_.TrackingToFrame(lastSolarRaw_);
        XMFLOAT4X4 before{};XMStoreFloat4x4(&before,walking);
        const bool candidate=raw&&anchored_&&!respawnGripLock_&&!vehicleInteractionBlocked_&&!climbing_.Active()&&
            (!orbit_||orbit_->Display().locked==OrbitControl::None);
        const auto head=raw?solarPassage_.TrackedHead(lastSolarRaw_,*raw):solarPassage_.WorldHead();
        const bool shuttleNear=candidate&&shuttle_&&shuttle_->NearSeat(head,std::max(0.,lastSolarTime_));
        const bool allow=candidate&&!shuttleNear;
        const bool wasMounted=vehicles_->Mounted();
        const bool owns=vehicles_->Frame(input,raw,before,solarPassage_.TrackingOrigin(lastSolarRaw_),allow,trackingToWorld);
        if(owns){
            climbing_.ClearPreview();
            if(wasMounted!=vehicles_->Mounted()){
                betaPosture_=0;betaPostureOffset_=0.f;
                if(building_)building_->ResetVrBody();
                if(orbit_)orbit_->Suspend();
                ++trackingRevision_;
            }
            if(raw){
                solarPassage_.SetTrackingToFrame(XMLoadFloat4x4(&trackingToWorld),*raw,input.trackingResidual);
                input.solarTime=SolarElapsed(input.targetDisplayTime,solarOrigin_);
                solarPassage_.Publish(*raw,input,trackingToWorld);
                lastSolarRaw_=*raw;lastSolarTime_=input.solarTime;
                anchored_=true;trackingContinuous_=input.focused;
                initialPosePending_=anchorPending_=solarRecenterPending_=false;
            }
            locomotionTime_=input.targetDisplayTime;locomotionFocused_=input.focused;
            input.trackingRevision=trackingRevision_;
            input.controlContext=ControlContext::GroundVehicle;
            return false;
        }
    }
    if(betaPostureEnabled_&&solarSystem_&&building_&&(!vehicles_||!vehicles_->Mounted())&&
       (!shuttle_||!shuttle_->Active())&&!shuttleSeatTransition_&&!shuttleReturn_){
        const bool wasClimbing=climbing_.Active();
        if(wasClimbing&&!raw){
            climbing_.TrackingChanged(false);
            climbing_.ProtectLastCamera();
            input.cameraWoodGuard=true;
            input.solarTime=SolarElapsed(input.targetDisplayTime,solarOrigin_);
            lastSolarTime_=input.solarTime;
            solarPassage_.Publish(lastSolarRaw_,input,trackingToWorld);
            climbingOwnsFrame_=true;input.controlContext=ControlContext::Pedestrian;
            input.trackingRevision=trackingRevision_;trackingContinuous_=false;
            return false;
        }
        if(raw&&anchored_){
            const auto walking=solarPassage_.TrackingToFrame(lastSolarRaw_)*
                XMMatrixTranslation(0.f,betaPostureOffset_,0.f);
            const auto head=solarPassage_.TrackedHead(lastSolarRaw_,*raw)+WorldPoint{0,betaPostureOffset_,0};
            const bool allow=buildingGravity_&&!respawnGripLock_&&!vehicleInteractionBlocked_&&!anchorPending_&&!initialPosePending_&&
                (!orbit_||orbit_->Display().locked==OrbitControl::None)&&
                (!shuttle_||!shuttle_->NearSeat(head,std::max(0.,lastSolarTime_)));
            const auto result=climbing_.Step(input,*raw,controls.grab,controls.handPose,*building_,walking,allow,
                input.Vector(controls.turn),locomotion_.yawSpeed,trackingToWorld);
            if(result==TreeClimbing::Result::None&&climbing_.Previewing()){
                climbingOwnsFrame_=true;
                if(orbit_)orbit_->Suspend();
            }
            if(result!=TreeClimbing::Result::None){
                climbingOwnsFrame_=true;
                if(!wasClimbing){if(orbit_)orbit_->Suspend();building_->ResetVrBody();++trackingRevision_;DiagnosticLine("beta_climb=begin\r\n");}
                const bool landed=result==TreeClimbing::Result::Landed;climbingLanded_=landed;
                climbing_.ProtectCamera(*building_,*raw,trackingToWorld);
                input.cameraWoodGuard=true;
                betaPosture_=landed?2u:0u;betaPostureOffset_=landed?-1.20f:0.f;
                auto rig=XMLoadFloat4x4(&trackingToWorld);
                if(landed){
                    rig=rig*XMMatrixTranslation(0.f,-betaPostureOffset_,0.f);
                    building_->ResetVrBody();
                    ++trackingRevision_;DiagnosticLine("beta_climb=landed_prone\r\n");
                }
                solarPassage_.SetTrackingToFrame(rig,*raw);
                if(landed)building_->MoveVrBody(climbing_.NominalLandedBody(),{},0.,true,XMMatrixIdentity(),.45f);
                input.solarTime=SolarElapsed(input.targetDisplayTime,solarOrigin_);
                solarPassage_.Publish(*raw,input,trackingToWorld);
                if(landed){
                    XMStoreFloat4x4(&trackingToWorld,XMLoadFloat4x4(&trackingToWorld)*XMMatrixTranslation(0.f,betaPostureOffset_,0.f));
                    input.head.p.y+=betaPostureOffset_;
                }
                lastSolarRaw_=*raw;lastSolarTime_=input.solarTime;
                trackingContinuous_=input.focused;locomotionTime_=input.targetDisplayTime;locomotionFocused_=input.focused;
                initialPosePending_=anchorPending_=solarRecenterPending_=false;
                input.crossingCount=0;input.controlContext=ControlContext::Pedestrian;
                input.trackingRevision=trackingRevision_;
                return false;
            }
        }
    }
    if(solarSystem_&&shuttle_&&!sessionTour_){
        const bool wasAboard=shuttle_->Active();
        const bool wasSeated=wasAboard&&shuttle_->SeatReached();
        const bool nearSeat=betaPostureEnabled_&&raw&&anchored_&&!respawnGripLock_&&
            (!orbit_||orbit_->Display().locked==OrbitControl::None)&&
            shuttle_->NearSeat(solarPassage_.TrackedHead(lastSolarRaw_,*raw),
                               std::max(0.,lastSolarTime_));
        shuttle_->ReadInput(input,raw,controls,nearSeat);
        aboard=shuttle_->Active();
        if(betaPostureEnabled_&&aboard!=wasAboard){
            if(aboard){
                XMStoreFloat4x4(&shuttleBoardFrom_,solarPassage_.TrackingToFrame(lastSolarRaw_));
                shuttleBoardOrigin_=solarPassage_.TrackingOrigin(lastSolarRaw_);
                shuttleBoardFrom_._41=shuttleBoardFrom_._42=shuttleBoardFrom_._43=0.f;
                shuttleSeatTransition_=true;
            }else{
                shuttleSeatTransition_=false;shuttleReturn_=true;shuttleCancel_=!wasSeated;
            }
        }
        if(aboard!=wasAboard){
            boardShuttle=aboard;
            betaPosture_=0;betaPostureOffset_=0.f;
            if(building_)building_->ResetVrBody();
            if(!aboard&&!betaPostureEnabled_)solarPassage_.LevelRig();
            if(orbit_)orbit_->Suspend();
            ++trackingRevision_;
        }
        if(input.Pressed(controls.shuttle,1u))
            input.State(controls.equipRightTool).pressed[1]=false;
    }
    // Right stick click is reserved for BETA noclip, not a second weapon cycle.
    if(betaPostureEnabled_&&input.Pressed(controls.noclip,1u))
        input.State(controls.equipRightTool).pressed[1]=false;
    const bool toolOwnsStick=orbit_&&!aboard&&!climbingOwnsFrame_&&orbit_->ReadInput(input);
    if(orbit_&&orbit_->PauseOpen()){PauseFrame(input,raw,trackingToWorld);return false;}
    if(toolOwnsStick)input.State(controls.noclip).pressed[1]=false;
    if(aboard)shuttle_->ReadOptions(input,controls);
    input.controlContext=aboard?ControlContext::Shuttle:
        toolOwnsStick?ControlContext::PedestrianTool:ControlContext::Pedestrian;
    const auto toggleNoclip=[&]{
        if(buildingGravity_){
            buildingGravity_=false;
            building_->ResetVrBody();
            if(solarSystem_)solarPassage_.FollowUp(building_->WalkUp(solarPassage_.WorldHead()));
        }else{
            const auto head=solarSystem_?solarPassage_.LocalHead():
                TransformPoint(raw->p,XMLoadFloat4x4(&trackingToWorld));
            const auto valid=building_->ReenterVrBody(solarSystem_?solarPassage_.WorldHead():WorldPoint{head.x,head.y,head.z});
            if(!valid)return;
            if(solarSystem_){
                solarPassage_.SetWorldHead(building_->PreciseBody(*valid));
                solarPassage_.FollowUp(building_->WalkUp(solarPassage_.WorldHead()));
            }else{
                const auto d=Sub(*valid,head);
                XMStoreFloat4x4(&trackingToWorld,XMLoadFloat4x4(&trackingToWorld)*XMMatrixTranslation(d.x,d.y,d.z));
                lastHead_=*valid;
            }
            buildingGravity_=true;
            betaPostureOffset_=0.f;
        }
        betaPosture_=0;
        ++trackingRevision_;
    };
    if(building_&&!aboard&&!toolOwnsStick&&input.focused&&raw&&anchored_){
        if(betaPostureEnabled_){
            if(input.Pressed(controls.noclip,1u))toggleNoclip();
            if(buildingGravity_&&input.Pressed(controls.gravity,0u))betaPosture_=(betaPosture_+1u)%3u;
        }else if(input.Pressed(controls.gravity,0u))toggleNoclip();
    }
    const bool recenter=!aboard&&input.Pressed(controls.recenter);
    auto turn=aboard||toolOwnsStick?XMFLOAT2{}:input.Vector(controls.turn);
    const bool liftControl=!EarthFreeRoam()&&building_&&!aboard&&!toolOwnsStick&&!climbingOwnsFrame_&&input.focused&&input.Down(controls.grab,0)&&
        (solarSystem_?solarPassage_.Sphere()==0u:spectacle_.Inside());
    const int liftDirection=liftControl?(turn.y>.65f?1:turn.y<-.65f?-1:0):0;
    int liftStep=liftDirection!=liftStick_?liftDirection:0;
    liftStick_=liftDirection;
    if(liftControl)turn.y=0.f;
    if(building_&&!aboard&&!toolOwnsStick&&input.focused&&!liftStep)
        liftStep=int(input.Pressed(controls.heightUp,0))-int(input.Pressed(controls.heightDown,0));
    input.crossingCount=0;
    if(solarSystem_){
        const bool test=tubeEnabled_&&raw&&buildingGravity_&&!aboard&&!boardShuttle&&!toolOwnsStick&&
            !recenter&&!anchorPending_&&!initialPosePending_&&trackingContinuous_&&input.focused&&
            building_&&building_->VrBodyReference().has_value();
        const auto before=test?*building_->VrBodyReference():XMFLOAT3{};
        SolarFrame(input,raw,trackingToWorld,turn,recenter,boardShuttle,liftStep);
        if(test&&building_->VrBodyReference()&&OrganicCrossed(before,*building_->VrBodyReference(),tubePortal_,tubePortalYaw_))
            EnterTube(input,*raw,*building_->VrBodyReference(),trackingToWorld);
        return false;
    }
    if(recenter){
        if(raw&&anchored_&&!anchorPending_&&!initialPosePending_)
            lastHead_=TransformPoint(raw->p,XMLoadFloat4x4(&trackingToWorld));
        anchorPending_=true;
    }
    if(raw){
        const bool reanchor=anchorPending_||!anchored_;
        const bool continuous=input.focused&&trackingContinuous_&&hasLastHead_&&!reanchor;
        if(reanchor){
            if(initialPosePending_&&building_)building_->ResetVrBody();
            Anchor(*raw,stage,trackingToWorld);
        }

        const auto transform=XMLoadFloat4x4(&trackingToWorld);
        const auto travel=Locomotion(input,*raw,transform,turn);
        const float units=spectacleEnabled_?spectacle_.UnitsPerMeter():1.f;
        const auto shift=Scale(travel.meters,units);
        if(travel.yaw!=0.f||Dot(travel.meters,travel.meters)>0.f){
            const auto head=TransformPoint(raw->p,transform);
            XMStoreFloat4x4(&trackingToWorld,transform*XMMatrixTranslation(-head.x,0,-head.z)*
                XMMatrixRotationY(travel.yaw)*XMMatrixTranslation(head.x+shift.x,shift.y,head.z+shift.z));
        }
        input.head=FromMatrix(Matrix(*raw)*XMLoadFloat4x4(&trackingToWorld));
        if(spectacleEnabled_&&continuous){
            const auto deltaMeters=Scale(Sub(input.head.p,lastHead_),1.f/spectacle_.UnitsPerMeter());
            const auto position=spectacle_.Move(lastHead_,deltaMeters,input);
            if(input.crossingCount!=0u){
                ReanchorTracking(trackingToWorld,*raw,position,spectacle_.UnitsPerMeter());
                input.head.p=position;
                ++trackingRevision_;
            }
        }
        if(building_){
            const auto now=input.targetDisplayTime;
            const double dt=buildingTime_?double(now-buildingTime_)*1.e-9:0.;
            buildingTime_=now;
            if(!spectacle_.Inside()||input.crossingCount)building_->ResetVrBody();
            if(continuous&&liftStep&&spectacle_.Inside())building_->RequestVrLift(input.head.p,liftStep);
            if(spectacle_.Inside()&&!input.crossingCount&&(continuous||!building_->VrBodyReference())){
                const auto corrected=building_->MoveVrBody(input.head.p,shift,continuous?dt:0.,buildingGravity_,
                    XMMatrixRotationY(travel.yaw));
                const auto correction=Sub(corrected,input.head.p);
                XMStoreFloat4x4(&trackingToWorld,XMLoadFloat4x4(&trackingToWorld)*
                    XMMatrixTranslation(correction.x,correction.y,correction.z));
                input.head.p=corrected;
            }
        }
        lastHead_=input.head.p;
        hasLastHead_=true;
    }else{
        locomotionTime_=0;
        locomotionFocused_=false;
    }
    trackingContinuous_=raw&&input.focused;
    if(spectacleEnabled_){
        input.insideSphere=spectacle_.Sphere();
        input.sceneUnitsPerMeter=spectacle_.UnitsPerMeter();
        input.farClipMeters=spectacle_.Inside()?SpectacleInteriorFarMeters:FarZ;
    }
    input.trackingRevision=trackingRevision_;
    return false;
}
void StandardVrInput::Event(TrackingEvent event){
    if(vehicles_)vehicles_->TrackingChanged(event);
    if(climbing_.Active()&&event!=TrackingEvent::ReferenceSpaceRebased)climbing_.TrackingChanged(event==TrackingEvent::ReferenceSpaceChanged);
    if(event==TrackingEvent::ReferenceSpaceRebased){++trackingRevision_;return;}
    trackingContinuous_=false;
    if(event==TrackingEvent::SessionStopped){locomotionTime_=0;locomotionFocused_=false;nextStanceStep_=0;}
    else anchorPending_=true;
}
TrackingMapping StandardVrInput::Mapping(){return {this,[](void* context,FrameInput& input,const Pose* raw,bool stage,XMFLOAT4X4& transform){return static_cast<StandardVrInput*>(context)->Frame(input,raw,stage,transform);},[](void* context,TrackingEvent event){static_cast<StandardVrInput*>(context)->Event(event);},[](void* context,XMFLOAT3& center,float radius){return static_cast<StandardVrInput*>(context)->climbing_.LateCamera(center,radius);}};}
bool StandardVrInput::LoadConfiguration(const std::wstring& path,const std::filesystem::path& user){
    auto read=[](const std::filesystem::path& file,LocomotionSettings& settings){
        bool valid=true;
        ReadLocalProfile(file,[&](std::string_view key,std::string_view value){
            if(!key.starts_with("oasis."))return;
            key.remove_prefix(6);
            if(key=="locomotion_reference"){
                if(value=="head")settings.reference=LocomotionSettings::Reference::Head;
                else if(value=="left_hand")settings.reference=LocomotionSettings::Reference::LeftHand;
                else if(value=="right_hand")settings.reference=LocomotionSettings::Reference::RightHand;
                else if(value=="world")settings.reference=LocomotionSettings::Reference::World;
                else valid=false;
                return;
            }
            const std::string text(value);
            char* tail=nullptr;
            const float number=std::strtof(text.c_str(),&tail);
            if(text.empty()||*tail||!std::isfinite(number)){valid=false;return;}
            if(key=="speed"&&number>=0&&number<=10)settings.speed=number;
            else if(key=="yaw_speed"&&number>=0&&number<=10)settings.yawSpeed=number;
            else if(key=="height_speed"&&number>=0&&number<=5)settings.heightSpeed=number;
            else if(key=="height_min")settings.heightMin=number;
            else if(key=="height_max")settings.heightMax=number;
            else valid=false;
        });
        return valid&&settings.heightMin<=settings.heightMax;
    };
    LocomotionSettings factory;
    if(!read(std::filesystem::path(path),factory))Fail("input.ini: invalid factory locomotion");
    locomotion_=factory;
    if(user.empty())return true;
    auto next=factory;
    if(!read(user,next))return false;
    locomotion_=next;
    return true;
}
}
