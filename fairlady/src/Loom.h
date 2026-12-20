#pragma once
#include "Rack.h"
#include "Studio.h"
#include <map>
#include <memory>

namespace fairlady::wiring {
enum Slot { Motor, Metering, Inlet, Boost, Header, Line, Branch, Box, Differential,
            Wheels, Body, Tool, Desk, Slots };
inline constexpr const wchar_t* names[]={L"Bloc",L"Alimentation",L"Admission",L"Turbo",L"Collecteur",
    L"Ligne A",L"Ligne B",L"Boîte",L"Pont",L"Pneus",L"Châssis",L"Accessoire",L"Console"};
inline constexpr const wchar_t* pins[]={L"Bloc",L"Admission",L"Sortie A",L"Turbo",L"Convertisseur",L"Boîte",
    L"Pneus",L"Caisse",L"Soupapes",L"Accessoire",L"Gauche",L"Droite",L"Supports",L"Sortie B"};
inline constexpr int stocks=int(std::size(cards))+2;
const wchar_t* Name(int stock);
struct Source {
    Patch patch{};
    studio::Spec spec{};
    VoiceDesign design{};
    bool Studio()const{return design.kernel==Kernel::Studio;}
    bool Mono()const{return design.kernel==Kernel::Mono;}
    bool GT()const{return design.kernel==Kernel::Twin||design.kernel==Kernel::Sport;}
    bool Split()const{return design.kernel==Kernel::Sport||(!Studio()&&!Mono()&&!GT()&&patch.sound.cylinders>0);}
    static Source Stock(int i);
    std::vector<Parameter> Controls(int slot);
};
struct Part {
    int stock=-1;
    bool connected=false;
    std::map<std::string,float> values;
    bool Active()const{return connected&&stock>=0;}
    Source Resolve(int slot)const;
};
struct Cord {
    int from,to;
    float gain=0; // dB
    bool invert=false;
};
struct Board {
    std::array<Part,Slots> parts{};
    std::array<int,2> feed{}; // collector, left, right, other line
    std::vector<Cord> cords;
    float trim=0;
    static bool Supports(int slot,int stock);
    void Fit(int slot,int stock,const Source* edited=nullptr);
    void Populate(int stock,const Source* edited=nullptr);
    void LongBlock(int stock);
    void Direct();
    void Connect(int from,int to);
    bool Ready()const;
    bool On(int slot)const{return parts[slot].Active();}
    std::vector<int> Inputs()const;
    std::vector<int> Outputs()const;
    bool Save(const std::filesystem::path& path)const;
    static bool Load(const std::filesystem::path& path,Board& result);
};
struct Program {
    struct Stage { int slot;Source voice; };
    std::vector<Stage> stages;
    void Compile();
    std::array<Source,Slots> nodes{};
    std::array<bool,Slots> wired{};
    Source engine;
    PowertrainConfig drive;
    studio::Spec vehicle;
    bool studioBox=false;
    bool ready=false,rolling=false,externalFuel=false;
    std::array<int,2> feed{}; // collector, left, right, other line
    std::vector<Cord> cords;
    float trim{};
    explicit Program(const Board&);
};
struct Clock {
    AudioControlFrame audio{};
    studio::Motion motion{};
};
class Bench {
    PowertrainSimulation sim;
    studio::Motion motion;
public:
    Clock clock{};
    void Reset(const Program&);
    void Step(const Program&,float dt,float gas,float brake,float grade,float dyno);
};
class Player {
    struct State;
    std::unique_ptr<State> state;
public:
    explicit Player(const Program&);
    ~Player();
    void Render(const Program&,const Clock&,float* stereo,std::size_t frames,AudioMeters& levels);
};
}
