#pragma once
#include "LocalProfile.h"
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <future>
#include <sstream>
#include <string>
#include <string_view>

namespace OASIS {
enum class HapticAction : unsigned {
    CaptureSaved, SurfaceEnter, SurfaceSlide, SurfaceExit, ShuttleBoot, ShuttleIgnition, RotorReverse, ShuttleJet, ShuttleFan, DustGlass, DustHull, MenuDetent, ToolPush, ToolClick, ToolLevel, ToolSelect, ToolAdjust, ToolSnap, ToolLimit, ToolSet, ToolAux, ToolSaved, ToolDenied, Grab, Release, ToolCycle, Recenter, GravityOn, GravityOff, Posture, Noclip, BranchGrab, BranchRelease, Landing, Walk, Turn, LightSwitch, DoorHandle, DoorOpen, DoorClose, DoorLock, LiftCall, LiftFloor, LiftStop, Key, BookGrab, BookPage, ShipBoard, ShipOff, ShipGrip, ShipRelease, ThrustDelta, ShipAccel, ShipTurn, AirBrake, ShipAssist, TravelOn, TravelOff, SeekTravel, ShipLight, ShipLeave, VehicleBoard, VehicleIgnition, VehicleStart, VehicleStop, VehicleStall, VehicleRestart, GearUp, GearDown, GearNeutral, GearReverse, ClutchIn, ClutchDrop, VehicleAccel, VehicleBrake, WheelLift, WheelLand, Misfire, Redline, RoadImpact, EngineSteady, VehicleLight, LampDetach, LampAttach, VehicleLeave, Basalt, Scoria, LaserEnter, LaserCutting, LaserExit, CutComplete, Fragment, Projectile, Mug, FragmentGrab, GlassBreak, HeldImpact, MembraneEnter, MembraneContact, MembraneExit, PortalEnter, PortalExit, RainHand, Wind, Thunder, Insects, Count
};
struct HapticActionInfo {const char* key;const char* label;int preset,gain;};
inline constexpr std::array<HapticActionInfo,unsigned(HapticAction::Count)> HapticActions{{
    {"capture","CAPTURE SAVED",1,32},
    {"surface_enter","SURFACE ENTER",1,16},
    {"surface_slide","SURFACE SLIDE",5,0},
    {"surface_exit","SURFACE EXIT",1,12},
    {"shuttle_boot","SHIP BOOT",7,40},
    {"shuttle_ignition","SHIP IGNITION",4,70},
    {"rotor_reverse","ROTOR REVERSE",3,60},
    {"shuttle_jet","SHIP JET STEADY",0,0},
    {"shuttle_fan","SHIP FAN STEADY",0,0},
    {"dust_glass","GLASS IMPACT",1,15},
    {"dust_hull","HULL IMPACT",6,35},
    {"menu_detent","MENU DETENT",2,22},
    {"tool.push","TOOL PUSH",1,35},
    {"tool.click","TOOL CLICK",2,25},
    {"tool.level","MENU LEVEL",2,25},
    {"tool.select","MENU SELECT",2,20},
    {"tool.adjust","SLIDER STEP",1,10},
    {"tool.snap","SLIDER SNAP",2,30},
    {"tool.limit","SLIDER LIMIT",1,25},
    {"tool.set","SET",7,35},
    {"tool.aux","AUX",2,25},
    {"tool.saved","SET SAVED",7,30},
    {"tool.denied","SET DENIED",7,20},
    {"player.grab","OBJECT GRAB",2,25},
    {"player.release","OBJECT RELEASE",2,10},
    {"player.tool","TOOL CHANGE",3,25},
    {"player.recenter","RECENTER",1,15},
    {"player.gravity_on","GRAVITY ON",6,25},
    {"player.gravity_off","GRAVITY OFF",7,20},
    {"player.posture","POSTURE",1,15},
    {"player.noclip","NOCLIP",2,15},
    {"player.branch_grab","BRANCH GRAB",3,35},
    {"player.branch_release","BRANCH RELEASE",2,15},
    {"player.landing","LANDING",6,40},
    {"player.walk","WALK",0,0},
    {"player.turn","TURN",0,0},
    {"building.light","LIGHT SWITCH",2,30},
    {"building.handle","DOOR HANDLE",3,25},
    {"building.door_open","DOOR OPEN",1,15},
    {"building.door_close","DOOR CLOSE",6,35},
    {"building.lock","DOOR LOCK",3,40},
    {"building.lift_call","LIFT CALL",1,30},
    {"building.lift_floor","LIFT FLOOR",2,25},
    {"building.lift_stop","LIFT STOP",6,15},
    {"building.key","KEYBOARD",2,10},
    {"book.grab","BOOK GRAB",1,15},
    {"book.page","BOOK PAGE",2,8},
    {"ship.board","SHIP BOARD",3,35},
    {"ship.off","SHIP POWER OFF",4,30},
    {"ship.grip","SHIP GRIP",2,25},
    {"ship.release","SHIP RELEASE",2,10},
    {"ship.thrust_delta","TURBINE DELTA",4,65},
    {"ship.accel","SHIP ACCEL",4,55},
    {"ship.turn","SHIP TURN",4,50},
    {"ship.brake","AIR BRAKE",6,40},
    {"ship.assist","SHIP ASSIST",1,15},
    {"ship.travel_on","TRAVEL X4",4,50},
    {"ship.travel_off","TRAVEL X1",1,20},
    {"ship.seek_travel","SEEK TRAVEL",2,30},
    {"ship.light","SHIP LIGHT",2,25},
    {"ship.leave","SHIP LEAVE",3,25},
    {"vehicle.board","VEHICLE BOARD",3,35},
    {"vehicle.ignition","VEHICLE CONTACT",2,25},
    {"vehicle.start","VEHICLE START",4,55},
    {"vehicle.stop","VEHICLE STOP",6,25},
    {"vehicle.stall","VEHICLE STALL",6,50},
    {"vehicle.restart","VEHICLE RESTART",4,50},
    {"vehicle.gear_up","GEAR UP",3,45},
    {"vehicle.gear_down","GEAR DOWN",3,45},
    {"vehicle.neutral","GEAR NEUTRAL",2,25},
    {"vehicle.reverse","GEAR REVERSE",3,45},
    {"vehicle.clutch_in","CLUTCH IN",2,15},
    {"vehicle.clutch_drop","CLUTCH DROP",6,60},
    {"vehicle.accel","VEHICLE ACCEL",4,40},
    {"vehicle.brake","VEHICLE BRAKE",4,40},
    {"vehicle.wheel_lift","WHEEL LIFT",6,30},
    {"vehicle.wheel_land","WHEEL LAND",6,55},
    {"vehicle.misfire","ENGINE MISFIRE",1,25},
    {"vehicle.redline","ENGINE REDLINE",8,30},
    {"vehicle.road","ROAD IMPACT",6,35},
    {"vehicle.steady","ENGINE STEADY",5,0},
    {"vehicle.light","VEHICLE LIGHT",2,25},
    {"vehicle.lamp_detach","LAMP DETACH",3,35},
    {"vehicle.lamp_attach","LAMP ATTACH",3,35},
    {"vehicle.leave","VEHICLE LEAVE",3,25},
    {"laser.basalt","BASALT ON",2,20},
    {"laser.scoria","SCORIA ON",2,20},
    {"laser.contact","LASER CONTACT",1,25},
    {"laser.cutting","LASER CUTTING",5,20},
    {"laser.exit","LASER EXIT",2,10},
    {"laser.cut","CUT COMPLETE",8,60},
    {"laser.fragment","FRAGMENT",6,40},
    {"object.projectile","PROJECTILE",6,50},
    {"object.mug","MUG SHOT",1,35},
    {"object.grab","FRAGMENT GRAB",3,25},
    {"object.glass","GLASS BREAK",8,55},
    {"object.impact","HELD IMPACT",6,40},
    {"world.membrane_in","MEMBRANE IN",6,35},
    {"world.membrane","MEMBRANE TOUCH",5,15},
    {"world.membrane_out","MEMBRANE OUT",1,25},
    {"world.portal_in","PORTAL ENTER",4,35},
    {"world.portal_out","PORTAL EXIT",7,25},
    {"world.rain_hand","RAIN HAND",1,0},
    {"world.wind","WIND",0,0},
    {"world.thunder","THUNDER",4,0},
    {"world.insects","INSECTS",0,0}
}};
struct HapticSegment {
    // wave, start Hz, end Hz, ms, attack, decay, sustain %, release, relative gain
    std::array<int,9> v{0,110,110,30,2,8,30,16,100};
    static constexpr std::array<int,9> lo{0,20,20,10,0,0,0,0,0},hi{3,400,400,2000,2000,2000,100,2000,100};
    void Set(unsigned k,int n){v[k]=std::clamp(n,lo[k],hi[k]);}
    float Envelope(float ms)const noexcept{
        if(ms<0||ms>=v[3])return 0;
        float a=float(std::min(v[4],v[3])),r=float(std::min(v[7],v[3]-int(a))),d=float(std::min(v[5],v[3]-int(a)-int(r))),s=.01f*v[6],e=s;
        if(a>0&&ms<a)e=ms/a;else if(d>0&&ms<a+d)e=1-(1-s)*(ms-a)/d;else if(r>0&&ms>v[3]-r)e=s*(v[3]-ms)/r;
        return std::clamp(e*.01f*v[8],0.f,1.f);
    }
    float Frequency(float ms)const noexcept{return v[1]+(v[2]-v[1])*std::clamp(ms/v[3],0.f,1.f);}
    float Signal(float ms)const noexcept{
        const float p=6.28318530718f*.001f*ms*(v[1]+.5f*(v[2]-v[1])*ms/v[3]);float w=std::sin(p);
        if(v[0]==1)w=2.f/3.14159265f*std::asin(w);else if(v[0]==2)w=w>=0?1.f:-1.f;else if(v[0]==3)w=std::sin(ms*12.9898f)*std::cos(ms*7.179f);
        return w*Envelope(ms);
    }
};
struct HapticPreset {
    std::string name;
    std::array<HapticSegment,8> segments{};
    int count=1,repeats=1,gap=0;
    int Period()const noexcept{int n=gap;for(int i=0;i<count;++i)n+=segments[i].v[3];return n;}
    int Duration()const noexcept{return Period()*repeats-gap;}
    const HapticSegment* At(float& ms)const noexcept{
        if(ms<0||ms>=Duration())return nullptr;ms=std::fmod(ms,float(Period()));
        for(int i=0;i<count;++i){if(ms<segments[i].v[3])return &segments[i];ms-=segments[i].v[3];}return nullptr;
    }
    float Envelope(float ms)const noexcept{auto* s=At(ms);return s?s->Envelope(ms):0;}
    float Signal(float ms)const noexcept{auto* s=At(ms);return s?s->Signal(ms):0;}
};
struct HapticBinding{int preset=0,gain=0,restore=50;};
class HapticLibrary{
    std::filesystem::path file_;
    std::future<bool> writer_;
    bool dirty_=false,loaded_=false;
    uint64_t due_=0;
    unsigned revision_=0;
    int masterGain_=300,backend_=1; // diagnostic baseline: CORE, 3x gain
    std::array<HapticPreset,64> presets_{};
    std::array<HapticBinding,HapticActions.size()> bindings_{};
    std::array<bool,HapticActions.size()> connected_{};
    void Seed(int id,const char* name,int hz,int ms,int a,int d,int s,int r,int w=0){
        auto& p=presets_[id];p.name=name;p.segments[0].v={w,hz,hz,ms,a,d,s,r,100};
    }
    std::string Serialize()const{
        std::ostringstream o;o<<"version=1\nmaster_gain="<<masterGain_<<"\nbackend="<<backend_<<'\n';
        for(unsigned i=1;i<presets_.size();++i){const auto& p=presets_[i];
            if(p.name.empty())continue;
            o<<"p."<<i<<".name="<<p.name<<'\n'<<"p."<<i<<".count="<<p.count<<'\n'<<"p."<<i<<".repeats="<<p.repeats<<'\n'<<"p."<<i<<".gap="<<p.gap<<'\n';
            for(int j=0;j<p.count;++j)for(unsigned k=0;k<9;++k)o<<"p."<<i<<".s"<<j<<'.'<<k<<'='<<p.segments[j].v[k]<<'\n';
        }
        for(unsigned i=0;i<bindings_.size();++i){auto& b=bindings_[i];o<<"a."<<HapticActions[i].key<<'='<<b.preset<<','<<b.gain<<','<<b.restore<<'\n';}
        return o.str();
    }
public:
    HapticLibrary(){
        Seed(1,"TOC",110,30,2,8,30,16);Seed(2,"CLICK",220,20,1,5,20,12);Seed(3,"CLACK",150,75,2,15,45,35);Seed(4,"RUMBLE",65,240,25,45,65,65);
        Seed(5,"BUZZ",180,120,8,8,85,15);Seed(6,"THUMP",80,130,4,20,60,90);Seed(7,"DOUBLE TOC",120,30,2,8,30,16);presets_[7].repeats=2;presets_[7].gap=50;Seed(8,"CRACKLE",150,180,3,20,55,80,3);
        for(unsigned i=0;i<bindings_.size();++i){auto& a=HapticActions[i];bindings_[i]={a.preset,a.gain,a.gain?a.gain:50};}
    }
    ~HapticLibrary(){if(writer_.valid())try{if(!writer_.get())dirty_=true;}catch(...){dirty_=true;}if(dirty_&&!file_.empty())try{auto data=Serialize();WriteLocalProfile(file_,[&](auto& o){o<<data;});}catch(...){}}
    void Changed(){dirty_=true;due_=GetTickCount64()+600;++revision_;}
    unsigned Revision()const noexcept{return revision_;}
    int MasterGain()const noexcept{return masterGain_;}
    int Backend()const noexcept{return backend_;} // 0 auto, 1 core
    void SetMasterGain(int n){n=std::clamp(n,0,500);if(n!=masterGain_){masterGain_=n;Changed();}}
    void SetBackend(int n){n=std::clamp(n,0,1);if(n!=backend_){backend_=n;Changed();}}
    bool Loaded()const noexcept{return loaded_;}
    void MarkConnected(unsigned id){if(id<connected_.size())connected_[id]=true;}
    bool Connected(unsigned id)const{return id<connected_.size()&&connected_[id];}
    void Import(unsigned action,HapticPreset preset,int gain){const unsigned id=9u+action;if(action>=12u||id>=presets_.size())return;presets_[id]=std::move(preset);bindings_[action]={int(id),gain,gain?gain:50};Changed();}
    void Load(const std::filesystem::path& path){
        file_=path;if(file_.empty())return;
        ReadLocalProfile(file_,[&](std::string_view key,std::string_view val){
            if(key=="version"){loaded_=val=="1";return;}
            if(key=="master_gain"||key=="backend"){int n;if(ProfileInt(val,n)){if(key=="master_gain")masterGain_=std::clamp(n,0,500);else backend_=std::clamp(n,0,1);}return;}
            if(key.starts_with("p.")){
                key.remove_prefix(2);auto sep=key.find('.');int id=0;
                if(sep==key.npos||!ProfileInt(key.substr(0,sep),id)||id<=0||id>=int(presets_.size()))return;
                auto& p=presets_[id];key.remove_prefix(sep+1);int n=0;
                if(key=="name"){if(val.size()<=16&&val.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789 _-")==val.npos)p.name=val.empty()?"PRESET "+std::to_string(id):std::string(val);return;}
                if(!ProfileInt(val,n))return;
                if(key=="count")p.count=std::clamp(n,1,8);else if(key=="repeats")p.repeats=std::clamp(n,1,6);else if(key=="gap")p.gap=std::clamp(n,0,2000);
                else if(key.starts_with("s")){key.remove_prefix(1);sep=key.find('.');int j,k;if(sep!=key.npos&&ProfileInt(key.substr(0,sep),j)&&ProfileInt(key.substr(sep+1),k)&&j>=0&&j<8&&k>=0&&k<9)p.segments[j].Set(unsigned(k),n);}
            }else if(key.starts_with("a.")){
                key.remove_prefix(2);for(unsigned i=0;i<HapticActions.size();++i)if(key==HapticActions[i].key){
                    auto p=val.find(','),q=p==val.npos?val.npos:val.find(',',p+1);int id,g,r;
                    if(p!=val.npos&&q!=val.npos&&ProfileInt(val.substr(0,p),id)&&ProfileInt(val.substr(p+1,q-p-1),g)&&ProfileInt(val.substr(q+1),r)&&id>=0&&id<int(presets_.size()))bindings_[i]={id,std::clamp(g,0,100),std::clamp(r,1,100)};break;
                }
            }
        });for(auto& b:bindings_)if(b.preset&&!Preset(b.preset))b.preset=0;
    }
    bool FlushDue(bool force=false){
        if(writer_.valid()&&writer_.wait_for(std::chrono::milliseconds(0))==std::future_status::ready){
            try{if(!writer_.get()){dirty_=true;due_=GetTickCount64()+1000;return false;}}catch(...){dirty_=true;due_=GetTickCount64()+1000;return false;}
        }
        if(!dirty_||file_.empty()||writer_.valid()||(!force&&GetTickCount64()<due_))return true;
        try{auto data=Serialize();auto path=file_;writer_=std::async(std::launch::async,[path,data=std::move(data)](){return WriteLocalProfile(path,[&](auto& o){o<<data;});});dirty_=false;return true;}catch(...){due_=GetTickCount64()+1000;return false;}
    }
    const HapticPreset* Preset(int id)const noexcept{return id>0&&id<int(presets_.size())&&!presets_[id].name.empty()?&presets_[id]:nullptr;}
    HapticPreset* EditPreset(int id)noexcept{return const_cast<HapticPreset*>(Preset(id));}
    const char* Name(int id)const noexcept{auto* p=Preset(id);return p?p->name.c_str():"NO HAPTIC";}
    unsigned PresetCount()const noexcept{unsigned n=0;for(unsigned i=1;i<presets_.size();++i)if(Preset(i))++n;return n;}
    int PresetAt(unsigned row)const noexcept{for(unsigned i=1;i<presets_.size();++i)if(Preset(i)){if(!row--)return int(i);}return 0;}
    int New(int source=1){for(int i=21;i<int(presets_.size());++i)if(!Preset(i)){presets_[i]=Preset(source)?*Preset(source):HapticPreset{};presets_[i].name="PRESET "+std::to_string(i);Changed();return i;}return 0;}
    void Delete(int id){if(id<21||!Preset(id))return;presets_[id]={};for(auto& b:bindings_)if(b.preset==id)b.preset=0;Changed();}
    HapticBinding& Binding(unsigned i){return bindings_[i];}
    const HapticBinding& Binding(unsigned i)const{return bindings_[i];}
    void Mute(unsigned i){auto& b=bindings_[i];if(b.gain){b.restore=b.gain;b.gain=0;}else b.gain=b.restore;Changed();}
    void Gain(unsigned i,int step){auto& b=bindings_[i];int n=std::clamp(b.gain+step,0,100);if(n==b.gain)return;if(b.gain)b.restore=b.gain;b.gain=n;if(n)b.restore=n;Changed();}
    void Bind(unsigned i,int step){auto& b=bindings_[i];int id=b.preset;for(unsigned k=0;k<presets_.size();++k){id=(id+step+int(presets_.size()))%int(presets_.size());if(!id||Preset(id)){b.preset=id;Changed();return;}}}
};
}
