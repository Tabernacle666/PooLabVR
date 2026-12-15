#include "ShuttlePilot.h"
#include "WeatherField.h"
#include "OasisMetric.h"
#include "VrInputMapping.h"
#include "LocalProfile.h"
#include "MaterialProfiles.h"
#include "shuttle/ShuttleLayout.h"

#include <cstdio>
#include <charconv>
#include <fstream>
#include <string_view>
#include <utility>
#include <iomanip>
#include <limits>

namespace OASIS {
void DiagnosticLine(const char*) noexcept;
namespace {
using Vaisseaux::Vec3;
using Vaisseaux::Cross;

constexpr int64_t ReadyTime=2'000'000'000;
constexpr float Degrees=XM_PI/180.f;
constexpr float Mass=Vaisseaux::Lunaire::DryKg+Vaisseaux::Lunaire::FuelCapacityKg;
constexpr Vec3 Inertia{1900.,3300.,3600.};
constexpr float UprightTolerance=27.f*Degrees;
constexpr float StickEngage=.68f, StickRelease=.24f;
constexpr float SeatStepMetres=.025f;
constexpr float SeatReference=8.f;
XMFLOAT3 SeatEye(float position) noexcept {
    auto eye=ShuttleLayout::Eye;
    eye.y+=(position-SeatReference)*SeatStepMetres;
    return eye;
}
// The cabin's +X is forward; OpenXR's application pose +Z is forward.
// Only the heading is calibrated, never the user's physical pitch/roll.
XMMATRIX CockpitAnchor(const Pose& head,float seatPosition) noexcept {
    const auto direction=TransformDirection({0.f,0.f,1.f},Matrix(head));
    const auto right=TransformDirection({1.f,0.f,0.f},Matrix(head));
    const float yaw=std::hypot(direction.x,direction.z)>.001f?
        std::atan2(direction.x,direction.z):std::atan2(-right.z,right.x);
    const auto rotation=XMMatrixRotationY(yaw-XM_PIDIV2);
    const auto origin=Sub(head.p,TransformDirection(SeatEye(seatPosition),rotation));
    return rotation*XMMatrixTranslation(origin.x,origin.y,origin.z);
}
constexpr int FanRpmStep=50;

// The right-handed propulsion frame is X forward, Y left, Z up.
// The imported hull uses X forward, Y up, Z left.
XMFLOAT3 ModelDirection(Vec3 v) {return {float(v.x),float(v.z),float(v.y)};}
XMFLOAT3 CrossDirection(XMFLOAT3 a,XMFLOAT3 b) {
    XMFLOAT3 result;
    XMStoreFloat3(&result,XMVector3Cross(XMLoadFloat3(&a),XMLoadFloat3(&b)));
    return result;
}

double Shape(double radians,double travel,int percent) {
    const double axis=std::clamp(radians/travel,-1.,1.);
    const double dead=double(percent)*.01;
    return std::copysign(std::pow(std::max(0.,(std::abs(axis)-dead)/(1.-dead)),1.35),axis);
}

bool ValidShuttleRoot(FXMMATRIX root) noexcept {
    if(XMMatrixIsNaN(root)||XMMatrixIsInfinite(root))return false;
    const float determinant=XMVectorGetX(XMMatrixDeterminant(root));
    return std::isfinite(determinant)&&std::abs(determinant)>1.e-8f;
}

XMMATRIX RotationOnly(FXMMATRIX matrix) {
    auto result=matrix;
    result.r[3]=XMVectorSet(0,0,0,1);
    return result;
}

const auto Centre=Vaisseaux::CentreOfMass(Vaisseaux::Lunaire::DryKg,Vaisseaux::Lunaire::DryCentreMetres,
                                         Vaisseaux::Lunaire::FuelCapacityKg,Vaisseaux::Lunaire::FuelCentreMetres);
}

std::array<ShuttlePilot::PersistentSetting,28> ShuttlePilot::PersistentSettings() noexcept {
    return {{{"angle_g",offset_[0],-40,40},{"angle_d",offset_[1],-40,40},{"zone_neutre",deadZone_,0,45},
             {"couleur",theme_,0,int(Vaisseaux::Lunaire::Themes.size())-1},
             {"reacteurs",reactorLimit_,0,125},{"helices_rpm",fanRpmSteps_,12,120},
             {"helices_montee",fanRiseTenths_,1,50},{"assise",seat_,0,10},
             {"reacteurs_volume_min",mix_[0],0,100},{"reacteurs_volume_max",mix_[1],0,100},
             {"helices_volume_min",mix_[2],0,100},{"helices_volume_max",mix_[3],0,100},
             {"impacts_volume",mix_[4],0,100},{"ignition_volume",mix_[5],0,100},
             {"poussiere_densite",mix_[6],0,100},{"exterieur_volume",mix_[7],0,100},
             {"flammes_visuelles",flameVisual_,30,70},{"habitacle_nuit",nightTrim_,0,100},{"phares_nuit",nightHeadlights_,0,100},{"air_impurity_pct",airImpurity_,0,100},
             {"beam_softness_pct",beamSoftness_,5,80},{"beam_scatter_pct",beamScatterGain_,0,300},{"beam_samples",beamSamples_,4,24},
             {"highbeam_range",highBeamRange_,120,400},{"highbeam_intensity",highBeamIntensity_,0,100},{"highbeam_elevation",highBeamElevation_,0,20},
             {"cruise_volume",cruiseVolume_,0,100},{"condensation_rate",condensationRate_,1,12}}};
}

void ShuttlePilot::ApplyPropulsionSettings() {
    auto& curve=propulsion_.reactor.curve;
    curve=Vaisseaux::Lunaire::Propulsion.reactor.curve;
    for(auto& point:curve){
        point.forceN*=.01*reactorLimit_;
        point.inputW*=.01*reactorLimit_;
    }
    propulsion_.fan.maxRpm=fanRpmSteps_*FanRpmStep;
    propulsion_.fan.spinUpSeconds=fanRiseTenths_*.1;
}

void ShuttlePilot::LoadSettings(const std::filesystem::path& path) {
    settingsPath_=path;
    if(path.empty())return;
    std::error_code fileError;
    settingsDirty_=!std::filesystem::exists(path,fileError)&&!fileError;
    const auto settings=PersistentSettings();
    for(size_t i=0;i<settings.size();++i)factorySettings_[i]=settings[i].value;
    for(const bool factory:{true,false})ReadLocalProfile(path,[&](std::string_view key,std::string_view text){
        if(factory!=key.starts_with("factory."))return;
        if(factory)key.remove_prefix(8);
        if(!factory&&key=="vaisseau"){
            int selected{};
            if(ProfileInt(text,selected))craft_=std::clamp(selected,1,2);
            return;
        }
        if(!factory&&(key=="lightbeam_focus_m"||key=="lightbeam_width_deg"||key=="roadbeam_width_deg"||key=="roadbeam_intensity_pct"||key=="roadbeam_elevation_deg")){
            float v{};const auto result=std::from_chars(text.data(),text.data()+text.size(),v);
            if(result.ec==std::errc{}&&result.ptr==text.data()+text.size()&&std::isfinite(v)){
                if(key=="roadbeam_intensity_pct")roadIntensity_=std::clamp(v,0.f,100.f);
                if(key=="roadbeam_elevation_deg")roadElevation_=std::clamp(v,-45.f,45.f);
                if(v<=0.f)return;
                if(key=="lightbeam_focus_m"&&std::isfinite(v*2.f))beamFocus_=v;
                if(key=="lightbeam_width_deg"&&v<180.f)beamWidth_=v;
                if(key=="roadbeam_width_deg"&&v>=1.f&&v<=150.f)roadWidth_=v;
            }
            return;
        }
        int value{};
        if(!ProfileInt(text,value))return;
        for(size_t i=0;i<settings.size();++i){
            const auto& option=settings[i];
            if(key!=option.key)continue;
            option.value=std::clamp(value,option.min,option.max);
            if(factory)factorySettings_[i]=option.value;
            break;
        }
    });
    factorySettings_[8]=std::min(factorySettings_[8],factorySettings_[9]);
    factorySettings_[10]=std::min(factorySettings_[10],factorySettings_[11]);
    mix_[0]=std::min(mix_[0],mix_[1]);
    mix_[2]=std::min(mix_[2],mix_[3]);
    factoryReady_=true;
    profiles_.Load(path.parent_path());
    ApplyPropulsionSettings();
}

bool ShuttlePilot::SaveSettings() {
    const bool saved=profiles_.Save();
    if(settingsDirty_&&!settingsPath_.empty()&&WriteLocalProfile(settingsPath_,[&](std::ostream& out){
        const auto options=PersistentSettings();
        for(size_t i=0;i<options.size();++i){
            const auto& option=options[i];
            out<<option.key<<'='<<option.value<<'\n';
            if(factoryReady_)out<<"factory."<<option.key<<'='<<factorySettings_[i]<<'\n';
        }
        out<<"vaisseau="<<craft_<<'\n';
        out<<std::setprecision(std::numeric_limits<float>::max_digits10)
           <<"lightbeam_focus_m="<<beamFocus_<<'\n'<<"lightbeam_width_deg="<<beamWidth_<<'\n'
           <<"roadbeam_width_deg="<<roadWidth_<<'\n'
           <<"roadbeam_intensity_pct="<<roadIntensity_<<'\n'<<"roadbeam_elevation_deg="<<roadElevation_<<'\n';
    }))settingsDirty_=false;
    return saved&&(!settingsDirty_||settingsPath_.empty());
}

void ShuttlePilot::OverwriteFactory(){
    const auto options=PersistentSettings();
    for(size_t i=0;i<options.size();++i)factorySettings_[i]=options[i].value;
    factoryReady_=settingsDirty_=true;
    profiles_.OverwriteFactory();
    if(materialProfiles_)materialProfiles_->OverwriteFactory();
}

void ShuttlePilot::Board(const Pose& head) {
    seatPosition_=float(seat_);
    XMStoreFloat4x4(&modelToTracking_,CockpitAnchor(head,seatPosition_));
    cockpitCalibrationPending_=false;neutralPending_={};
    occupied_=true;CancelBeam();beamValid_=false;cruiseLevel_=cruiseBoost_=false;cruiseStableSeconds_=0.;optionPage_=OptionPage::Travel;
    map_.periodSeconds=Vaisseaux::Lunaire::MapPeriodSeconds;
    exitArmed_=false;
    exitHeldSince_=0;
    velocity_={};localVelocity_={};angularVelocity_={};pitchDegrees_=0.f;
    devices_={};loads_={};
    brake_={};
    stickLatched_=mixStickLatched_=true;
    avionics_=false;
    wake_.Clear();ClearCondensation();freeAttitude_=false;
    dustTravel_=0.f;
    rotorDirection_={};
    rotorReversals_=0u;
    ResetNeutral();
}

void ShuttlePilot::Leave() {
    cockpitCalibrationPending_=false;neutralPending_={};
    occupied_=avionics_=false;CancelBeam();beamValid_=false;cruiseLevel_=cruiseBoost_=false;cruiseStableSeconds_=0.;
    wake_.Clear();ClearCondensation();freeAttitude_=false;
    dustTravel_=0.f;
    rotorDirection_={};
    rotorReversals_=0u;
    power_=Power::Off;
    hasAlignedSince_=false;
    exitHeldSince_=0;
    demand_={};
    brake_={};
    velocity_={};localVelocity_={};angularVelocity_={};pitchDegrees_=0.f;
    devices_={};
    loads_={};
    ignition_=false;
}

void ShuttlePilot::ResetNeutral(bool requireUpright) {
    requireUpright_=requireUpright;
    power_=Power::Aligning;
    hasAlignedSince_=false;
    heldFraction_=0.f;
    aligned_={};
    demand_={};
}

void ShuttlePilot::AdjustSettings(const FrameInput& input,const VrInputActions& actions) {
    const auto move=input.Vector(actions.shuttleSystems);
    if(std::abs(move.x)<StickRelease&&std::abs(move.y)<StickRelease)stickLatched_=false;
    if(!stickLatched_&&std::max(std::abs(move.x),std::abs(move.y))>=StickEngage){
        stickLatched_=true;
        if(std::abs(move.y)>std::abs(move.x)){
            constexpr std::array live{Setting::Calibrate,Setting::Seat,Setting::Color,Setting::NightTrim,Setting::NightHeadlights,Setting::AirImpurity};
            const int count=int(live.size());
            const int row=int(std::find(live.begin(),live.end(),setting_)-live.begin());
            setting_=live[(row+(move.y>0.f?count-1:1))%count];
        }else{
            const int step=move.x>0.f?1:-1;
            switch(setting_){
                case Setting::LeftAngle:
                case Setting::RightAngle:{
                    auto& angle=offset_[uint32_t(setting_)];
                    const int next=std::clamp(angle+step,-40,40);
                    if(next!=angle){angle=next;ResetNeutral();}
                    break;
                }
                case Setting::DeadZone:deadZone_=std::clamp(deadZone_+step,0,45);break;
                case Setting::Color:{
                    const int count=int(Vaisseaux::Lunaire::Themes.size());
                    theme_=(theme_+step+count)%count;
                    break;
                }
                case Setting::ReactorLimit:reactorLimit_=std::clamp(reactorLimit_+5*step,0,125);break;
                case Setting::FanRpm:fanRpmSteps_=std::clamp(fanRpmSteps_+step,12,120);break;
                case Setting::FanRise:fanRiseTenths_=std::clamp(fanRiseTenths_+step,1,50);break;
                case Setting::Seat:seat_=std::clamp(seat_+step,0,10);break;
                case Setting::FlameVisual:flameVisual_=std::clamp(flameVisual_+step,30,70);break;
                case Setting::NightTrim:nightTrim_=std::clamp(nightTrim_+5*step,0,100);break;
                case Setting::NightHeadlights:nightHeadlights_=std::clamp(nightHeadlights_+5*step,0,100);break;
                case Setting::AirImpurity:airImpurity_=std::clamp(airImpurity_+step,0,100);break;
                default:break;
            }
            ApplyPropulsionSettings();
            settingsDirty_=true;
            menuChanged_=true;
        }
    }
    if(!input.Pressed(actions.shuttleCalibrate,0u))return;
    if(setting_==Setting::Calibrate){
        // Explicit calibration is a cockpit/controls re-anchor, not an
        // ignition restart. Keep all existing propulsion state and velocity.
        cockpitCalibrationPending_=true;
        const auto& hands=input.State(actions.handPose).pose;
        for(uint32_t hand=0;hand<2;++hand){
            neutralPending_[hand]=!hands[hand].tracked;
            if(hands[hand].tracked)neutral_[hand]=hands[hand].pose;
        }
        demand_={};brake_={};
        menuChanged_=true;
    }else if(factoryReady_){
        const size_t selected=size_t(setting_);
        const size_t index=selected>=size_t(Setting::FlameVisual)?16u+selected-size_t(Setting::FlameVisual):selected>size_t(Setting::Calibrate)?selected-1u:selected;
        auto option=PersistentSettings()[index];
        if(option.value!=factorySettings_[index]){
            option.value=factorySettings_[index];
            if(setting_==Setting::LeftAngle||setting_==Setting::RightAngle)ResetNeutral();
            ApplyPropulsionSettings();
            settingsDirty_=menuChanged_=true;
        }
    }
}

bool ShuttlePilot::Upright(const PoseActionState& hand,uint32_t slot) const {
    if(!hand.tracked)return false;
    // The grip-space Z axis points from the little finger to the thumb.
    const auto up=TransformDirection({0,0,1},Matrix(hand.pose));
    const auto forward=TransformDirection({1,0,0},XMLoadFloat4x4(&modelToTracking_));
    const float angle=float(offset_[slot])*Degrees;
    const auto target=Add({0,std::cos(angle),0},Scale(Unit({forward.x,0,forward.z}),std::sin(angle)));
    return Dot(up,target)>=std::cos(UprightTolerance);
}

Vaisseaux::HandDemand ShuttlePilot::HandAxes(const PoseActionState& hand,uint32_t slot) const {
    if(!hand.tracked)return {};
    const auto neutral=Matrix(neutral_[slot]);
    const auto current=Matrix(hand.pose);
    const auto restUp=TransformDirection({0,0,1},neutral);
    const auto up=TransformDirection({0,0,1},current);
    const auto model=XMLoadFloat4x4(&modelToTracking_);
    const auto headward=TransformDirection({1,0,0},model);
    auto fore=Sub(headward,Scale(restUp,Dot(headward,restUp)));
    if(Length(fore)<.001f)fore=CrossDirection(restUp,TransformDirection({0,0,1},model));
    const auto forward=Unit(fore);
    const auto left=CrossDirection(forward,restUp);
    const double keepUp=std::clamp(double(Dot(up,restUp)),-1.,1.);
    if(keepUp<=0.)return {};

    // Swing the neutral grip to the current shaft direction before measuring twist.
    const auto axis=CrossDirection(restUp,up);
    auto neutralSide=TransformDirection({1,0,0},neutral);
    if(Length(axis)>.00001f)
        neutralSide=TransformDirection(neutralSide,
            XMMatrixRotationAxis(XMLoadFloat3(&axis),float(std::atan2(Length(axis),keepUp))));
    const auto side=TransformDirection({1,0,0},current);
    const double twist=std::atan2(Dot(up,CrossDirection(neutralSide,side)),Dot(neutralSide,side));
    return {Shape(std::atan2(Dot(up,forward),keepUp),24.*Degrees,deadZone_),
            Shape(std::atan2(Dot(up,left),keepUp),24.*Degrees,deadZone_),
            Shape(twist*(slot==0?1.:-1.),30.*Degrees,deadZone_)};
}

void ShuttlePilot::CancelBeam() noexcept {beamAssist_=false;beamNeutral_=beamTime_=0;beamMoved_=false;}
void ShuttlePilot::InitBeam(){
    if(beamValid_||!HasValidWorldPose())return;
    beamTarget_=TransformPoint({beamFocus_,0,0},ModelToWorld());beamValid_=true;
}
void ShuttlePilot::ReadBeam(const FrameInput& input,const VrInputActions& actions){
    InitBeam();const auto now=input.targetDisplayTime;
    const float dt=beamTime_&&now>beamTime_&&now-beamTime_<=250'000'000?float(double(now-beamTime_)*1.e-9):0.f;
    if(!dt){beamNeutral_=0;beamAssist_=false;}beamTime_=now;
    const auto& s=input.State(actions.shuttleOptions);
    const auto stick=input.Vector(actions.shuttleOptions);
    bool manual=false;
    for(const auto& h:demand_.hands)manual|=std::max({std::abs(h.longitudinal),std::abs(h.lateral),std::abs(h.vertical)})>.025;
    const bool bothBrakes=brake_[0]>=.65f&&brake_[1]>=.65f;
    if(!(s.active[0]||s.active[1])||!beamValid_||!Ready()||!SeatReached()){CancelBeam();beamValid_=false;return;}
    const auto root=ModelToWorld();
    if(std::hypot(stick.x,stick.y)>.12f){
        beamAssist_=false;beamNeutral_=0;
        const auto p=beamMoved_?TransformPoint(beamTarget_,XMMatrixInverse(nullptr,root)):XMFLOAT3{beamFocus_,0,0};
        const float az=std::clamp(std::atan2(-p.z,p.x)+stick.x*dt*.9f,-XM_PIDIV4,XM_PIDIV4);
        const float el=std::clamp(std::atan2(p.y,std::hypot(p.x,p.z))+stick.y*dt*.9f,-std::atan(.5f),std::atan(.5f));
        const auto target=TransformPoint(Scale({std::cos(el)*std::cos(az),std::sin(el),-std::cos(el)*std::sin(az)},beamFocus_),root);
        if(std::isfinite(target.x)&&std::isfinite(target.y)&&std::isfinite(target.z)){beamTarget_=target;beamMoved_=true;}
        return;
    }
    // Flight is still SEEK, but with the narrow spot carried forward by
    // the hull. Releasing a completed brake-assisted observation also
    // returns the spot to the forward axis, never to road optics.
    if(manual||(!bothBrakes&&(beamNeutral_||beamAssist_))){
        beamMoved_=beamAssist_=false;beamNeutral_=0;
    }
    if(!beamMoved_)beamTarget_=TransformPoint({beamFocus_,0,0},root);
    if(manual||!bothBrakes||!beamMoved_){beamAssist_=false;beamNeutral_=0;return;}
    if(!beamNeutral_)beamNeutral_=now;
    if(!beamAssist_&&now-beamNeutral_>=250'000'000&&Length(velocity_)<=.25f)beamAssist_=true;
}
void ShuttlePilot::ReadOptions(const FrameInput& input,const VrInputActions& actions) {
    if(!input.focused||!avionics_){mixStickLatched_=true;CancelBeam();return;}
    if(input.Pressed(actions.shuttleOptionsPage)){
        if(optionPage_==OptionPage::Travel)optionPage_=OptionPage::Lightbeam;
        else optionPage_=OptionPage::Travel;
        stickLatched_=true;
        CancelBeam();beamValid_=false;
        if(optionPage_==OptionPage::Lightbeam)InitBeam();
        optionField_=0;mixStickLatched_=true;menuChanged_=true;
        return;
    }
    if(optionPage_==OptionPage::Lightbeam){
        // Left stick owns optics, right stick continues to aim the seeker.
        const auto left=input.Vector(actions.shuttleSystems);
        const float extent=std::max(std::abs(left.x),std::abs(left.y));
        if(extent<StickRelease)stickLatched_=false;
        if(!stickLatched_&&extent>=StickEngage){
            stickLatched_=true;
            const bool focus=std::abs(left.y)>std::abs(left.x);
            const float axis=focus?left.y:left.x;
            auto& value=focus?beamFocus_:beamWidth_;
            const float next=std::clamp(value*(axis>0.f?1.1f:1.f/1.1f),focus?1.f:1.f,focus?1000.f:150.f);
            if(next!=value){
                value=next;
                if(focus&&beamValid_&&HasValidWorldPose()){
                    const auto origin=TransformPoint({0,0,0},ModelToWorld());
                    const auto dir=Unit(Sub(beamTarget_,origin));
                    if(Length(dir)>.5f)beamTarget_=Add(origin,Scale(dir,beamFocus_));
                }
                settingsDirty_=menuChanged_=true;
            }
        }
        ReadBeam(input,actions);return;
    }
    if(Sneaking())return;
    const auto stick=input.Vector(actions.shuttleOptions);
    const float extent=std::max(std::abs(stick.x),std::abs(stick.y));
    if(extent<StickRelease)mixStickLatched_=false;
    const bool step=!mixStickLatched_&&extent>=StickEngage;
    if(step)mixStickLatched_=true;
    const bool travel=optionPage_==OptionPage::Travel;
    const int fields=travel?3:2;
    if(step&&std::abs(stick.y)>std::abs(stick.x)){
        optionField_=(optionField_+(stick.y>0.f?fields-1:1))%fields;
        menuChanged_=true;return;
    }
    const bool reset=input.Pressed(actions.shuttleMixReset,1u);
    if(!step&&!reset)return;
    const float direction=stick.x>0.f?1.f:-1.f;
    if(travel){
        auto& value=optionField_==0?roadWidth_:optionField_==1?roadIntensity_:roadElevation_;
        const float next=optionField_==0?std::clamp(value*(direction>0.f?1.1f:1.f/1.1f),1.f,150.f):
            optionField_==1?std::clamp(value+5.f*direction,0.f,100.f):std::clamp(value+direction,-45.f,45.f);
        value=reset?(optionField_==0?40.f:optionField_==1?50.f:0.f):next;
    }else{
        auto& value=optionField_?beamWidth_:beamFocus_;
        const float next=reset?(optionField_?5.f:15.f):value*(direction>0.f?1.1f:1.f/1.1f);
        if(std::isfinite(next)&&next>0.f&&(optionField_?next<180.f:std::isfinite(next*2.f)))value=next;
    }
    settingsDirty_=menuChanged_=true;
}

namespace {constexpr std::array<unsigned,16> ShipDevSlots{0,1,2,4,5,6,16,19,20,21,22,23,24,25,26,27};constexpr std::array<int,16> ShipDevDefaults{0,0,10,100,77,8,30,10,35,100,12,180,80,6,50,3};}
int ShuttlePilot::ToolValue(unsigned i) const{
    if(i>=31u&&i<47u)return const_cast<ShuttlePilot*>(this)->PersistentSettings()[ShipDevSlots[i-31u]].value;
    if(i<8u)return mix_[i];
    if(i==8u||i==11u)return int(optionCue_);
    if(i==9u||i==10u)return profiles_.Value(false,optionCue_,int(i-9u));
    if(i>=12u&&i<=18u)return profiles_.Value(true,optionCue_,int(i-12u));
    if(i==19u)return int(materialSlot_);
    if(i>=20u&&i<=29u&&materialProfiles_)return materialProfiles_->Value(materialSlot_,i-20u);
    return 0;
}
int ShuttlePilot::ToolFactory(unsigned i) const{
    if(i>=31u&&i<47u)return factoryReady_?factorySettings_[ShipDevSlots[i-31u]]:ShipDevDefaults[i-31u];
    if(i<8u)return factoryReady_?factorySettings_[8u+i]:DefaultMix[i];
    if(i==9u||i==10u)return profiles_.FactoryValue(false,optionCue_,int(i-9u));
    if(i>=12u&&i<=18u)return profiles_.FactoryValue(true,optionCue_,int(i-12u));
    if(i>=20u&&i<=29u&&materialProfiles_)return materialProfiles_->FactoryValue(materialSlot_,i-20u);
    return 0;
}
const char* ShuttlePilot::ToolName(unsigned i) const{
    if(i>=8u&&i<=18u)return FeedbackProfiles::Key(FeedbackCue(optionCue_));
    if(i>=19u&&i<=29u)return MaterialProfiles::Key(materialSlot_);
    return "";
}
void ShuttlePilot::ToolEdit(unsigned i,int steps,bool reset){
    if(i>=31u&&i<47u){
        auto option=PersistentSettings()[ShipDevSlots[i-31u]];
        const int next=std::clamp(reset?ToolFactory(i):option.value+steps*((i==34u||i==40u||i==42u||i==43u||i==45u)?5:1),option.min,option.max);
        if(next!=option.value){option.value=next;ApplyPropulsionSettings();settingsDirty_=true;}
    }else if(i<8u){
        const int lo=i==1u||i==3u?mix_[i-1u]:0;
        const int hi=i==0u||i==2u?mix_[i+1u]:100;
        const int next=std::clamp(reset?ToolFactory(i):mix_[i]+5*steps,lo,hi);
        if(next!=mix_[i]){mix_[i]=next;settingsDirty_=true;}
    }else if(i==8u||i==11u)optionCue_=uint32_t(reset?0:std::clamp(int(optionCue_)+steps,0,int(FeedbackCueCount)-1));
    else if(i==9u||i==10u)profiles_.Edit(false,optionCue_,int(i-9u),steps,reset);
    else if(i>=12u&&i<=18u)profiles_.Edit(true,optionCue_,int(i-12u),steps,reset);
    else if(i==19u)materialSlot_=uint32_t(reset?0:std::clamp(int(materialSlot_)+steps,0,int(MaterialProfiles::SlotCount)-1));
    else if(i>=20u&&i<=29u&&materialProfiles_)materialProfiles_->Edit(materialSlot_,i-20u,steps,reset);
}

void ShuttlePilot::ReadUnified(const FrameInput& input,const Pose* raw,const VrInputActions& actions,bool nearSeat) {
    menuChanged_=false;
    const auto now=input.targetDisplayTime;
    const bool discontinuity=lastSample_&&(now<=lastSample_||now-lastSample_>250'000'000);
    lastSample_=now;
    const auto& hands=input.State(actions.handPose).pose;
    const bool active=input.focused&&raw&&!discontinuity;
    const auto grip=[&](uint32_t hand){return hands[hand].tracked?input.Analog(actions.grab,hand):0.f;};
    const auto event=interaction_.Update(active,nearSeat,grip(0),grip(1),input.Down(actions.shuttle,1u),now);
    demand_={};brake_={};
    if(event==VehicleInteraction::Event::Board){
        // The hull stays parked until SeatReached. Publish that same root
        // before avionics/audio can consume it on the very first grip frame.
        XMStoreFloat4x4(&modelToWorld_,ParkedRoot(std::max(0.,input.solarTime)));
        Board(*raw);
        avionics_=true;
    }else if(event==VehicleInteraction::Event::Cancel){
        Leave();return;
    }else if(event==VehicleInteraction::Event::Leave){
        parkedRoot_=modelToWorld_;
        Leave();return;
    }else if(event==VehicleInteraction::Event::Feature){
        lightMode_=LightMode((unsigned(lightMode_)+1u)%4u);
        if(LightbeamActive()&&(lightMode_==LightMode::Sneaking||lightMode_==LightMode::Off)){
            optionPage_=OptionPage::Travel;
            optionField_=0;
            stickLatched_=mixStickLatched_=true;
            CancelBeam();
            beamValid_=false;
        }
        menuChanged_=true;
    }
    if(!active||!occupied_||!interaction_.Seated())return;
    if(!LightbeamActive()&&!Sneaking())AdjustSettings(input,actions);
    if(interaction_.Running()&&power_!=Power::Running&&hands[0].tracked&&hands[1].tracked){
        for(uint32_t hand=0;hand<2;++hand)neutral_[hand]=hands[hand].pose;
        power_=Power::Running;
        heldFraction_=1.f;
        ignition_=event==VehicleInteraction::Event::Start;
        avionics_=true;
    }
    if(!Ready())return;
    freeAttitude_=grip(0)<.05f&&grip(1)<.05f;
    // Same flight demand and airbrakes as the original pilot. Grip release
    // does not affect power or ownership.
    demand_.powered=hands[0].tracked||hands[1].tracked;
    for(uint32_t hand=0;hand<2;++hand){
        if(neutralPending_[hand]&&hands[hand].tracked){neutral_[hand]=hands[hand].pose;neutralPending_[hand]=false;}
        demand_.hands[hand]=freeAttitude_||cockpitCalibrationPending_?Vaisseaux::HandDemand{}:HandAxes(hands[hand],hand);
        if(hands[hand].tracked){
            const float dead=.01f*float(deadZone_);
            brake_[hand]=std::clamp((input.Analog(actions.shuttleBrake,hand)-dead)/(1.f-dead),0.f,1.f);
        }
    }
}

void ShuttlePilot::ReadInput(const FrameInput& input,const Pose* raw,const VrInputActions& actions,bool nearSeat) {
    if(unifiedMode_){ReadUnified(input,raw,actions,nearSeat);return;}
    menuChanged_=false;
    const int64_t now=input.targetDisplayTime;
    const bool discontinuity=lastSample_&&(now<=lastSample_||now-lastSample_>250'000'000);
    lastSample_=now;
    if(!input.focused||!raw||discontinuity){
        exitHeldSince_=0;
        hasAlignedSince_=false;
        heldFraction_=0.f;
        aligned_={};
        demand_={};
        brake_={};
        return;
    }

    if(!occupied_){
        if(input.Pressed(actions.shuttle,1u))Board(*raw);
        else return;
    }
    if(!input.Down(actions.shuttle,1u)){
        exitArmed_=true;
        exitHeldSince_=0;
    }else if(exitArmed_){
        if(!exitHeldSince_)exitHeldSince_=now;
        if(now-exitHeldSince_>=VehicleInteraction::ExitHoldNs()){Leave();return;}
    }
    if(!LightbeamActive())AdjustSettings(input,actions);
    const auto& hands=input.State(actions.handPose).pose;
    for(uint32_t hand=0;hand<2;++hand)aligned_[hand]=hands[hand].tracked&&(!requireUpright_||Upright(hands[hand],hand));
    demand_={};
    brake_={};
    if(power_==Power::Aligning){
        if(!aligned_[0]||!aligned_[1]){
            hasAlignedSince_=false;heldFraction_=0.f;
            return;
        }
        if(!hasAlignedSince_){
            alignedSince_=now;
            hasAlignedSince_=true;
        }
        heldFraction_=std::clamp(float(double(now-alignedSince_)/ReadyTime),0.f,1.f);
        if(now-alignedSince_<ReadyTime)return;
        for(uint32_t hand=0;hand<2;++hand)neutral_[hand]=hands[hand].pose;
        power_=Power::Running;
        ignition_=true;
        avionics_=true;
    }
    // Poses can drop independently. A lost controller cannot leave a command latched.
    freeAttitude_=false; // legacy session has no grip-based ownership
    demand_.powered=hands[0].tracked||hands[1].tracked;
    for(uint32_t hand=0;hand<2;++hand){
        demand_.hands[hand]=HandAxes(hands[hand],hand);
        if(hands[hand].tracked){
            const float dead=.01f*float(deadZone_);
            brake_[hand]=std::clamp((input.Analog(actions.shuttleBrake,hand)-dead)/(1.f-dead),0.f,1.f);
        }
    }
}

void ShuttlePilot::AllocateBeam(Vaisseaux::FlightDemand& demand,FXMMATRIX rotation,XMFLOAT3 origin,XMFLOAT3 vertical,double density) const{
    if(!beamAssist_||!demand.powered)return;
    const auto inverse=XMMatrixTranspose(rotation);
    const auto p=TransformDirection(Sub(beamTarget_,origin),inverse);
    if(Length(p)<1.e-4f)return;
    const auto up=TransformDirection(vertical,inverse);
    const double yaw=std::atan2(double(p.z),double(p.x));
    const double pitch=std::atan2(double(p.y),std::hypot(double(p.x),double(p.z)));
    const double roll=-std::atan2(double(up.z),double(up.y));
    const Vec3 torque{Inertia.x*(.65*roll-1.8*angularVelocity_.x),Inertia.y*(-.85*pitch-2.*angularVelocity_.y),Inertia.z*(.85*yaw-1.7*angularVelocity_.z)};
    const auto speed=TransformDirection(velocity_,inverse);
    const double fx=-Mass*.6*speed.x,fz=-Mass*.6*speed.y;
    const auto curveForce=[](const Vaisseaux::PowerCurve& curve,double x){
        for(size_t i=1;i<curve.size();++i)if(x<=curve[i].rpmFraction){
            const auto& a=curve[i-1];const auto& b=curve[i];
            return std::lerp(a.forceN,b.forceN,(x-a.rpmFraction)/(b.rpmFraction-a.rpmFraction));
        }return curve.back().forceN;
    };
    const auto invert=[](double force,const auto& evaluate){
        if(force<=0.)return 0.;double lo=0.,hi=1.;
        for(int i=0;i<12;++i){const double mid=(lo+hi)*.5;if(evaluate(mid)<force)lo=mid;else hi=mid;}
        return (lo+hi)*.5;
    };
    demand.independent=true;
    const auto& fan=propulsion_.fan;
    for(size_t i=0;i<Vaisseaux::Lunaire::Mounts.size();++i){
        const auto& m=Vaisseaux::Lunaire::Mounts[i];auto& cmd=demand.devices[i];cmd={};
        if(m.organ==Vaisseaux::Organ::Reactor){
            const double force=.5*fx-torque.z*m.positionMetres.y/(2.*1.32*1.32);
            cmd.longitudinal=m.direction*invert(std::max(0.,force*m.direction),[&](double x){return curveForce(propulsion_.reactor.curve,x);});
        }else{
            const double force=.25*fz+torque.x*m.positionMetres.y/(4.*1.32*1.32)-torque.y*m.positionMetres.x/(4.*.76*.76);
            cmd.vertical=std::copysign(invert(std::abs(force),[&](double x){
                const double rpm=std::lerp(fan.idleRpm,fan.maxRpm,x);
                const double lift=std::sin(x*fan.pitchMaxRad)/std::sin(fan.pitchMaxRad);
                return lift*(curveForce(fan.curve,rpm/fan.maxRpm)*density/fan.referenceDensityKgM3+
                    fan.vacuumGasMaxN*x*(1.-std::min(1.,density/fan.referenceDensityKgM3)));
            }),force);
        }
    }
}
VrTravel ShuttlePilot::Advance(double seconds,SolarPassage& passage,const Pose& previousHead) {
    if(!Active()||seconds<=0.||(unifiedMode_&&!SeatReached()))return {};
    auto model=XMLoadFloat4x4(&modelToTracking_);
    const auto modelRotation=RotationOnly(model);
    const auto inverseModel=XMMatrixTranspose(modelRotation);
    const float seatMovement=std::clamp(float(seat_)-seatPosition_,-float(10.*seconds),float(10.*seconds));
    seatPosition_+=seatMovement;
    const auto eyeShift=TransformDirection({0.f,seatMovement*SeatStepMetres,0.f},modelRotation);
    model.r[3]=XMVectorSubtract(model.r[3],XMLoadFloat3(&eyeShift));
    XMStoreFloat4x4(&modelToTracking_,model);
    // Seat travel is a tracking-rig adjustment, not engine thrust. Apply
    // the matching world-space displacement even before ignition so the
    // camera moves relative to the hull and the parked hull stays fixed.
    const auto seatTravel=TransformDirection(eyeShift,passage.RigRotation());
    if(unifiedMode_&&!Ready())return {seatTravel};
    const auto pivotRaw=TransformPoint(ModelDirection(Centre),model);
    const auto fromPivot=Add(Sub(previousHead.p,pivotRaw),Scale(eyeShift,-1.f));
    auto demand=demand_;
    const float braking=.5f*(brake_[0]+brake_[1]);
    bool verticalNeutral=true;
    for(const auto& hand:demand_.hands)verticalNeutral&=std::abs(hand.vertical)<=.025;
    const float verticalBrake=verticalNeutral?braking:0.f;
    // Either active airbrake returns the four lift fans to an equal fore/aft split.
    // Braking itself remains proportional and independent of the lift distribution.
    demand.liftBalance=std::max(brake_[0],brake_[1])>0.001f?1.:0.;
    const float density=passage.Inside()?1.f:0.f;
    const unsigned steps=unsigned(std::ceil(seconds*120.));
    const double dt=seconds/steps;
    XMFLOAT3 translation=seatTravel;
    for(unsigned i=0;i<steps;++i){
        const auto toFrame=modelRotation*passage.RigRotation();
        const auto forward=TransformDirection({1.f,0.f,0.f},toFrame);
        const auto up=TransformDirection({0.f,1.f,0.f},toFrame);
        // Cruise is speed-owned, never hand-pose-owned. Entry dwell prevents
        // rapid reengagement near 8 m/s; release follows the specified thresholds.
        const bool seek=LightbeamActive();
        const float speedBefore=Length(velocity_);
        cruiseLevel_=!seek&&speedBefore>6.f;
        // Transform the hull offset before adding the double world origin.
        // Never recover that offset by subtracting two rounded world poses.
        const auto hullOffset=Add(TransformDirection(Sub(TransformPoint({0,0,0},model),previousHead.p),
            passage.RigRotation()),translation);
        const auto hull=passage.WorldHead()+WorldPoint{hullOffset.x,hullOffset.y,hullOffset.z};
        const auto radial=flightWeather_?flightBody_.Up(hull):WorldPoint{0,1,0};
        const XMFLOAT3 vertical{float(radial.x),float(radial.y),float(radial.z)};
        const auto localUp=TransformDirection(vertical,XMMatrixTranspose(toFrame));
        const double pitch=std::asin(std::clamp(double(Dot(forward,vertical)),-1.,1.));
        const double roll=-std::atan2(double(localUp.z),double(localUp.y));
        if(seek||speedBefore<8.f)cruiseBoost_=false;
        if(!cruiseBoost_){
            const bool stable=cruiseLevel_&&speedBefore>=8.f&&std::abs(pitch)<8.*Degrees&&
                std::abs(roll)<8.*Degrees&&std::abs(angularVelocity_.x)<.12&&std::abs(angularVelocity_.y)<.12;
            cruiseStableSeconds_=stable?cruiseStableSeconds_+dt:0.;
            if(cruiseStableSeconds_>=.25)cruiseBoost_=true;
        }
        demand.rearThrustMultiplier=cruiseBoost_?4.:1.;
        demand.longitudinalSpeedMps=Dot(velocity_,forward);
        if(beamAssist_&&!freeAttitude_){
            AllocateBeam(demand,toFrame,{float(hull.x),float(hull.y),float(hull.z)},vertical,density);
        }
        const auto wrench=Vaisseaux::StepPropulsion(propulsion_,Vaisseaux::Lunaire::Mounts,
            demand,density,Centre,dt,devices_,loads_);
        const auto acceleration=TransformDirection(ModelDirection(wrench.forceN*(1./Mass)),toFrame);
        if(braking>0.f){
            const auto horizontal=Sub(velocity_,Scale(up,Dot(velocity_,up)));
            const float speed=Length(horizontal);
            if(speed>0.f){
                const float stop=float(braking*std::min(8.f,3.f*speed)*dt);
                velocity_=Sub(velocity_,Scale(horizontal,std::min(1.f,stop/speed)));
            }
        }
        velocity_=Add(velocity_,Scale(acceleration,float(dt)));
        Weather::Vec gustWind{};
        float altitude=0.f,storm=0.f,gust=0.f;
        if(flightWeather_&&density>0.f){
            altitude=float(flightBody_.Altitude(hull));storm=Weather::Storm(altitude);
            const Weather::Vec world{float(hull.x),float(hull.y),float(hull.z)};
            const auto field=Weather::Evaluate(world,world,weatherClock_+i*dt,{42.f,weatherIntensity_,true,false});
            gust=field.gust;gustWind=field.wind*Weather::WindScale(altitude);
            // Aerodynamic response to the shared wind, not an independent oscillator.
            // Preserve the historical flight response below the storm layer.
            if(storm>0.f){
                const XMFLOAT3 wind{gustWind.x,gustWind.y,gustWind.z};
                const auto relative=Sub(wind,velocity_);
                const float coupling=.11f*storm;
                velocity_=Add(velocity_,Scale(relative,float(dt)*coupling));
                // The storm-layer downdraft follows the local vertical.
                const float down=float(dt)*storm*(.25f+1.5f*Weather::Smooth(150.f,160.f,altitude))*(1.f+gust);
                velocity_=Sub(velocity_,Scale(vertical,down));
            }
        }
        // Gentle radial damping, independent of hull pitch. Manual
        // vertical thrust is not opposed; no absolute altitude lock.
        if(verticalBrake>0.f){
            const float climb=Dot(velocity_,vertical);
            const float speed=std::abs(climb);
            const float amount=float(verticalBrake*std::min(2.8f,1.05f*speed)*dt);
            velocity_=Sub(velocity_,Scale(vertical,std::copysign(std::min(speed,amount),climb)));
        }
        if(density>0.f){
            const double drag=cruiseLevel_?.008:.09;
            velocity_=Scale(velocity_,float(1./(1.+drag*Length(velocity_)*dt)));
        }
        // A change from fast TRAVEL to SEEK decelerates continuously rather
        // than snapping the VR camera. Once at 4 m/s no axis can exceed it.
        if(seek){
            const float limit=std::max(4.f,speedBefore-float(6.*dt));
            const float speed=Length(velocity_);
            if(speed>limit)velocity_=Scale(velocity_,limit/speed);
        }
        translation=Add(translation,Scale(velocity_,float(dt)));

        const Vec3 momentum{Inertia.x*angularVelocity_.x,Inertia.y*angularVelocity_.y,Inertia.z*angularVelocity_.z};
        // Trim the fore/aft centre-of-mass offset without removing the commanded lift bias.
        const Vec3 trim{0.,Centre.x*wrench.forceN.z,0.};
        auto torque=wrench.torqueNm-trim-Cross(angularVelocity_,momentum);
        if(freeAttitude_){
            // Shortest tilt correction toward frame-up, independent of yaw.
            // The antipodal case has no unique axis: choose a continuous roll
            // direction from angular momentum, or a deterministic one at rest.
            const double sx=-double(localUp.z),sy=double(localUp.x);
            const double sine=std::hypot(sx,sy);
            const double angle=std::atan2(sine,double(localUp.y));
            double ex=0.,ey=0.;
            if(sine>1.e-5){ex=angle*sx/sine;ey=angle*sy/sine;}
            else if(localUp.y<0.f)ex=std::copysign(double(XM_PI),std::abs(angularVelocity_.x)>.01?angularVelocity_.x:1.);
            torque.x+=Inertia.x*std::clamp(2.2*ex-2.0*angularVelocity_.x,-1.6,1.6);
            torque.y+=Inertia.y*std::clamp(2.2*ey-2.0*angularVelocity_.y,-1.6,1.6);
            torque.z-=Inertia.z*1.2*angularVelocity_.z;
        }else if(cruiseLevel_){
            // Keep at least 75% of manual roll/pitch torque. Assistance
            // contributes bounded leveling acceleration, never changes yaw.
            const double gain=std::clamp((double(speedBefore)-6.)/2.,0.,1.);
            torque.x*=1.-.25*gain;torque.y*=1.-.25*gain;
            torque.x+=Inertia.x*gain*std::clamp(.8*roll-.6*angularVelocity_.x,-.65,.65);
            torque.y+=Inertia.y*gain*std::clamp(.8*pitch-.6*angularVelocity_.y,-.65,.65);
        }
        if(storm>0.f){
            // Wind pressure at a center of pressure above the mass center.
            // The existing attitude controller must oppose this moment.
            const auto windLocal=TransformDirection({gustWind.x,gustWind.y,gustWind.z},XMMatrixTranspose(toFrame));
            torque.x+=Inertia.x*storm*.014*double(windLocal.z);
            torque.y-=Inertia.y*storm*.010*double(windLocal.x);
        }
        angularVelocity_=angularVelocity_*std::exp(-(1.4+8.*(demand.independent?0.:demand.liftBalance))*dt)+
            Vec3{torque.x/Inertia.x,torque.y/Inertia.y,torque.z/Inertia.z}*dt;
        const double rate=std::sqrt(angularVelocity_.x*angularVelocity_.x+
                                    angularVelocity_.y*angularVelocity_.y+angularVelocity_.z*angularVelocity_.z);
        constexpr double MaxRate=1.6;
        if(rate>MaxRate)angularVelocity_=angularVelocity_*(MaxRate/rate);
        if(rate>1.e-8){
            const auto axis=ModelDirection(angularVelocity_*(-1.));
            const auto rotation=XMMatrixRotationAxis(XMLoadFloat3(&axis),float(std::min(rate,MaxRate)*dt));
            passage.RotateRig(fromPivot,inverseModel*rotation*modelRotation);
        }
    }
    for(uint32_t side=0;side<2;++side){
        const auto& rotor=loads_[4u+2u*side];
        if(rotor.rpm<80.||rotor.rotorDirection==0)continue;
        auto& previous=rotorDirection_[side];
        if(previous!=0&&previous!=rotor.rotorDirection)rotorReversals_|=1u<<side;
        previous=rotor.rotorDirection;
    }
    dustTravel_=std::fmod(dustTravel_+float(seconds)*std::min(Length(velocity_),180.f),40.f);
    return {translation};
}

void ShuttlePilot::Crossed(std::span<const MembraneCrossing> crossings) {
    if(!Active())return;
    for(const auto& crossing:crossings){
        const auto body=SolarBodyToCosmos(crossing.sphere,SolarBody(crossing.sphere,crossing.solarTime));
        const auto change=crossing.entering?XMMatrixInverse(nullptr,body):body;
        velocity_=TransformDirection(velocity_,change);
    }
}

bool ShuttlePilot::ApplyCockpitCalibration(SolarPassage& passage,const Pose& previous,const Pose& current){
    if(!cockpitCalibrationPending_||!Active()||!SeatReached())return false;
    // Preserve H = modelToTracking * trackingToFrame exactly. Change the
    // tracking basis instead of translating/rotating the actual airframe.
    const auto hull=XMLoadFloat4x4(&modelToTracking_)*passage.TrackingToFrame(previous);
    const auto anchor=CockpitAnchor(current,float(seat_));
    const auto tracking=XMMatrixInverse(nullptr,anchor)*hull;
    if(!ValidShuttleRoot(hull)||!ValidShuttleRoot(anchor)||!ValidShuttleRoot(tracking))return false;
    XMStoreFloat4x4(&modelToTracking_,anchor);
    seatPosition_=float(seat_);
    passage.SetTrackingToFrame(tracking,current);
    cockpitCalibrationPending_=false;
    // Hand neutral is in raw tracking space, which was not changed here.
    // Retain power, brakes, world velocity, angular velocity and seeker aim.
    const bool powered=demand_.powered;demand_={};demand_.powered=powered;
    return true;
}
void ShuttlePilot::Reanchor(const Pose& previous,const Pose& head) {
    if(!Active())return;
    const auto change=XMMatrixInverse(nullptr,Matrix(previous))*Matrix(head);
    XMStoreFloat4x4(&modelToTracking_,XMLoadFloat4x4(&modelToTracking_)*change);
    if(Ready()){
        for(auto& pose:neutral_)pose=FromMatrix(Matrix(pose)*change);
        demand_={};
    }else{
        hasAlignedSince_=false;
        heldFraction_=0.f;
    }
}

void ShuttlePilot::SetCanopy(std::span<const ShuttleWake::Triangle> canopy){
    if(canopy.data()==canopy_.data()&&canopy.size()==canopy_.size())return;
    canopy_=canopy;canopyArea_.clear();canopyArea_.reserve(canopy.size());
    float total=0.f;
    for(const auto& t:canopy){
        total+=.5f*Length(CrossDirection(Sub(t[1],t[0]),Sub(t[2],t[0])));
        canopyArea_.push_back(total);
    }
    ClearCondensation();
}
float ShuttlePilot::CondensationRandom() noexcept {
    condensationSeed_^=condensationSeed_<<13u;condensationSeed_^=condensationSeed_>>17u;condensationSeed_^=condensationSeed_<<5u;
    return (float(condensationSeed_>>8u)+.5f)*(1.f/16777216.f);
}
void ShuttlePilot::ClearCondensation() noexcept {
    condensation_={};condensationImpact_={};condensationImpactCount_=0;condensationTime_=-1.;rainPhase_=0.f;
    condensationHazard_=0.f;condensationNext_=-std::log(std::max(1.e-6f,CondensationRandom()));
}
void ShuttlePilot::StepCondensation(const FrameInput& input,FXMMATRIX root){
    condensationImpact_={};condensationImpactCount_=0;
    const double elapsed=input.time-condensationTime_;
    if(condensationTime_<0.||elapsed<0.||elapsed>.25){ClearCondensation();condensationTime_=input.time;return;}
    condensationTime_=input.time;
    if(elapsed<=0.)return;
    const float dt=float(elapsed);
    const float units=std::max(.0001f,input.sceneUnitsPerMeter);
    const auto center=TransformPoint({0,0,0},root);
    const float altitude=flightWeather_?float(flightBody_.Altitude({center.x,center.y,center.z})):
        (center.y-SolarSceneCenter(0u,input.solarTime).y)/units;
    const float storm=flightWeather_?Weather::Storm(altitude):0.f;
    const float rain=flightWeather_?Weather::Rain(groundRain_,altitude):0.f;
    if(rainPhase_>=4.f){
        const float before=rainPhase_;
        rainPhase_+=dt*2.5f;
        if(before<5.f&&rainPhase_>=5.f)for(auto& d:condensation_)d.age=d.life;
        if(rainPhase_>=6.f)rainPhase_=0.f;
    }
    const auto down=Unit(TransformDirection({0,-1,0},XMMatrixInverse(nullptr,root)));
    const auto spin=ModelDirection(angularVelocity_);
    for(auto& d:condensation_){
        if(d.age>=d.life)continue;
        d.age+=dt;
        auto flow=Add(Scale(localVelocity_,-.035f),Add(Scale(down,.035f),Scale(CrossDirection(spin,Sub(d.point,ShuttleLayout::Eye)),-.12f)));
        flow=Sub(flow,Scale(d.normal,Dot(flow,d.normal)));
        const float speed=Length(flow);
        if(speed>.38f)flow=Scale(flow,.38f/speed);
        d.point=Add(d.point,Scale(flow,dt));
        d.tail=Add(d.tail,Scale(Sub(d.point,d.tail),1.f-std::exp(-dt*7.f)));
        if(Length(Sub(d.point,d.origin))>.22f)d.age=d.life;
    }
    if(!input.focused||!Ready()||input.insideSphere!=0u||(altitude<=110.f&&rain<=0.f)||canopyArea_.empty()||canopyArea_.back()<=0.f){
        condensationHazard_=0.f;return;
    }
    const float rate=float(condensationRate_)*(altitude>110.f?1.f:rain)+rain*(2.f+16.f*storm);
    condensationHazard_+=rate*dt;
    // Exponential inter-arrival intervals, with a fixed capacity rather than a particle system.
    for(unsigned emitted=0;condensationHazard_>=condensationNext_&&emitted<24u;++emitted){
        condensationHazard_-=condensationNext_;
        condensationNext_=-std::log(std::max(1.e-6f,CondensationRandom()));
        auto slot=std::find_if(condensation_.begin(),condensation_.end(),[](const auto& d){return d.age>=d.life;});
        if(slot==condensation_.end())continue;
        const float sample=CondensationRandom()*canopyArea_.back();
        const auto index=std::min(size_t(std::upper_bound(canopyArea_.begin(),canopyArea_.end(),sample)-canopyArea_.begin()),canopy_.size()-1u);
        const auto& t=canopy_[index];
        const float a=std::sqrt(CondensationRandom()),b=CondensationRandom();
        const auto point=Add(Scale(t[0],1.f-a),Add(Scale(t[1],a*(1.f-b)),Scale(t[2],a*b)));
        const auto normal=Unit(CrossDirection(Sub(t[1],t[0]),Sub(t[2],t[0])));
        const float size=CondensationRandom();
        *slot={point,point,normal,point,0.f,.8f+.75f*CondensationRandom(),(.005f+.009f*size)*(1.f+.25f*storm)};
        condensationImpact_={TransformPoint(point,root),std::clamp(.35f+.55f*size+.10f*storm,0.f,1.f),true};
        condensationImpacts_[condensationImpactCount_++]=condensationImpact_;
        ++condensationSerial_;
        if(rain>0.f&&rainPhase_<4.f)rainPhase_+=1.f;
    }
}
void ShuttlePilot::WriteCondensation(FrameInput& input) const{
    input.shuttleCondensationCount=0u;
    if(!Active()||!Ready()||!HasValidWorldPose()||input.insideSphere!=0u)return;
    const auto root=ModelToWorld();
    const float units=std::max(.0001f,input.sceneUnitsPerMeter);
    for(const auto& d:condensation_){
        if(d.age>=d.life)continue;
        const auto point=TransformPoint(d.point,root),tail=TransformPoint(d.tail,root);
        const unsigned i=input.shuttleCondensationCount++;
        const float strength=std::min(1.f,d.age*12.f)*std::clamp((d.life-d.age)*3.f,0.f,1.f);
        input.shuttleCondensation[i]={point.x,point.y,point.z,strength};
        input.shuttleCondensationTail[i]={tail.x,tail.y,tail.z,d.radius*units};
    }
}
void ShuttlePilot::Publish(FXMMATRIX trackingToWorld,const FrameInput& input) {
    if(!Active()||(unifiedMode_&&!SeatReached()))return;
    const auto root=XMLoadFloat4x4(&modelToTracking_)*trackingToWorld;
    // Never replace the last valid parked/flight pose with a singular or
    // non-finite transform. Consumers must not see a partially published pose.
    if(!ValidShuttleRoot(root))return;
    XMStoreFloat4x4(&modelToWorld_,root);
    const auto base=TransformPoint({0,0,0},trackingToWorld);
    const auto offset=TransformDirection({modelToTracking_._41,modelToTracking_._42,modelToTracking_._43},trackingToWorld);
    rootLow_=input.trackingResidual+WorldPoint{base.x,base.y,base.z}+
        WorldPoint{offset.x,offset.y,offset.z}-WorldPoint{modelToWorld_._41,modelToWorld_._42,modelToWorld_._43};
    const auto model=RotationOnly(XMLoadFloat4x4(&modelToTracking_));
    const auto frame=trackingToWorld;
    const auto orientation=Matrix(FromMatrix(model*frame));
    localVelocity_=TransformDirection(velocity_,XMMatrixTranspose(RotationOnly(orientation)));
    const auto forward=TransformDirection({1.f,0.f,0.f},orientation);
    pitchDegrees_=XMConvertToDegrees(std::asin(std::clamp(forward.y,-1.f,1.f)));
    const auto up=TransformDirection({0,1,0},XMMatrixTranspose(RotationOnly(orientation)));
    rollDegrees_=XMConvertToDegrees(-std::atan2(up.z,up.y));
    activeBody_=input.insideSphere;
    wake_.Step(input,root,localVelocity_,loads_,Mix(Mixer::DustDensity),canopy_);
    StepCondensation(input,root);
    map_.Refresh(input.solarTime,{input.head.p.x,input.head.p.z},activeBody_,[&](size_t owner){
        (void)owner;
        return Vaisseaux::MapDot{SpectacleCenter.x,SpectacleCenter.z};
    });
}

XMFLOAT3 ShuttlePilot::HandleAngles(uint32_t hand) const noexcept {
    const auto& axes=demand_.hands[hand];
    return {float(axes.longitudinal)*24.f*Degrees,float(axes.lateral)*24.f*Degrees,
            float(axes.vertical)*(hand==0u?30.f:-30.f)*Degrees};
}

bool ShuttlePilot::ConsumeIgnition() noexcept {return std::exchange(ignition_,false);}
uint32_t ShuttlePilot::ConsumeRotorReversals() noexcept {return std::exchange(rotorReversals_,0u);}

XMFLOAT4X4 ShuttlePilot::SavedRoot()const noexcept {
    if(Active()&&SeatReached())return modelToWorld_;
    XMFLOAT4X4 root;
    XMStoreFloat4x4(&root,ParkedRoot(0.));
    return root;
}
bool ShuttlePilot::ValidParking(const XMFLOAT4X4& root) noexcept {
    return root._14==0.f&&root._24==0.f&&root._34==0.f&&root._44==1.f&&
        ValidShuttleRoot(XMLoadFloat4x4(&root));
}

XMMATRIX ShuttlePilot::ParkedRoot(double time) const noexcept {
    if(unifiedMode_&&parkedRoot_)return XMLoadFloat4x4(&*parkedRoot_);
    const auto p=ParkingPosition();
    return XMMatrixScaling(OasisSceneUnitsPerMeter,OasisSceneUnitsPerMeter,OasisSceneUnitsPerMeter)*
        XMMatrixRotationY(-XM_PIDIV2)*XMMatrixTranslation(p.x,p.y,p.z)*SolarBodyToCosmos(0u,SolarBody(0u,time));
}
namespace {
WorldPoint HullPoint(FXMMATRIX root,WorldPoint low,XMFLOAT3 local){
    const auto p=TransformPoint({0,0,0},root);
    const auto d=TransformDirection(local,root);
    return WorldPoint{p.x,p.y,p.z}+low+WorldPoint{d.x,d.y,d.z};
}
}
bool ShuttlePilot::NearSeat(WorldPoint head,double time) const noexcept {
    const auto eye=HullPoint(ParkedRoot(time),rootLow_,SeatEye(float(seat_)));
    return (head-eye).Length()<=VehicleInteraction::ApproachMeters;
}
XMMATRIX ShuttlePilot::SeatTracking(double time,WorldPoint& origin) const noexcept {
    const auto inverse=XMMatrixInverse(nullptr,XMLoadFloat4x4(&modelToTracking_));
    const auto root=ParkedRoot(time);
    origin=HullPoint(root,rootLow_,TransformPoint({0,0,0},inverse));
    return RotationOnly(inverse)*RotationOnly(root);
}
void ShuttlePilot::ExitTo(SolarPassage& passage)const noexcept {
    const auto side=HullPoint(ModelToWorld(),rootLow_,{ShuttleLayout::Eye.x,.725f,-1.65f});
    passage.SetWorldHead(side);
    const auto radial=flightBody_.Up(side);
    passage.FollowUp({float(radial.x),float(radial.y),float(radial.z)});
}

XMFLOAT3 ShuttlePilot::ParkingPosition() const noexcept {
    return parkingOverride_.value_or(ShuttleLayout::Parking);
}

Pose ShuttlePilot::ParkingPose(double time) const noexcept {
    const auto eye=SeatEye(seatPosition_);
    const auto spot=Add(ParkingPosition(),
        Scale({-eye.z,eye.y,eye.x},OasisSceneUnitsPerMeter));
    return FromMatrix(XMMatrixTranslation(spot.x,spot.y,spot.z)*SolarBodyToCosmos(0u,SolarBody(0u,time)));
}

XMMATRIX ShuttlePilot::ModelToWorld() const noexcept {return XMLoadFloat4x4(&modelToWorld_);}
bool ShuttlePilot::HasValidWorldPose() const noexcept {return ValidShuttleRoot(ModelToWorld());}

void ShuttlePilot::LogSample(uint64_t frame) const noexcept {
    const auto& g=demand_.hands[0];
    const auto& d=demand_.hands[1];
    const auto jet=[&](size_t i){return std::hypot(loads_[i].forceN.x,loads_[i].forceN.y);};
    const auto forePercent=[&](size_t aft){
        const double a=std::abs(loads_[aft].forceN.z),b=std::abs(loads_[aft+1u].forceN.z);
        return a+b>1.e-6?100.*b/(a+b):50.;
    };
    char line[768];
    std::snprintf(line,sizeof(line),
        "navette_image=%llu a_bord=%u allumee=%u grip_g=%.2f grip_d=%.2f "
        "axes_g_long_lat_twist=%.2f,%.2f,%.2f axes_d_long_lat_twist=%.2f,%.2f,%.2f "
        "reacteurs_n_ar_g_av_g_ar_d_av_d=%.0f,%.0f,%.0f,%.0f "
        "helices_rpm_ar_g_av_g_ar_d_av_d=%.0f,%.0f,%.0f,%.0f "
        "helices_av_g_pct=%.1f helices_av_d_pct=%.1f vx_m_s=%.3f vy_m_s=%.3f vz_m_s=%.3f "
        "tangage_deg=%.2f zone_neutre_pct=%d assise=%.2f "
        "limite_reacteurs_pct=%d limite_helices_rpm=%d montee_90_s=%.1f\r\n",
        static_cast<unsigned long long>(frame),unsigned(Active()),unsigned(Ready()),brake_[0],brake_[1],
        g.longitudinal,g.lateral,g.vertical,d.longitudinal,d.lateral,d.vertical,
        jet(0u),jet(1u),jet(2u),jet(3u),loads_[4].rpm,loads_[5].rpm,loads_[6].rpm,loads_[7].rpm,
        forePercent(4u),forePercent(6u),localVelocity_.x,localVelocity_.y,localVelocity_.z,
        pitchDegrees_,deadZone_,seatPosition_,reactorLimit_,fanRpmSteps_*FanRpmStep,fanRiseTenths_*.1);
    DiagnosticLine(line);
}

uint32_t ShuttlePilot::DisplayData(uint32_t page) const noexcept {
    if(!avionics_||(Sneaking()&&page!=0u&&page!=2u)||(LightbeamActive()&&page==3u))return 0;
    uint32_t payload=0;
    if(page==3u){
        int value=0;
        switch(setting_){
            case Setting::LeftAngle:case Setting::RightAngle:value=offset_[uint32_t(setting_)]+40;break;
            case Setting::DeadZone:value=deadZone_;break;
            case Setting::Color:value=int(theme_);break;
            case Setting::ReactorLimit:value=reactorLimit_;break;
            case Setting::FanRpm:value=fanRpmSteps_;break;
            case Setting::FanRise:value=fanRiseTenths_;break;
            case Setting::Seat:value=seat_;break;
            case Setting::FlameVisual:value=flameVisual_;break;
            case Setting::NightTrim:value=nightTrim_;break;
            case Setting::NightHeadlights:value=nightHeadlights_;break;
            case Setting::AirImpurity:value=airImpurity_;break;
            default:break;
        }
        const uint32_t state=power_==Power::Running?21u:uint32_t(heldFraction_*20.f);
        payload=uint32_t(setting_)|(uint32_t(value)<<4u)|(state<<11u)|
                (uint32_t(aligned_[0])<<16u)|(uint32_t(aligned_[1])<<17u);
    }else if(page==1u){
        for(uint32_t i=0;i<PropulsorCount;++i){
            const auto& force=loads_[i].forceN;
            uint32_t direction=0;
            if(i<4u&&std::hypot(force.x,force.y)>4.8)
                direction=force.y>.08*std::abs(force.x)?3u:force.y<-.08*std::abs(force.x)?1u:2u;
            else if(i>=4u&&std::abs(force.z)>1.)
                direction=force.z>0.?1u:2u;
            payload|=direction<<(2u*i);
        }
    }else if(page==2u){
        // Right CRT has only the two driving modes / three pages.
        payload=(Sneaking()?uint32_t(OptionPage::Lightbeam):uint32_t(optionPage_))<<18u;
    }else if(page==0u){
        payload=activeBody_==Invalid?15u:activeBody_;
    }else if(page==5u){
        const auto horizontal=std::hypot(localVelocity_.x,localVelocity_.z);
        const float vertical=std::abs(localVelocity_.y);
        // Keep finer resolution around zero, with a wider range for free flight.
        const auto speed=uint32_t(std::round(std::clamp(horizontal<=25.5f?horizontal*10.f:
            255.f+(horizontal-25.5f)*2.f,0.f,1023.f)));
        const auto climb=uint32_t(std::round(std::clamp(vertical<=63.f?vertical:
            63.f+(vertical-63.f)*.25f,0.f,127.f)));
        payload=speed|(climb<<10u)|(uint32_t(localVelocity_.y<0.f&&climb!=0u)<<17u);
    }
    // The CRT data is stored in the cockpit display payload.
    return 1u+uint32_t(theme_)+(page<<3u)+(payload<<6u);
}
}
