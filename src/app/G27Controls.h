#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace OASIS::VehicleLab::G27 {
// Windows DirectInput indices, zero based. Wheel and shifter are one device.
enum Button : unsigned {
    Front=0, Centre=1, Rear=2, Unlock=3, Up=4, Down=5,
    Right=6, Left=7, First=8, Reverse=14, OK=15, Auto=16,
    Ignition=17, Sensitivity=18, Lights=19, Wiper=20, Beam=21, Hazard=22
};
constexpr unsigned Bit(unsigned i){return 1u<<i;}
struct Report {
    unsigned device{},buttons{};
    int x{},y{}; // hat
    double steer{},gas{},brake{},clutch{};
    bool pad{};
    double lookX{},lookY{};
    int Gate()const{
        const unsigned mask=(buttons>>First)&127u;
        if(!mask||(mask&(mask-1)))return 0;
        if(buttons&Bit(Reverse))return -1;
        for(int n=1;n<=6;++n)if(mask&Bit(n-1))return n;
        return 0;
    }
};
Report Read() noexcept;
inline double Axis(double x,double dead,double end=1.){
    return std::copysign(std::clamp((std::abs(x)-dead)/(end-dead),0.,1.),x);
}
inline Report Decode(unsigned id,unsigned buttons,unsigned pov,double x,double gas,double brake,double clutch){
    Report r{id,buttons};
    if(pov<36000){
        switch(((pov+4500)/9000)%4){
            case 0:r.y=1;break;
            case 1:r.x=1;break;
            case 2:r.y=-1;break;
            default:r.x=-1;
        }
    }
    r.steer=Axis(x,.012);
    r.gas=Axis(gas,.035,.97);r.brake=Axis(brake,.04,.94);r.clutch=Axis(clutch,.05,.83);
    return r;
}
struct Controls {
    Report input{};
    unsigned pressed{},range{};
    int dx{},dy{},signal{},selection{},gear{};
    bool parkedGate{};
    bool armed{},driving{},manual{},startStop{},rescue{},turned{};
    double ignition{},confirm{},highlight{},blink{},hold{},coupling=1.;
    bool Edge(Button b)const{return (pressed&Bit(b))!=0;}
    bool Flash(int side)const{return (signal==side||signal==2)&&blink<.36;}
    double Steering()const{
        constexpr double gain[]{1.,900./540.,900./270.};
        return std::clamp(input.steer*gain[range],-1.,1.);
    }
    void Reset(){
        const unsigned setting=range;
        *this={};range=setting;
    }
    // The GT starts in D. A gate already held at boarding/ignition is
    // parking history, not a selection. Wait for a fresh shift through N.
    void Automatic(){
        manual=false;gear=0;hold=0.;coupling=1.;
        parkedGate=input.Gate()!=0;

    }
    void ToggleManual(double speed,int top){
        if(!input.device||input.pad)return;
        if(manual){Automatic();return;}
        const int gate=input.Gate();
        if(gate>top||(gate<0&&std::abs(speed)>.12)||(gate>0&&speed<-.12))return;
        manual=true;hold=0.;parkedGate=false;gear=gate;
    }
    // A long press must begin in the valid context. A held key on reconnect,
    // a change of tile or a moving vehicle cannot finish an earlier press.
    bool Long(Button b,bool valid,double dt,double& timer,double threshold){
        if(!valid||!(input.buttons&Bit(b)))timer=0.;
        else if(Edge(b)||timer>0.){
            timer+=dt;
            if(timer>=threshold){timer=0.;return true;}
        }
        return false;
    }
    void Update(Report r,double dt,double speed,int actual,int top,bool sos=false,bool mapOpen=false,bool touring=false){
        if(!r.device||r.device!=input.device){
            const bool transfer=touring&&input.device&&r.device&&r.pad!=input.pad;
            Reset();input=r;
            if(touring)Automatic();
            armed=r.device&&(transfer||r.gas==0.)&&(touring||r.Gate()==0);
            driving=transfer&&armed;
            return;
        }
        const auto old=input;
        input=r;
        const bool stopped=std::abs(speed)<.12;
        pressed=r.buttons&~old.buttons;
        dx=dy=0;
        if(!old.x&&!old.y){dx=r.x;dy=r.y;}
        if(!armed&&r.gas==0.&&(r.Gate()==0||(touring&&parkedGate&&r.Gate()>0)))armed=true;
        if(touring&&parkedGate&&!r.Gate())parkedGate=false;
        if(armed&&(r.gas>0.||r.brake>0.||(std::abs(r.steer-old.steer)>.002||std::abs(r.steer)>.05)||((!touring||manual)&&r.clutch>.08)||
                   (r.Gate()&&!parkedGate)||Edge(Up)||Edge(Down)||Edge(Auto)))driving=true;
        startStop=Long(Ignition,!mapOpen&&stopped&&r.gas==0.,dt,ignition,.85);
        rescue=Long(OK,sos&&stopped&&!dx&&!dy&&r.gas==0.,dt,confirm,1.5);
        if(Edge(Sensitivity)&&stopped)range=(range+1)%3;
        highlight=std::max(0.,highlight-dt);
        if(dx||dy||Edge(OK))highlight=4.;
        const int request=Edge(Hazard)?2:Edge(Left)?-1:Edge(Right)?1:0;
        if(request){signal=signal==request?0:request;blink=0.;turned=false;}
        if(signal==1||signal==-1){
            if(signal*Steering()>.21)turned=true;
            if(turned&&std::abs(Steering())<.06){signal=0;turned=false;}
        }
        blink=std::fmod(blink+dt,.72);
        if(!driving)return;
        hold=std::max(0.,hold-dt);
        const int gate=r.Gate();
        if(touring){
            if(r.pad){Automatic();return;}
            if(Edge(Auto)){ToggleManual(speed,top);return;}
            if(!manual){hold=0.;return;}
        }
        if(gate!=old.Gate()&&!parkedGate&&(!touring||gate||manual)){
            manual=true;hold=0.;
            // Require a fresh selection after a direction conflict.
            gear=gate>top||(gate<0&&!stopped)||(gate>0&&speed<-.12)?0:gate;
        }
        if(!touring&&gate==0&&Edge(Auto)&&speed>=-.12){manual=false;hold=0.;}
        if(!manual&&Edge(Up)!=Edge(Down)&&speed>=-.12){
            gear=std::clamp((hold>0.?gear:std::max(1,actual))+(Edge(Up)?1:-1),1,top);
            hold=2.5;
        }
    }
    bool Override()const{return manual||hold>0.;}
    bool Neutral()const{return manual&&gear==0;}
    double Engage(double dt){
        // Friction zone from 80% to 15% pedal. Faster separation than take-up.
        const double t=std::clamp((.80-input.clutch)/.65,0.,1.);
        const double target=Neutral()?0.:t*t*(3.-2.*t);
        coupling+=std::clamp(target-coupling,-dt*46.,dt*8.);
        return Neutral()||t==0.?0.:coupling;
    }
    void Differentials(bool (&locks)[3],int click)const{
        for(int i=0;i<3;++i){
            if(Edge(Unlock))locks[i]=false;
            else if((pressed&Bit(i))||click==i)locks[i]=!locks[i];
        }
    }
    void View(bool& exterior,double speed,bool spareRed)const{
        if(spareRed&&Edge(Unlock))exterior=!exterior;
        else if((dx||dy)&&std::abs(speed)<.12)exterior=false;
    }
    int Select(int count){
        if(dx||dy)selection=(selection+count+dx-dy)%count;
        return Edge(OK)&&!dx&&!dy?selection:-1;
    }
};
}
