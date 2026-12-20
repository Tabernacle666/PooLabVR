#pragma once
#include "Pilot.h"
#include <algorithm>
#include <chrono>
#include <cstdio>

namespace OASIS::Maree {
// A bounded snapshot is published at each room boundary. No file I/O on the render thread.
inline constexpr int rooms=10, levels=11;
// Warm median at step 7 on the 720x720 stereo software renderer. IDs stay
// stable for meshes, narration and arcade. Only the guided route changes.
inline constexpr std::array<int,rooms> tourOrder{4,9,5,8,6,3,2,7,1,0};
static_assert([]{
    std::array<bool,rooms> seen{};
    for(int id:tourOrder){
        if(id<0 || id>=rooms || seen[id])return false;
        seen[id]=true;
    }
    return true;
}());
inline constexpr const char* units[rooms]={"cups","butterflies","glass","draws","harmonics",
                                          "fetches","mirrors","plants","ants","sources"};
struct TourReport {
    struct Step {
        int room{}, level{}, load{}, frames{}, late{}, gpuSamples{};
        double elapsed{}, worst{}, gpu{}, cpu{};
        double triangles{}, workers{};
        char result[16]="step";
    };
    std::array<Step,rooms*levels> rows{};
    int used{}, failed{}, width{}, height{};
    bool complete{};
};
struct Museum {
    static constexpr int loads[rooms][levels]={
        {1,48,256,1000,1400,1900,2800,4300,6200,8700,12000}, // cups
        {1,64,256,1000,3200,8000,18000,36000,70000,125000,200000}, // butterflies
        {1,4,12,26,48,80,125,190,280,400,560}, // translucent bells
        {1,8,25,64,160,320,600,1000,1700,2800,4600}, // individual organ chords
        {1,3,6,12,20,32,48,72,104,144,192}, // nested plasma harmonics
        {1,2,4,6,10,15,22,32,46,64,88}, // filtered atlas samples
        {1,2,3,5,8,12,18,25,36,48,64}, // additional views
        {1,9,20,36,64,96,142,202,278,400,560}, // MG2 candidates
        {1,128,512,1536,3072,6144,12000,24000,48000,96000,192000}, // agents
        {1,16,64,128,256,512,1024,2048,4096,8192,16384} // choir
    };
    static constexpr float beat=1.04f, intro=5.65f;
    bool active{}, arcade{}, rested{}, muted{}, suspended{}, publish{};
    int room{}, visitIndex{}, level{}, score{}, soundId{}, hitId{}, clip=-1;
    double time{}, total{}, previous=-1, stepStart{}, restAt{}, hitAt=-2, lock{};
    float aimX{},aimY{},targetX{},targetY{},radius{},hitX{},hitY{};
    bool aimed{}, won{}, disabled{};
    int resumeRoom=-1;
    unsigned triangles{},workers{};
    TourReport report;
    bool fixed() const {return active && !arcade;}
    bool showing() const {return fixed() && exhibit() && !disabled && !suspended;}
    TourReport::Step sample;
    static double clock(){
        return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
    }
    bool exhibit() const {return room>=0 && room<rooms;}
    int quantity() const {return exhibit()?loads[room][rested?0:level]:1;}
    void speak(int n){clip=n; ++soundId;}
    void enter(int n){
        visitIndex=arcade || n<0 || n>=rooms ? n :
            int(std::find(tourOrder.begin(),tourOrder.end(),n)-tourOrder.begin());
        room=n; disabled=false; level=0; time=stepStart=0; rested=false; hitAt=-2; score=0; lock=0; won=false;
        sample={}; triangles=workers=0;
        if(fixed() && exhibit())publish=true;
        speak(arcade?-1:n<0?0:n==rooms?(report.failed?21:22):1+2*n);
    }
    void begin(int game=-1){
        arcade=game>=0; active=true; total=0; previous=-1; suspended=false;
        if(!arcade){
            if(resumeRoom<0)report={};
            publish=false;
        }
        enter(game);
    }
    void saveStep(const char* reason){
        if(sample.frames && report.used<int(report.rows.size())){
            std::snprintf(sample.result,sizeof sample.result,"%s",reason);
            report.rows[report.used++]=sample;
        }
        sample={}; stepStart=time;
    }
    void visit(int index){enter(index==rooms?rooms:tourOrder[index]);}
    void finishRoom(){
        if(visitIndex+1==rooms){report.complete=true;publish=true;}
        visit(visitIndex+1);
    }
    void recover(const char* reason="error"){
        if(!fixed() || !exhibit())return;
        disabled=true;
        if(rested)return;
        if(!sample.frames){
            sample.room=visitIndex+1;sample.load=quantity();sample.level=level;
            std::snprintf(sample.result,sizeof sample.result,"%s",reason);
            if(report.used<int(report.rows.size()))report.rows[report.used++]=sample;
            sample={};
        }else saveStep(reason);
        rested=true;restAt=time;
    }
    void stop(){
        if(!arcade && !report.complete){saveStep("interrupted");publish=true;resumeRoom=-1;}
        active=false; speak(-1);
    }
    void pause(){previous=-1; suspended=true;}
    void play(const Input& in,const Input& old,float dt){
        V aim=in.aim;
        auto d=in.dir;
        float t=d.z<-.05f?(-2.6f-aim.z)/d.z:-1.f;
        aimX=t>0?aim.x+t*d.x:8;
        aimY=t>0?aim.y+t*d.y:8;
        float a=float(time),s=float(score);
        radius=.205f;
        switch(room){
            case 0: targetX=.52f*(score%3-1);targetY=.14f*std::sin(2*a+s);break;
            case 1: targetX=.79f*std::sin(1.5f*a+s);targetY=.37f*std::sin(2.4f*a);break;
            case 2: targetX=.64f*std::sin(a);targetY=.32f*std::cos(1.6f*a);radius=.3f;break;
            case 3: targetX=0;targetY=0;radius=.25f;break;
            default:targetX=.71f*std::cos(1.85f*a);targetY=.39f*std::sin(1.85f*a);break;
        }
        aimed=room==3?std::abs(std::sin(a*pi))<.43f:
              std::hypot(aimX-targetX,aimY-targetY)<radius;
        if(won) return;
        bool tap=(in.trigger&&!old.trigger)||(in.a&&!old.a);
        if(room==2) lock=std::max(0.,lock+((in.trigger||in.a)&&aimed?dt:-dt*.5));
        if(time-hitAt>.33 && (room==2?lock>.55:tap && aimed)){
            ++score; ++hitId; hitAt=time; hitX=targetX; hitY=targetY; lock=0;
            won=score>=8;
        }
    }
    // Absolute elapsed time, never an obligation to draw N frames. Each sample
    // describes the load just submitted. GPU queries arrive one submission late.
    void advance(double now,const Input& in,const Input& old,double gpuMs,double cpuMs){
        if(!in.focus){pause();return;}
        double dt=previous<0?0.:std::max(0.,now-previous);
        previous=now; suspended=false;
        if((in.b&&!old.b)||(in.y&&!old.y)){stop();return;}
        if(in.x&&!old.x) muted=!muted;
        time+=dt; total+=dt;
        if(arcade){
            if(won && (in.a&&!old.a)){enter((room+1)%5);return;}
            level=room==4?3:room==3?2:room==2?2:room==1?2:1;
            play(in,old,float(std::min(.1,dt)));
            return;
        }
        if(room<0){
            if(time>=5.65){
                int next=std::max(0,resumeRoom);
                resumeRoom=-1;
                if(next==rooms){report.complete=true;publish=true;}
                visit(next);
            }
            return;
        }
        if(room==rooms){if(time>=5.7) stop();return;}
        // Independent deadlines: a stalled room cannot spend the following rooms' time.
        if(time>=19.5){recover("timeout");finishRoom();return;}
        if(!disabled && time>=intro && clip==1+room*2)speak(2+room*2);
        if(rested){
            if(time>=std::max(13.,restAt+2.2))finishRoom();
            return;
        }
        if(dt>0 && time>.8){
            sample.room=visitIndex+1;sample.level=level;sample.load=quantity();
            ++sample.frames;sample.elapsed+=dt;
            sample.worst=std::max(sample.worst,dt*1000.);
            sample.late+=dt>1.35/72.;
            sample.cpu+=cpuMs; sample.triangles+=triangles; sample.workers+=workers;
            if(gpuMs>=0 && sample.frames>1){sample.gpu+=gpuMs;++sample.gpuSamples;}
            // Ignore the single worst interval when estimating sustained throughput.
            bool sustained=sample.frames>=5 && sample.elapsed>=.45 &&
                           (sample.late*4>=sample.frames ||
                            (sample.frames-1)/(sample.elapsed-sample.worst*.001)<60.);
            bool severe=(dt>.080 || (gpuMs>65. && sample.frames>1));
            if(sustained || severe){
                // A single scheduling hitch is a reason to back off, not proof of saturation.
                saveStep(sustained?"saturated":"guard");
                if(sustained) ++report.failed;
                rested=true; restAt=time;
                return;
            }
        }
        if(time>=intro+level*beat){
            if(level==levels-1){
                saveStep("ceiling"); rested=true;restAt=time;
            }else{
                saveStep("step");
                ++level;
            }
        }
    }
};
}
