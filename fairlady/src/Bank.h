#pragma once
#include "PowertrainSimulation.h"
#include "ProceduralAudioDSP.h"
#include "../oasis/VehicleEngineDsp.h"
#include <memory>

namespace fairlady {
enum class VehiclePreset {
    Z31July, Fairlady300ZX, Z31Eight, ChevyK10_1978, ChevyK10_62IDI, ChevyK10_6BT59,
    GT94, BigRed, FourTrax, XL500R, Civic, Ford300, Japan, F190, Backhoe, Berco, SPX,
    Viper, Gallardo, Cobra, Devil6, Devil8, Devil4, GTDevil
};
struct Recipe {
    VehiclePreset preset;
    const wchar_t *key, *name, *detail;
    // Only the OASIS previews have a nonzero bench mass.
    OASIS::VehicleLab::EngineModel model{};
    float idle{}, torqueNm{}, massKg{}, finalDrive{};
};
inline constexpr Recipe bank[] = {
    {VehiclePreset::Z31July,L"Z31_060_R2",L"Z31 · 17 juillet",L"1988  ·  V6 2,96 L turbo"},
    {VehiclePreset::Fairlady300ZX,L"300ZX_1988_TT",L"Z31 archive",L"1988  ·  V6 2,96 L turbo"},
    {VehiclePreset::Z31Eight,L"Z31_EIGHT",L"Z31 V8 · origine",L"2,96 L turbo  ·  8 cylindres"},
    {VehiclePreset::ChevyK10_1978,L"CHEVY_K10_1978_350",L"K10 1978 · 350",L"Réf. V8 berline / camion  ·  5,7 L"},
    {VehiclePreset::ChevyK10_62IDI,L"CHEVY_K10_GM_6.2_IDI",L"K10 · 6,2 IDI",L"V8 diesel  ·  injection indirecte"},
    {VehiclePreset::ChevyK10_6BT59,L"CHEVY_K10_6BT_5.9",L"K10 · 6BT",L"6 en ligne  ·  5,9 L turbo diesel"},
    {VehiclePreset::GT94,L"OASIS_GT94",L"GT94 · origine",L"V8 turbo  ·  3,5 L",OASIS::VehicleLab::EngineModel::PomonaV8,550,628,1280,2.95f},
    {VehiclePreset::BigRed,L"OASIS_BIGRED",L"Big Red 250",L"ATC  ·  monocylindre",OASIS::VehicleLab::EngineModel::BigRed250,920,23,320,8},
    {VehiclePreset::FourTrax,L"OASIS_FOURTRAX",L"FourTrax 300",L"TRX300FW  ·  monocylindre",OASIS::VehicleLab::EngineModel::FourTrax300,1150,25,355,8},
    {VehiclePreset::XL500R,L"OASIS_XL500R",L"XL500R",L"Moto  ·  monocylindre",OASIS::VehicleLab::EngineModel::XL500R,1200,39,235,5},
    {VehiclePreset::Civic,L"OASIS_CIVIC",L"Civic CX",L"D15  ·  4 cylindres",OASIS::VehicleLab::EngineModel::Civic1500,820,125,1040,4.058f},
    {VehiclePreset::Ford300,L"OASIS_FORD300",L"Ford 300",L"6 en ligne  ·  4,9 L",OASIS::VehicleLab::EngineModel::Ford300,700,360,1900,3.73f},
    {VehiclePreset::Japan,L"OASIS_L6",L"L6 Japan",L"6 en ligne  ·  4,9 L",OASIS::VehicleLab::EngineModel::L6_japan,750,360,1750,3.73f},
    {VehiclePreset::F190,L"OASIS_F190",L"Ford F190",L"6,6 L  ·  turbo diesel",OASIS::VehicleLab::EngineModel::FordDiesel66,700,546,4200,4.88f},
    {VehiclePreset::Backhoe,L"OASIS_3900",L"Pépine",L"3,9 L  ·  turbo diesel",OASIS::VehicleLab::EngineModel::Turbo3900,820,380,7400,12},
    {VehiclePreset::Berco,L"OASIS_GX390",L"Bercomac",L"GX390  ·  souffleur",OASIS::VehicleLab::EngineModel::GX390,2200,26,300,9},
    {VehiclePreset::SPX,L"OASIS_ROTAX",L"SPX · Rotax 657",L"Motomarine  ·  2 temps",OASIS::VehicleLab::EngineModel::Rotax657,1450,76,325,5},
    {VehiclePreset::Viper,L"DEVIL_VIPER",L"Viper RT/10",L"Réf. V10  ·  8 L  ·  54° / 90°"},
    {VehiclePreset::Gallardo,L"DEVIL_GALLARDO",L"Gallardo",L"V10  ·  5 L  ·  72°"},
    {VehiclePreset::Cobra,L"DEVIL_COBRA",L"Cobra · bloc seul",L"Réf. V8 sport  ·  passage 4"},
    {VehiclePreset::Devil6,L"DEVIL_Z31_V6",L"Z31 Devil V6",L"2,96 L turbo  ·  177 Hz"},
    {VehiclePreset::Devil8,L"DEVIL_Z31_V8",L"Z31 Devil V8",L"2,96 L turbo  ·  148 Hz"},
    {VehiclePreset::Devil4,L"DEVIL_V4",L"V4 Devil · atelier",L"Base à personnaliser  ·  1,48 L"},
    {VehiclePreset::GTDevil,L"OASIS_GT94_DEVIL",L"GT94 verte · Devil",L"V8 Devil  ·  habitacle OASIS",OASIS::VehicleLab::EngineModel::PomonaV8,550,628,1280,2.95f}
};
constexpr const Recipe& Entry(VehiclePreset id){ return bank[static_cast<unsigned>(id)]; }
constexpr bool Oasis(VehiclePreset id){ return Entry(id).massKg > 0; }
constexpr bool GranTurismo(VehiclePreset id){return id==VehiclePreset::GT94||id==VehiclePreset::GTDevil;}
constexpr bool Devil(VehiclePreset id){return id>=VehiclePreset::Viper && id<=VehiclePreset::Devil4;}
constexpr bool July(VehiclePreset id){return id==VehiclePreset::Z31July||Devil(id);}
// Display order is independent of stable factory keys. The old Legacy key
// remains readable by old manifests but does not occupy a card.
inline constexpr VehiclePreset cards[]={
    VehiclePreset::Viper,VehiclePreset::Gallardo,VehiclePreset::Cobra,VehiclePreset::ChevyK10_1978,
    VehiclePreset::Devil6,VehiclePreset::Devil8,VehiclePreset::Devil4,VehiclePreset::GTDevil,
    VehiclePreset::Z31July,VehiclePreset::Z31Eight,VehiclePreset::ChevyK10_62IDI,VehiclePreset::ChevyK10_6BT59,
    VehiclePreset::GT94,VehiclePreset::BigRed,VehiclePreset::FourTrax,VehiclePreset::XL500R,
    VehiclePreset::Civic,VehiclePreset::Ford300,VehiclePreset::Japan,VehiclePreset::F190,
    VehiclePreset::Backhoe,VehiclePreset::Berco,VehiclePreset::SPX
};
void BuildFactoryPreset(VehiclePreset id, PowertrainConfig& config, AudioParameters& audio);
AudioControlFrame Capture(const PowertrainSimulation& simulation);

// Additional controls used only by the native OASIS instruments in the lab.
// The unedited BankVoice API remains the reference for regression tests.
struct Native {
    OASIS::VehicleLab::EngineSoundProfile engine{};
    float accessory=1,mechanical=1,jet=1,tool=1,fan=5,swivel=0,deflector=0,hoist=0;
    float yaw=0,grip=1,pavement=1,body=1;
    int cabin=0,opening=0;
    bool outside=false;
};
// The component compiler instantiates algorithms, never a vehicle ID.
enum class Kernel { Classic, July, Mono, Twin, Sport, Studio };
enum class Response { Flat, Fan, ThreeWheel, FourWheel, Motorcycle, Truck, Hydraulic };
struct VoiceDesign {
    Kernel kernel{};
    Response response{};
    static VoiceDesign From(VehiclePreset id);
};
class BankVoice {
public:
    explicit BankVoice(VehiclePreset id);
    BankVoice(VoiceDesign design,const Native& native);
    ~BankVoice();
    void Render(float* stereo, std::size_t frames, const AudioControlFrame& frame,
                const AudioParameters& p, AudioMeters& meters, float* monitor,const Native* native=nullptr,wiring::Ports* ports=nullptr);
private:
    struct State;
    std::unique_ptr<State> state;
};
}
