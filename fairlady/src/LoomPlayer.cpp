#include "Loom.h"
#include <algorithm>
#include <cmath>

namespace fairlady::wiring {
namespace {
bool wave(const Source& s){return !s.Mono()&&!s.GT()&&!s.Studio();}
bool compatible(const Source& x,const Source& y){
    if(wave(x)&&wave(y))return x.Split()==y.Split();
    return x.design.kernel==y.design.kernel;
}
// The legacy wave buses use a 20 mPa reference and +12 dB calibration.
// The other families deliver levels already referred to full scale.
float unit(const Source& s){
    if(!wave(s))return 1;
    return s.Split()?s.patch.sound.pipes.drive*s.patch.sound.pipes.level:199.05359f;
}
// Fixed matching levels in the native pressure domains. From RMS probes at
// 80% pedal, before the downpipe. No tracking gain or waveform normalization.
float pressureUnit(const Source& s){
    if(s.Studio())return .18f;
    if(s.Mono())return .045f;
    if(s.design.kernel==Kernel::Twin)return .014f;
    return .002f;
}
constexpr int block=1024;
}
void Program::Compile(){
    stages.push_back({Motor,engine});
    auto add=[&](int i){
        auto v=nodes[i];
        if(v.Studio()){
            auto spec=vehicle;
            if(i==Line||i==Branch){
                const auto& pipe=v.spec;
                spec.down=pipe.down;spec.can=pipe.can;spec.absorb=pipe.absorb;
                spec.pipe=pipe.pipe;spec.boreOut=pipe.boreOut;spec.tap=pipe.tap;
            }
            v.spec=spec;
        }
        if(v.GT()){
            auto& n=v.patch.native;
            const auto& listener=engine.patch.native;
            n.yaw=listener.yaw;n.cabin=listener.cabin;n.outside=listener.outside;n.opening=listener.opening;
            n.pavement=listener.pavement;n.grip=listener.grip;
        }
        if(v.Mono()&&i==Desk)v.patch.native.accessory=engine.patch.native.accessory;
        stages.push_back({i,v});
    };
    if(wired[Header]){
        if(wired[Branch]&&feed[0]==3)add(Branch);
        if(wired[Line]&&(feed[0]||!compatible(engine,nodes[Line])))add(Line);
        if(wired[Branch]&&feed[0]!=3)add(Branch);
    }
    if(wired[Tool]&&(!engine.Mono()||engine.design.response!=nodes[Tool].design.response))add(Tool);
    if(wave(nodes[Box])&&!wave(engine))add(Box);
    if(!engine.Studio()&&(nodes[Box].Studio()||nodes[Body].Studio()||nodes[Wheels].Studio())){
        if(!nodes[Desk].Studio())add(nodes[Box].Studio()?Box:nodes[Body].Studio()?Body:Wheels);
    }
    if(!engine.GT()&&!nodes[Desk].GT()){
        for(int part:{Box,Body,Wheels})if(nodes[part].GT()){add(part);break;}
    }
    if(stages.size()>1||!compatible(engine,nodes[Desk])){
        if(compatible(engine,nodes[Desk]))stages.push_back({Desk,engine});
        else add(Desk);
    }
}
struct Player::State:Ports {
    struct Voice {
        std::unique_ptr<BankVoice> bank;
        std::unique_ptr<studio::Synth> synth;
    };
    std::vector<Voice> voices;
    struct Pressure { float lane[2]{},side[2]{};float outlet[2][2]{};bool dual{},split{},two[2]{}; };
    Pressure gas[block]{};
    Frame dry[block]{};
    float temp[block*2]{};
    const Program* program{};
    const Program::Stage* pass{};
    bool final{};
    size_t index{},pressureIndex{};
    float tyreR[block]{},windR[block]{};
    float scale{},adapter{};
    struct Send {int from,to;float gain;};
    std::array<Send,PinCount*PinCount> sends{};
    int count{};
    bool External()const override{return pass->slot!=Motor;}
    float Structure(float x)override{return External()?dry[index][Block]:x;}
    void Outlet(float x,int bank)override{
        if(pass->slot!=Line&&pass->slot!=Branch&&pass->slot!=Motor)return;
        auto& g=gas[pass->voice.GT()?pressureIndex:index];
        int pipe=pass->slot==Branch;
        g.outlet[pipe][bank]=x;g.two[pipe]|=bank==1;
    }
    float Gas(float x,int bank)override{
        auto& g=gas[pass->voice.GT()?pressureIndex:index];
        if(!External()){g.lane[bank]=x;g.dual|=bank==1;return x;}
        const int pipe=pass->slot==Branch;
        int input=program->feed[pipe];
        if(input==3){
            const auto& y=g.outlet[1-pipe];
            return adapter*(!g.two[1-pipe]?y[0]:pass->voice.GT()?y[bank]:.5f*(y[0]+y[1]));
        }
        if(input)return adapter*(g.split?g.side[input-1]:g.lane[g.dual?input-1:0]);
        if(g.dual&&!pass->voice.GT())return (g.lane[0]+g.lane[1])*(adapter*.5f);
        return adapter*g.lane[g.dual?bank:0];
    }
    float Side(float x,int bank)override{
        auto& g=gas[pass->voice.GT()?pressureIndex:index];
        if(!External()){g.side[bank]=x;g.split=true;return x;}
        if(program->feed[pass->slot==Branch])return Gas(x,bank);
        return adapter*(g.split?g.side[bank]:g.lane[g.dual?bank:0]);
    }
    void NextPressure()override{++pressureIndex;}
    void Stereo(Frame& x,float& tyre,float& wind)override{
        const auto& parts=program->nodes;
        auto& r=dry[index];
        if(pass->slot!=Line&&pass->slot!=Branch&&!(pass->slot==Desk&&program->engine.GT())){
            if(parts[Box].GT())r[Gear]=x[Gear]*scale;
            if(parts[Wheels].GT()){r[Tyre]=x[Tyre]*scale;tyreR[index]=tyre*scale;}
            if(parts[Body].GT()){r[Shell]=x[Shell]*scale;r[Mount]=x[Mount]*scale;windR[index]=wind*scale;}
        }
        auto at=index;
        Route(x);
        if(!final)return;
        tyre=wind=0;
        for(int i=0;i<count;i++){
            auto& c=sends[i];
            float y=r[c.from];
            if(c.from==Tyre&&parts[Wheels].GT())y=tyreR[at];
            if(c.from==Shell&&parts[Body].GT())y=windR[at];
            if(c.to==Tyre)tyre+=y*c.gain;
            if(c.to==Shell)wind+=y*c.gain;
        }
    }
    void Route(Frame& x)override{
        auto& raw=dry[index++];
        const int role=pass->slot;
        if(role==Motor){
            raw=x;
            for(auto& v:raw)v*=scale;
        }else if(role==Line){
            for(int k:{Tail,Left,Right})raw[k]=x[k]*scale;
        }else if(role==Branch){
            raw[Return]=(x[Tail]+.5f*(x[Left]+x[Right]))*scale;
        }else if(role==Tool)raw[Implement]=x[Implement]*scale;
        else if(role==Box&&wave(pass->voice)){
            raw[Converter]=x[Converter]*scale;raw[Gear]=x[Gear]*scale;
        }
        if(pass->voice.Studio()&&role!=Branch&&role!=Line&&!(role==Desk&&program->engine.Studio())){
            const auto& parts=program->nodes;
            if(parts[Box].Studio())raw[Gear]=x[Gear]*scale;
            if(parts[Wheels].Studio())raw[Tyre]=x[Tyre]*scale;
            if(parts[Body].Studio())raw[Shell]=x[Shell]*scale;
        }
        if(final){
            x={};
            for(int i=0;i<count;i++){
                auto& c=sends[i];x[c.to]+=raw[c.from]*c.gain;
            }
        }
    }
};
Player::Player(const Program& p):state(std::make_unique<State>()){
    for(auto& step:p.stages){
        State::Voice v;
        if(step.voice.Studio())v.synth=std::make_unique<studio::Synth>();
        else v.bank=std::make_unique<BankVoice>(step.voice.design,step.voice.patch.native);
        state->voices.push_back(std::move(v));
    }
}
Player::~Player()=default;
void Player::Render(const Program& p,const Clock& clock,float* stereo,size_t frames,AudioMeters& meters){
    auto& s=*state;
    meters={};
    if(!p.ready||p.cords.empty()||s.voices.size()!=p.stages.size()){
        std::fill_n(stereo,2*frames,0.f);return;
    }
    s.program=&p;s.count=0;
    for(auto& c:p.cords)s.sends[s.count++]={c.from,c.to,(c.invert?-1.f:1.f)*std::pow(10.f,c.gain/20)};
    float master=std::pow(10.f,p.trim/20);
    double sum=0;
    for(size_t offset=0;offset<frames;offset+=block){
        auto n=std::min<size_t>(block,frames-offset);
        auto out=stereo+offset*2;
        for(size_t j=0;j<s.voices.size();j++){
            auto& voice=s.voices[j];
            s.pass=&p.stages[j];s.final=j+1==p.stages.size();s.index=s.pressureIndex=0;
            auto& v=s.pass->voice;
            s.scale=unit(v)/unit(p.stages.back().voice);
            const int pipe=s.pass->slot==Branch;
            auto& upstream=p.feed[pipe]==3?p.nodes[pipe?Line:Branch]:p.engine;
            s.adapter=pressureUnit(v)/pressureUnit(upstream);
            float* buffer=s.final?out:s.temp;
            if(voice.synth){
                studio::Levels levels;
                voice.synth->Render({v.spec,clock.motion},buffer,n,levels,&s);
            }else{
                auto a=clock.audio;
                if(j)a.cylinderCount=v.patch.drive.cylinderCount;
                AudioMeters local;
                voice.bank->Render(buffer,n,a,v.patch.sound,local,nullptr,&v.patch.native,&s);
            }
        }
        for(size_t i=0;i<2*n;i++){
            auto& y=out[i];y=std::clamp(y*master,-1.f,1.f);
            meters.masterPeak=std::max(meters.masterPeak,std::abs(y));
            sum+=double(y)*y;
        }
    }
    if(frames)meters.masterRms=float(std::sqrt(sum/(2*frames)));
}
}
