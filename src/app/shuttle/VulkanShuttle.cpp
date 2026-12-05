#include "VulkanShuttle.h"
#include "ShuttleAudio.h"
#include "OasisCampus.h"
#include "VrInputMapping.h"
#include "XR.h"
#include "shuttle/ShuttleLayout.h"
#include <xaudio2.h>

namespace OASIS {
void DiagnosticLine(const char* line) noexcept {OutputDebugStringA(line);}
struct VulkanShuttle::Audio {
    IXAudio2* engine{};
    IXAudio2MasteringVoice* output{};
    std::unique_ptr<ShuttleAudio> sound;
    HRESULT apartment{CoInitializeEx(nullptr,COINIT_MULTITHREADED)};
    Audio(const std::filesystem::path& path,const FeedbackProfiles& profiles){
        if(SUCCEEDED(XAudio2Create(&engine,0,XAUDIO2_DEFAULT_PROCESSOR))&&
           SUCCEEDED(engine->CreateMasteringVoice(&output)))
            sound=std::make_unique<ShuttleAudio>(*engine,*output,path,profiles);
    }
    ~Audio(){
        sound.reset();
        if(output)output->DestroyVoice();
        if(engine)engine->Release();
        if(SUCCEEDED(apartment))CoUninitialize();
    }
};
VulkanShuttle::VulkanShuttle(const std::filesystem::path& profile):profile_(profile){
    pilot_.SetUnifiedInteraction(true);pilot_.LoadSettings(profile_);
    const auto& pad=Campus::PropPads[Campus::ShuttlePad];
    pilot_.SetParkingPosition({pad.x,.925f,pad.z});
}
VulkanShuttle::~VulkanShuttle(){Flush();}
void VulkanShuttle::Flush(){pilot_.SaveSettings();}
void VulkanShuttle::Release(){
    pilot_.ReleaseForRespawn();exitRemaining_=0.;seated_=false;previousTime_=0.;
}
void VulkanShuttle::StartExit(const Pose& raw,const XMFLOAT4X4& tracking){
    exitFrom_=tracking;
    passage_.Start(pilot_.ExitPose(),raw,0.);
    XMStoreFloat4x4(&exitTo_,passage_.TrackingToFrame(raw));
    exitRemaining_=.42;seated_=false;
}
bool VulkanShuttle::Frame(FrameInput& input,const Pose& raw,XMFLOAT4X4& tracking,bool enabled,bool curved,bool allowBoard,bool toolOpen){
    input.solarTime=input.time;
    const double dt=previousTime_>0.?std::clamp(input.time-previousTime_,0.,.10):0.;
    previousTime_=input.time;
    const auto& pad=Campus::PropPads[Campus::ShuttlePad];
    altitudeFloor_=Campus::GroundY(pad.x,pad.z,curved);
    pilot_.SetParkingPosition({pad.x,.925f+altitudeFloor_,pad.z});
    enabled_=enabled;
    if(!enabled_&&pilot_.Active()){
        StartExit(raw,tracking);pilot_.ReleaseForRespawn();
    }
    if(exitRemaining_>0.){
        const float t=std::clamp(float(1.-exitRemaining_/.42+dt/.42),0.f,1.f);
        XMStoreFloat4x4(&tracking,Matrix(Blend(FromMatrix(XMLoadFloat4x4(&exitFrom_)),
            FromMatrix(XMLoadFloat4x4(&exitTo_)),t*t*(3.f-2.f*t))));
        exitRemaining_=std::max(0.,exitRemaining_-dt);
        return true;
    }
    if(!enabled_)return false;
    const bool prior=pilot_.Active();
    const auto& a=StandardVrActions();
    if(prior&&!toolOpen)pilot_.ReadOptions(input,a);
    pilot_.ReadInput(input,&raw,a,allowBoard&&pilot_.NearSeat(input.head.p,input.solarTime));
    if(!pilot_.Active()){
        if(!prior)return false;
        if(seated_)StartExit(raw,tracking);
        else tracking=boardFrom_;
        return true;
    }
    const bool nowSeated=pilot_.SeatReached();
    if(!prior)boardFrom_=tracking;
    if(!seated_){
        const auto from=FromMatrix(XMLoadFloat4x4(&boardFrom_));
        const auto to=FromMatrix(pilot_.SeatTracking(input.solarTime));
        const float grip=pilot_.SeatTravel();
        passage_.SetTrackingToFrame(Matrix(Blend(from,to,grip*grip*(3.f-2.f*grip))),raw);
    }else{
        if(!pilot_.ApplyCockpitCalibration(passage_,previousRaw_,raw)){
            auto travel=pilot_.Advance(dt,passage_,previousRaw_);
            const auto point=Add(passage_.LocalHead(),travel.meters);
            const float minimum=Campus::GroundY(point.x,point.z,curved)+1.1f;
            travel.meters.y=std::max(travel.meters.y,minimum-passage_.LocalHead().y);
            passage_.Advance(travel,Sub(raw.p,previousRaw_.p),input.solarTime-dt,input);
        }
    }
    seated_=nowSeated;previousRaw_=raw;
    passage_.Publish(raw,input,tracking);
    pilot_.Publish(XMLoadFloat4x4(&tracking),input);
    if(pilot_.MenuChanged())saveAt_=input.time+.5;
    return true;
}
void VulkanShuttle::UpdateAudio(const FrameInput& input,XR* xr,bool haptics){
    if(saveAt_&&input.time>=saveAt_){Flush();saveAt_=0.;}
    if(enabled_&&pilot_.AvionicsOn()&&!audio_)audio_=std::make_unique<Audio>(profile_.parent_path()/L"feedback",pilot_.Profiles());
    const bool ignition=pilot_.ConsumeIgnition();
    const auto reversals=pilot_.ConsumeRotorReversals();
    if(audio_&&audio_->sound)audio_->sound->Update(pilot_,input,enabled_,ignition);
    if(!enabled_)audio_.reset();
    if(!haptics||!xr||!enabled_||!input.focused)return;
    auto pulse=[&](FeedbackCue cue,unsigned hands){
        const auto& p=pilot_.Profiles().Pulse(cue);
        if(p.mode&&p.strength)
            for(unsigned h=0;h<2;++h)if(hands&(1u<<h))
                xr->Pulse(h,float(p.strength)*.01f,XrDuration(p.duration)*1000000);
    };
    if(ignition)pulse(FeedbackCue::ShuttleIgnition,3u);
    if(reversals)pulse(FeedbackCue::RotorReverse,reversals);
}
void VulkanShuttle::Lights(FXMMATRIX root,ShuttleLights& lights)const{
    if(!enabled_||!pilot_.AvionicsOn())return;
    const bool seek=pilot_.LightbeamActive();
    if(!seek&&!pilot_.LightingEnabled())return;
    const float elevation=pilot_.RoadElevation()+(pilot_.HighBeam()?pilot_.HighBeamElevation():0.f);
    const float range=seek?std::max(36.f,pilot_.BeamFocus()*2.f):pilot_.HighBeam()?pilot_.HighBeamRange():120.f;
    const float road=pilot_.HighBeam()?pilot_.HighBeamIntensity():pilot_.RoadIntensity();
    const float power=(seek?10500.f:21000.f*road*.01f)*pilot_.NightHeadlights();
    const float aperture=XMConvertToRadians(.5f*(seek?pilot_.BeamWidth():pilot_.RoadWidth()));
    const auto target=pilot_.BeamWorldLocked()?pilot_.BeamTarget():TransformPoint({pilot_.BeamFocus(),0,0},root);
    for(size_t i=0;i<2;++i){
        const auto source=TransformPoint({roofLamp_.x+.018f,roofLamp_.y,i?roofLamp_.z:-roofLamp_.z},root);
        const auto direction=seek?Unit(Sub(target,source)):Unit(TransformDirection(
            {std::cos(XMConvertToRadians(elevation)),std::sin(XMConvertToRadians(elevation)),0.f},root));
        lights.lamps[i]={source.x,source.y,source.z,power};
        lights.axes[i]={direction.x,direction.y,direction.z,range};
    }
    lights.optics={std::cos(aperture),std::cos(aperture*(1.f-pilot_.BeamSoftness())),seek?1.f:0.f,std::tan(aperture)};
}
}
