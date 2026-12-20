#pragma once
#include "PowertrainSimulation.h"
#include "ProceduralAudioDSP.h"
#include "../oasis/VehicleEngineDsp.h"
#include <memory>

namespace fairlady {
enum class VehiclePreset {
    Z31July, Fairlady300ZX, Z31Eight, ChevyK10_1978, ChevyK10_62IDI, ChevyK10_6BT59,
    GT94, BigRed, FourTrax, XL500R, Civic, Ford300, Japan, F190, Backhoe, Berco, SPX
};
struct Recipe {
    VehiclePreset preset;
    const wchar_t *key, *name, *detail;
    // No engine model for the six native Fairlady presets.
    OASIS::VehicleLab::EngineModel model{};
    float idle{}, torqueNm{}, massKg{}, finalDrive{};
};
inline constexpr Recipe bank[] = {
    {VehiclePreset::Z31July,L"Z31_060_R2",L"Z31 · 17 juillet",L"1988  ·  V6 2,96 L turbo"},
    {VehiclePreset::Fairlady300ZX,L"300ZX_1988_TT",L"Z31 Legacy",L"1988  ·  V6 2,96 L turbo"},
    {VehiclePreset::Z31Eight,L"Z31_EIGHT",L"Z31 V8",L"2,96 L turbo  ·  8 cylindres"},
    {VehiclePreset::ChevyK10_1978,L"CHEVY_K10_1978_350",L"K10 1978 · 350",L"V8 5,7 L  ·  4 corps  ·  TH350"},
    {VehiclePreset::ChevyK10_62IDI,L"CHEVY_K10_GM_6.2_IDI",L"K10 · 6,2 IDI",L"V8 diesel  ·  injection indirecte"},
    {VehiclePreset::ChevyK10_6BT59,L"CHEVY_K10_6BT_5.9",L"K10 · 6BT",L"6 en ligne  ·  5,9 L turbo diesel"},
    {VehiclePreset::GT94,L"OASIS_GT94",L"GT94 verte",L"V8 turbo  ·  3,5 L",OASIS::VehicleLab::EngineModel::PomonaV8,550,628,1280,2.95f},
    {VehiclePreset::BigRed,L"OASIS_BIGRED",L"Big Red 250",L"ATC  ·  monocylindre",OASIS::VehicleLab::EngineModel::BigRed250,920,23,320,8},
    {VehiclePreset::FourTrax,L"OASIS_FOURTRAX",L"FourTrax 300",L"TRX300FW  ·  monocylindre",OASIS::VehicleLab::EngineModel::FourTrax300,1150,25,355,8},
    {VehiclePreset::XL500R,L"OASIS_XL500R",L"XL500R",L"Moto  ·  monocylindre",OASIS::VehicleLab::EngineModel::XL500R,1200,39,235,5},
    {VehiclePreset::Civic,L"OASIS_CIVIC",L"Civic CX",L"D15  ·  4 cylindres",OASIS::VehicleLab::EngineModel::Civic1500,820,125,1040,4.058f},
    {VehiclePreset::Ford300,L"OASIS_FORD300",L"Ford 300",L"6 en ligne  ·  4,9 L",OASIS::VehicleLab::EngineModel::Ford300,700,360,1900,3.73f},
    {VehiclePreset::Japan,L"OASIS_L6",L"L6 Japan",L"6 en ligne  ·  4,9 L",OASIS::VehicleLab::EngineModel::L6_japan,750,360,1750,3.73f},
    {VehiclePreset::F190,L"OASIS_F190",L"Ford F190",L"6,6 L  ·  turbo diesel",OASIS::VehicleLab::EngineModel::FordDiesel66,700,546,4200,4.88f},
    {VehiclePreset::Backhoe,L"OASIS_3900",L"Pépine",L"3,9 L  ·  turbo diesel",OASIS::VehicleLab::EngineModel::Turbo3900,820,380,7400,12},
    {VehiclePreset::Berco,L"OASIS_GX390",L"Bercomac",L"GX390  ·  souffleur",OASIS::VehicleLab::EngineModel::GX390,2200,26,300,9},
    {VehiclePreset::SPX,L"OASIS_ROTAX",L"SPX · Rotax 657",L"Motomarine  ·  2 temps",OASIS::VehicleLab::EngineModel::Rotax657,1450,76,325,5}
};
constexpr const Recipe& Entry(VehiclePreset id){ return bank[static_cast<unsigned>(id)]; }
constexpr bool Oasis(VehiclePreset id){ return Entry(id).massKg > 0; }
void BuildFactoryPreset(VehiclePreset id, PowertrainConfig& config, AudioParameters& audio);
AudioControlFrame Capture(const PowertrainSimulation& simulation);

class BankVoice {
public:
    explicit BankVoice(VehiclePreset id);
    ~BankVoice();
    void Render(float* stereo, std::size_t frames, const AudioControlFrame& frame,
                const AudioParameters& p, AudioMeters& meters, float* monitor);
private:
    struct State;
    std::unique_ptr<State> state;
};
}
