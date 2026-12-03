#pragma once
#include "HapticLibrary.h"
#include "FeedbackProfiles.h"
#include "XR.h"
#include <cstdio>

namespace OASIS {
void DiagnosticLine(const char*) noexcept;
class HapticRuntime {
    HapticLibrary& library_;
    ActionId output_;
    struct Voice{int preset{};unsigned action{};int priority{};float magnitude{},gain{};double start{},sent{};unsigned backend{};bool preview{};};
    std::array<Voice,HandCount> voices_{};
    std::array<std::array<double,HapticActions.size()>,HandCount> cooldown_{};
    std::array<float,HandCount> rates_{};
    std::array<bool,HandCount> rateKnown_{};
    std::array<unsigned,HandCount> reportedBackend_{};
    std::array<XrResult,HandCount> lastResult_{XR_ERROR_RUNTIME_FAILURE,XR_ERROR_RUNTIME_FAILURE};
    std::array<double,HandCount> probeUntil_{};
    int backend_=-1;
    std::array<float,128> buffer_{};
    double now_{},previous_{};
    uint64_t frame_{},trackingRevision_{};
    ControlContext context_{ControlContext::Pedestrian};
    bool enabled_{};
    static int Priority(HapticAction a){
        switch(a){
        case HapticAction::SurfaceSlide:case HapticAction::ShuttleJet:case HapticAction::ShuttleFan:case HapticAction::LaserCutting:case HapticAction::EngineSteady:case HapticAction::Walk:case HapticAction::Turn:return 1;
        case HapticAction::ThrustDelta:case HapticAction::ShipAccel:case HapticAction::ShipTurn:case HapticAction::VehicleAccel:case HapticAction::VehicleBrake:return 2;
        case HapticAction::CutComplete:case HapticAction::GlassBreak:case HapticAction::ShuttleIgnition:case HapticAction::Landing:return 5;
        default:return 3;
        }
    }
    void Report(uint32_t h,unsigned mode){if(reportedBackend_[h]==mode)return;reportedBackend_[h]=mode;char line[120];std::snprintf(line,sizeof(line),"haptic_backend hand=%u mode=%s device_rate=%.0f\r\n",h,mode==1?"PCM":mode==2?"ENVELOPE":"CORE",rates_[h]);DiagnosticLine(line);}
    void Result(uint32_t h,XrResult result,float gain,float seconds){if(lastResult_[h]==result)return;lastResult_[h]=result;char line[160];std::snprintf(line,sizeof(line),"haptic_submit hand=%u xr_result=%d amp=%.3f duration_ms=%.1f\r\n",h,int(result),gain,1000.f*seconds);DiagnosticLine(line);}
    static ControlContext HapticContext(ControlContext c){return c==ControlContext::PedestrianTool?ControlContext::Pedestrian:c;}
    void Start(int preset,unsigned action,int priority,float magnitude,float gain,uint32_t hand,bool preview){
        if(!enabled_||!library_.Preset(preset)||gain<=0||magnitude<=0||library_.MasterGain()==0||now_<probeUntil_[hand])return;
        auto& v=voices_[hand];
        if(v.preset&&priority<v.priority)return;
        if(v.preset&&priority==v.priority&&priority<=2&&magnitude*gain<=v.magnitude*v.gain)return;
        v={preset,action,priority,magnitude,gain,now_,0.,library_.Backend()?3u:0u,preview};
    }
public:
    HapticRuntime(HapticLibrary& library,ActionId output):library_(library),output_(output){}
    void Migrate(const FeedbackProfiles& legacy){
        if(library_.Loaded())return;
        FeedbackProfiles factory;
        for(unsigned i=0;i<FeedbackCueCount;++i){
            auto cue=FeedbackCue(i);const auto& p=legacy.Pulse(cue);const auto& f=factory.Pulse(cue);
            if(p.mode==f.mode&&p.strength==f.strength&&p.duration==f.duration&&p.delay==f.delay&&p.echo==f.echo&&p.echoDuration==f.echoDuration&&p.interval==f.interval)continue;
            HapticPreset h;h.name="LEGACY "+std::to_string(i+1);h.count=0;
            auto segment=[&](int ms,int level){if(ms<=0||h.count>=int(h.segments.size()))return;auto& s=h.segments[h.count++];s.v={0,110,110,std::clamp(ms,10,2000),0,0,100,0,level};};
            if(p.mode==int(FeedbackProfiles::HapticMode::Shake)&&p.echo>0){
                segment(p.delay>0?std::min(p.delay,p.duration):p.duration,100);segment(std::max(0,p.delay-p.duration),0);segment(p.echoDuration,p.echo);
            }else {segment(p.delay,0);segment(p.duration,100);}
            if(!h.count)segment(30,0);
            library_.Import(i,std::move(h),p.mode?p.strength:0);
        }
        library_.Changed();
    }
    void Begin(XR& xr,const FrameInput& input,bool active){
        const bool discontinuity=!input.focused||!active||HapticContext(context_)!=HapticContext(input.controlContext)||trackingRevision_!=input.trackingRevision||(previous_&&(input.time<previous_||input.time-previous_>.25))||backend_!=library_.Backend();
        if(discontinuity){for(uint32_t h=0;h<HandCount;++h)if(voices_[h].preset||probeUntil_[h]>now_)xr.StopHaptic(output_,h);voices_={};cooldown_={};probeUntil_={};}
        backend_=library_.Backend();
        enabled_=input.focused&&active;context_=input.controlContext;trackingRevision_=input.trackingRevision;previous_=now_=input.time;frame_=input.frameId;
        if(!enabled_)rateKnown_={};
    }
    void Emit(HapticAction action,uint32_t hand,float magnitude=1.f){
        const unsigned i=unsigned(action);if(i>=HapticActions.size()||!enabled_)return;
        const auto& b=library_.Binding(i);if(!b.preset||!b.gain||!std::isfinite(magnitude)||magnitude<=0)return;
        const int priority=Priority(action);
        auto one=[&](uint32_t h){auto& next=cooldown_[h][i];if(now_<next)return;
            next=now_+(priority<=2?.13:.025);Start(b.preset,i,priority,std::clamp(magnitude,0.f,1.f),.01f*b.gain,h,false);
        };
        if(hand<HandCount)one(hand);else for(uint32_t h=0;h<HandCount;++h)one(h);
    }
    void Preview(int id,int hand){for(uint32_t h=0;h<HandCount;++h)if(hand==2||int(h)==hand)Start(id,0,10,1.f,1.f,h,true);}
    void Probe(XR& xr,int selection){
        if(!enabled_)return;
        for(uint32_t h=0;h<HandCount;++h)if(selection==3||selection==int(h)+1){
            voices_[h]={};xr.StopHaptic(output_,h);xr.LogHapticRoute(output_,h);
            const float amplitude=std::clamp(library_.MasterGain()*.01f,0.f,1.f);
            const auto result=amplitude>0.f?xr.Haptic({h,amplitude,.25f,frame_,output_}):XR_SUCCESS;
            probeUntil_[h]=now_+.30;char line[160];std::snprintf(line,sizeof(line),"haptic_probe hand=%u xr_result=%d amplitude=%.3f duration_ms=250\r\n",h,int(result),amplitude);DiagnosticLine(line);
        }
    }
    void Tick(XR& xr){
        if(!enabled_)return;
        for(uint32_t h=0;h<HandCount;++h){
            auto& v=voices_[h];
            if(library_.MasterGain()==0){if(v.preset||probeUntil_[h]>now_)xr.StopHaptic(output_,h);v={};probeUntil_[h]=0;continue;}
            if(!v.preset)continue;
            const auto* p=library_.Preset(v.preset);
            if(!v.preview){const auto& b=library_.Binding(v.action);if(b.preset!=v.preset||!b.gain){xr.StopHaptic(output_,h);v={};continue;}v.gain=.01f*b.gain;}
            if(!p){xr.StopHaptic(output_,h);v={};continue;}
            const double total=p->Duration()*.001;
            const double elapsed=std::max(0.,now_-v.start);
            if(elapsed>=total){v={};continue;} // let the finite last hardware pulse finish
            const float gain=v.gain*v.magnitude*.01f*library_.MasterGain();
            HapticEvent e{h,gain,0.f,frame_,output_};
            if(!rateKnown_[h]){rates_[h]=xr.HapticSampleRate(output_,h);rateKnown_[h]=true;}
            // Source rate is at least 1 kHz; OpenXR can resample to the device.
            const float rate=std::clamp(rates_[h],1000.f,4000.f);
            if(v.backend<=1){
                if(v.sent>elapsed+.025)continue;
                const double offset=std::max(v.sent,elapsed);const auto n=std::min(unsigned(buffer_.size()),unsigned(std::max(1.,std::ceil(std::min(total-offset,.045)*rate))));
                for(unsigned i=0;i<n;++i)buffer_[i]=std::clamp(gain*p->Signal(float(1000.*(offset+i/rate))),-1.f,1.f);
                uint32_t consumed=0;const auto result=xr.HapticPCM(e,buffer_.data(),n,rate,v.sent>0.,consumed);
                if(result==XR_SUCCESS&&consumed){v.backend=1;Report(h,1);v.sent=offset+std::min(consumed,n)/double(rate);continue;}
                if(result==XR_SUCCESS&&v.sent>elapsed)continue;
                v.backend=2;v.sent=0;
            }
            if(v.backend==2){
                if(v.sent>elapsed+.001)continue;
                const double span=std::min(total-elapsed,.25);
                const unsigned n=std::min(unsigned(buffer_.size()),unsigned(std::max(2.,std::ceil(span*1000.))));
                for(unsigned i=0;i<n;++i)buffer_[i]=std::clamp(gain*p->Envelope(float(1000.*(elapsed+span*i/n))),0.f,1.f);
                e.duration=float(span);
                if(xr.HapticEnvelope(e,buffer_.data(),n)==XR_SUCCESS){Report(h,2);v.sent=elapsed+span;continue;}
                v.backend=3;v.sent=0;
            }
            if(v.backend==3){
                // A single bounded pulse covers at least 35 ms; never overwrite it
                // every render frame. For short presets preserve their peak.
                if(v.sent>elapsed+.005)continue;
                const double span=std::min(total-elapsed,.035);
                float peak=0.f;
                for(int i=0;i<16;++i){const float ms=float(1000.*(elapsed+span*i/16.));peak=std::max(peak,p->Envelope(ms));}
                e.amplitude=std::clamp(gain*peak,0.f,1.f);e.duration=float(std::max(.035,span));
                if(e.amplitude>0.f){
                    // CORE uses the runtime's resonant/default frequency, not
                    // a requested carrier which some PC runtimes ignore.
                    const auto result=xr.Haptic(e);Result(h,result,e.amplitude,e.duration);
                    if(result==XR_SUCCESS)Report(h,3);
                }else xr.StopHaptic(output_,h);
                v.sent=elapsed+e.duration;
            }
        }
    }
};
}
