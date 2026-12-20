#pragma once
#include "Ports.h"
#include <array>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

// Vehicle studio is a separate instrument. None of its configuration is
// serialized into the historical Fairlady component or Devil snapshots.
namespace fairlady::studio {
inline constexpr int tracks=8;
enum Track { Block, Injection, Intake, Rotor, Tail, Box, Tread, Shell };
enum Route { Nose, Rear, Structure, Outside, Direct };
inline constexpr const wchar_t* labels[]={L"Bloc",L"Distribution",L"Admission",L"Turbo",L"Sortie",L"Boîte",L"Roulement",L"Caisse"};
inline constexpr const wchar_t* routes[]={L"Avant",L"Arrière",L"Structure",L"Dehors",L"Direct"};
inline constexpr const wchar_t* surfaces[]={L"Asphalte",L"Béton",L"Gravier"};
inline constexpr const wchar_t* pages[]={L"Moteur",L"Collecteur",L"Air et ligne",L"Transmission",L"Pneus",L"Carrosserie",L"Couple"};
struct Strip {
    float gain{},pan{},hp=20,lp=18000;
    int route=Nose;
    bool mute{},solo{};
};
struct Spec {
    bool diesel=true, automatic=true, outside=false, colour=true, equal=false;
    int ground=0,tap=0; // Tail monitor: outlet, collector, turbine, before muffler
    int rearContacts{},externalCount{};
    float displacement{}; // External crankshaft, litres
    float bore=111.76f,stroke=111.76f,compression=16.7f,idle=700,limit=2600,flywheel=1.65f;
    // Acoustic estimates only. The first Ford revision had these paths off.
    float torsion=.74f, branches=.78f, lash=.46f, rack=.58f;
    float burn=23,spread=.06f,blockHz=104,loss=.25f;
    std::array<int,6> order{1,5,3,6,2,4};
    std::array<float,6> tube{.54f,.41f,.29f,.29f,.41f,.54f};
    float valve=130,diameter=47,collector=3.4f,turbine=.48f;
    float inlet=.33f,mouth=80,plenum=9,boost=.70f,spool=.40f;
    float down=1.55f,can=.787f,absorb=.48f,pipe=1.65f,boreOut=90;
    std::array<float,5> ratios{3.45f,2.25f,1.41f,1,0};
    float axle=4.30f,shift=.34f,mass=4200,drag=4.25f,stall=80.8f;
    float radius=.5095f,width=260,pressure=690,blocks=54,pattern=.19f,loadFront=.55f;
    float rough=.5f,rubber=.6f,contact=1,rolling=.013f;
    float glazing=.58f,seal=.67f,bodyHz=72,mount=23.5f,coupling=.48f;
    float aperture=0,wind=.35f,seat=.25f,impact=.34f,master=0;
    // Ford: estimated idle, digitised Ford curve, two published net anchors.
    std::array<float,10> rpm{700,1000,1200,1400,1600,1800,2000,2200,2400,2600};
    std::array<float,10> torque{275,433,479,512,536,546.4f,536,520,495,457.4f};
    std::array<Strip,tracks> strips{};
    int Count() const {return diesel?6:4;}
    int Gears() const {return automatic?4:5;}
    float Litres()const;
    float Torque(float speed)const;
    float Patch(int axleIndex)const; // metres of contact under one tyre
    float Primary(int cylinder)const;
};
struct Control {
    const char* key;
    const wchar_t *label,*unit,*hint;
    float *value,low,high;
    float Pos()const;
    void Set(float normalized);
};
Spec Factory(bool diesel);
std::vector<Control> Controls(Spec& s,int page);
bool Save(const std::filesystem::path& path,const Spec& s);
bool Load(const std::filesystem::path& path,Spec& s,std::wstring& error);

struct Motion {
    float rpm{},speed{},pedal{},brake{},boost{},torque{},shaft{},load{},fuel{},temp=400;
    float hold{},change{},clutch{},slip{},grade{},rotor{},air{};
    int gear=1,last=1;
    void Step(const Spec& s,float dt,float gas,float stop,float slope,float dyno=0,float combustion=-1);
};
struct Frame {Spec rig;Motion state;};
struct Levels {
    std::array<float,tracks> peak{},rms{};
    float output{},pre{},maxReduction{};
};
class Synth {
    struct Delay {
        std::array<float,2048> data{};
        unsigned pos{};
        float Tick(float x,float samples);
    };
    struct Mode {
        float a{},b{},k{},y{},z{};
        void Tune(float hz,float damp);
        float Tick(float x);
    };
    struct LP {
        float y{},k{};
        void Tune(float hz);
        float Tick(float x){return y+=k*(x-y);}
    };
    struct Channel { LP hp,lp,wall;float gain=0,l=0,r=0; };
    Channel channels[tracks]{};
    Delay runners[6],intake,down,pipe,can,returnLine;
    float reflection{},scatter[6]{};
    Mode ends,cover,head,front,rear;
    Mode block,clank,plenum,collector,caseMode,body,mount,breath;
    LP turbine,silencer,air,road,wind,click,dc[2],tire;
    float cycle{},rpm{},load{},speed{},boost{},shaft{},mesh{},rotor{},brake{};
    float wheel{},pump{},bump{},master{},prevJet{},prevBlock{};
    std::uint32_t seed=98341;
    float Noise();
    bool initialized=false;
    int lastGear=1;
public:
    void Render(const Frame& frame,float* stereo,std::size_t count,Levels& levels,wiring::Ports* ports=nullptr);
};
}
