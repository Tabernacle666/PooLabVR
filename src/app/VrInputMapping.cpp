#include "VrInputMapping.h"
#include "LocalProfile.h"
#include "vehicle/VulkanBike.h"
#include "shuttle/VulkanShuttle.h"
#include <cstdlib>
namespace OASIS {
namespace { VrInputActions standardVrActions; constexpr float Postures[]{0.f,-.72f,-1.20f}; }
const VrInputActions& StandardVrActions() noexcept{return standardVrActions;}
void DeclareStandardVrInputActions(InputSystem& input){VrInputActions a;a.navigationSet=input.RegisterActionSet("navigation","Navigation");a.interactionSet=input.RegisterActionSet("interaction","Interaction");a.trackingSet=input.RegisterActionSet("tracking","Tracking");a.move=input.RegisterAction(a.navigationSet,"navigation.move","Move",InputActionType::Vector2);a.turn=input.RegisterAction(a.navigationSet,"navigation.turn","Turn",InputActionType::Vector2);a.recenter=input.RegisterAction(a.navigationSet,"navigation.recenter","Recenter",InputActionType::Boolean);a.heightUp=input.RegisterAction(a.navigationSet,"navigation.height_up","Height up",InputActionType::Boolean);a.heightDown=input.RegisterAction(a.navigationSet,"navigation.height_down","Height down",InputActionType::Boolean);a.quit=input.RegisterAction(a.interactionSet,"interaction.quit","Quit",InputActionType::Boolean);a.handPose=input.RegisterAction(a.trackingSet,"tracking.hand_pose","Hand pose",InputActionType::Pose);
    a.gravity=input.RegisterAction(a.navigationSet,"navigation.gravity","Posture",InputActionType::Boolean);
    a.noclip=input.RegisterAction(a.navigationSet,"navigation.noclip","Free flight",InputActionType::Boolean);
    a.run=input.RegisterAction(a.navigationSet,"navigation.run","Run",InputActionType::Boolean);
    a.capture=input.RegisterAction(a.interactionSet,"interaction.capture","Screenshot",InputActionType::Boolean);
    a.grab=input.RegisterAction(a.interactionSet,"interaction.grab","Grab tree",InputActionType::Float);
    a.toolPage=input.RegisterAction(a.interactionSet,"interaction.tool_page","Tool page",InputActionType::Boolean);
    a.toolChange=input.RegisterAction(a.interactionSet,"interaction.tool_change","Toggle presence",InputActionType::Boolean);
    a.vehicleClutch=input.RegisterAction(a.interactionSet,"interaction.vehicle_clutch","Clutch",InputActionType::Float);
    a.vehicleBrake=input.RegisterAction(a.interactionSet,"interaction.vehicle_brake","Front brake",InputActionType::Float);
    a.vehicleRearBrake=input.RegisterAction(a.interactionSet,"interaction.vehicle_rear","Rear brake",InputActionType::Boolean);
    a.vehicleExit=input.RegisterAction(a.interactionSet,"interaction.vehicle_exit","Leave vehicle",InputActionType::Boolean);
    a.shuttle=a.vehicleExit;
    const auto flight=input.RegisterActionSet("shuttle","Shuttle");
    a.shuttleOptions=input.RegisterAction(flight,"shuttle.options","Shuttle options",InputActionType::Vector2);
    a.shuttleOptionsPage=input.RegisterAction(flight,"shuttle.options_page","Shuttle option page",InputActionType::Boolean);
    a.shuttleSystems=input.RegisterAction(flight,"shuttle.systems","Shuttle systems",InputActionType::Vector2);
    a.shuttleCalibrate=input.RegisterAction(flight,"shuttle.calibrate","Shuttle calibrate",InputActionType::Boolean);
    a.shuttleBrake=input.RegisterAction(flight,"shuttle.brake","Shuttle brake",InputActionType::Float);
    a.shuttleMixReset=input.RegisterAction(a.interactionSet,"interaction.shuttle_mix_reset","Reset shuttle option",InputActionType::Boolean);
    standardVrActions=a;}

bool StandardVrInput::Frame(FrameInput& input,const Pose* raw,bool stage,XMFLOAT4X4& tracking){
    const auto& a=StandardVrActions();
    hapticGrips_=0;
    input.farClipMeters=FarZ;
    input.trackingRevision=revision_;
    climbing_.BeginCameraFrame();
    if(!raw||!input.focused){
        if(shuttle_)shuttle_->LostTracking();
        climbing_.TrackingChanged(false);
        if(climbing_.Active())climbing_.ProtectLastCamera();
        focused_=false;previousTime_=0;return false;
    }
    const bool menu=input.Pressed(a.quit);
    if(menu&&menuTime_&&input.targetDisplayTime-menuTime_<450000000ll)return true;
    auto turn=input.Vector(a.turn);
    const auto previous=presence_.Presence();
    auto occupied=[&]() -> VulkanBike* {
        for(auto* vehicle:vehicles_)if(vehicle&&vehicle->Occupied())return vehicle;
        return nullptr;
    };
    auto* const rider=occupied();
    const bool riding=rider!=nullptr;
    const bool flying=shuttle_&&shuttle_->Occupied();
    const bool toolPressed=flying?input.Pressed(a.gravity,0u):input.Pressed(riding?a.noclip:a.toolPage,1u);
    presence_.Update(toolPressed,turn.y,turn.x,input.Pressed(a.toolChange,1u));
    if(presence_.Open())turn.x=0.f;
    const bool curved=presence_.Presence().Has(SceneSet::Curvature);
    const bool curveChanged=curved!=previous.Has(SceneSet::Curvature);
    if(menu)menuTime_=input.targetDisplayTime;
    if(menu){
        if(rider)rider->LeaveSeat();
        if(shuttle_)shuttle_->Release();
        lastHead_=Campus::SpawnHead;
        lastHead_.y+=Campus::GroundY(lastHead_.x,lastHead_.z,curved);
        anchorPending_=true;posture_=0;freeFlight_=false;heightOffset_=0.f;
        climbing_.ReleaseForRespawn();
    }
    if(curveChanged){
        // The supporting tree can move vertically when the datum changes.
        // Hold the camera in place instead of pulling it along with a grip.
        if(climbing_.Active()){
            freeFlight_=true;
            climbing_.ReleaseForRespawn();
        }else climbing_.ClearPreview();
        climbing_.SetCurvature(curved);
    }
    const bool recenter=input.Pressed(a.recenter);
    if(recenter&&!climbing_.Active())anchorPending_=true;
    const auto rawForward=TransformDirection({0,0,1},Matrix(*raw));
    if(anchorPending_||!anchored_){
        const float yaw=std::atan2(rawForward.x,rawForward.z);
        const auto target=lastHead_;
        XMStoreFloat4x4(&tracking,XMMatrixTranslation(-raw->p.x,-raw->p.y,-raw->p.z)*XMMatrixRotationY(-yaw)*XMMatrixTranslation(target.x,target.y,target.z));
        anchorPending_=false;anchored_=true;++revision_;previousTime_=0;
    }
    const double elapsed=previousTime_?double(input.targetDisplayTime-previousTime_)*1e-9:0.;
    const float dt=focused_&&elapsed>0.&&elapsed<=.25?float(elapsed):0.f;
    previousTime_=input.targetDisplayTime;focused_=true;
    const auto transform=XMLoadFloat4x4(&tracking);
    const auto head=TransformPoint(raw->p,transform);
    input.head=FromMatrix(Matrix(*raw)*transform);
    if(!menu&&!climbing_.Active()){
        if(shuttle_&&shuttle_->Frame(input,*raw,tracking,presence_.Presence().Has(SceneSet::Shuttle),
            curved,!riding&&!presence_.Open(),presence_.Open())){
            input.head=FromMatrix(Matrix(*raw)*XMLoadFloat4x4(&tracking));
            lastHead_=input.head.p;
            if(flying!=shuttle_->Occupied()||input.Pressed(a.shuttleCalibrate))++revision_;
            input.trackingRevision=revision_;
            return false;
        }
        constexpr SceneSet sets[]{SceneSet::Bike,SceneSet::BigRed};
        VulkanBike* controlling=nullptr;
        for(size_t i=0;i<vehicles_.size();++i){
            auto* vehicle=vehicles_[i];
            if(!vehicle)continue;
            const bool allowBoard=!rider&&!controlling;
            const bool owns=vehicle->Frame(input,*raw,tracking,presence_.Presence().Has(sets[i]),
                curved,presence_.Open(),dt,allowBoard);
            if(owns)controlling=vehicle;
        }
        if(controlling){
            input.head=FromMatrix(Matrix(*raw)*XMLoadFloat4x4(&tracking));
            lastHead_=input.head.p;
            if(rider!=occupied()||recenter)++revision_;
            input.trackingRevision=revision_;
            hapticGrips_=controlling->Haptic();
            return false;
        }
    }
    if(input.Pressed(a.noclip,1u)){
        freeFlight_=!freeFlight_;posture_=0;
        climbing_.ReleaseForRespawn();
    }
    if(!freeFlight_&&input.Pressed(a.gravity,0u))posture_=(posture_+1u)%3u;
    const bool forestWasOn=previous.Has(SceneSet::Forest);
    const bool forestOn=presence_.Presence().Has(SceneSet::Forest);
    if(forestWasOn&&!forestOn){
        // Preserve the comparison point if the user switches while suspended.
        if(climbing_.Active())freeFlight_=true;
        climbing_.ReleaseForRespawn();
    }
    const bool wasClimbing=climbing_.Active();
    const auto oldGrips=climbing_.GripMask();
    const auto climb=forestOn?climbing_.Step(input,*raw,a.grab,a.handPose,transform,!freeFlight_&&!menu&&!recenter&&!curveChanged,turn,locomotion_.yawSpeed,tracking):
        TreeClimbing::Result::None;
    hapticGrips_=climbing_.GripMask()&~oldGrips;
    if(climb!=TreeClimbing::Result::None){
        if(!wasClimbing||climb==TreeClimbing::Result::Landed)++revision_;
        if(climb==TreeClimbing::Result::Landed){posture_=2u;heightOffset_=0.f;}
        climbing_.ProtectCamera(*raw,tracking);
        input.head=FromMatrix(Matrix(*raw)*XMLoadFloat4x4(&tracking));
        lastHead_=input.head.p;input.trackingRevision=revision_;
        return false;
    }
    auto reference=Matrix(*raw)*transform;
    if(locomotion_.reference==LocomotionSettings::Reference::World)reference=XMMatrixIdentity();
    else if(locomotion_.reference!=LocomotionSettings::Reference::Head){
        const auto hand=locomotion_.reference==LocomotionSettings::Reference::LeftHand?0u:1u;
        const auto& p=input.PoseState(a.handPose,hand);
        if(p.tracked)reference=Matrix(p.pose)*transform;
    }
    auto forward=TransformDirection({0,0,1},reference);
    auto right=TransformDirection({1,0,0},reference);
    if(!freeFlight_){forward.y=0.f;if(Length(forward)<.001f)forward={0,0,1};forward=Unit(forward);right={forward.z,0,-forward.x};}
    const auto move=input.Vector(a.move);
    const bool running=input.Down(a.run,0)||input.Down(a.run,1);
    const float speed=running?locomotion_.runSpeed:locomotion_.speed;
    auto shift=Scale(Add(Scale(right,move.x),Scale(forward,move.y)),speed*dt);
    constexpr float edge=Campus::TerritoryHalf-.1f;
    shift.x=std::clamp(head.x+shift.x,-edge,edge)-head.x;
    shift.z=std::clamp(head.z+shift.z,-edge,edge)-head.z;
    const int height=int(input.Down(a.heightUp,0))-int(input.Down(a.heightDown,0));
    if(freeFlight_)shift.y+=(height+(presence_.Open()?0.f:turn.y))*locomotion_.heightSpeed*dt;
    else{
        heightOffset_=std::clamp(heightOffset_+height*locomotion_.heightSpeed*dt,locomotion_.heightMin,locomotion_.heightMax);
        const float target=std::max(.15f,1.72f+Postures[posture_]+heightOffset_);
        // Keep room-scale head motion; only adjust the rig when posture/height changes.
        const float ground=Campus::GroundY(head.x+shift.x,head.z+shift.z,curved);
        shift.y=ground-Campus::GroundY(head.x,head.z,curved);
        if(height||input.Pressed(a.gravity,0u)||input.Pressed(a.noclip,1u))shift.y=ground+target-head.y;
        shift.y=std::max(shift.y,ground+.12f-head.y);
    }
    XMStoreFloat4x4(&tracking,transform*XMMatrixTranslation(-head.x,-head.y,-head.z)*
        XMMatrixRotationY(turn.x*locomotion_.yawSpeed*dt)*XMMatrixTranslation(head.x+shift.x,head.y+shift.y,head.z+shift.z));
    input.head=FromMatrix(Matrix(*raw)*XMLoadFloat4x4(&tracking));
    lastHead_=input.head.p;input.trackingRevision=revision_;
    (void)stage;
    return false;
}
void StandardVrInput::Event(TrackingEvent event){
    focused_=false;previousTime_=0;
    for(auto* vehicle:vehicles_)if(vehicle)vehicle->TrackingChanged(event);
    if(shuttle_)shuttle_->LostTracking();
    climbing_.TrackingChanged(event==TrackingEvent::ReferenceSpaceChanged);
    if(event==TrackingEvent::ReferenceSpaceRebased)++revision_;
    else if(event==TrackingEvent::ReferenceSpaceChanged)anchorPending_=true;
}
TrackingMapping StandardVrInput::Mapping(){return {this,
    [](void* p,FrameInput& f,const Pose* raw,bool stage,XMFLOAT4X4& m){return static_cast<StandardVrInput*>(p)->Frame(f,raw,stage,m);},
    [](void* p,TrackingEvent e){static_cast<StandardVrInput*>(p)->Event(e);},
    [](void* p,XMFLOAT3& center,float radius){return static_cast<StandardVrInput*>(p)->climbing_.LateCamera(center,radius);}};}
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
            else if(key=="run_speed"&&number>=0&&number<=100)settings.runSpeed=number;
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
