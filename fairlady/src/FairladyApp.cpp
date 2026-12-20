#include "FairladyApp.h"
#include "Workshop.h"
#include "Reprise.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <iomanip>
#include <iterator>
#include <sstream>
#include <utility>
#include <vector>

#include <shellapi.h>

#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "dxgi.lib")
#pragma comment(lib, "d2d1.lib")
#pragma comment(lib, "dwrite.lib")
#pragma comment(lib, "windowscodecs.lib")

namespace fairlady {
namespace {
constexpr float kCanvasW = 1920.0f;
constexpr float kCanvasH = 1080.0f;
constexpr float kPi = 3.14159265358979323846f;
bool PointInRect(float x, float y, const D2D1_RECT_F& r) {
    return x >= r.left && x <= r.right && y >= r.top && y <= r.bottom;
}

D2D1_COLOR_F Color(float r, float g, float b, float a = 1.0f) {
    return D2D1::ColorF(r, g, b, a);
}

std::wstring Fixed(float value, int decimals = 0) {
    std::wostringstream ss;
    ss << std::fixed << std::setprecision(decimals) << value;
    return ss.str();
}

LRESULT CALLBACK WindowProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam) {
    FairladyApp* app = reinterpret_cast<FairladyApp*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (message == WM_NCCREATE) {
        auto* create = reinterpret_cast<CREATESTRUCTW*>(lParam);
        app = reinterpret_cast<FairladyApp*>(create->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(app));
    }

    return app ? app->HandleMessage(hwnd, message, wParam, lParam)
               : DefWindowProcW(hwnd, message, wParam, lParam);
}

float Snap(float value, float grid) {
    if (grid <= 0.0f) return value;
    return std::round(value / grid) * grid;
}

float NormalizeRange(float value, float lo, float hi) {
    return std::clamp((value - lo) / std::max(0.000001f, hi - lo), 0.0f, 1.0f);
}

float LinearToDb(float value) {
    return 20.0f * std::log10(std::max(value, 1.0e-6f));
}

float Wrap01Visual(float value) {
    value = std::fmod(value, 1.0f);
    return value < 0.0f ? value + 1.0f : value;
}

float EvaluateCylinderWaveVisual(float phase, const EngineWaveConfig& config) {
    const float p = Wrap01Visual(phase);
    constexpr float twoPi = 2.0f * kPi;
    switch (config.waveform) {
        case CylinderWaveform::Sine:
            return std::cos(twoPi * p);
        case CylinderWaveform::Square:
            return std::sin(twoPi * p) >= 0.0f ? 1.0f : -1.0f;
        case CylinderWaveform::Saw:
            return 1.0f - 2.0f * p;
        case CylinderWaveform::PressurePulse: {
            const int harmonics = std::clamp(config.harmonicCount, 1, 96);
            const float widthCycles = std::clamp(config.combustionDurationDegrees / 720.0f, 0.008f, 0.35f);
            float sum = 0.0f;
            float norm = 0.0f;
            for (int h = 1; h <= harmonics; ++h) {
                const float hf = static_cast<float>(h);
                const float weight = std::exp(-0.5f * std::pow(twoPi * hf * widthCycles * 0.36f, 2.0f));
                sum += weight * std::cos(twoPi * hf * p);
                norm += weight;
            }
            return norm > 1.0e-6f ? sum / norm : 0.0f;
        }
        case CylinderWaveform::DieselDirectPulse: {
            const int harmonics = std::clamp(config.harmonicCount, 1, 96);
            const float widthCycles = std::clamp(config.combustionDurationDegrees / 720.0f, 0.006f, 0.18f);
            float sum = 0.0f;
            float norm = 0.0f;
            for (int h = 1; h <= harmonics; ++h) {
                const float hf = static_cast<float>(h);
                const float fast = std::exp(-0.5f * std::pow(twoPi * hf * widthCycles * 0.22f, 2.0f));
                const float burn = 0.48f * std::exp(-0.5f * std::pow(twoPi * hf * widthCycles * 0.62f, 2.0f));
                const float weight = fast + burn;
                sum += weight * std::cos(twoPi * hf * p - 0.12f * hf);
                norm += weight;
            }
            return norm > 1.0e-6f ? sum / norm : 0.0f;
        }
        case CylinderWaveform::DieselIndirectPulse: {
            const int harmonics = std::clamp(config.harmonicCount, 1, 96);
            const float widthCycles = std::clamp(config.combustionDurationDegrees / 720.0f, 0.010f, 0.24f);
            const float transferDelay = 18.0f / 720.0f;
            float sum = 0.0f;
            float norm = 0.0f;
            for (int h = 1; h <= harmonics; ++h) {
                const float hf = static_cast<float>(h);
                const float pre = 0.42f * std::exp(-0.5f * std::pow(twoPi * hf * widthCycles * 0.32f, 2.0f));
                const float main = std::exp(-0.5f * std::pow(twoPi * hf * widthCycles * 0.78f, 2.0f));
                sum += pre * std::cos(twoPi * hf * p) + main * std::cos(twoPi * hf * (p - transferDelay));
                norm += pre + main;
            }
            return norm > 1.0e-6f ? sum / norm : 0.0f;
        }
        case CylinderWaveform::HarmonicBank:
        default: {
            const int count = std::clamp(config.harmonicCount, 1, static_cast<int>(kMaxHarmonics));
            float sum = 0.0f;
            float norm = 0.0f;
            for (int i = 0; i < count; ++i) {
                const float amplitude = std::clamp(config.harmonicAmplitude[static_cast<std::size_t>(i)], -2.0f, 2.0f);
                const float phaseRadians = config.harmonicPhaseDegrees[static_cast<std::size_t>(i)] * kPi / 180.0f;
                const float harmonic = static_cast<float>(i + 1);
                sum += amplitude * std::cos(twoPi * harmonic * p + phaseRadians);
                norm += std::abs(amplitude);
            }
            return norm > 1.0e-6f ? sum / norm : 0.0f;
        }
    }
}

std::wstring AudioBusName(AudioBus bus) {
    switch (bus) {
        case AudioBus::BlockRadiation: return L"BLOCK RADIATION";
        case AudioBus::IntakeMouth: return L"INTAKE MOUTH";
        case AudioBus::Tailpipe: return L"TAILPIPE";
        case AudioBus::TurboHousing: return L"TURBO HOUSING";
        case AudioBus::ConverterHousing: return L"CONVERTER HOUSING";
        case AudioBus::TransmissionCase: return L"TRANSMISSION CASE";
        case AudioBus::TireRoad: return L"TIRE / ROAD";
        case AudioBus::Count: break;
    }
    return L"UNKNOWN";
}

std::wstring WaveformName(CylinderWaveform waveform) {
    switch (waveform) {
        case CylinderWaveform::Sine: return L"SINE";
        case CylinderWaveform::Square: return L"SQUARE";
        case CylinderWaveform::Saw: return L"SAW";
        case CylinderWaveform::PressurePulse: return L"PRESSURE PULSE";
        case CylinderWaveform::HarmonicBank: return L"HARMONIC BANK";
        case CylinderWaveform::DieselDirectPulse: return L"DIESEL DIRECT";
        case CylinderWaveform::DieselIndirectPulse: return L"DIESEL IDI";
    }
    return L"?";
}

std::wstring WaveStageName(WaveStage stage) {
    switch (stage) {
        case WaveStage::CylinderSource: return L"CYLINDER SOURCE";
        case WaveStage::BlockForce: return L"PISTON → BLOCK FORCE";
        case WaveStage::BlockRadiation: return L"BLOCK RADIATION";
        case WaveStage::IntakeRunner: return L"INTAKE RUNNERS";
        case WaveStage::IntakeMouth: return L"INTAKE MOUTH";
        case WaveStage::TurboInducer: return L"TURBO INDUCER";
        case WaveStage::TurboDiffuser: return L"TURBO DIFFUSER";
        case WaveStage::TurboVolute: return L"TURBO VOLUTE";
        case WaveStage::TurboChargePipe: return L"CHARGE PIPE";
        case WaveStage::TurboIntercooler: return L"INTERCOOLER OUT";
        case WaveStage::ExhaustRunner: return L"EXHAUST RUNNERS";
        case WaveStage::ExhaustManifold: return L"EXHAUST MANIFOLD";
        case WaveStage::TurbineOutlet: return L"EXHAUST OUTLET";
        case WaveStage::Downpipe: return L"DOWNPIPE";
        case WaveStage::MufflerChamber1: return L"MUFFLER CHAMBER 1";
        case WaveStage::MufflerChamber2: return L"MUFFLER CHAMBER 2";
        case WaveStage::Tailpipe: return L"TAILPIPE";
        case WaveStage::TurboHousing: return L"TURBO HOUSING";
        case WaveStage::ConverterHousing: return L"CONVERTER HOUSING";
        case WaveStage::TransmissionCase: return L"TRANSMISSION CASE";
        case WaveStage::TireRoad: return L"TIRE / ROAD";
        case WaveStage::FinalMix: return L"FINAL MIX";
        case WaveStage::Count: break;
    }
    return L"UNKNOWN";
}

AudioBus BusForStage(WaveStage stage) {
    switch (stage) {
        case WaveStage::CylinderSource:
        case WaveStage::BlockForce:
        case WaveStage::BlockRadiation: return AudioBus::BlockRadiation;
        case WaveStage::IntakeRunner:
        case WaveStage::IntakeMouth:
        case WaveStage::TurboInducer:
        case WaveStage::TurboDiffuser:
        case WaveStage::TurboVolute:
        case WaveStage::TurboChargePipe:
        case WaveStage::TurboIntercooler: return AudioBus::IntakeMouth;
        case WaveStage::ExhaustRunner:
        case WaveStage::ExhaustManifold:
        case WaveStage::TurbineOutlet:
        case WaveStage::Downpipe:
        case WaveStage::MufflerChamber1:
        case WaveStage::MufflerChamber2:
        case WaveStage::Tailpipe: return AudioBus::Tailpipe;
        case WaveStage::TurboHousing: return AudioBus::TurboHousing;
        case WaveStage::ConverterHousing: return AudioBus::ConverterHousing;
        case WaveStage::TransmissionCase: return AudioBus::TransmissionCase;
        case WaveStage::TireRoad: return AudioBus::TireRoad;
        case WaveStage::FinalMix: return AudioBus::BlockRadiation;
        case WaveStage::Count: break;
    }
    return AudioBus::BlockRadiation;
}

std::wstring WaveStageDomain(WaveStage stage) {
    switch (stage) {
        case WaveStage::CylinderSource:
        case WaveStage::IntakeRunner:
        case WaveStage::TurboInducer:
        case WaveStage::TurboDiffuser:
        case WaveStage::TurboVolute:
        case WaveStage::TurboChargePipe:
        case WaveStage::TurboIntercooler:
        case WaveStage::ExhaustRunner:
        case WaveStage::ExhaustManifold:
        case WaveStage::TurbineOutlet:
        case WaveStage::Downpipe:
        case WaveStage::MufflerChamber1:
        case WaveStage::MufflerChamber2: return L"GAS PRESSURE WAVE";
        case WaveStage::BlockForce: return L"STRUCTURE FORCE / VELOCITY";
        case WaveStage::BlockRadiation:
        case WaveStage::IntakeMouth:
        case WaveStage::Tailpipe:
        case WaveStage::TurboHousing:
        case WaveStage::ConverterHousing:
        case WaveStage::TransmissionCase:
        case WaveStage::TireRoad:
        case WaveStage::FinalMix: return L"AIR PRESSURE AT RADIATOR";
        case WaveStage::Count: break;
    }
    return L"—";
}

std::wstring WaveStageSource(WaveStage stage) {
    switch (stage) {
        case WaveStage::CylinderSource: return L"Burned fuel energy / cylinder event → pressure pulse harmonic bank.";
        case WaveStage::BlockForce: return L"Cylinder pressure × piston area, projected through the bank geometry.";
        case WaveStage::BlockRadiation: return L"Block structural mode driven only by piston force.";
        case WaveStage::IntakeRunner: return L"Pressure change at each intake-valve event, delayed by runner length.";
        case WaveStage::IntakeMouth: return L"Runner waves excite the plenum; the mouth radiates the resulting gas wave.";
        case WaveStage::TurboInducer: return L"Convected eddies, tip leakage and map-bound surge/choke at the compressor eye.";
        case WaveStage::TurboDiffuser: return L"Inducer pressure field delayed through the radial diffuser and its annular mode.";
        case WaveStage::TurboVolute: return L"Diffuser wave plus blade-field interaction at the fixed volute tongue.";
        case WaveStage::TurboChargePipe: return L"Volute outlet pressure wave propagated through the charge-pipe geometry.";
        case WaveStage::TurboIntercooler: return L"Charge wave after intercooler volume, core loss and post-cooler pipe.";
        case WaveStage::ExhaustRunner: return L"Cylinder pressure released at exhaust-valve opening.";
        case WaveStage::ExhaustManifold: return L"Delayed runner waves sum and reflect in the collector volume.";
        case WaveStage::TurbineOutlet: return L"Manifold pressure wave after the optional turbine interface; direct outlet when naturally aspirated.";
        case WaveStage::Downpipe: return L"Turbine-outlet gas wave delayed and attenuated by downpipe geometry.";
        case WaveStage::MufflerChamber1: return L"Downpipe wave transmitted/reflected at chamber 1 impedance step.";
        case WaveStage::MufflerChamber2: return L"Chamber 1 output through the interconnect into chamber 2.";
        case WaveStage::Tailpipe: return L"Chamber 2 gas wave radiated by the tailpipe opening.";
        case WaveStage::TurboHousing: return L"Blade loading within audio band plus explicit non-zero shaft imbalance only.";
        case WaveStage::ConverterHousing: return L"Pump/turbine blade pressure difference × transmitted torque × slip.";
        case WaveStage::TransmissionCase: return L"Gear tooth contact force transmitted by shafts/bearings to the case.";
        case WaveStage::TireRoad: return L"No contact excitation model: source remains zero.";
        case WaveStage::FinalMix: return L"Sum of radiating endpoints after mixer gains; creates no source.";
        case WaveStage::Count: break;
    }
    return L"—";
}

std::wstring WaveStageDestination(WaveStage stage) {
    switch (stage) {
        case WaveStage::CylinderSource: return L"splits to piston/block, intake event and exhaust valve paths";
        case WaveStage::BlockForce: return L"block structural resonator";
        case WaveStage::BlockRadiation: return L"air → listener / final mixer";
        case WaveStage::IntakeRunner: return L"plenum resonator";
        case WaveStage::IntakeMouth: return L"air → listener / final mixer";
        case WaveStage::TurboInducer: return L"diffuser";
        case WaveStage::TurboDiffuser: return L"volute / tongue";
        case WaveStage::TurboVolute: return L"charge pipe";
        case WaveStage::TurboChargePipe: return L"intercooler core";
        case WaveStage::TurboIntercooler: return L"intake plenum / intake-mouth radiator";
        case WaveStage::ExhaustRunner: return L"collector / manifold";
        case WaveStage::ExhaustManifold: return L"turbine pressure interface";
        case WaveStage::TurbineOutlet: return L"downpipe";
        case WaveStage::Downpipe: return L"muffler chamber 1";
        case WaveStage::MufflerChamber1: return L"interconnect → chamber 2";
        case WaveStage::MufflerChamber2: return L"tailpipe";
        case WaveStage::Tailpipe: return L"air → listener / final mixer";
        case WaveStage::TurboHousing:
        case WaveStage::ConverterHousing:
        case WaveStage::TransmissionCase:
        case WaveStage::TireRoad: return L"air → listener / final mixer";
        case WaveStage::FinalMix: return L"XAudio2 output";
        case WaveStage::Count: break;
    }
    return L"—";
}

struct PhysicalUiParameter {
    std::wstring label;
    std::wstring value;
    float normalized = 0.0f;
    bool active = true;
};

int PhysicalParameterCount(AudioBus bus) {
    switch (bus) {
        case AudioBus::BlockRadiation: return 17;
        case AudioBus::IntakeMouth: return 7;
        case AudioBus::Tailpipe: return 20;
        case AudioBus::TurboHousing: return 37;
        case AudioBus::ConverterHousing: return 5;
        case AudioBus::TransmissionCase: return 8;
        case AudioBus::TireRoad: return 0;
        case AudioBus::Count: break;
    }
    return 0;
}

int PhysicalParameterPageCount(AudioBus bus) {
    return std::max(1, (PhysicalParameterCount(bus) + 4) / 5);
}

PhysicalUiParameter DescribePhysicalParameter(AudioBus bus, int slot, const AudioParameters& p) {
    PhysicalUiParameter out{L"UNUSED", L"—", 0.0f, false};
    switch (bus) {
        case AudioBus::BlockRadiation:
            switch (slot) {
                case 0: out = {L"CYLINDER WAVEFORM", WaveformName(p.engine.waveform), static_cast<float>(static_cast<int>(p.engine.waveform)) / 4.0f, true}; break;
                case 1: out = {L"HARMONIC COUNT", std::to_wstring(p.engine.harmonicCount), NormalizeRange(static_cast<float>(p.engine.harmonicCount), 1.0f, static_cast<float>(kMaxHarmonics)), true}; break;
                case 2: out = {L"COMBUSTION DURATION", Fixed(p.engine.combustionDurationDegrees) + L" deg", NormalizeRange(p.engine.combustionDurationDegrees, 18.0f, 180.0f), true}; break;
                case 3: out = {L"PRESSURE LIMIT", Fixed(p.engine.peakCylinderPressurePa / 1.0e6f, 2) + L" MPa", NormalizeRange(p.engine.peakCylinderPressurePa, 2.0e6f, 12.0e6f), true}; break;
                case 4: out = {L"BORE", Fixed(p.engine.boreM * 1000.0f, 1) + L" mm", NormalizeRange(p.engine.boreM, 0.050f, 0.130f), true}; break;
                case 5: out = {L"DISPLACEMENT", Fixed(p.engine.displacementL, 2) + L" L", NormalizeRange(p.engine.displacementL, 0.25f, 8.0f), true}; break;
                case 6: out = {L"FUEL LHV", Fixed(p.engine.fuelLowerHeatingValueJPerKg / 1.0e6f, 1) + L" MJ/kg", NormalizeRange(p.engine.fuelLowerHeatingValueJPerKg, 30.0e6f, 55.0e6f), true}; break;
                case 7: out = {L"COMBUSTION EFFICIENCY", Fixed(p.engine.combustionEfficiency * 100.0f, 1) + L" %", NormalizeRange(p.engine.combustionEfficiency, 0.05f, 0.50f), true}; break;
                case 8: out = {L"PRESSURE CONVERSION", Fixed(p.engine.pressureConversionEfficiency * 100.0f, 1) + L" %", NormalizeRange(p.engine.pressureConversionEfficiency, 0.02f, 0.50f), true}; break;
                case 9: out = {L"EXHAUST VALVE EVENT", Fixed(p.engine.exhaustValveOpenDegreesAfterFire) + L" deg ATDC", NormalizeRange(p.engine.exhaustValveOpenDegreesAfterFire, 60.0f, 220.0f), true}; break;
                case 10: out = {L"INTAKE EVENT BEFORE FIRE", Fixed(p.engine.intakeValveEventDegreesBeforeFire) + L" deg", NormalizeRange(p.engine.intakeValveEventDegreesBeforeFire, 240.0f, 520.0f), true}; break;
                case 11: out = {L"BLOCK MODAL FREQUENCY", Fixed(p.engine.blockModalFrequencyHz) + L" Hz", NormalizeRange(p.engine.blockModalFrequencyHz, 70.0f, 1200.0f), true}; break;
                case 12: out = {L"BLOCK DAMPING", Fixed(p.engine.blockDampingRatio, 2), NormalizeRange(p.engine.blockDampingRatio, 0.01f, 0.80f), true}; break;
                case 13: out = {L"BLOCK MASS", Fixed(p.engine.blockMassKg) + L" kg", NormalizeRange(p.engine.blockMassKg, 60.0f, 420.0f), true}; break;
                case 14: out = {L"BLOCK RADIATION", Fixed(p.engine.blockRadiationEfficiency * 100.0f) + L" %", NormalizeRange(p.engine.blockRadiationEfficiency, 0.0f, 0.50f), true}; break;
                case 15: out = {L"BANK ANGLE", Fixed(p.engine.bankAngleDegrees, 1) + L" deg", NormalizeRange(p.engine.bankAngleDegrees, 0.0f, 180.0f), true}; break;
                case 16: out = {L"BLOCK RADIATOR NORMAL", Fixed(p.engine.blockRadiatorNormalDegrees, 1) + L" deg", NormalizeRange(p.engine.blockRadiatorNormalDegrees, -180.0f, 180.0f), true}; break;
            }
            break;
        case AudioBus::IntakeMouth:
            switch (slot) {
                case 0: out = {L"RUNNER LENGTH", Fixed(p.intake.runnerLengthM, 3) + L" m", NormalizeRange(p.intake.runnerLengthM, 0.08f, 1.50f), true}; break;
                case 1: out = {L"RUNNER DIAMETER", Fixed(p.intake.runnerDiameterM * 1000.0f) + L" mm", NormalizeRange(p.intake.runnerDiameterM, 0.018f, 0.090f), true}; break;
                case 2: out = {L"PLENUM VOLUME", Fixed(p.intake.plenumVolumeM3 * 1000.0f, 2) + L" L", NormalizeRange(p.intake.plenumVolumeM3, 0.0008f, 0.016f), true}; break;
                case 3: out = {L"PLENUM NECK LENGTH", Fixed(p.intake.plenumNeckLengthM, 3) + L" m", NormalizeRange(p.intake.plenumNeckLengthM, 0.02f, 0.45f), true}; break;
                case 4: out = {L"MOUTH DIAMETER", Fixed(p.intake.mouthDiameterM * 1000.0f) + L" mm", NormalizeRange(p.intake.mouthDiameterM, 0.030f, 0.180f), true}; break;
                case 5: out = {L"WALL LOSS", Fixed(p.intake.wallLossNepersPerM, 2) + L" Np/m", NormalizeRange(p.intake.wallLossNepersPerM, 0.0f, 2.0f), true}; break;
                case 6: out = {L"MOUTH RADIATION", Fixed(p.intake.radiationEfficiency * 100.0f) + L" %", NormalizeRange(p.intake.radiationEfficiency, 0.0f, 0.50f), true}; break;
            }
            break;
        case AudioBus::Tailpipe:
            switch (slot) {
                case 0: out = {L"EXHAUST RUNNER LENGTH", Fixed(p.exhaust.runnerLengthM, 3) + L" m", NormalizeRange(p.exhaust.runnerLengthM, 0.08f, 1.80f), true}; break;
                case 1: out = {L"RUNNER DIAMETER", Fixed(p.exhaust.runnerDiameterM * 1000.0f) + L" mm", NormalizeRange(p.exhaust.runnerDiameterM, 0.018f, 0.090f), true}; break;
                case 2: out = {L"MANIFOLD VOLUME", Fixed(p.exhaust.manifoldVolumeM3 * 1000.0f, 2) + L" L", NormalizeRange(p.exhaust.manifoldVolumeM3, 0.0005f, 0.020f), true}; break;
                case 3: out = {L"MANIFOLD OUTLET", Fixed(p.exhaust.manifoldOutletDiameterM * 1000.0f) + L" mm", NormalizeRange(p.exhaust.manifoldOutletDiameterM, 0.025f, 0.110f), true}; break;
                case 4: out = {L"MANIFOLD NECK LENGTH", Fixed(p.exhaust.manifoldNeckLengthM, 3) + L" m", NormalizeRange(p.exhaust.manifoldNeckLengthM, 0.02f, 0.50f), true}; break;
                case 5: out = {L"DOWNPIPE LENGTH", Fixed(p.exhaust.downpipeLengthM, 2) + L" m", NormalizeRange(p.exhaust.downpipeLengthM, 0.15f, 2.50f), true}; break;
                case 6: out = {L"DOWNPIPE DIAMETER", Fixed(p.exhaust.downpipeDiameterM * 1000.0f) + L" mm", NormalizeRange(p.exhaust.downpipeDiameterM, 0.030f, 0.130f), true}; break;
                case 7: out = {L"EXHAUST WALL LOSS", Fixed(p.exhaust.wallLossNepersPerM, 2) + L" Np/m", NormalizeRange(p.exhaust.wallLossNepersPerM, 0.0f, 2.0f), true}; break;
                case 8: out = {L"TURBINE PRESSURE PASS", Fixed(p.exhaust.turbinePressureTransmissionAtFullLoad * 100.0f) + L" %", NormalizeRange(p.exhaust.turbinePressureTransmissionAtFullLoad, 0.05f, 1.0f), true}; break;
                case 9: out = {L"CHAMBER 1 LENGTH", Fixed(p.exhaust.chamber1LengthM, 2) + L" m", NormalizeRange(p.exhaust.chamber1LengthM, 0.10f, 1.00f), true}; break;
                case 10: out = {L"CHAMBER 1 DIAMETER", Fixed(p.exhaust.chamber1DiameterM * 1000.0f) + L" mm", NormalizeRange(p.exhaust.chamber1DiameterM, 0.08f, 0.42f), true}; break;
                case 11: out = {L"CHAMBER 1 ABSORPTION", Fixed(p.exhaust.chamber1Absorption * 100.0f) + L" %", NormalizeRange(p.exhaust.chamber1Absorption, 0.0f, 0.96f), true}; break;
                case 12: out = {L"INTERCONNECT LENGTH", Fixed(p.exhaust.interconnectLengthM, 2) + L" m", NormalizeRange(p.exhaust.interconnectLengthM, 0.03f, 1.00f), true}; break;
                case 13: out = {L"INTERCONNECT DIAMETER", Fixed(p.exhaust.interconnectDiameterM * 1000.0f) + L" mm", NormalizeRange(p.exhaust.interconnectDiameterM, 0.015f, 0.120f), true}; break;
                case 14: out = {L"CHAMBER 2 LENGTH", Fixed(p.exhaust.chamber2LengthM, 2) + L" m", NormalizeRange(p.exhaust.chamber2LengthM, 0.10f, 1.00f), true}; break;
                case 15: out = {L"CHAMBER 2 DIAMETER", Fixed(p.exhaust.chamber2DiameterM * 1000.0f) + L" mm", NormalizeRange(p.exhaust.chamber2DiameterM, 0.08f, 0.42f), true}; break;
                case 16: out = {L"CHAMBER 2 ABSORPTION", Fixed(p.exhaust.chamber2Absorption * 100.0f) + L" %", NormalizeRange(p.exhaust.chamber2Absorption, 0.0f, 0.96f), true}; break;
                case 17: out = {L"TAILPIPE LENGTH", Fixed(p.exhaust.tailpipeLengthM, 2) + L" m", NormalizeRange(p.exhaust.tailpipeLengthM, 0.10f, 2.00f), true}; break;
                case 18: out = {L"TAILPIPE DIAMETER", Fixed(p.exhaust.tailpipeDiameterM * 1000.0f) + L" mm", NormalizeRange(p.exhaust.tailpipeDiameterM, 0.025f, 0.140f), true}; break;
                case 19: out = {L"TAILPIPE RADIATION", Fixed(p.exhaust.tailpipeRadiationEfficiency * 100.0f) + L" %", NormalizeRange(p.exhaust.tailpipeRadiationEfficiency, 0.0f, 0.50f), true}; break;
            }
            break;
        case AudioBus::TurboHousing:
            switch (slot) {
                case 0: out = {L"MAIN BLADES", std::to_wstring(p.turbo.compressorBladeCount), NormalizeRange(static_cast<float>(p.turbo.compressorBladeCount), 4.0f, 20.0f), true}; break;
                case 1: out = {L"SPLITTER BLADES", std::to_wstring(p.turbo.compressorSplitterBladeCount), NormalizeRange(static_cast<float>(p.turbo.compressorSplitterBladeCount), 0.0f, 16.0f), true}; break;
                case 2: out = {L"TURBINE BLADES", std::to_wstring(p.turbo.turbineBladeCount), NormalizeRange(static_cast<float>(p.turbo.turbineBladeCount), 4.0f, 28.0f), true}; break;
                case 3: out = {L"INDUCER DIAMETER", Fixed(p.turbo.compressorInducerDiameterM * 1000.0f, 1) + L" mm", NormalizeRange(p.turbo.compressorInducerDiameterM, 0.025f, 0.110f), true}; break;
                case 4: out = {L"EXDUCER DIAMETER", Fixed(p.turbo.compressorExducerDiameterM * 1000.0f, 1) + L" mm", NormalizeRange(p.turbo.compressorExducerDiameterM, 0.035f, 0.140f), true}; break;
                case 5: out = {L"TIP CLEARANCE", Fixed(p.turbo.compressorTipClearanceM * 1000.0f, 3) + L" mm", NormalizeRange(p.turbo.compressorTipClearanceM, 0.00005f, 0.00120f), true}; break;
                case 6: out = {L"DIFFUSER OUTER DIAMETER", Fixed(p.turbo.diffuserOuterDiameterM * 1000.0f) + L" mm", NormalizeRange(p.turbo.diffuserOuterDiameterM, 0.045f, 0.220f), true}; break;
                case 7: out = {L"DIFFUSER WIDTH", Fixed(p.turbo.diffuserPassageWidthM * 1000.0f, 1) + L" mm", NormalizeRange(p.turbo.diffuserPassageWidthM, 0.002f, 0.025f), true}; break;
                case 8: out = {L"DIFFUSER VANES", std::to_wstring(p.turbo.diffuserVaneCount), NormalizeRange(static_cast<float>(p.turbo.diffuserVaneCount), 0.0f, 32.0f), true}; break;
                case 9: out = {L"VOLUTE OUTLET", Fixed(p.turbo.voluteOutletDiameterM * 1000.0f) + L" mm", NormalizeRange(p.turbo.voluteOutletDiameterM, 0.030f, 0.150f), true}; break;
                case 10: out = {L"TONGUE CLEARANCE", Fixed(p.turbo.voluteTongueClearanceM * 1000.0f, 1) + L" mm", NormalizeRange(p.turbo.voluteTongueClearanceM, 0.001f, 0.025f), true}; break;
                case 11: out = {L"INLET DUCT LENGTH", Fixed(p.turbo.inletDuctLengthM, 2) + L" m", NormalizeRange(p.turbo.inletDuctLengthM, 0.05f, 1.50f), true}; break;
                case 12: out = {L"INLET DUCT DIAMETER", Fixed(p.turbo.inletDuctDiameterM * 1000.0f) + L" mm", NormalizeRange(p.turbo.inletDuctDiameterM, 0.035f, 0.180f), true}; break;
                case 13: out = {L"CHARGE PIPE LENGTH", Fixed(p.turbo.chargePipeLengthM, 2) + L" m", NormalizeRange(p.turbo.chargePipeLengthM, 0.08f, 2.50f), true}; break;
                case 14: out = {L"CHARGE PIPE DIAMETER", Fixed(p.turbo.chargePipeDiameterM * 1000.0f) + L" mm", NormalizeRange(p.turbo.chargePipeDiameterM, 0.030f, 0.140f), true}; break;
                case 15: out = {L"INTERCOOLER VOLUME", Fixed(p.turbo.intercoolerVolumeM3 * 1000.0f, 2) + L" L", NormalizeRange(p.turbo.intercoolerVolumeM3, 0.0005f, 0.030f), true}; break;
                case 16: out = {L"CORE HYDRAULIC DIAMETER", Fixed(p.turbo.intercoolerHydraulicDiameterM * 1000.0f, 2) + L" mm", NormalizeRange(p.turbo.intercoolerHydraulicDiameterM, 0.001f, 0.018f), true}; break;
                case 17: out = {L"INTERCOOLER WAVE LOSS", Fixed(p.turbo.intercoolerLoss * 100.0f) + L" %", NormalizeRange(p.turbo.intercoolerLoss, 0.0f, 0.96f), true}; break;
                case 18: out = {L"POST-COOLER LENGTH", Fixed(p.turbo.postIntercoolerLengthM, 2) + L" m", NormalizeRange(p.turbo.postIntercoolerLengthM, 0.05f, 2.0f), true}; break;
                case 19: out = {L"POST-COOLER DIAMETER", Fixed(p.turbo.postIntercoolerDiameterM * 1000.0f) + L" mm", NormalizeRange(p.turbo.postIntercoolerDiameterM, 0.030f, 0.150f), true}; break;
                case 20: out = {L"SURGE FLOW COEFFICIENT", Fixed(p.turbo.surgeFlowCoefficient, 4), NormalizeRange(p.turbo.surgeFlowCoefficient, 0.005f, 0.100f), true}; break;
                case 21: out = {L"CHOKE FLOW COEFFICIENT", Fixed(p.turbo.chokeFlowCoefficient, 4), NormalizeRange(p.turbo.chokeFlowCoefficient, 0.040f, 0.300f), true}; break;
                case 22: out = {L"INDUCER TURBULENCE COUPLING", Fixed(p.turbo.inducerTurbulenceEfficiency, 3), NormalizeRange(p.turbo.inducerTurbulenceEfficiency, 0.0f, 0.20f), true}; break;
                case 23: out = {L"TIP LEAKAGE COUPLING", Fixed(p.turbo.tipLeakageEfficiency, 3), NormalizeRange(p.turbo.tipLeakageEfficiency, 0.0f, 0.15f), true}; break;
                case 24: out = {L"BLADE LOADING COUPLING", Fixed(p.turbo.bladeLoadingEfficiency, 3), NormalizeRange(p.turbo.bladeLoadingEfficiency, 0.0f, 0.08f), true}; break;
                case 25: out = {L"VOLUTE TONGUE COUPLING", Fixed(p.turbo.voluteTongueEfficiency, 3), NormalizeRange(p.turbo.voluteTongueEfficiency, 0.0f, 0.10f), true}; break;
                case 26: out = {L"SURGE PULSATION COUPLING", Fixed(p.turbo.surgePulsationEfficiency, 3), NormalizeRange(p.turbo.surgePulsationEfficiency, 0.0f, 0.30f), true}; break;
                case 27: out = {L"CHOKE TURBULENCE COUPLING", Fixed(p.turbo.chokeTurbulenceEfficiency, 3), NormalizeRange(p.turbo.chokeTurbulenceEfficiency, 0.0f, 0.20f), true}; break;
                case 28: out = {L"INTAKE-MOUTH RADIATION", Fixed(p.turbo.ductRadiationEfficiency * 100.0f) + L" %", NormalizeRange(p.turbo.ductRadiationEfficiency, 0.0f, 0.30f), true}; break;
                case 29: out = {L"HOUSING RADIATION", Fixed(p.turbo.housingRadiationEfficiency * 100.0f) + L" %", NormalizeRange(p.turbo.housingRadiationEfficiency, 0.0f, 0.40f), true}; break;
                case 30: out = {L"HOUSING MODE", Fixed(p.turbo.housingModalFrequencyHz) + L" Hz", NormalizeRange(p.turbo.housingModalFrequencyHz, 300.0f, 14000.0f), true}; break;
                case 31: out = {L"HOUSING DAMPING", Fixed(p.turbo.housingDampingRatio, 2), NormalizeRange(p.turbo.housingDampingRatio, 0.01f, 0.80f), true}; break;
                case 32: out = {L"IMBALANCE MASS", Fixed(p.turbo.imbalanceMassKg * 1.0e6f, 3) + L" mg", NormalizeRange(p.turbo.imbalanceMassKg, 0.0f, 10.0e-6f), true}; break;
                case 33: out = {L"ECCENTRICITY", Fixed(p.turbo.eccentricityM * 1.0e6f, 3) + L" µm", NormalizeRange(p.turbo.eccentricityM, 0.0f, 25.0e-6f), true}; break;
                case 34: out = {L"THERMAL CLEARANCE START", Fixed(p.turbo.thermalClearanceStartK) + L" K", NormalizeRange(p.turbo.thermalClearanceStartK, 320.0f, 900.0f), true}; break;
                case 35: out = {L"THERMAL ECCENTRICITY", Fixed(p.turbo.thermalEccentricityPerK * 1.0e6f, 4) + L" µm/K", NormalizeRange(p.turbo.thermalEccentricityPerK, 0.0f, 0.08e-6f), true}; break;
                case 36: out = {L"BLADE FLOW MODULATION", Fixed(p.turbo.bladeFlowModulationDepth * 100.0f) + L" %", NormalizeRange(p.turbo.bladeFlowModulationDepth, 0.0f, 0.65f), true}; break;
            }
            break;
        case AudioBus::ConverterHousing:
            switch (slot) {
                case 0: out = {L"PUMP BLADES", std::to_wstring(p.converter.pumpBladeCount), NormalizeRange(static_cast<float>(p.converter.pumpBladeCount), 8.0f, 48.0f), true}; break;
                case 1: out = {L"TURBINE BLADES", std::to_wstring(p.converter.turbineBladeCount), NormalizeRange(static_cast<float>(p.converter.turbineBladeCount), 8.0f, 48.0f), true}; break;
                case 2: out = {L"HOUSING MODE", Fixed(p.converter.housingModalFrequencyHz) + L" Hz", NormalizeRange(p.converter.housingModalFrequencyHz, 80.0f, 4200.0f), true}; break;
                case 3: out = {L"HOUSING DAMPING", Fixed(p.converter.housingDampingRatio, 2), NormalizeRange(p.converter.housingDampingRatio, 0.01f, 0.80f), true}; break;
                case 4: out = {L"HOUSING RADIATION", Fixed(p.converter.housingRadiationEfficiency * 100.0f) + L" %", NormalizeRange(p.converter.housingRadiationEfficiency, 0.0f, 0.40f), true}; break;
            }
            break;
        case AudioBus::TransmissionCase:
            switch (slot) {
                case 0: out = {L"1ST DRIVING TEETH", std::to_wstring(p.transmission.drivingToothCount[0]), NormalizeRange(static_cast<float>(p.transmission.drivingToothCount[0]), 8.0f, 48.0f), true}; break;
                case 1: out = {L"2ND DRIVING TEETH", std::to_wstring(p.transmission.drivingToothCount[1]), NormalizeRange(static_cast<float>(p.transmission.drivingToothCount[1]), 8.0f, 48.0f), true}; break;
                case 2: out = {L"3RD DRIVING TEETH", std::to_wstring(p.transmission.drivingToothCount[2]), NormalizeRange(static_cast<float>(p.transmission.drivingToothCount[2]), 8.0f, 48.0f), true}; break;
                case 3: out = {L"4TH DRIVING TEETH", std::to_wstring(p.transmission.drivingToothCount[3]), NormalizeRange(static_cast<float>(p.transmission.drivingToothCount[3]), 8.0f, 48.0f), true}; break;
                case 4: out = {L"GEAR PITCH RADIUS", Fixed(p.transmission.gearPitchRadiusM * 1000.0f) + L" mm", NormalizeRange(p.transmission.gearPitchRadiusM, 0.015f, 0.150f), true}; break;
                case 5: out = {L"CASE MODE", Fixed(p.transmission.caseModalFrequencyHz) + L" Hz", NormalizeRange(p.transmission.caseModalFrequencyHz, 100.0f, 10000.0f), true}; break;
                case 6: out = {L"CASE DAMPING", Fixed(p.transmission.caseDampingRatio, 2), NormalizeRange(p.transmission.caseDampingRatio, 0.01f, 0.80f), true}; break;
                case 7: out = {L"CASE RADIATION", Fixed(p.transmission.caseRadiationEfficiency * 100.0f) + L" %", NormalizeRange(p.transmission.caseRadiationEfficiency, 0.0f, 0.40f), true}; break;
            }
            break;
        case AudioBus::TireRoad:
        case AudioBus::Count:
            break;
    }
    return out;
}

} // namespace

FairladyApp::~FairladyApp() {
    audio_.Shutdown();
    LeaveFullscreen();
    ReleaseDeviceResources();
    CoUninitialize();
}

int FairladyApp::Run(HINSTANCE instance, int showCommand) {
    if (!userLibrary_.Initialize()) {
        MessageBoxW(nullptr,L"Impossible d’ouvrir la bibliothèque Fairlady dans LocalAppData.",L"Fairlady",MB_ICONERROR);
        return 1;
    }
    if (!CreateMainWindow(instance, showCommand)) return 1;
    if (!InitializeGraphics()) {
        MessageBoxW(hwnd_, L"Initialisation DirectX 11 / Direct2D impossible.", L"Fairlady Lab", MB_ICONERROR);
        return 2;
    }

    audio_.Initialize(); // Non-fatal: the visual/mechanical lab remains usable without an audio device.
    RefreshVehicleAssetPacks();
    activeVisualPackIndex_ = -1;
    ApplyPreset(VehiclePreset::Viper);
    activeView_ = AppView::Bank;
    DragAcceptFiles(hwnd_, TRUE);
    lastFrame_ = std::chrono::steady_clock::now();

    const std::wstring commandLine = GetCommandLineW();
    exclusiveRequested_ = commandLine.find(L"--windowed") == std::wstring::npos;
    if (exclusiveRequested_) EnterExclusiveFullscreen();

    MSG msg{};
    while (running_) {
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) {
                running_ = false;
                break;
            }
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        if (!running_) break;

        const auto now = std::chrono::steady_clock::now();
        float dt = std::chrono::duration<float>(now - lastFrame_).count();
        lastFrame_ = now;
        dt = std::clamp(dt, 0.0f, 0.05f);
        Update(dt);
        Render();
    }
    return static_cast<int>(msg.wParam);
}

bool FairladyApp::CreateMainWindow(HINSTANCE instance, int showCommand) {
    const wchar_t* className = L"FairladyLabWindowClass";
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = WindowProc;
    wc.hInstance = instance;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = reinterpret_cast<HBRUSH>(GetStockObject(BLACK_BRUSH));
    wc.lpszClassName = className;
    if (!RegisterClassExW(&wc) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) return false;

    RECT work{};
    SystemParametersInfoW(SPI_GETWORKAREA,0,&work,0);
    const LONG width=std::max(640L,std::min({1920L,work.right-work.left-40L,(work.bottom-work.top-80L)*16L/9L}));
    RECT rect{0,0,width,width*9L/16L};
    AdjustWindowRect(&rect, WS_OVERLAPPEDWINDOW, FALSE);
    hwnd_ = CreateWindowExW(
        0, className, L"OASIS — Fairlady Lab",
        WS_OVERLAPPEDWINDOW,
        CW_USEDEFAULT, CW_USEDEFAULT,
        rect.right - rect.left, rect.bottom - rect.top,
        nullptr, nullptr, instance, this);
    if (!hwnd_) return false;
    ShowWindow(hwnd_, showCommand);
    UpdateWindow(hwnd_);
    return true;
}

bool FairladyApp::InitializeGraphics() {
    if (FAILED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED))) return false;

    if (FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, d2dFactory_.GetAddressOf()))) return false;
    if (FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                                   reinterpret_cast<IUnknown**>(dwriteFactory_.GetAddressOf())))) return false;

    HRESULT wicHr = CoCreateInstance(CLSID_WICImagingFactory2, nullptr, CLSCTX_INPROC_SERVER,
                                     IID_PPV_ARGS(wicFactory_.GetAddressOf()));
    if (FAILED(wicHr)) {
        wicHr = CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                                 IID_PPV_ARGS(wicFactory_.GetAddressOf()));
    }
    if (FAILED(wicHr)) return false;

    UINT flags = D3D11_CREATE_DEVICE_BGRA_SUPPORT;
#ifdef _DEBUG
    flags |= D3D11_CREATE_DEVICE_DEBUG;
#endif
    const D3D_FEATURE_LEVEL requested[] = {D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0};
    D3D_FEATURE_LEVEL actual{};
    HRESULT hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, flags,
                                   requested, static_cast<UINT>(std::size(requested)),
                                   D3D11_SDK_VERSION, d3dDevice_.GetAddressOf(), &actual,
                                   d3dContext_.GetAddressOf());
    if (FAILED(hr)) {
        hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, flags,
                               requested, static_cast<UINT>(std::size(requested)),
                               D3D11_SDK_VERSION, d3dDevice_.GetAddressOf(), &actual,
                               d3dContext_.GetAddressOf());
    }
    if (FAILED(hr)) return false;

    Microsoft::WRL::ComPtr<IDXGIDevice> dxgiDevice;
    Microsoft::WRL::ComPtr<IDXGIAdapter> adapter;
    Microsoft::WRL::ComPtr<IDXGIFactory> factory;
    if (FAILED(d3dDevice_.As(&dxgiDevice))) return false;
    if (FAILED(dxgiDevice->GetAdapter(adapter.GetAddressOf()))) return false;
    if (FAILED(adapter->GetParent(IID_PPV_ARGS(factory.GetAddressOf())))) return false;

    RECT rc{};
    GetClientRect(hwnd_, &rc);
    clientWidth_ = std::max<LONG>(1, rc.right - rc.left);
    clientHeight_ = std::max<LONG>(1, rc.bottom - rc.top);

    DXGI_SWAP_CHAIN_DESC desc{};
    desc.BufferDesc.Width = clientWidth_;
    desc.BufferDesc.Height = clientHeight_;
    desc.BufferDesc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    desc.BufferDesc.RefreshRate.Numerator = 60;
    desc.BufferDesc.RefreshRate.Denominator = 1;
    desc.SampleDesc.Count = 1;
    desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    desc.BufferCount = 2;
    desc.OutputWindow = hwnd_;
    desc.Windowed = TRUE;
    desc.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;
    desc.Flags = DXGI_SWAP_CHAIN_FLAG_ALLOW_MODE_SWITCH;
    if (FAILED(factory->CreateSwapChain(d3dDevice_.Get(), &desc, swapChain_.GetAddressOf()))) return false;
    factory->MakeWindowAssociation(hwnd_, DXGI_MWA_NO_ALT_ENTER);

    return CreateDeviceResources();
}

bool FairladyApp::CreateDeviceResources() {
    if (!swapChain_) return false;
    Microsoft::WRL::ComPtr<IDXGISurface> surface;
    if (FAILED(swapChain_->GetBuffer(0, IID_PPV_ARGS(surface.GetAddressOf())))) return false;

    const auto props = D2D1::RenderTargetProperties(
        D2D1_RENDER_TARGET_TYPE_HARDWARE,
        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED),
        96.0f, 96.0f);
    if (FAILED(d2dFactory_->CreateDxgiSurfaceRenderTarget(surface.Get(), &props, renderTarget_.GetAddressOf()))) return false;

    renderTarget_->CreateSolidColorBrush(Color(0.012f, 0.020f, 0.024f), brushBackground_.GetAddressOf());
    renderTarget_->CreateSolidColorBrush(Color(0.025f, 0.035f, 0.039f), brushPanel_.GetAddressOf());
    renderTarget_->CreateSolidColorBrush(Color(0.040f, 0.052f, 0.056f), brushPanel2_.GetAddressOf());
    renderTarget_->CreateSolidColorBrush(Color(0.16f, 0.19f, 0.20f), brushBorder_.GetAddressOf());
    renderTarget_->CreateSolidColorBrush(Color(0.88f, 0.89f, 0.87f), brushText_.GetAddressOf());
    renderTarget_->CreateSolidColorBrush(Color(0.48f, 0.51f, 0.51f), brushMuted_.GetAddressOf());
    renderTarget_->CreateSolidColorBrush(Color(0.95f, 0.50f, 0.07f), brushBronze_.GetAddressOf());
    renderTarget_->CreateSolidColorBrush(Color(0.43f, 0.25f, 0.08f), brushBronzeDim_.GetAddressOf());
    renderTarget_->CreateSolidColorBrush(Color(0.22f, 0.78f, 0.34f), brushGreen_.GetAddressOf());
    renderTarget_->CreateSolidColorBrush(Color(0.95f, 0.10f, 0.08f), brushRed_.GetAddressOf());
    renderTarget_->CreateSolidColorBrush(Color(0.16f, 0.62f, 0.95f), brushBlue_.GetAddressOf());
    renderTarget_->CreateSolidColorBrush(Color(0.08f, 0.12f, 0.13f), brushGrid_.GetAddressOf());

    const wchar_t* family = L"Segoe UI";
    dwriteFactory_->CreateTextFormat(family, nullptr, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL,
                                     DWRITE_FONT_STRETCH_CONDENSED, 12.0f, L"fr-CA", fontSmall_.GetAddressOf());
    dwriteFactory_->CreateTextFormat(family, nullptr, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL,
                                     DWRITE_FONT_STRETCH_CONDENSED, 15.0f, L"fr-CA", fontBody_.GetAddressOf());
    dwriteFactory_->CreateTextFormat(family, nullptr, DWRITE_FONT_WEIGHT_SEMI_BOLD, DWRITE_FONT_STYLE_NORMAL,
                                     DWRITE_FONT_STRETCH_CONDENSED, 16.0f, L"fr-CA", fontHeader_.GetAddressOf());
    dwriteFactory_->CreateTextFormat(family, nullptr, DWRITE_FONT_WEIGHT_SEMI_BOLD, DWRITE_FONT_STYLE_NORMAL,
                                     DWRITE_FONT_STRETCH_CONDENSED, 22.0f, L"fr-CA", fontTitle_.GetAddressOf());
    dwriteFactory_->CreateTextFormat(family, nullptr, DWRITE_FONT_WEIGHT_BOLD, DWRITE_FONT_STYLE_NORMAL,
                                     DWRITE_FONT_STRETCH_CONDENSED, 32.0f, L"fr-CA", fontLarge_.GetAddressOf());
    dwriteFactory_->CreateTextFormat(L"Consolas", nullptr, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL,
                                     DWRITE_FONT_STRETCH_NORMAL, 22.0f, L"fr-CA", fontDigital_.GetAddressOf());

    const bool builtInsLoaded = LoadAssets();
    LoadActiveVisualPack();
    return builtInsLoaded;
}

void FairladyApp::ReleaseDeviceResources() {
    assets_.clear();
    brushBackground_.Reset(); brushPanel_.Reset(); brushPanel2_.Reset(); brushBorder_.Reset();
    brushText_.Reset(); brushMuted_.Reset(); brushBronze_.Reset(); brushBronzeDim_.Reset();
    brushGreen_.Reset(); brushRed_.Reset(); brushBlue_.Reset(); brushGrid_.Reset();
    fontSmall_.Reset(); fontBody_.Reset(); fontHeader_.Reset(); fontTitle_.Reset(); fontLarge_.Reset(); fontDigital_.Reset();
    renderTarget_.Reset();
}

void FairladyApp::Resize(std::uint32_t width, std::uint32_t height) {
    if (!swapChain_ || width == 0 || height == 0) return;
    clientWidth_ = width;
    clientHeight_ = height;
    ReleaseDeviceResources();
    swapChain_->ResizeBuffers(0, width, height, DXGI_FORMAT_UNKNOWN, DXGI_SWAP_CHAIN_FLAG_ALLOW_MODE_SWITCH);
    CreateDeviceResources();
}

void FairladyApp::EnterExclusiveFullscreen() {
    if (!swapChain_ || fullscreen_) return;
    DXGI_MODE_DESC mode{};
    mode.Width = 3840;
    mode.Height = 2160;
    mode.RefreshRate.Numerator = 60;
    mode.RefreshRate.Denominator = 1;
    mode.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    mode.ScanlineOrdering = DXGI_MODE_SCANLINE_ORDER_UNSPECIFIED;
    mode.Scaling = DXGI_MODE_SCALING_UNSPECIFIED;
    swapChain_->ResizeTarget(&mode); // Best effort: DXGI selects closest supported mode.
    if (SUCCEEDED(swapChain_->SetFullscreenState(TRUE, nullptr))) fullscreen_ = true;
}

void FairladyApp::LeaveFullscreen() {
    if (swapChain_ && fullscreen_) {
        swapChain_->SetFullscreenState(FALSE, nullptr);
        fullscreen_ = false;
    }
}

void FairladyApp::ToggleFullscreen() {
    if (fullscreen_) LeaveFullscreen();
    else EnterExclusiveFullscreen();
}

void FairladyApp::BuildInitialNodes() {
    nodes_.clear();
    const auto add = [this](ModuleType type, float x, float y, float w = 136.0f, float h = 180.0f) {
        if (simulation_.IsInstalled(type)) nodes_.push_back(NodeVisual{type, x, y, w, h, type == selectedModule_});
    };
    add(ModuleType::Driver, 350.0f, 205.0f, 120.0f, 180.0f);
    add(ModuleType::Engine, 500.0f, 205.0f);
    add(ModuleType::TorqueConverter, 660.0f, 205.0f);
    add(ModuleType::Transmission, 825.0f, 205.0f, 150.0f, 180.0f);
    if (simulation_.Config().transferCaseRequired) {
        add(ModuleType::TransferCase, 970.0f, 205.0f, 138.0f, 180.0f);
        add(ModuleType::PropShaft, 1120.0f, 205.0f, 112.0f, 180.0f);
        add(ModuleType::RearDifferential, 1242.0f, 205.0f, 112.0f, 180.0f);
        add(ModuleType::WheelLeft, 1372.0f, 125.0f, 110.0f, 160.0f);
        add(ModuleType::WheelRight, 1372.0f, 355.0f, 110.0f, 160.0f);
    } else {
        add(ModuleType::PropShaft, 1005.0f, 205.0f);
        add(ModuleType::RearDifferential, 1170.0f, 205.0f);
        add(ModuleType::WheelLeft, 1360.0f, 125.0f, 130.0f, 160.0f);
        add(ModuleType::WheelRight, 1360.0f, 355.0f, 130.0f, 160.0f);
    }
}

void FairladyApp::Update(float dt) {
    input_.Update();
    const auto& pad = input_.Primary();
    const bool focused = GetForegroundWindow() == hwnd_;
    const unsigned buttons = pad.connected ? pad.buttons : 0;
    const unsigned edges = focused ? buttons & ~lastButtons_ : 0;
    lastButtons_ = buttons;
    if (activeView_ == AppView::Bank) {
        if (edges & 0x4000) usePersonal_ = !usePersonal_;
        if (edges & 1) selection_ = std::max(0, selection_-4);
        if (edges & 2) selection_ = std::min(int(std::size(cards)), selection_+4);
        if (edges & 4) selection_ = std::max(0, selection_-1);
        if (edges & 8) selection_ = std::min(int(std::size(cards)), selection_+1);
        if (edges & 0x1000) {if(selection_==int(std::size(cards)))OpenStudio(true);else Choose(cards[selection_]);}
    } else if (edges & 0x2000) {
        if(activeView_==AppView::Studio)LeaveStudio();
        else activeView_=AppView::Bank;
    }
    float throttle = focused && pad.connected ? pad.rightTrigger : 0.f;
    float brake = focused && pad.connected ? pad.leftTrigger : 0.f;
    if (focused && (GetAsyncKeyState('W') & 0x8000)) throttle = 1.f;
    if (focused && (GetAsyncKeyState('S') & 0x8000)) brake = 1.f;
    if(activeView_==AppView::Studio){
        if(throttle>.03f||brake>.03f)studioGas_=studioBrake_=0;
        studioClock_=std::min(.1f,studioClock_+dt);
        constexpr float step=1.f/240;
        while(studioClock_>=step){
            rig_.state.Step(rig_.rig,step,std::max(throttle,studioGas_),std::max(brake,studioBrake_),studioGrade_,studioDyno_);
            studioClock_-=step;
        }
        audio_.PublishStudio(rig_);
        UpdateMouseLogical();
        return;
    }
    if (throttle > .03f || brake > .03f) pedal_ = 0.f;
    if (simulation_.State().engineRunning) throttle = std::max(throttle, pedal_);
    simulation_.SetControls(throttle, brake);

    // Fixed mechanical stepping at 240 Hz.
    static float accumulator = 0.0f;
    accumulator += dt;
    constexpr float step = 1.0f / 240.0f;
    int safety = 0;
    while (accumulator >= step && safety++ < 16) {
        simulation_.Update(step);
        accumulator -= step;
    }
    const auto& c=simulation_.Config();
    const bool shortTest=activePreset_==VehiclePreset::Cobra;
    const bool run=reprise_>=0 && activeView_==AppView::DevilLab && throttle<=.03f && brake<=.03f;
    audio_.UpdateControl(Capture(simulation_));
    reprise_=audio_.TestClock(run,shortTest,activePreset_==VehiclePreset::Gallardo,c.idleRpm,c.redlineRpm);
    if(reprise_>=0){
        auto f=shortTest?FourthPass(reprise_,c.engineDisplacementL,c.cylinderCount):
            Reprise(activePreset_==VehiclePreset::Gallardo,reprise_,c.engineDisplacementL,c.cylinderCount,c.idleRpm,c.redlineRpm);
        repriseRpm_=f.rpm;
    }

    animationTime_ += dt;
    referenceToastSeconds_ = std::max(0.0f, referenceToastSeconds_ - dt);
    UpdateMouseLogical();
}

void FairladyApp::Render() {
    if (!renderTarget_) return;
    const auto size = renderTarget_->GetSize();
    uiScale_ = std::min(size.width / kCanvasW, size.height / kCanvasH);
    uiOffsetX_ = (size.width - kCanvasW * uiScale_) * 0.5f;
    uiOffsetY_ = (size.height - kCanvasH * uiScale_) * 0.5f;

    renderTarget_->BeginDraw();
    renderTarget_->SetTransform(D2D1::Matrix3x2F::Identity());
    renderTarget_->Clear(Color(0.006f, 0.010f, 0.012f));
    renderTarget_->SetTransform(D2D1::Matrix3x2F::Scale(uiScale_, uiScale_) *
                                D2D1::Matrix3x2F::Translation(uiOffsetX_, uiOffsetY_));

    renderTarget_->FillRectangle(D2D1::RectF(0, 0, kCanvasW, kCanvasH), brushBackground_.Get());
    if(activeView_!=AppView::Studio)DrawTopBar();
    if(activeView_==AppView::Studio)StudioScreen(true);
    else if (activeView_ == AppView::Bank) {
        DrawBank();
    } else if(activeView_==AppView::DevilLab && Devil(activePreset_)){
        DrawDevil();
    } else if (Oasis(activePreset_) && (activeView_ == AppView::Mixer || activeView_ == AppView::WaveLab)) {
        DrawOasis();
    } else if (activeView_ == AppView::Drive) {
        DrawDrive();
    } else if (activeView_ == AppView::Workbench) {
        DrawLibrary();
        DrawWorkbench();
        DrawInspector();
        DrawBottomPanel();
    } else if (activeView_ == AppView::WaveLab) {
        DrawAcousticMicroscope();
    } else if (activeView_ == AppView::RoadDyno) {
        DrawRoadDyno();
    } else if (activeView_ == AppView::Mixer) {
        DrawMixer();
    } else if (activeView_ == AppView::Vehicles) {
        DrawVehicles();
    } else {
        DrawConfiguration();
    }
    if(activeView_!=AppView::Studio)DrawFooter();

    const HRESULT hr = renderTarget_->EndDraw();
    if (hr == D2DERR_RECREATE_TARGET) {
        ReleaseDeviceResources();
        CreateDeviceResources();
        return;
    }
    swapChain_->Present(1, 0);
}

void FairladyApp::DrawTopBar() {
    const D2D1_RECT_F bar = D2D1::RectF(0, 0, 1920, 70);
    renderTarget_->FillRectangle(bar, brushPanel_.Get());
    DrawLine({0, 69}, {1920, 69}, brushBorder_.Get(), 1.0f);

    renderTarget_->DrawRectangle(D2D1::RectF(16, 12, 62, 58), brushBronze_.Get(), 2.0f);
    DrawText(L"FL", D2D1::RectF(16, 10, 62, 60), fontTitle_.Get(), brushBronze_.Get(),
             DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    DrawText(L"Fairlady Lab", D2D1::RectF(76, 10, 238, 39), fontTitle_.Get(), brushText_.Get());
    DrawText(July(activePreset_) ? L"OASIS  /  0.6.0-r2" : L"OASIS  /  0.10.1", D2D1::RectF(76, 40, 250, 63), fontSmall_.Get(), brushMuted_.Get());

    struct Tab { const wchar_t* label; AppView view; float width; };
    const std::array<Tab, 8> tabs{{
        {L"DRIVE", AppView::Drive, 106.0f},
        {L"POWERTRAIN", AppView::Workbench, 142.0f},
        {L"WAVE LAB", AppView::WaveLab, 126.0f},
        {L"DYNO", AppView::RoadDyno, 100.0f},
        {L"MIX ROOM", AppView::Mixer, 122.0f},
        {L"BANQUE", AppView::Bank, 120.0f},
        {L"SYSTEM", AppView::System, 104.0f},
        {L"VISUELS", AppView::Vehicles, 112.0f}
    }};
    float x = 268.0f;
    for (const auto& tab : tabs) {
        const bool active = activeView_ == tab.view;
        const D2D1_RECT_F r = D2D1::RectF(x, 8, x + tab.width, 62);
        renderTarget_->FillRoundedRectangle(D2D1::RoundedRect(r, 3, 3), active ? brushPanel2_.Get() : brushPanel_.Get());
        renderTarget_->DrawRoundedRectangle(D2D1::RoundedRect(r, 3, 3), active ? brushBronze_.Get() : brushBorder_.Get(), active ? 1.5f : 1.0f);
        DrawText(tab.label, r, fontHeader_.Get(), active ? brushBronze_.Get() : brushText_.Get(),
                 DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        x += tab.width + 4.0f;
    }

    if (activeView_ == AppView::WaveLab && !Oasis(activePreset_)) {
        struct WaveTab { const wchar_t* label; WaveLabPage page; };
        const std::array<WaveTab, 4> waveTabs{{
            {L"ENGINE SOURCE", WaveLabPage::EngineSource},
            {L"WAVE PATH", WaveLabPage::WavePath},
            {L"TURBO FLOW", WaveLabPage::TurboFlow},
            {L"RADIATORS", WaveLabPage::Radiators}
        }};
        float wx = 1240.0f;
        for (const auto& tab : waveTabs) {
            if (tab.page == WaveLabPage::TurboFlow && July(activePreset_)) {
                wx += 136.0f;
                continue;
            }
            const bool active = waveLabPage_ == tab.page;
            const D2D1_RECT_F r = D2D1::RectF(wx, 14, wx + 132.0f, 56);
            DrawPanel(r, 3.0f, active);
            DrawText(tab.label, r, fontSmall_.Get(), active ? brushBronze_.Get() : brushText_.Get(),
                     DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
            wx += 136.0f;
        }
    } else {
        if(Devil(activePreset_))DrawRoundedButton(D2D1::RectF(1233,12,1314,58),L"F9 DEVIL",true,activeView_==AppView::DevilLab);
        const D2D1_RECT_F preset = D2D1::RectF(1318, 14, 1780, 56);
        DrawPanel(preset, 3.0f);
        DrawText(PresetName(), D2D1::RectF(1332, 14, 1750, 56), fontBody_.Get(), brushText_.Get(),
                 DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        DrawText(L"⌄", D2D1::RectF(1746, 14, 1776, 56), fontTitle_.Get(), brushMuted_.Get(),
                 DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    }

    const D2D1_RECT_F full = D2D1::RectF(1790, 14, 1846, 56);
    DrawPanel(full, 3.0f);
    DrawText(L"F11", full, fontSmall_.Get(), brushMuted_.Get(), DWRITE_TEXT_ALIGNMENT_CENTER,
             DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    const D2D1_RECT_F close = D2D1::RectF(1852, 14, 1908, 56);
    DrawPanel(close, 3.0f);
    DrawText(L"×", close, fontTitle_.Get(), brushRed_.Get(), DWRITE_TEXT_ALIGNMENT_CENTER,
             DWRITE_PARAGRAPH_ALIGNMENT_CENTER);

}

void FairladyApp::DrawDrive() {
    const auto& state = simulation_.State();
    const auto params = audio_.Parameters();
    const auto meters = audio_.Meters();
    DrawPanel(D2D1::RectF(12, 82, 1908, 1008), 4.0f);
    DrawText(L"DRIVE — DYNAMIC DASHBOARD", D2D1::RectF(28, 94, 760, 132), fontTitle_.Get(), brushText_.Get());
    DrawText(L"RT / W   Gaz       LT / S   Frein       Espace   Relâcher       F4   Banc       F6   Banque",
             D2D1::RectF(28, 132, 1050, 160), fontBody_.Get(), brushMuted_.Get());

    DrawPanel(D2D1::RectF(28, 176, 1198, 730), 4.0f);
    if (Oasis(activePreset_)) {
        DrawWaveform(D2D1::RectF(44,192,1182,606));
    } else if (auto* vehicle = Asset(ActiveVehicleAsset(false))) {
        renderTarget_->DrawBitmap(vehicle, D2D1::RectF(44, 192, 1182, 678), 0.92f,
                                  D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
    } else {
        DrawText(L"NO VEHICLE HERO ASSET", D2D1::RectF(44, 192, 1182, 678), fontLarge_.Get(), brushMuted_.Get(),
                 DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    }
    renderTarget_->FillRectangle(D2D1::RectF(48, 620, 1178, 682), brushPanel_.Get());
    DrawText(VehicleCaption(), D2D1::RectF(66, 628, 760, 674), fontHeader_.Get(), brushText_.Get(),
             DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    DrawText(L"GEAR " + (state.gear == 0 ? std::wstring(L"N") : std::to_wstring(state.gear)),
             D2D1::RectF(760, 624, 930, 678), fontLarge_.Get(), brushBronze_.Get(),
             DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    DrawText(state.converterLocked ? L"LOCK-UP" : L"CONVERTER",
             D2D1::RectF(930, 624, 1160, 678), fontHeader_.Get(), state.converterLocked ? brushGreen_.Get() : brushMuted_.Get(),
             DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);

    DrawGauge(D2D1::RectF(1220, 176, 1542, 514), L"ENGINE RPM", state.rpm, GaugeKind::Rpm,
              Fixed(state.rpm), L"RPM", Asset(ActiveGaugeAsset(GaugeKind::Rpm)));
    DrawGauge(D2D1::RectF(1558, 176, 1880, 514), L"INDICATED SPEED", simulation_.IndicatedSpeedKmh(), GaugeKind::Speed,
              Fixed(simulation_.IndicatedSpeedKmh()), L"km/h", Asset(ActiveGaugeAsset(GaugeKind::Speed)));
    DrawGauge(D2D1::RectF(1220, 532, 1542, 850), L"TC SLIP", state.converterSlip * 100.0f,
              GaugeKind::ConverterSlip, Fixed(state.converterSlip * 100.0f, 1), L"%",
              Asset(ActiveGaugeAsset(GaugeKind::ConverterSlip)));
    DrawGauge(D2D1::RectF(1558, 532, 1880, 850), L"BOOST / VAC", simulation_.BoostBar(), GaugeKind::Boost,
              Fixed(simulation_.BoostBar(), 2), L"bar", Asset(ActiveGaugeAsset(GaugeKind::Boost)));

    DrawPanel(D2D1::RectF(28, 748, 1198, 944), 4.0f);
    DrawInputBar(D2D1::RectF(48, 774, 572, 820), L"LT", L"BRAKE", state.brake);
    DrawInputBar(D2D1::RectF(590, 774, 1118, 820), L"RT", L"THROTTLE / FUEL DEMAND", state.throttle);
    DrawAudioMeter(D2D1::RectF(48, 838, 572, 880), L"ENGINE LOAD", state.engineLoad, state.engineRunning);
    DrawAudioMeter(D2D1::RectF(590, 838, 1118, 880), L"MASTER AUDIO", std::clamp(meters.masterRms * 4.0f, 0.0f, 1.0f),
                   audio_.IsAvailable() && !params.muted);
    DrawRoundedButton(D2D1::RectF(48, 892, 310, 930), state.engineRunning ? L"ENGINE RUNNING" : L"START ENGINE",
                      simulation_.CanStart(), state.engineRunning, !state.engineRunning);
    DrawRoundedButton(D2D1::RectF(326, 892, 588, 930), L"STOP ENGINE", state.engineRunning, false, true);
    DrawRoundedButton(D2D1::RectF(604, 892, 852, 930), L"OPEN POWERTRAIN", true, false);
    DrawRoundedButton(D2D1::RectF(868, 892, 1118, 930), L"OPEN DYNO", true, false);

    DrawPanel(D2D1::RectF(1220, 868, 1880, 944), 4.0f);
    DrawText(L"LIVE", D2D1::RectF(1238, 880, 1320, 930), fontHeader_.Get(), brushGreen_.Get(),
             DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    DrawText(L"True " + Fixed(simulation_.SpeedKmh(), 1) + L" km/h   Ind " + Fixed(simulation_.IndicatedSpeedKmh(), 1) +
             L" km/h   Torque " + Fixed(state.engineTorqueNm) + L" N·m   Turbo " + Fixed(state.turboRpm) + L" RPM",
             D2D1::RectF(1320, 880, 1860, 930), fontBody_.Get(), brushText_.Get(),
             DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);

}

void FairladyApp::DrawLibrary() {
    const D2D1_RECT_F panel = D2D1::RectF(12, 82, 318, 700);
    DrawPanel(panel, 4.0f);
    DrawText(L"BIBLIOTHÈQUE DE MODULES", D2D1::RectF(26, 92, 302, 122), fontHeader_.Get(), brushText_.Get());
    DrawPanel(D2D1::RectF(24, 124, 306, 160), 3.0f);
    DrawText(L"Filtrer...", D2D1::RectF(36, 124, 272, 160), fontBody_.Get(), brushMuted_.Get(),
             DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);

    const std::array<ModuleType, 9> types{
        ModuleType::Driver, ModuleType::Engine, ModuleType::TorqueConverter, ModuleType::Transmission,
        ModuleType::TransferCase, ModuleType::PropShaft, ModuleType::RearDifferential,
        ModuleType::WheelLeft, ModuleType::WheelRight};

    for (int i = 0; i < static_cast<int>(types.size()); ++i) {
        const ModuleType type = types[static_cast<std::size_t>(i)];
        D2D1_RECT_F r = LibraryRowRect(i);
        const bool selected = type == selectedModule_;
        const bool installed = simulation_.IsInstalled(type);
        renderTarget_->FillRoundedRectangle(D2D1::RoundedRect(r, 3, 3), selected ? brushPanel2_.Get() : brushPanel_.Get());
        renderTarget_->DrawRoundedRectangle(D2D1::RoundedRect(r, 3, 3), selected ? brushBronze_.Get() : brushBorder_.Get(), selected ? 1.5f : 1.0f);
        DrawStatusDot(r.left + 18, (r.top + r.bottom) * 0.5f, installed);
        DrawText(ModuleName(type), D2D1::RectF(r.left + 34, r.top, r.right - 58, r.bottom),
                 fontBody_.Get(), installed ? brushText_.Get() : brushMuted_.Get(),
                 DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        DrawText(installed ? L"1" : L"ADD", D2D1::RectF(r.right - 62, r.top, r.right - 12, r.bottom),
                 fontSmall_.Get(), installed ? brushMuted_.Get() : brushBronze_.Get(),
                 DWRITE_TEXT_ALIGNMENT_TRAILING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    }

    DrawRoundedButton(D2D1::RectF(24, 664, 306, 694), L"+ MODULE PERSONNALISÉ (À VENIR)", false);
}

void FairladyApp::DrawWorkbench() {
    const D2D1_RECT_F panel = D2D1::RectF(330, 82, 1524, 690);
    DrawPanel(panel, 4.0f);
    DrawText(L"BANC DE CHAÎNE CINÉMATIQUE", D2D1::RectF(346, 92, 700, 122), fontHeader_.Get(), brushText_.Get());
    DrawText(simulation_.HasCompleteDrivetrain() ? L"GRAPHE OK" : L"CHAÎNE INCOMPLÈTE",
             D2D1::RectF(1300, 92, 1504, 122), fontSmall_.Get(),
             simulation_.HasCompleteDrivetrain() ? brushGreen_.Get() : brushBronze_.Get(),
             DWRITE_TEXT_ALIGNMENT_TRAILING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);

    DrawGrid(D2D1::RectF(340, 126, 1514, 678));
    DrawConnections();
    for (const auto& node : nodes_) DrawNode(node);

    if (!simulation_.IsInstalled(ModuleType::Engine)) {
        const D2D1_RECT_F hint = D2D1::RectF(485, 270, 635, 345);
        renderTarget_->DrawRoundedRectangle(D2D1::RoundedRect(hint, 4, 4), brushBronze_.Get(), 1.5f);
        DrawText(L"AJOUTER\nENGINE", hint, fontHeader_.Get(), brushBronze_.Get(),
                 DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    }
}

void FairladyApp::DrawInspector() {
    const D2D1_RECT_F panel = D2D1::RectF(1534, 82, 1908, 690);
    DrawPanel(panel, 4.0f);
    DrawText(L"INSPECTEUR DE MODULE", D2D1::RectF(1550, 92, 1888, 122), fontHeader_.Get(), brushText_.Get());
    DrawStatusDot(1558, 134, simulation_.IsInstalled(selectedModule_));
    DrawText(ModuleName(selectedModule_), D2D1::RectF(1574, 120, 1888, 148), fontHeader_.Get(), brushText_.Get(),
             DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);

    const std::array<std::wstring, 3> tabs{L"SPEC", L"DYNAMICS", L"I/O"};
    float x = 1550.0f;
    for (std::size_t i = 0; i < tabs.size(); ++i) {
        D2D1_RECT_F r = D2D1::RectF(x, 154, x + 112, 190);
        renderTarget_->FillRectangle(r, i == 0 ? brushPanel2_.Get() : brushPanel_.Get());
        renderTarget_->DrawRectangle(r, i == 0 ? brushBronze_.Get() : brushBorder_.Get(), 1.0f);
        DrawText(tabs[i], r, fontSmall_.Get(), i == 0 ? brushBronze_.Get() : brushMuted_.Get(),
                 DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        x += 114.0f;
    }

    const auto& st = simulation_.State();
    const auto& c = simulation_.Config();
    float y = 208.0f;
    auto row = [&](const std::wstring& left, const std::wstring& right, ID2D1Brush* rightBrush = nullptr) {
        DrawText(left, D2D1::RectF(1554, y, 1728, y + 25), fontSmall_.Get(), brushMuted_.Get(),
                 DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        DrawText(right, D2D1::RectF(1728, y, 1888, y + 25), fontBody_.Get(), rightBrush ? rightBrush : brushText_.Get(),
                 DWRITE_TEXT_ALIGNMENT_TRAILING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        DrawLine({1554, y + 26}, {1888, y + 26}, brushGrid_.Get(), 1.0f);
        y += 31.0f;
    };

    if (selectedModule_ == ModuleType::Engine) {
        row(L"État", st.engineRunning ? L"RUNNING" : L"OFF", st.engineRunning ? brushGreen_.Get() : brushMuted_.Get());
        std::wstring architecture;
        switch (activePreset_) {
            case VehiclePreset::Z31Eight: architecture = L"Z31 V8 · EFI TURBO"; break;
            default: architecture = Entry(activePreset_).detail; break;
            case VehiclePreset::Z31July:
            case VehiclePreset::Fairlady300ZX: architecture = L"V6 60° EFI TURBO"; break;
            case VehiclePreset::ChevyK10_1978: architecture = L"V8 90° 4BBL CARB"; break;
            case VehiclePreset::ChevyK10_6BT59: architecture = L"I6 DIRECT DIESEL TURBO"; break;
            case VehiclePreset::ChevyK10_62IDI: architecture = L"V8 90° IDI DIESEL"; break;
        }
        row(L"Architecture", architecture);
        row(L"Cylindrée", Fixed(c.engineDisplacementL * 1000.0f) + L" cm³");
        row(L"Régime", Fixed(st.rpm) + L" RPM");
        row(L"Charge réelle", Fixed(st.engineLoad * 100.0f) + L" %", brushBronze_.Get());
        row(L"Couple vilebrequin", Fixed(st.netCrankTorqueNm) + L" N·m");
        row(L"Collecteur", Fixed(st.manifoldPressureBar, 2) + L" bar");
        if (c.turboEnabled) {
            row(L"Compresseur", Fixed(st.compressorOutletPressureBar, 2) + L" bar / " + Fixed(st.turboRpm / 1000.0f, 1) + L"k");
        } else {
            row(L"Pompe de reprise", Fixed(st.acceleratorPumpFuelGps, 2) + L" g/s");
        }
        row(L"AFR / température", Fixed(st.actualAfr, 1) + L" / " + Fixed(st.engineTemperatureC) + L" °C");
    } else if (selectedModule_ == ModuleType::TorqueConverter) {
        row(L"Couplage", st.converterCoupled ? L"ACTIVE" : L"IDLE", st.converterCoupled ? brushGreen_.Get() : brushMuted_.Get());
        row(L"Pompe", Fixed(st.pumpRpm) + L" RPM");
        row(L"Turbine", Fixed(st.turbineRpm) + L" RPM");
        row(L"Speed ratio", Fixed(st.converterSpeedRatio, 3));
        row(L"Slip réel", Fixed(st.converterSlip * 100.0f, 2) + L" %", st.converterSlip < 0.02f ? brushGreen_.Get() : brushBronze_.Get());
        row(L"Torque ratio", Fixed(st.converterRatio, 2) + L"×");
        row(L"Pompe torque", Fixed(st.converterPumpTorqueNm) + L" N·m");
        row(L"Lock-up commande", Fixed(st.lockupCommand * 100.0f) + L" %");
        row(L"Lock-up couple", Fixed(st.lockupTorqueNm) + L" N·m");
        row(L"État lock-up", st.converterLocked ? L"LOCKED" : L"OPEN", st.converterLocked ? brushGreen_.Get() : brushMuted_.Get());
    } else if (selectedModule_ == ModuleType::Transmission) {
        row(L"Type", L"AUTO " + std::to_wstring(c.gearCount) + L"-SPEED");
        row(L"Rapport", st.gear == 0 ? L"N" : std::to_wstring(st.gear));
        row(L"État", st.shifting ? L"SHIFTING" : L"ENGAGED", st.shifting ? brushBronze_.Get() : brushGreen_.Get());
        row(L"Temps rapport", Fixed(st.gearTime, 1) + L" s");
        row(L"Facteur couple", Fixed(st.shiftTorqueFactor, 2));
        std::wstring kickdownText;
        if (c.kickdownType == KickdownType::MechanicalForced) {
            kickdownText = st.kickdownSwitchActive ? L"FLOOR SWITCH" : L"FLOOR READY";
        } else if (c.kickdownType == KickdownType::ProtectionLimited) {
            kickdownText = L"PROTECTED";
        } else {
            kickdownText = st.kickdownArmed ? L"OPTIMIZED" : L"LATCHED";
        }
        row(L"Kickdown", kickdownText, st.kickdownSwitchActive ? brushBronze_.Get() : nullptr);
        row(L"1re", Fixed(c.gearRatios[0], 3));
        row(L"2e", Fixed(c.gearRatios[1], 3));
        row(L"3e", Fixed(c.gearRatios[2], 3));
        if (c.gearCount >= 4) row(L"4e", Fixed(c.gearRatios[3], 3));
    } else if (selectedModule_ == ModuleType::TransferCase) {
        row(L"Type", IsK10Preset() ? L"NEW PROCESS 203" : L"N/A");
        row(L"Architecture", L"FULL-TIME 4WD");
        row(L"High range", Fixed(c.transferCaseHighRatio, 2) + L":1");
        row(L"Low range", L"2.00:1");
        row(L"Center diff", L"OPEN / LOCKABLE");
        row(L"Driven wheels", std::to_wstring(c.drivenWheelCount));
        row(L"Physique", simulation_.IsInstalled(ModuleType::TransferCase) ? L"ACTIVE" : L"ABSENT");
    } else {
        row(L"Installé", simulation_.IsInstalled(selectedModule_) ? L"OUI" : L"NON");
        row(L"Physique", L"ACTIVE");
        row(L"Audio", audio_.IsAvailable() ? L"PROCÉDURAL ON" : L"AUCUN PÉRIPH.", audio_.IsAvailable() ? brushGreen_.Get() : brushRed_.Get());
        row(L"Force route", Fixed(st.roadLoadForceN) + L" N");
        row(L"Force motrice", Fixed(st.driveForceN) + L" N");
        row(L"Masse effective", Fixed(st.effectiveMassKg) + L" kg");
    }

    const bool canStart = simulation_.CanStart() && !st.engineRunning;
    DrawRoundedButton(D2D1::RectF(1554, 548, 1888, 596), L"START ENGINE", canStart, false, true);
    DrawRoundedButton(D2D1::RectF(1554, 604, 1888, 644), L"STOP ENGINE", st.engineRunning, st.engineRunning, false);
    const auto component = CurrentReferenceComponent();
    const bool sealed = userLibrary_.HasComponent(ActiveVehicleId(), component);
    DrawRoundedButton(D2D1::RectF(1554, 650, 1694, 684), sealed ? L"RE-SEAL" : L"SEAL REF", true, sealed);
    DrawRoundedButton(D2D1::RectF(1702, 650, 1818, 684), L"FACTORY", true, false);
    if (selectedModule_ == ModuleType::Engine && simulation_.IsInstalled(ModuleType::Engine)) {
        DrawRoundedButton(D2D1::RectF(1826, 650, 1888, 684), L"DEL", true, false, true);
    }
}

void FairladyApp::DrawBottomPanel() {
    const auto& s = simulation_.State();
    const D2D1_RECT_F panel = D2D1::RectF(12, 700, 1908, 1008);
    DrawPanel(panel, 4.0f);

    DrawGauge(D2D1::RectF(22, 714, 270, 950), L"RPM", s.rpm, GaugeKind::Rpm,
              Fixed(s.rpm), L"RPM", Asset(ActiveGaugeAsset(GaugeKind::Rpm)));
    DrawGauge(D2D1::RectF(280, 714, 528, 950), L"VITESSE VÉHICULE", simulation_.SpeedKmh(), GaugeKind::Speed,
              Fixed(simulation_.SpeedKmh()), L"km/h", Asset(ActiveGaugeAsset(GaugeKind::Speed)));
    DrawGauge(D2D1::RectF(538, 714, 750, 950), L"TC SLIP", s.converterSlip * 100.0f, GaugeKind::ConverterSlip,
              Fixed(s.converterSlip * 100.0f), L"%", Asset(ActiveGaugeAsset(GaugeKind::ConverterSlip)));

    DrawPanel(D2D1::RectF(760, 714, 858, 950), 4.0f);
    DrawText(L"RAPPORT", D2D1::RectF(770, 724, 848, 750), fontSmall_.Get(), brushMuted_.Get(),
             DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    DrawText(s.gear == 0 ? L"N" : std::to_wstring(s.gear), D2D1::RectF(770, 756, 848, 900), fontLarge_.Get(), brushBronze_.Get(),
             DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    DrawText(s.shifting ? L"SHIFT" : (s.converterLocked ? L"LOCK-UP" : L"AUTO"), D2D1::RectF(770, 906, 848, 938),
             fontSmall_.Get(), s.shifting ? brushRed_.Get() : brushGreen_.Get(),
             DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);

    DrawTorqueCurve(D2D1::RectF(868, 714, 1250, 950));

    DrawPanel(D2D1::RectF(1260, 714, 1515, 950), 4.0f);
    DrawText(L"APERÇU VÉHICULE", D2D1::RectF(1274, 724, 1498, 750), fontSmall_.Get(), brushMuted_.Get());
    if (Oasis(activePreset_)) {
        DrawWaveform(D2D1::RectF(44,192,1182,606));
    } else if (auto* vehicle = Asset(ActiveVehicleAsset(false))) {
        renderTarget_->DrawBitmap(vehicle, D2D1::RectF(1274, 754, 1500, 916), 0.88f,
                                  D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
    }
    DrawText(VehicleCaption(), D2D1::RectF(1274, 920, 1500, 942), fontSmall_.Get(), brushText_.Get());

    DrawPanel(D2D1::RectF(1525, 714, 1896, 950), 4.0f);
    DrawText(L"ÉTAT MÉCANIQUE", D2D1::RectF(1540, 724, 1880, 752), fontHeader_.Get(), brushText_.Get());
    float y = 760.0f;
    auto status = [&](const std::wstring& name, const std::wstring& value, ID2D1Brush* valueBrush) {
        DrawText(name, D2D1::RectF(1540, y, 1710, y + 25), fontSmall_.Get(), brushMuted_.Get(),
                 DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        DrawText(value, D2D1::RectF(1710, y, 1880, y + 25), fontBody_.Get(), valueBrush,
                 DWRITE_TEXT_ALIGNMENT_TRAILING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        y += 30.0f;
    };
    status(L"ENGINE", s.engineRunning ? L"RUNNING" : L"OFF", s.engineRunning ? brushGreen_.Get() : brushMuted_.Get());
    status(L"CONVERTER", s.converterLocked ? L"LOCKED" : (s.converterCoupled ? L"HYDRO" : L"OPEN"), s.converterLocked ? brushGreen_.Get() : brushBronze_.Get());
    status(L"TRANSMISSION", s.gear > 0 ? L"GEAR " + std::to_wstring(s.gear) : L"NEUTRAL", s.gear > 0 ? brushGreen_.Get() : brushMuted_.Get());
    status(L"ENGINE LOAD", Fixed(s.engineLoad * 100.0f) + L" %", brushBronze_.Get());
    status(L"ROAD LOAD", Fixed(s.roadLoadForceN) + L" N", brushBlue_.Get());
    status(L"ACCEL", Fixed(s.accelerationMps2, 2) + L" m/s²", brushText_.Get());

    DrawInputBar(D2D1::RectF(22, 960, 430, 995), L"LT", L"ASSIGNÉ : BRAKE", s.brake);
    DrawInputBar(D2D1::RectF(442, 960, 850, 995), L"RT", L"ASSIGNÉ : THROTTLE", s.throttle);
    DrawText(input_.StatusText(), D2D1::RectF(870, 960, 1510, 995), fontSmall_.Get(),
             input_.ConnectedCount() > 0 ? brushGreen_.Get() : brushBronze_.Get(),
             DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    DrawText(L"W/S = secours clavier", D2D1::RectF(1525, 960, 1880, 995), fontSmall_.Get(), brushMuted_.Get(),
             DWRITE_TEXT_ALIGNMENT_TRAILING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
}

namespace {
D2D1_RECT_F RecipeCard(int i) {
    float x=42.f+464.f*(i%4), y=218.f+122.f*(i/4);
    return D2D1::RectF(x,y,x+444,y+115);
}
D2D1_RECT_F MixTrack(int i) {
    float x=60.f+916.f*(i%2), y=530.f+93.f*(i/2);
    return D2D1::RectF(x,y,x+845,y+29);
}
}
void FairladyApp::Choose(VehiclePreset preset) {
    activeVisualPackIndex_=-1;
    ApplyPreset(preset);
    LoadActiveVisualPack();
    simulation_.StartEngine();
    activeView_=AppView::Drive;
}

void FairladyApp::DrawBank() {
    DrawPanel(D2D1::RectF(12,82,1908,1008),4);
    DrawRoundedButton(D2D1::RectF(618,102,1084,152),L"STUDIO   ·   F10      Ford 6,6  /  WRX 2,0",true,true);
    DrawText(L"Banque de moteurs",D2D1::RectF(42,104,611,150),fontLarge_.Get(),brushText_.Get());
    DrawText(L"Clic ou croix + A   Démarrer au ralenti       B   Retour       X   Origine / personnel",
             D2D1::RectF(44,164,1110,204),fontBody_.Get(),brushMuted_.Get());
    DrawRoundedButton(D2D1::RectF(1128,106,1460,161),L"Recettes d’origine",true,!usePersonal_);
    DrawRoundedButton(D2D1::RectF(1480,106,1878,161),L"Mes réglages enregistrés",true,usePersonal_);
    DrawText(usePersonal_ ? L"Les réglages absents prennent les valeurs d’origine." : L"Les réglages personnels restent intacts.",
             D2D1::RectF(1128,174,1878,210),fontBody_.Get(),brushMuted_.Get());
    for(int i=0;i<int(std::size(cards));++i) {
        const auto& item=Entry(cards[i]);
        auto card=RecipeCard(i);
        bool selected=i==selection_ || PointInRect(mouseLogicalX_,mouseLogicalY_,card);
        DrawPanel(card,5,selected);
        bool oasis=Oasis(item.preset);
        float x=card.left+22,y=card.top+5;
        const wchar_t* version = oasis ? L"OASIS" :
            Devil(item.preset) ? L"DEVIL   /   F9  ATELIER" : item.preset == VehiclePreset::Z31July ? L"FAIRLADY   /   0.6.0-r2" : L"FAIRLADY   /   0.10.1";
        DrawText(version,D2D1::RectF(x,y,card.right-46,y+25),
                 fontSmall_.Get(),oasis?brushGreen_.Get():brushBronze_.Get());
        if(activePreset_==item.preset && simulation_.State().engineRunning)
            DrawStatusDot(card.right-27,y+10,true);
        DrawText(item.name,D2D1::RectF(x,y+29,card.right-10,y+71),
                 fontTitle_.Get(),selected?brushBronze_.Get():brushText_.Get());
        DrawText(item.detail,D2D1::RectF(x,y+72,card.right-12,y+108),fontBody_.Get(),brushMuted_.Get());
    }
    const auto extra=RecipeCard(int(std::size(cards)));
    DrawRoundedButton(extra,L"F10     STUDIO    /    Ford et WRX",true,
        selection_==int(std::size(cards))||PointInRect(mouseLogicalX_,mouseLogicalY_,extra));
    DrawText(L"F1   Conduite      F2   Mécanique      F3   Son      F4   Banc      F5   Mixage      F6   Banque      F7   Réglages      F8   Visuels      F9   Atelier Devil",
             D2D1::RectF(44,950,1878,994),fontBody_.Get(),brushMuted_.Get());
}

void FairladyApp::DrawOasis() {
    const auto p=audio_.Parameters();
    const bool gt=GranTurismo(activePreset_);
    DrawPanel(D2D1::RectF(12,82,1908,1008),4);
    DrawText(VehicleCaption(),D2D1::RectF(42,106,1280,151),fontTitle_.Get(),brushText_.Get());
    DrawText(L"DSP OASIS   /   Régime et charge du banc Fairlady   /   F4 pour régler la pente et la résistance",
        D2D1::RectF(42,158,1850,192),fontBody_.Get(),brushMuted_.Get());
    DrawWaveform(D2D1::RectF(42,205,1878,447));
    const wchar_t* names[]{L"Bloc",L"Admission",L"Échappement",gt?L"Turbo":L"Fréquence du bloc",
        gt?L"Boîte":L"Longueur admission",gt?L"Pneus":L"Tube de descente",gt?L"Vent":L"Absorption",L"Volume général"};
    for(int i=0;i<8;++i) {
        const float db=i==7?p.masterTrimDb:p.busTrimDb[i];
        const bool physical=!gt && i>=3 && i<=6;
        const float range=physical?6.f:20.f;
        const auto value=physical?Fixed(std::pow(10.f,db/20.f),2)+L" ×":Fixed(db,1)+L" dB";
        DrawParameterSlider(MixTrack(i),names[i],.5f+.5f*db/range,value);
    }
    DrawRoundedButton(D2D1::RectF(60,897,465,959),L"Enregistrer pour ce moteur",true);
    DrawRoundedButton(D2D1::RectF(490,897,905,959),L"Réécouter l’original",true);
    DrawAudioMeter(D2D1::RectF(976,897,1821,959),L"Sortie",audio_.Meters().masterRms,true);
}

void FairladyApp::DrawFooter() {
    renderTarget_->FillRectangle(D2D1::RectF(0,1018,1920,1080),brushPanel_.Get());
    const auto& ps=simulation_.State();
    const float grade=simulation_.Config().roadGradePercent;
    DrawParameterSlider(D2D1::RectF(32,1046,437,1071),L"GAZ  ·  RT / W",
                        ps.throttle,Fixed(ps.throttle*100)+L" %");
    DrawRoundedButton(D2D1::RectF(458,1028,658,1070),L"Relâcher",true,pedal_>0.f);
    DrawParameterSlider(D2D1::RectF(699,1046,1099,1071),L"PENTE",
                        (grade+10.f)/20.f,Fixed(grade,1)+L" %");
    DrawRoundedButton(D2D1::RectF(1120,1028,1225,1070),L"Plat",true);
    std::wstring text=Fixed(ps.rpm)+L" tr/min     "+Fixed(simulation_.SpeedKmh(),1)+L" km/h     "+
        (ps.engineRunning?L"F6  Banque":L"Entrée  Démarrer");
    if(reprise_>=0)text=L"Reprise  ·  "+Fixed(repriseRpm_)+L" tr/min";
    if (referenceToastSeconds_>0.f) text=referenceToast_;
    if (!audio_.IsAvailable()) text=L"Audio indisponible";
    else if (audio_.Parameters().muted) text=L"Muet   ·   M pour réactiver";
    DrawText(text,D2D1::RectF(1245,1020,1900,1079),fontBody_.Get(),brushText_.Get(),
             DWRITE_TEXT_ALIGNMENT_CENTER,DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
}

namespace {
D2D1_RECT_F RowBox(float x,float y,float step,int i,float height=46){
    x+=i*step;
    return D2D1::RectF(x,y,x+step-8,y+height);
}
D2D1_RECT_F DevilTrack(int i){
    if(i<0)return i==-1?D2D1::RectF(565,353,1170,380):D2D1::RectF(1240,353,1860,380);
    const float x=54.f+930.f*(i%2),y=453.f+100.f*(i/2);
    return D2D1::RectF(x,y,x+878,y+23);
}
int Decimals(float span){return span<.1f?5:span<=2?3:span<=20?2:span<=200?1:0;}
}
void FairladyApp::DrawDevil(){
    auto p=audio_.Parameters();
    auto& c=simulation_.Config();
    auto knobs=Workshop(p,c);
    DrawPanel(D2D1::RectF(18,82,1902,1006),5);
    const wchar_t* tabs[]={L"1   BLOC",L"2   SOUFFLE",L"3   TUYAUX",L"4   ÉCOUTE",L"5   BANC"};
    for(int i=0;i<5;i++)DrawRoundedButton(RowBox(40,98,190,i),tabs[i],true,devilPage_==i);
    DrawRoundedButton(RowBox(1000,98,213,0),p.isolated?L"Bloc seul":L"Mix complet",true,p.isolated);
    DrawRoundedButton(RowBox(1215,98,165,0),c.turboEnabled?L"Turbo":L"Atmosphérique",true,c.turboEnabled);
    DrawRoundedButton(RowBox(1380,98,267,0),reprise_>=0?L"Arrêter la reprise":activePreset_==VehiclePreset::Cobra?L"Passage 4  ·  5,5 s":L"Reprise  ·  25 s",true,reprise_>=0);
    DrawRoundedButton(RowBox(1647,98,240,0),L"Réglages usine",true);
    DrawText(L"Cylindres",D2D1::RectF(45,184,190,217),fontHeader_.Get(),brushText_.Get());
    DrawText(L"Allumage",D2D1::RectF(45,253,190,287),fontHeader_.Get(),brushText_.Get());
    for(int i=0;i<12;i++){
        DrawRoundedButton(RowBox(190,170,68,i),std::to_wstring(i+1),true,p.cylinders==i+1);
        if(i<p.cylinders){
            const int id=p.engine.firingOrder[i];
            DrawRoundedButton(RowBox(190,239,68,i),std::to_wstring(id),true,id==selectedCylinder_+1);
            DrawRoundedButton(RowBox(1050,170,69,i),std::to_wstring(i+1)+(p.engine.cylinderBank[i]?L"D":L"G"),true,selectedCylinder_==i);
        }
    }
    DrawText(L"Cliquer sur un rang pour échanger deux cylindres. En haut à droite, choisir le cylindre à régler.",
             D2D1::RectF(1050,249,1880,287),fontBody_.Get(),brushMuted_.Get());
    DrawText(L"Cylindre "+std::to_wstring(selectedCylinder_+1),D2D1::RectF(45,335,205,373),fontTitle_.Get(),brushBronze_.Get());
    const bool right=p.engine.cylinderBank[selectedCylinder_]!=0;
    DrawRoundedButton(RowBox(220,330,145,0),L"Gauche",true,!right);
    DrawRoundedButton(RowBox(220,330,145,1),L"Droite",true,right);
    const float phase=p.engine.ignitionPhaseTrimDegrees[selectedCylinder_],trim=p.pipes.trim[selectedCylinder_];
    DrawParameterSlider(DevilTrack(-1),L"PHASE   −90 à +90°",(phase+90)/180,Fixed(phase,1)+L"°");
    DrawParameterSlider(DevilTrack(-2),L"TUBE   −25 à +35 cm",(trim+.25f)/.6f,Fixed(100*trim,1)+L" cm");
    for(int i=0;i<10;i++){
        const auto k=knobs[devilPage_*10+i];
        const auto bar=DevilTrack(i);
        const int precision=Decimals(k.high-k.low);
        DrawParameterSlider(bar,k.label,k.Fraction(),Fixed(*k.value,precision)+L" "+k.unit);
        DrawText(std::wstring(k.part)+L"    ·    "+Fixed(k.low,precision)+L" à "+Fixed(k.high,precision)+L" "+k.unit,
            D2D1::RectF(bar.left+180,bar.top-21,bar.right-142,bar.top),fontSmall_.Get(),brushBronze_.Get());
        DrawText(k.effect,D2D1::RectF(bar.left,bar.bottom+6,bar.right,bar.bottom+33),fontBody_.Get(),brushMuted_.Get());
    }
    for(int i=0;i<3;i++)DrawRoundedButton(RowBox(44,937,82,i),std::wstring(1,wchar_t(L'A'+i)),true,i==devilSlot_);
    DrawRoundedButton(RowBox(300,937,185,0),L"Sauver",true);
    DrawRoundedButton(RowBox(300,937,185,1),L"Charger",true);
    DrawText(reprise_>=0?L"Banc de reprise   ·   "+Fixed(reprise_,1)+L" s   ·   "+Fixed(repriseRpm_)+L" tr/min   ·   Espace pour reprendre la main":
        L"Copies personnelles par moteur   ·   F3  Harmoniques et silencieux   ·   F5  Mixage   ·   F6  Banque",
        D2D1::RectF(699,945,1870,986),fontHeader_.Get(),brushText_.Get());
}
void FairladyApp::ClickDevil(float x,float y){
    auto p=audio_.Parameters();
    auto& c=simulation_.Config();
    auto hit=[&](D2D1_RECT_F r){return PointInRect(x,y,r);};
    for(int i=0;i<5;i++)if(hit(RowBox(40,98,190,i))){devilPage_=i;return;}
    if(hit(RowBox(1000,98,213,0)))p.isolated=!p.isolated;
    else if(hit(RowBox(1215,98,165,0)))c.turboEnabled=!c.turboEnabled;
    else if(hit(RowBox(1380,98,267,0))){
        pedal_=0;
        reprise_=reprise_<0?0.f:-1.f;
        return;
    }else if(hit(RowBox(1647,98,240,0))){
        const bool personal=usePersonal_;
        usePersonal_=false;
        ApplyPreset(activePreset_);
        usePersonal_=personal;
        simulation_.StartEngine();
        return;
    }else if(hit(RowBox(300,937,185,0))){
        referenceToast_=userLibrary_.SaveWorkshop(ActiveVehicleId(),devilSlot_,p,c)?
            L"Copie personnelle enregistrée":L"Échec de l’enregistrement";
        referenceToastSeconds_=3;
        return;
    }else if(hit(RowBox(300,937,185,1))){
        bool ok=userLibrary_.LoadWorkshop(ActiveVehicleId(),devilSlot_,p,c);
        if(ok){selectedCylinder_=0;reprise_=-1;audio_.SetParameters(p);}
        referenceToast_=ok?L"Copie chargée":L"Copie absente ou incompatible";
        referenceToastSeconds_=3;
        return;
    }
    for(int i=0;i<3;i++)if(hit(RowBox(44,937,82,i))){devilSlot_=i;return;}
    for(int i=0;i<12;i++){
        if(hit(RowBox(190,170,68,i))){
            ResizeEngine(p,c,i+1);
            selectedCylinder_=std::min(selectedCylinder_,i);
        }
        if(i>=p.cylinders)continue;
        if(hit(RowBox(1050,170,69,i))){selectedCylinder_=i;return;}
        if(hit(RowBox(190,239,68,i))){audio_.CycleFiringOrderSlot(i,p.cylinders);return;}
    }
    for(int i=0;i<2;i++)if(hit(RowBox(220,330,145,i)))p.engine.cylinderBank[selectedCylinder_]=i;
    for(int i=-2;i<10;i++){
        auto bar=DevilTrack(i);
        bar.top-=8;bar.bottom+=8;
        if(hit(bar)){labDrag_=100+i;SetCapture(hwnd_);DriveSlider(x);return;}
    }
    audio_.SetParameters(p);
}
void FairladyApp::MoveDevil(float x,int i){
    if(activeView_!=AppView::DevilLab||!Devil(activePreset_))return;
    auto p=audio_.Parameters();
    auto& c=simulation_.Config();
    const auto bar=DevilTrack(i);
    const float v=std::clamp((x-bar.left)/(bar.right-bar.left),0.f,1.f);
    if(i==-1)p.engine.ignitionPhaseTrimDegrees[selectedCylinder_]=std::round(180*v)-90;
    else if(i==-2)p.pipes.trim[selectedCylinder_]=(std::round(600*v)-250)/1000.f;
    else Workshop(p,c)[devilPage_*10+i].Move(v);
    SyncEngine(p,c);
    audio_.SetParameters(p);
}

void FairladyApp::DriveSlider(float x) {
    if(labDrag_>=98){MoveDevil(x,labDrag_-100);return;}
    if(labDrag_==0) {
        pedal_=std::clamp((x-32.f)/405.f,0.f,1.f);
        if(pedal_>0 && simulation_.CanStart() && !simulation_.State().engineRunning)simulation_.StartEngine();
    } else if(labDrag_==1) {
        float grade=std::clamp((x-699.f)/20.f-10.f,-10.f,10.f);
        simulation_.Config().roadGradePercent=std::abs(grade)<.2f?0.f:grade;
    } else if(labDrag_>=2) {
        int i=labDrag_-2;
        const auto r=MixTrack(i);
        float value=std::clamp(2.f*(x-r.left)/(r.right-r.left)-1.f,-1.f,1.f);
        if(std::abs(value)<.02f)value=0;
        float range=!GranTurismo(activePreset_) && i>=3 && i<=6?6.f:20.f;
        if(i==7)audio_.SetMasterTrimDb(value*range);
        else audio_.SetBusTrimDb(static_cast<AudioBus>(i),value*range);
    }
}

void FairladyApp::DrawAudioMeter(const D2D1_RECT_F& rect, const std::wstring& label, float value, bool active) {
    DrawPanel(rect, 3.0f, active);
    DrawText(label, D2D1::RectF(rect.left + 10, rect.top, rect.left + 116, rect.bottom), fontSmall_.Get(),
             active ? brushText_.Get() : brushMuted_.Get(), DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    const D2D1_RECT_F track = D2D1::RectF(rect.left + 122, rect.top + 10, rect.right - 12, rect.bottom - 10);
    renderTarget_->FillRectangle(track, brushGrid_.Get());
    value = std::clamp(value, 0.0f, 1.0f);
    renderTarget_->FillRectangle(D2D1::RectF(track.left, track.top, track.left + (track.right - track.left) * value, track.bottom),
                                 active ? brushBronze_.Get() : brushMuted_.Get());
}

void FairladyApp::DrawParameterSlider(const D2D1_RECT_F& rect, const std::wstring& label, float normalized,
                                       const std::wstring& value, bool active) {
    DrawText(label, D2D1::RectF(rect.left, rect.top - 20, rect.left + 180, rect.top), fontSmall_.Get(),
             active ? brushMuted_.Get() : brushBorder_.Get(), DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    DrawText(value, D2D1::RectF(rect.right - 140, rect.top - 20, rect.right, rect.top), fontSmall_.Get(),
             active ? brushText_.Get() : brushMuted_.Get(), DWRITE_TEXT_ALIGNMENT_TRAILING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    renderTarget_->FillRectangle(rect, brushGrid_.Get());
    normalized = std::clamp(normalized, 0.0f, 1.0f);
    renderTarget_->FillRectangle(D2D1::RectF(rect.left, rect.top, rect.left + (rect.right - rect.left) * normalized, rect.bottom),
                                 active ? brushBronze_.Get() : brushMuted_.Get());
    const float knobX = rect.left + (rect.right - rect.left) * normalized;
    renderTarget_->FillEllipse(D2D1::Ellipse({knobX, (rect.top + rect.bottom) * 0.5f}, 5.0f, 11.0f),
                               active ? brushText_.Get() : brushMuted_.Get());
}

void FairladyApp::DrawWaveform(const D2D1_RECT_F& rect) {
    DrawPanel(rect, 4.0f);
    const auto parameters = audio_.Parameters();
    const std::wstring monitorTitle = L"FORME D’ONDE — MONITOR: " + WaveStageName(parameters.monitorStage) +
        (parameters.monitorSolo ? L" [SOLO AUDIO]" : L"");
    DrawText(monitorTitle, D2D1::RectF(rect.left + 12, rect.top + 8, rect.right - 12, rect.top + 34),
             fontHeader_.Get(), parameters.monitorSolo ? brushBronze_.Get() : brushText_.Get());
    const D2D1_RECT_F plot = D2D1::RectF(rect.left + 14, rect.top + 42, rect.right - 14, rect.bottom - 14);
    DrawGrid(plot);
    DrawLine({plot.left, (plot.top + plot.bottom) * 0.5f}, {plot.right, (plot.top + plot.bottom) * 0.5f}, brushBorder_.Get(), 1.0f);
    const auto waveform = audio_.Waveform();
    if (waveform.size() < 2) return;
    D2D1_POINT_2F previous{plot.left, (plot.top + plot.bottom) * 0.5f};
    for (std::size_t i = 1; i < waveform.size(); ++i) {
        const float x = plot.left + (plot.right - plot.left) * static_cast<float>(i) / static_cast<float>(waveform.size() - 1);
        const float y = (plot.top + plot.bottom) * 0.5f - std::clamp(waveform[i], -1.0f, 1.0f) * (plot.bottom - plot.top) * 0.43f;
        const D2D1_POINT_2F point{x, y};
        DrawLine(previous, point, brushBronze_.Get(), 1.5f);
        previous = point;
    }
}

void FairladyApp::DrawSpectrum(const D2D1_RECT_F& rect) {
    DrawPanel(rect, 4.0f);
    DrawText(L"SPECTRE DU POINT DE SONDE — 0 À 12 kHz", D2D1::RectF(rect.left + 12, rect.top + 8, rect.right - 12, rect.top + 34),
             fontHeader_.Get(), brushText_.Get());
    const D2D1_RECT_F plot = D2D1::RectF(rect.left + 16, rect.top + 42, rect.right - 14, rect.bottom - 28);
    DrawGrid(plot);
    const auto waveform = audio_.Waveform();
    if (waveform.size() < 64) return;
    constexpr int bars = 48;
    const float maxBin = static_cast<float>(waveform.size()) * 0.25f; // 12 kHz at 48 kHz.
    for (int b = 0; b < bars; ++b) {
        const float curved = std::pow(static_cast<float>(b + 1) / static_cast<float>(bars), 1.55f);
        const int k = std::max(1, static_cast<int>(curved * maxBin));
        float real = 0.0f;
        float imag = 0.0f;
        for (std::size_t n = 0; n < waveform.size(); n += 2) {
            const float window = 0.5f - 0.5f * std::cos(2.0f * kPi * static_cast<float>(n) / static_cast<float>(waveform.size() - 1));
            const float angle = 2.0f * kPi * static_cast<float>(k) * static_cast<float>(n) / static_cast<float>(waveform.size());
            real += waveform[n] * window * std::cos(angle);
            imag -= waveform[n] * window * std::sin(angle);
        }
        const float magnitude = std::sqrt(real * real + imag * imag) / 18.0f;
        const float level = std::clamp(std::log10(1.0f + magnitude * 9.0f), 0.0f, 1.0f);
        const float x0 = plot.left + (plot.right - plot.left) * static_cast<float>(b) / static_cast<float>(bars);
        const float x1 = plot.left + (plot.right - plot.left) * static_cast<float>(b + 1) / static_cast<float>(bars) - 2.0f;
        const float y = plot.bottom - level * (plot.bottom - plot.top);
        renderTarget_->FillRectangle(D2D1::RectF(x0 + 1.0f, y, x1, plot.bottom), level > 0.76f ? brushRed_.Get() : brushBronze_.Get());
    }
    DrawText(L"80 Hz", D2D1::RectF(plot.left, plot.bottom + 3, plot.left + 80, rect.bottom), fontSmall_.Get(), brushMuted_.Get());
    DrawText(L"1 kHz", D2D1::RectF((plot.left + plot.right) * 0.45f, plot.bottom + 3, (plot.left + plot.right) * 0.60f, rect.bottom), fontSmall_.Get(), brushMuted_.Get());
    DrawText(L"12 kHz", D2D1::RectF(plot.right - 80, plot.bottom + 3, plot.right, rect.bottom), fontSmall_.Get(), brushMuted_.Get(), DWRITE_TEXT_ALIGNMENT_TRAILING);
}

void FairladyApp::DrawAudioChain(const D2D1_RECT_F& rect) {
    DrawPanel(rect, 4.0f);
    DrawText(L"RADIATING ENDPOINTS — EVERY BUS HAS A SOURCE AND A PROPAGATION PATH",
             D2D1::RectF(rect.left + 14, rect.top + 8, rect.right - 14, rect.top + 34),
             fontHeader_.Get(), brushText_.Get());

    static const std::array<std::wstring, kAudioBusCount> sources{
        L"cylinder pressure → piston force",
        L"intake valve pulse → plenum",
        L"exhaust valve pressure → chambers",
        L"blade loading / explicit imbalance",
        L"fluid blade ripple from slip + torque",
        L"tooth contact force → case",
        L"no contact source model — silent"
    };
    static const std::array<std::wstring, kAudioBusCount> domains{
        L"STRUCTURE → AIR", L"GAS → AIR", L"GAS → AIR", L"STRUCTURE → AIR",
        L"FLUID/STRUCTURE → AIR", L"STRUCTURE → AIR", L"SURFACE → STRUCTURE/AIR"
    };

    const auto params = audio_.Parameters();
    const auto meters = audio_.Meters();
    constexpr float cardW = 196.0f;
    constexpr float cardH = 96.0f;
    constexpr float gapX = 12.0f;
    constexpr float gapY = 12.0f;
    for (std::size_t i = 0; i < kAudioBusCount; ++i) {
        const int row = static_cast<int>(i / 4);
        const int col = static_cast<int>(i % 4);
        const float x = rect.left + 18.0f + col * (cardW + gapX);
        const float y = rect.top + 48.0f + row * (cardH + gapY);
        const D2D1_RECT_F card = D2D1::RectF(x, y, x + cardW, y + cardH);
        const bool selected = static_cast<std::size_t>(selectedAudioBus_) == i;
        const bool enabled = params.busEnabled[i];
        DrawPanel(card, 4.0f, selected);
        DrawStatusDot(card.left + 13, card.top + 15, enabled);
        DrawText(AudioBusName(static_cast<AudioBus>(i)),
                 D2D1::RectF(card.left + 26, card.top + 3, card.right - 6, card.top + 28),
                 fontHeader_.Get(), enabled ? brushText_.Get() : brushMuted_.Get(),
                 DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        DrawText(sources[i], D2D1::RectF(card.left + 10, card.top + 30, card.right - 10, card.top + 51),
                 fontSmall_.Get(), brushMuted_.Get(), DWRITE_TEXT_ALIGNMENT_LEADING,
                 DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        DrawText(domains[i], D2D1::RectF(card.left + 10, card.top + 51, card.right - 10, card.top + 70),
                 fontSmall_.Get(), i == static_cast<std::size_t>(AudioBus::TireRoad) ? brushRed_.Get() : brushBlue_.Get(),
                 DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        const D2D1_RECT_F meter = D2D1::RectF(card.left + 10, card.bottom - 17, card.right - 10, card.bottom - 8);
        renderTarget_->FillRectangle(meter, brushGrid_.Get());
        renderTarget_->FillRectangle(D2D1::RectF(meter.left, meter.top,
            meter.left + (meter.right - meter.left) * std::clamp(meters.busPeak[i] * 2.5f, 0.0f, 1.0f), meter.bottom),
            enabled ? brushBronze_.Get() : brushMuted_.Get());
    }

    const float mixX = rect.left + 18.0f + 3.0f * (cardW + gapX);
    const float mixY = rect.top + 48.0f + (cardH + gapY);
    const D2D1_RECT_F mix = D2D1::RectF(mixX, mixY, mixX + cardW, mixY + cardH);
    DrawPanel(mix, 4.0f, true);
    DrawText(L"FINAL MIXER", D2D1::RectF(mix.left + 8, mix.top + 4, mix.right - 8, mix.top + 30),
             fontHeader_.Get(), brushBronze_.Get(), DWRITE_TEXT_ALIGNMENT_CENTER,
             DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    DrawText(L"gain / mute only\nno source synthesis", D2D1::RectF(mix.left + 8, mix.top + 30, mix.right - 8, mix.top + 66),
             fontSmall_.Get(), brushMuted_.Get(), DWRITE_TEXT_ALIGNMENT_CENTER,
             DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    const float level = std::clamp(meters.masterRms * 4.0f, 0.0f, 1.0f);
    renderTarget_->FillRectangle(D2D1::RectF(mix.left + 18, mix.bottom - 18,
        mix.left + 18 + (mix.right - mix.left - 36) * level, mix.bottom - 9), brushGreen_.Get());
}

void FairladyApp::DrawAudioInspector(const D2D1_RECT_F& rect) {
    DrawPanel(rect, 4.0f);
    const std::size_t busIndex = static_cast<std::size_t>(selectedAudioBus_);
    const std::size_t stageIndex = static_cast<std::size_t>(selectedWaveStage_);
    const auto params = audio_.Parameters();
    const auto meters = audio_.Meters();

    DrawText(L"WAVE NODE INSPECTOR", D2D1::RectF(rect.left + 16, rect.top + 10, rect.right - 16, rect.top + 38),
             fontHeader_.Get(), brushText_.Get());
    DrawStatusDot(rect.left + 20, rect.top + 58, params.busEnabled[busIndex]);
    DrawText(WaveStageName(selectedWaveStage_), D2D1::RectF(rect.left + 36, rect.top + 42, rect.right - 16, rect.top + 76),
             fontTitle_.Get(), brushBronze_.Get(), DWRITE_TEXT_ALIGNMENT_LEADING,
             DWRITE_PARAGRAPH_ALIGNMENT_CENTER);

    DrawText(L"DOMAIN", D2D1::RectF(rect.left + 16, rect.top + 82, rect.left + 110, rect.top + 104),
             fontSmall_.Get(), brushMuted_.Get());
    DrawText(WaveStageDomain(selectedWaveStage_), D2D1::RectF(rect.left + 110, rect.top + 82, rect.right - 16, rect.top + 104),
             fontSmall_.Get(), brushBlue_.Get(), DWRITE_TEXT_ALIGNMENT_TRAILING);

    DrawText(L"PHYSICAL SOURCE — NO SYNTHETIC PARASITE", D2D1::RectF(rect.left + 16, rect.top + 110, rect.right - 16, rect.top + 132),
             fontSmall_.Get(), brushMuted_.Get());
    DrawPanel(D2D1::RectF(rect.left + 16, rect.top + 134, rect.right - 16, rect.top + 192), 3.0f);
    DrawText(WaveStageSource(selectedWaveStage_), D2D1::RectF(rect.left + 26, rect.top + 138, rect.right - 26, rect.top + 188),
             fontSmall_.Get(), brushText_.Get(), DWRITE_TEXT_ALIGNMENT_LEADING,
             DWRITE_PARAGRAPH_ALIGNMENT_CENTER);

    DrawText(L"OUTPUT / DESTINATION", D2D1::RectF(rect.left + 16, rect.top + 198, rect.right - 16, rect.top + 220),
             fontSmall_.Get(), brushMuted_.Get());
    DrawPanel(D2D1::RectF(rect.left + 16, rect.top + 222, rect.right - 16, rect.top + 262), 3.0f);
    DrawText(WaveStageDestination(selectedWaveStage_), D2D1::RectF(rect.left + 26, rect.top + 224, rect.right - 26, rect.top + 260),
             fontSmall_.Get(), brushBlue_.Get(), DWRITE_TEXT_ALIGNMENT_LEADING,
             DWRITE_PARAGRAPH_ALIGNMENT_CENTER);

    DrawText(L"PHYSICAL PARAMETERS", D2D1::RectF(rect.left + 16, rect.top + 272, rect.left + 260, rect.top + 296),
             fontSmall_.Get(), brushMuted_.Get());
    const int physicalPages = PhysicalParameterPageCount(selectedAudioBus_);
    DrawText(L"PAGE " + std::to_wstring(physicalParameterPage_ + 1) + L" / " + std::to_wstring(physicalPages),
             D2D1::RectF(rect.left + 260, rect.top + 272, rect.right - 16, rect.top + 296),
             fontSmall_.Get(), brushBronze_.Get(), DWRITE_TEXT_ALIGNMENT_TRAILING);

    for (int visible = 0; visible < 5; ++visible) {
        const int slot = physicalParameterPage_ * 5 + visible;
        const auto d = DescribePhysicalParameter(selectedAudioBus_, slot, params);
        const float y = rect.top + 304.0f + visible * 54.0f;
        DrawParameterSlider(D2D1::RectF(rect.left + 20, y, rect.right - 20, y + 30),
                            d.label, d.normalized, d.value, d.active);
    }

    DrawRoundedButton(D2D1::RectF(rect.left + 20, rect.top + 582, rect.right - 20, rect.top + 616),
                      physicalPages > 1 ? L"NEXT PHYSICAL PARAMETER PAGE" : L"SINGLE PHYSICAL PAGE",
                      physicalPages > 1, physicalPages > 1);
    DrawRoundedButton(D2D1::RectF(rect.left + 20, rect.top + 624, rect.right - 20, rect.top + 660),
                      params.monitorSolo ? L"MONITOR SOLO ON — HEARING THIS NODE" : L"MONITOR SOLO OFF — CLICK TO HEAR NODE",
                      true, params.monitorSolo);

    DrawPanel(D2D1::RectF(rect.left + 16, rect.top + 672, rect.right - 16, rect.top + 862), 3.0f);
    DrawText(L"FINAL RADIATOR MIXER — POST-PROPAGATION ONLY · F5 FULL CONSOLE",
             D2D1::RectF(rect.left + 28, rect.top + 682, rect.right - 28, rect.top + 708),
             fontSmall_.Get(), brushBronze_.Get());
    DrawText(AudioBusName(selectedAudioBus_), D2D1::RectF(rect.left + 28, rect.top + 710, rect.right - 28, rect.top + 736),
             fontHeader_.Get(), brushText_.Get());
    DrawParameterSlider(D2D1::RectF(rect.left + 28, rect.top + 742, rect.right - 28, rect.top + 772),
                        L"RADIATOR TRIM", NormalizeRange(params.busTrimDb[busIndex], -20.0f, 20.0f),
                        Fixed(params.busTrimDb[busIndex], 1) + L" dB");
    DrawRoundedButton(D2D1::RectF(rect.left + 28, rect.top + 786, rect.right - 28, rect.top + 822),
                      params.busEnabled[busIndex] ? L"RADIATOR IN MIX — CLICK TO MUTE" : L"RADIATOR MUTED — CLICK TO ENABLE",
                      true, params.busEnabled[busIndex]);
    DrawAudioMeter(D2D1::RectF(rect.left + 28, rect.top + 828, rect.right - 28, rect.top + 854),
                   L"RADIATOR PEAK", meters.busPeak[busIndex] * 2.5f, params.busEnabled[busIndex]);

    const float stagePeak = stageIndex < kWaveStageCount ? meters.stagePeak[stageIndex] : 0.0f;
    const float stageFrequency = stageIndex < kWaveStageCount ? meters.stageFrequencyHz[stageIndex] : 0.0f;
    DrawText(L"LIVE NODE", D2D1::RectF(rect.left + 18, rect.top + 872, rect.left + 160, rect.top + 896),
             fontSmall_.Get(), brushMuted_.Get());
    DrawText(L"Peak " + Fixed(stagePeak, 4), D2D1::RectF(rect.left + 160, rect.top + 872, rect.right - 18, rect.top + 896),
             fontBody_.Get(), brushText_.Get(), DWRITE_TEXT_ALIGNMENT_TRAILING);
    DrawText(L"Dominant physical rate", D2D1::RectF(rect.left + 18, rect.top + 898, rect.left + 240, rect.top + 922),
             fontSmall_.Get(), brushMuted_.Get());
    DrawText(Fixed(stageFrequency, 2) + L" Hz", D2D1::RectF(rect.left + 240, rect.top + 898, rect.right - 18, rect.top + 922),
             fontBody_.Get(), stageFrequency >= 21600.0f ? brushRed_.Get() : brushText_.Get(), DWRITE_TEXT_ALIGNMENT_TRAILING);
    if (stageFrequency >= 21600.0f) {
        DrawText(L"Above 48 kHz Nyquist guard: no clamping, no alias whistle.",
                 D2D1::RectF(rect.left + 18, rect.top + 922, rect.right - 18, rect.top + 946),
                 fontSmall_.Get(), brushRed_.Get());
    }

    const auto referenceComponent = CurrentReferenceComponent();
    const bool sealed = userLibrary_.HasComponent(ActiveVehicleId(), referenceComponent);
    DrawRoundedButton(D2D1::RectF(rect.left + 20, rect.bottom - 54, rect.left + 214, rect.bottom - 14),
                      sealed ? L"RE-SEAL REFERENCE" : L"SEAL REFERENCE", true, sealed);
    DrawRoundedButton(D2D1::RectF(rect.left + 222, rect.bottom - 54, rect.right - 116, rect.bottom - 14),
                      L"FACTORY", true, false);
    DrawRoundedButton(D2D1::RectF(rect.right - 108, rect.bottom - 54, rect.right - 20, rect.bottom - 14),
                      params.muted ? L"UNMUTE" : L"MUTE", audio_.IsAvailable(), !params.muted, params.muted);
}

void FairladyApp::DrawWaveStageGraph(const D2D1_RECT_F& rect) {
    DrawPanel(rect, 4.0f);
    DrawText(L"CAUSAL WAVE NETWORK — CLICK ANY NODE TO PROBE THE WAVE",
             D2D1::RectF(rect.left + 14, rect.top + 8, rect.right - 14, rect.top + 34),
             fontHeader_.Get(), brushText_.Get());
    const auto meters = audio_.Meters();

    struct StageCard { WaveStage stage; float x; float y; float w; };
    const std::array<StageCard, 17> cards{{
        {WaveStage::CylinderSource, 650, 128, 142}, {WaveStage::BlockForce, 810, 128, 142},
        {WaveStage::BlockRadiation, 970, 128, 160}, {WaveStage::IntakeRunner, 650, 205, 142},
        {WaveStage::IntakeMouth, 810, 205, 142}, {WaveStage::ExhaustRunner, 650, 282, 110},
        {WaveStage::ExhaustManifold, 772, 282, 110}, {WaveStage::TurbineOutlet, 894, 282, 100},
        {WaveStage::Downpipe, 1006, 282, 94}, {WaveStage::MufflerChamber1, 1112, 282, 104},
        {WaveStage::MufflerChamber2, 1228, 282, 104}, {WaveStage::Tailpipe, 1344, 282, 92},
        {WaveStage::TurboHousing, 650, 359, 142}, {WaveStage::ConverterHousing, 810, 359, 160},
        {WaveStage::TransmissionCase, 988, 359, 166}, {WaveStage::TireRoad, 1172, 359, 126},
        {WaveStage::FinalMix, 1316, 359, 120}
    }};

    auto connection = [&](WaveStage a, WaveStage b) {
        const StageCard* ca = nullptr; const StageCard* cb = nullptr;
        for (const auto& c : cards) { if (c.stage == a) ca = &c; if (c.stage == b) cb = &c; }
        if (!ca || !cb) return;
        DrawLine({ca->x + ca->w, ca->y + 29}, {cb->x, cb->y + 29}, brushBronzeDim_.Get(), 2.0f);
    };
    connection(WaveStage::CylinderSource, WaveStage::BlockForce);
    connection(WaveStage::BlockForce, WaveStage::BlockRadiation);
    connection(WaveStage::CylinderSource, WaveStage::IntakeRunner);
    connection(WaveStage::IntakeRunner, WaveStage::IntakeMouth);
    connection(WaveStage::CylinderSource, WaveStage::ExhaustRunner);
    connection(WaveStage::ExhaustRunner, WaveStage::ExhaustManifold);
    connection(WaveStage::ExhaustManifold, WaveStage::TurbineOutlet);
    connection(WaveStage::TurbineOutlet, WaveStage::Downpipe);
    connection(WaveStage::Downpipe, WaveStage::MufflerChamber1);
    connection(WaveStage::MufflerChamber1, WaveStage::MufflerChamber2);
    connection(WaveStage::MufflerChamber2, WaveStage::Tailpipe);

    for (const auto& card : cards) {
        const D2D1_RECT_F r = D2D1::RectF(card.x, card.y, card.x + card.w, card.y + 58.0f);
        const bool selected = card.stage == selectedWaveStage_;
        DrawPanel(r, 3.0f, selected);
        const std::size_t index = static_cast<std::size_t>(card.stage);
        const float peak = index < kWaveStageCount ? meters.stagePeak[index] : 0.0f;
        DrawText(WaveStageName(card.stage), D2D1::RectF(r.left + 6, r.top + 3, r.right - 6, r.top + 34),
                 fontSmall_.Get(), selected ? brushBronze_.Get() : brushText_.Get(),
                 DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        const D2D1_RECT_F meter = D2D1::RectF(r.left + 8, r.bottom - 12, r.right - 8, r.bottom - 6);
        renderTarget_->FillRectangle(meter, brushGrid_.Get());
        renderTarget_->FillRectangle(D2D1::RectF(meter.left, meter.top,
            meter.left + (meter.right - meter.left) * std::clamp(peak * 3.0f, 0.0f, 1.0f), meter.bottom),
            selected ? brushBronze_.Get() : brushGreen_.Get());
    }

    DrawText(L"BLOCK PATH", D2D1::RectF(1148, 128, 1436, 154), fontSmall_.Get(), brushMuted_.Get(), DWRITE_TEXT_ALIGNMENT_TRAILING);
    DrawText(L"INTAKE PATH", D2D1::RectF(970, 205, 1436, 231), fontSmall_.Get(), brushMuted_.Get(), DWRITE_TEXT_ALIGNMENT_TRAILING);
    DrawText(L"EXHAUST GAS PATH", D2D1::RectF(650, 258, 930, 280), fontSmall_.Get(), brushMuted_.Get());
    DrawText(L"INDEPENDENT STRUCTURAL SOURCES / FINAL RADIATORS", D2D1::RectF(650, 335, 1180, 357), fontSmall_.Get(), brushMuted_.Get());
}

void FairladyApp::DrawHarmonicEditor(const D2D1_RECT_F& rect) {
    DrawPanel(rect, 4.0f);
    const auto params = audio_.Parameters();
    const auto meters = audio_.Meters();
    const int count = std::clamp(simulation_.Config().cylinderCount, 1, static_cast<int>(kMaxCylinders));

    DrawText(L"CYLINDER SOURCE BUILDER — ONE SHARED HARMONIC BANK, ZERO PER-CYLINDER VARIATION",
             D2D1::RectF(rect.left + 16, rect.top + 10, rect.right - 16, rect.top + 38),
             fontHeader_.Get(), brushText_.Get());
    DrawText(L"Overall amplitude is locked to burned fuel energy and cylinder pressure. Bars only define waveform shape.",
             D2D1::RectF(rect.left + 16, rect.top + 38, rect.right - 16, rect.top + 64),
             fontSmall_.Get(), brushGreen_.Get());

    const D2D1_RECT_F plot = D2D1::RectF(rect.left + 20, rect.top + 76, rect.right - 20, rect.top + 252);
    DrawGrid(plot);
    const float centerY = (plot.top + plot.bottom) * 0.5f;
    DrawLine({plot.left, centerY}, {plot.right, centerY}, brushBorder_.Get(), 1.0f);
    const int shown = 16;
    const float barW = (plot.right - plot.left) / static_cast<float>(shown);
    for (int i = 0; i < shown; ++i) {
        const float a = params.engine.harmonicAmplitude[static_cast<std::size_t>(i)];
        const float x0 = plot.left + i * barW + 3.0f;
        const float x1 = plot.left + (i + 1) * barW - 3.0f;
        const float y = centerY - std::clamp(a / 2.0f, -1.0f, 1.0f) * (plot.bottom - plot.top) * 0.44f;
        const bool selected = i == selectedHarmonic_;
        renderTarget_->FillRectangle(D2D1::RectF(x0, std::min(y, centerY), x1, std::max(y, centerY)),
                                     selected ? brushBronze_.Get() : brushBlue_.Get());
        DrawText(std::to_wstring(i + 1), D2D1::RectF(x0, plot.bottom - 20, x1, plot.bottom),
                 fontSmall_.Get(), selected ? brushBronze_.Get() : brushMuted_.Get(), DWRITE_TEXT_ALIGNMENT_CENTER);
    }

    const int h = std::clamp(selectedHarmonic_, 0, static_cast<int>(kMaxHarmonics) - 1);
    const float amp = params.engine.harmonicAmplitude[static_cast<std::size_t>(h)];
    const float phase = params.engine.harmonicPhaseDegrees[static_cast<std::size_t>(h)];
    DrawParameterSlider(D2D1::RectF(rect.left + 24, rect.top + 270, rect.right - 24, rect.top + 302),
                        L"SELECTED HARMONIC " + std::to_wstring(h + 1) + L" AMPLITUDE",
                        std::clamp((amp + 2.0f) / 4.0f, 0.0f, 1.0f), Fixed(amp, 3));
    DrawParameterSlider(D2D1::RectF(rect.left + 24, rect.top + 318, rect.right - 24, rect.top + 350),
                        L"SELECTED HARMONIC PHASE", std::clamp((phase + 180.0f) / 360.0f, 0.0f, 1.0f),
                        Fixed(phase, 1) + L"°");

    DrawText(L"FIRING ORDER — CLICK SLOT TO SWAP WITH NEXT", D2D1::RectF(rect.left + 20, rect.top + 366, rect.right - 20, rect.top + 390),
             fontSmall_.Get(), brushBronze_.Get());
    const float usable = rect.right - rect.left - 40.0f;
    const float gap = 5.0f;
    const float boxW = (usable - gap * static_cast<float>(count - 1)) / static_cast<float>(count);
    for (int sequence = 0; sequence < count; ++sequence) {
        const float x = rect.left + 20.0f + sequence * (boxW + gap);
        const D2D1_RECT_F box = D2D1::RectF(x, rect.top + 394, x + boxW, rect.top + 444);
        DrawPanel(box, 3.0f, params.engine.firingOrder[static_cast<std::size_t>(sequence)] - 1 == selectedCylinder_);
        const int cylinder = params.engine.firingOrder[static_cast<std::size_t>(sequence)];
        const float basePhase = 720.0f * static_cast<float>(sequence) / static_cast<float>(count);
        DrawText(L"C" + std::to_wstring(cylinder) + L"\n" + Fixed(basePhase) + L"°", box,
                 fontSmall_.Get(), brushText_.Get(), DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    }

    DrawText(L"CYLINDER IGNITION PHASE TRIM — EXPLICIT USER VALUE", D2D1::RectF(rect.left + 20, rect.top + 454, rect.right - 20, rect.top + 478),
             fontSmall_.Get(), brushMuted_.Get());
    const int cyl = std::clamp(selectedCylinder_, 0, count - 1);
    const float trim = params.engine.ignitionPhaseTrimDegrees[static_cast<std::size_t>(cyl)];
    DrawParameterSlider(D2D1::RectF(rect.left + 24, rect.top + 482, rect.right - 24, rect.top + 514),
                        L"CYLINDER " + std::to_wstring(cyl + 1) + L" PHASE TRIM",
                        std::clamp((trim + 90.0f) / 180.0f, 0.0f, 1.0f), Fixed(trim, 1) + L"°");

    DrawText(L"Event rate / cylinder: " + Fixed(meters.perCylinderEventHz, 2) + L" Hz    Total: " +
             Fixed(meters.totalCombustionEventHz, 2) + L" Hz    Pressure: " +
             Fixed(meters.peakCylinderPressureKPa) + L" kPa",
             D2D1::RectF(rect.left + 20, rect.bottom - 36, rect.right - 20, rect.bottom - 10),
             fontSmall_.Get(), brushText_.Get());
}

void FairladyApp::DrawMufflerEditor(const D2D1_RECT_F& rect) {
    DrawPanel(rect, 4.0f);
    const auto params = audio_.Parameters();
    const auto meters = audio_.Meters();
    DrawText(L"MUFFLER GEOMETRY — THE WAVE ENTERS FROM THE DOWNPIPE AND LEAVES THROUGH THE TAILPIPE",
             D2D1::RectF(rect.left + 16, rect.top + 10, rect.right - 16, rect.top + 38),
             fontHeader_.Get(), brushText_.Get());
    DrawText(L"Length controls propagation time; section changes control impedance reflection; absorption removes energy.",
             D2D1::RectF(rect.left + 16, rect.top + 38, rect.right - 16, rect.top + 64),
             fontSmall_.Get(), brushGreen_.Get());

    const float y = rect.top + 170.0f;
    const float x0 = rect.left + 28.0f;
    const float x1 = rect.right - 28.0f;
    const float totalLength = params.exhaust.downpipeLengthM + params.exhaust.chamber1LengthM +
        params.exhaust.interconnectLengthM + params.exhaust.chamber2LengthM + params.exhaust.tailpipeLengthM;
    const float scale = (x1 - x0) / std::max(0.5f, totalLength);
    float cursor = x0;
    auto section = [&](const std::wstring& label, float length, float diameter, ID2D1Brush* brush, bool chamber) {
        const float w = std::max(38.0f, length * scale);
        const float h = chamber ? std::clamp(diameter * 500.0f, 66.0f, 145.0f) : std::clamp(diameter * 520.0f, 20.0f, 55.0f);
        const D2D1_RECT_F r = D2D1::RectF(cursor, y - h * 0.5f, std::min(x1, cursor + w), y + h * 0.5f);
        renderTarget_->FillRoundedRectangle(D2D1::RoundedRect(r, chamber ? 18.0f : 6.0f, chamber ? 18.0f : 6.0f), brushPanel2_.Get());
        renderTarget_->DrawRoundedRectangle(D2D1::RoundedRect(r, chamber ? 18.0f : 6.0f, chamber ? 18.0f : 6.0f), brush, 2.0f);
        DrawText(label + L"\n" + Fixed(length, 2) + L" m × " + Fixed(diameter * 1000.0f) + L" mm",
                 D2D1::RectF(r.left + 4, r.top, r.right - 4, r.bottom), fontSmall_.Get(), brushText_.Get(),
                 DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        cursor = r.right;
    };
    section(L"DOWNPIPE", params.exhaust.downpipeLengthM, params.exhaust.downpipeDiameterM, brushBlue_.Get(), false);
    section(L"CHAMBER 1", params.exhaust.chamber1LengthM, params.exhaust.chamber1DiameterM, brushBronze_.Get(), true);
    section(L"INTERCONNECT", params.exhaust.interconnectLengthM, params.exhaust.interconnectDiameterM, brushBlue_.Get(), false);
    section(L"CHAMBER 2", params.exhaust.chamber2LengthM, params.exhaust.chamber2DiameterM, brushBronze_.Get(), true);
    section(L"TAILPIPE", params.exhaust.tailpipeLengthM, params.exhaust.tailpipeDiameterM, brushGreen_.Get(), false);

    const std::array<std::pair<std::wstring, std::wstring>, 6> rows{{
        {L"Chamber 1 round-trip", Fixed(meters.mufflerRoundTrip1Hz, 1) + L" Hz"},
        {L"Chamber 1 absorption", Fixed(params.exhaust.chamber1Absorption * 100.0f, 1) + L" %"},
        {L"Chamber 2 round-trip", Fixed(meters.mufflerRoundTrip2Hz, 1) + L" Hz"},
        {L"Chamber 2 absorption", Fixed(params.exhaust.chamber2Absorption * 100.0f, 1) + L" %"},
        {L"Exhaust sound speed", Fixed(meters.exhaustSpeedOfSoundMps, 1) + L" m/s"},
        {L"Current monitored node", WaveStageName(selectedWaveStage_)}
    }};
    float rowY = rect.top + 310.0f;
    for (const auto& row : rows) {
        DrawText(row.first, D2D1::RectF(rect.left + 28, rowY, rect.left + 360, rowY + 30), fontBody_.Get(), brushMuted_.Get(),
                 DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        DrawText(row.second, D2D1::RectF(rect.left + 360, rowY, rect.right - 28, rowY + 30), fontHeader_.Get(), brushText_.Get(),
                 DWRITE_TEXT_ALIGNMENT_TRAILING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        rowY += 42.0f;
    }
    DrawText(L"Use the right inspector pages to edit every dimension and absorption value while holding throttle live.",
             D2D1::RectF(rect.left + 28, rect.bottom - 50, rect.right - 28, rect.bottom - 12),
             fontSmall_.Get(), brushBronze_.Get(), DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
}

void FairladyApp::DrawWaveSourceEditor(const D2D1_RECT_F& rect) {
    if (selectedAudioBus_ == AudioBus::BlockRadiation) {
        DrawHarmonicEditor(rect);
        return;
    }
    if (selectedAudioBus_ == AudioBus::Tailpipe) {
        DrawMufflerEditor(rect);
        return;
    }

    DrawPanel(rect, 4.0f);
    const auto meters = audio_.Meters();
    const std::size_t stage = static_cast<std::size_t>(selectedWaveStage_);
    DrawText(L"PHYSICAL SOURCE MODULE — " + WaveStageName(selectedWaveStage_),
             D2D1::RectF(rect.left + 16, rect.top + 10, rect.right - 16, rect.top + 40),
             fontHeader_.Get(), brushText_.Get());
    DrawPanel(D2D1::RectF(rect.left + 20, rect.top + 62, rect.right - 20, rect.top + 140), 3.0f);
    DrawText(WaveStageSource(selectedWaveStage_), D2D1::RectF(rect.left + 34, rect.top + 68, rect.right - 34, rect.top + 134),
             fontBody_.Get(), brushText_.Get(), DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    DrawText(L"PROPAGATION", D2D1::RectF(rect.left + 20, rect.top + 158, rect.right - 20, rect.top + 184),
             fontSmall_.Get(), brushMuted_.Get());
    DrawPanel(D2D1::RectF(rect.left + 20, rect.top + 188, rect.right - 20, rect.top + 254), 3.0f);
    DrawText(WaveStageDomain(selectedWaveStage_) + L" → " + WaveStageDestination(selectedWaveStage_),
             D2D1::RectF(rect.left + 34, rect.top + 192, rect.right - 34, rect.top + 250),
             fontHeader_.Get(), brushBlue_.Get(), DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    DrawText(L"Physical source frequency", D2D1::RectF(rect.left + 28, rect.top + 290, rect.left + 360, rect.top + 324),
             fontBody_.Get(), brushMuted_.Get());
    DrawText(Fixed(stage < kWaveStageCount ? meters.stageFrequencyHz[stage] : 0.0f, 2) + L" Hz",
             D2D1::RectF(rect.left + 360, rect.top + 290, rect.right - 28, rect.top + 324),
             fontTitle_.Get(), brushBronze_.Get(), DWRITE_TEXT_ALIGNMENT_TRAILING);
    DrawText(L"Wave peak before final mixer", D2D1::RectF(rect.left + 28, rect.top + 342, rect.left + 360, rect.top + 376),
             fontBody_.Get(), brushMuted_.Get());
    DrawText(Fixed(stage < kWaveStageCount ? meters.stagePeak[stage] : 0.0f, 5),
             D2D1::RectF(rect.left + 360, rect.top + 342, rect.right - 28, rect.top + 376),
             fontTitle_.Get(), brushText_.Get(), DWRITE_TEXT_ALIGNMENT_TRAILING);
    DrawText(L"No generic tone control exists in this source module. Geometry, force, speed, pressure, blade count, tooth count and explicit tolerances are edited in the right inspector.",
             D2D1::RectF(rect.left + 28, rect.top + 410, rect.right - 28, rect.bottom - 28),
             fontBody_.Get(), brushGreen_.Get(), DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
}

void FairladyApp::DrawCylinderTrack(const D2D1_RECT_F& rect, int cylinderIndex, int sequenceIndex,
                                      float firingDegrees, float phaseTrimDegrees, bool selected) {
    const auto params = audio_.Parameters();
    const auto meters = audio_.Meters();
    DrawPanel(rect, 3.0f, selected);

    const int cylinderBank = params.engine.cylinderBank[static_cast<std::size_t>(cylinderIndex)];
    const std::wstring label = L"C" + std::to_wstring(cylinderIndex + 1) +
        (cylinderBank == 0 ? L"  LEFT" : L"  RIGHT");
    DrawText(label, D2D1::RectF(rect.left + 8, rect.top + 4, rect.left + 110, rect.top + 25),
             fontSmall_.Get(), selected ? brushBronze_.Get() : brushText_.Get());
    DrawText(L"slot " + std::to_wstring(sequenceIndex + 1) + L"  fire " + Fixed(firingDegrees + phaseTrimDegrees, 1) + L"°",
             D2D1::RectF(rect.left + 8, rect.top + 25, rect.left + 110, rect.bottom - 3),
             fontSmall_.Get(), brushMuted_.Get());

    const D2D1_RECT_F plot = D2D1::RectF(rect.left + 118, rect.top + 5, rect.right - 8, rect.bottom - 5);
    const float centerY = (plot.top + plot.bottom) * 0.5f;
    DrawLine({plot.left, centerY}, {plot.right, centerY}, brushBorder_.Get(), 0.8f);
    for (int q = 0; q <= 4; ++q) {
        const float x = plot.left + (plot.right - plot.left) * static_cast<float>(q) / 4.0f;
        DrawLine({x, plot.top}, {x, plot.bottom}, q == 0 || q == 4 ? brushBorder_.Get() : brushGrid_.Get(), 0.65f);
    }

    const float pressureAuthority = std::clamp(
        meters.peakCylinderPressureKPa / std::max(1.0f, params.engine.peakCylinderPressurePa * 0.001f), 0.08f, 1.0f);
    constexpr int samples = 260;
    D2D1_POINT_2F previous{};
    const float phaseOffset = (firingDegrees + phaseTrimDegrees) / 720.0f;
    for (int i = 0; i < samples; ++i) {
        const float cycle = static_cast<float>(i) / static_cast<float>(samples - 1);
        const float value = EvaluateCylinderWaveVisual(cycle - phaseOffset, params.engine) * pressureAuthority;
        const D2D1_POINT_2F point{
            plot.left + cycle * (plot.right - plot.left),
            centerY - value * (plot.bottom - plot.top) * 0.43f};
        if (i > 0) DrawLine(previous, point, selected ? brushBronze_.Get() : brushBlue_.Get(), selected ? 1.65f : 1.15f);
        previous = point;
    }

    const float liveCycle = std::clamp(meters.engineCycleDegrees / 720.0f, 0.0f, 1.0f);
    const float liveValue = EvaluateCylinderWaveVisual(liveCycle - phaseOffset, params.engine) * pressureAuthority;
    const float liveX = plot.left + liveCycle * (plot.right - plot.left);
    const float liveY = centerY - liveValue * (plot.bottom - plot.top) * 0.43f;
    DrawLine({liveX, plot.top}, {liveX, plot.bottom}, brushGreen_.Get(), 1.0f);
    renderTarget_->FillEllipse(D2D1::Ellipse({liveX, liveY}, selected ? 4.0f : 3.0f, selected ? 4.0f : 3.0f),
                               selected ? brushBronze_.Get() : brushGreen_.Get());
}

void FairladyApp::DrawSharedCylinderSource(const D2D1_RECT_F& rect) {
    const auto params = audio_.Parameters();
    const auto meters = audio_.Meters();
    DrawPanel(rect, 4.0f);
    DrawText(L"SHARED CYLINDER SOURCE", D2D1::RectF(rect.left + 14, rect.top + 8, rect.left + 360, rect.top + 34),
             fontHeader_.Get(), brushText_.Get());
    DrawText(WaveformName(params.engine.waveform) + L"  •  " + std::to_wstring(params.engine.harmonicCount) + L" active harmonics",
             D2D1::RectF(rect.left + 360, rect.top + 8, rect.right - 14, rect.top + 34),
             fontSmall_.Get(), brushBronze_.Get(), DWRITE_TEXT_ALIGNMENT_TRAILING);

    const D2D1_RECT_F waveform = D2D1::RectF(rect.left + 14, rect.top + 42, rect.left + 500, rect.bottom - 58);
    DrawGrid(waveform);
    const float centerY = (waveform.top + waveform.bottom) * 0.5f;
    DrawLine({waveform.left, centerY}, {waveform.right, centerY}, brushBorder_.Get(), 1.0f);
    constexpr int samples = 300;
    D2D1_POINT_2F previous{};
    for (int i = 0; i < samples; ++i) {
        const float phase = static_cast<float>(i) / static_cast<float>(samples - 1);
        const float value = EvaluateCylinderWaveVisual(phase, params.engine);
        const D2D1_POINT_2F point{waveform.left + phase * (waveform.right - waveform.left),
                                 centerY - value * (waveform.bottom - waveform.top) * 0.43f};
        if (i > 0) DrawLine(previous, point, brushBronze_.Get(), 1.4f);
        previous = point;
    }
    DrawText(L"0°", D2D1::RectF(waveform.left, waveform.bottom - 20, waveform.left + 50, waveform.bottom),
             fontSmall_.Get(), brushMuted_.Get());
    DrawText(L"720°", D2D1::RectF(waveform.right - 60, waveform.bottom - 20, waveform.right, waveform.bottom),
             fontSmall_.Get(), brushMuted_.Get(), DWRITE_TEXT_ALIGNMENT_TRAILING);

    const D2D1_RECT_F harmonics = D2D1::RectF(rect.left + 516, rect.top + 42, rect.right - 14, rect.bottom - 58);
    DrawGrid(harmonics);
    const float hCenter = (harmonics.top + harmonics.bottom) * 0.5f;
    DrawLine({harmonics.left, hCenter}, {harmonics.right, hCenter}, brushBorder_.Get(), 1.0f);
    const float barW = (harmonics.right - harmonics.left) / static_cast<float>(kMaxHarmonics);
    for (int i = 0; i < static_cast<int>(kMaxHarmonics); ++i) {
        const float amplitude = params.engine.harmonicAmplitude[static_cast<std::size_t>(i)];
        const float x0 = harmonics.left + static_cast<float>(i) * barW + 2.0f;
        const float x1 = harmonics.left + static_cast<float>(i + 1) * barW - 2.0f;
        const float y = hCenter - std::clamp(amplitude / 2.0f, -1.0f, 1.0f) * (harmonics.bottom - harmonics.top) * 0.42f;
        const bool selected = i == selectedHarmonic_;
        ID2D1Brush* barBrush = selected ? brushBronze_.Get() :
            (i < params.engine.harmonicCount ? brushBlue_.Get() : brushBorder_.Get());
        renderTarget_->FillRectangle(D2D1::RectF(x0, std::min(y, hCenter), x1, std::max(y, hCenter)), barBrush);
        DrawText(std::to_wstring(i + 1), D2D1::RectF(x0, harmonics.bottom - 18, x1, harmonics.bottom),
                 fontSmall_.Get(), selected ? brushBronze_.Get() : brushMuted_.Get(), DWRITE_TEXT_ALIGNMENT_CENTER);
    }

    const int h = std::clamp(selectedHarmonic_, 0, static_cast<int>(kMaxHarmonics) - 1);
    const float amplitude = params.engine.harmonicAmplitude[static_cast<std::size_t>(h)];
    const float phase = params.engine.harmonicPhaseDegrees[static_cast<std::size_t>(h)];
    const float frequency = meters.perCylinderEventHz * static_cast<float>(h + 1);
    DrawParameterSlider(D2D1::RectF(rect.left + 18, rect.bottom - 48, rect.left + 642, rect.bottom - 16),
                        L"H" + std::to_wstring(h + 1) + L" AMPLITUDE",
                        std::clamp((amplitude + 2.0f) / 4.0f, 0.0f, 1.0f), Fixed(amplitude, 3));
    DrawParameterSlider(D2D1::RectF(rect.left + 662, rect.bottom - 48, rect.right - 18, rect.bottom - 16),
                        L"H" + std::to_wstring(h + 1) + L" PHASE  •  " + Fixed(frequency, 2) + L" Hz",
                        std::clamp((phase + 180.0f) / 360.0f, 0.0f, 1.0f), Fixed(phase, 1) + L"°");
}

void FairladyApp::DrawEnginePulseStudio() {
    const auto params = audio_.Parameters();
    const auto meters = audio_.Meters();
    const auto& state = simulation_.State();
    const int count = std::clamp(simulation_.Config().cylinderCount, 1, static_cast<int>(kMaxCylinders));

    DrawPanel(D2D1::RectF(12, 82, 1908, 136), 4.0f);
    DrawText(L"ENGINE PULSE STUDIO", D2D1::RectF(28, 88, 420, 130), fontTitle_.Get(), brushText_.Get(),
             DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    DrawText(std::to_wstring(count) + L" CYLINDERS  •  720° CYCLE  •  " + Fixed(state.rpm) + L" RPM  •  " +
             Fixed(meters.perCylinderEventHz, 2) + L" Hz/CYL  •  " + Fixed(meters.totalCombustionEventHz, 2) + L" EVENTS/s",
             D2D1::RectF(420, 88, 1888, 130), fontHeader_.Get(), brushBronze_.Get(),
             DWRITE_TEXT_ALIGNMENT_TRAILING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);

    const D2D1_RECT_F tracksPanel = D2D1::RectF(12, 146, 1328, 680);
    DrawPanel(tracksPanel, 4.0f);
    DrawText(L"CYLINDER TRACKS — ACTUAL SHARED SOURCE, PHASED BY FIRING ORDER",
             D2D1::RectF(28, 154, 1120, 182), fontHeader_.Get(), brushText_.Get());
    DrawText(L"0°", D2D1::RectF(146, 158, 220, 182), fontSmall_.Get(), brushMuted_.Get());
    DrawText(L"180°", D2D1::RectF(414, 158, 490, 182), fontSmall_.Get(), brushMuted_.Get(), DWRITE_TEXT_ALIGNMENT_CENTER);
    DrawText(L"360°", D2D1::RectF(690, 158, 766, 182), fontSmall_.Get(), brushMuted_.Get(), DWRITE_TEXT_ALIGNMENT_CENTER);
    DrawText(L"540°", D2D1::RectF(968, 158, 1044, 182), fontSmall_.Get(), brushMuted_.Get(), DWRITE_TEXT_ALIGNMENT_CENTER);
    DrawText(L"720°", D2D1::RectF(1240, 158, 1308, 182), fontSmall_.Get(), brushMuted_.Get(), DWRITE_TEXT_ALIGNMENT_TRAILING);

    const float rowsTop = 188.0f;
    const float rowsBottom = 666.0f;
    const float gap = 4.0f;
    const float rowH = (rowsBottom - rowsTop - gap * static_cast<float>(count - 1)) / static_cast<float>(count);
    for (int cylinder = 0; cylinder < count; ++cylinder) {
        int sequenceIndex = 0;
        for (int sequence = 0; sequence < count; ++sequence) {
            if (params.engine.firingOrder[static_cast<std::size_t>(sequence)] - 1 == cylinder) {
                sequenceIndex = sequence;
                break;
            }
        }
        const float firingDegrees = 720.0f * static_cast<float>(sequenceIndex) / static_cast<float>(count);
        const float y = rowsTop + static_cast<float>(cylinder) * (rowH + gap);
        DrawCylinderTrack(D2D1::RectF(24, y, 1316, y + rowH), cylinder, sequenceIndex, firingDegrees,
                          params.engine.ignitionPhaseTrimDegrees[static_cast<std::size_t>(cylinder)],
                          cylinder == selectedCylinder_);
    }

    DrawSharedCylinderSource(D2D1::RectF(12, 692, 1328, 1008));

    const D2D1_RECT_F inspector = D2D1::RectF(1340, 146, 1908, 1008);
    DrawPanel(inspector, 4.0f);
    DrawText(L"TIMING & SHAPE", D2D1::RectF(1358, 156, 1890, 188), fontTitle_.Get(), brushText_.Get());
    const int selected = std::clamp(selectedCylinder_, 0, count - 1);
    int selectedSequence = 0;
    for (int sequence = 0; sequence < count; ++sequence) {
        if (params.engine.firingOrder[static_cast<std::size_t>(sequence)] - 1 == selected) selectedSequence = sequence;
    }
    const float selectedBase = 720.0f * static_cast<float>(selectedSequence) / static_cast<float>(count);
    const float selectedTrim = params.engine.ignitionPhaseTrimDegrees[static_cast<std::size_t>(selected)];
    DrawPanel(D2D1::RectF(1358, 198, 1890, 266), 3.0f, true);
    DrawText(L"CYLINDER " + std::to_wstring(selected + 1), D2D1::RectF(1372, 202, 1600, 232),
             fontHeader_.Get(), brushBronze_.Get());
    DrawText(L"Base " + Fixed(selectedBase, 1) + L"°  + trim " + Fixed(selectedTrim, 1) + L"°  = fire " +
             Fixed(selectedBase + selectedTrim, 1) + L"°",
             D2D1::RectF(1372, 230, 1876, 260), fontBody_.Get(), brushText_.Get());
    DrawParameterSlider(D2D1::RectF(1360, 280, 1888, 312), L"IGNITION PHASE TRIM",
                        std::clamp((selectedTrim + 90.0f) / 180.0f, 0.0f, 1.0f), Fixed(selectedTrim, 1) + L"°");

    DrawText(L"FIRING ORDER — CLICK A SLOT TO SWAP WITH THE NEXT CYLINDER",
             D2D1::RectF(1358, 326, 1890, 352), fontSmall_.Get(), brushMuted_.Get());
    constexpr int columns = 4;
    const float boxGap = 8.0f;
    const float boxW = (532.0f - boxGap * 3.0f) / 4.0f;
    for (int sequence = 0; sequence < count; ++sequence) {
        const int row = sequence / columns;
        const int column = sequence % columns;
        const float bx = 1358.0f + static_cast<float>(column) * (boxW + boxGap);
        const float by = 356.0f + static_cast<float>(row) * 62.0f;
        const int cylinder = params.engine.firingOrder[static_cast<std::size_t>(sequence)];
        const bool active = cylinder - 1 == selectedCylinder_;
        const D2D1_RECT_F box = D2D1::RectF(bx, by, bx + boxW, by + 54.0f);
        DrawPanel(box, 3.0f, active);
        DrawText(L"S" + std::to_wstring(sequence + 1) + L"  C" + std::to_wstring(cylinder) + L"\n" +
                 Fixed(720.0f * static_cast<float>(sequence) / static_cast<float>(count), 0) + L"°",
                 box, fontSmall_.Get(), active ? brushBronze_.Get() : brushText_.Get(),
                 DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    }

    DrawText(L"SOURCE SHAPE", D2D1::RectF(1358, 492, 1890, 518), fontSmall_.Get(), brushMuted_.Get());
    const std::array<std::pair<const wchar_t*, CylinderWaveform>, 5> shapes{{
        {L"SINE", CylinderWaveform::Sine}, {L"SQUARE", CylinderWaveform::Square},
        {L"SAW", CylinderWaveform::Saw}, {L"PULSE", CylinderWaveform::PressurePulse},
        {L"BANK", CylinderWaveform::HarmonicBank}}};
    for (int i = 0; i < static_cast<int>(shapes.size()); ++i) {
        const float bx = 1358.0f + static_cast<float>(i) * 106.4f;
        DrawRoundedButton(D2D1::RectF(bx, 522, bx + 98.0f, 558), shapes[static_cast<std::size_t>(i)].first,
                          true, params.engine.waveform == shapes[static_cast<std::size_t>(i)].second);
    }
    DrawParameterSlider(D2D1::RectF(1360, 574, 1888, 606), L"ACTIVE HARMONICS",
                        static_cast<float>(params.engine.harmonicCount - 1) / static_cast<float>(kMaxHarmonics - 1),
                        std::to_wstring(params.engine.harmonicCount));

    DrawText(L"CAUSAL OUTPUTS", D2D1::RectF(1358, 626, 1890, 652), fontSmall_.Get(), brushMuted_.Get());
    const std::array<std::pair<std::wstring, std::wstring>, 3> paths{{
        {L"BLOCK", L"pressure → piston force → block structure → block radiation"},
        {L"INTAKE", L"valve event → runner → plenum → intake mouth"},
        {L"EXHAUST", L"valve event → runner → manifold → muffler → tailpipe"}}};
    float py = 658.0f;
    for (const auto& path : paths) {
        DrawPanel(D2D1::RectF(1358, py, 1890, py + 60.0f), 3.0f);
        DrawText(path.first, D2D1::RectF(1370, py + 4, 1480, py + 56), fontHeader_.Get(), brushBronze_.Get(),
                 DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        DrawText(path.second, D2D1::RectF(1490, py + 4, 1878, py + 56), fontSmall_.Get(), brushText_.Get(),
                 DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        py += 68.0f;
    }

    DrawText(L"Pressure " + Fixed(meters.peakCylinderPressureKPa, 0) + L" kPa  •  Fuel " +
             Fixed(meters.burnedFuelMgPerEvent, 2) + L" mg/event  •  Energy " +
             Fixed(meters.combustionEnergyJPerEvent, 1) + L" J/event",
             D2D1::RectF(1358, 870, 1890, 906), fontSmall_.Get(), brushGreen_.Get(),
             DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    DrawRoundedButton(D2D1::RectF(1358, 940, 1608, 990), L"SEAL ENGINE SOURCE", true,
                      userLibrary_.HasComponent(ActiveVehicleId(), ReferenceComponent::EngineSource));
    DrawRoundedButton(D2D1::RectF(1618, 940, 1762, 990), L"FACTORY", true, false);
    DrawRoundedButton(D2D1::RectF(1772, 940, 1890, 990), params.muted ? L"UNMUTE" : L"MUTE",
                      audio_.IsAvailable(), !params.muted, params.muted);
}

void FairladyApp::DrawRadiatorLab() {
    const auto params = audio_.Parameters();
    const auto meters = audio_.Meters();
    DrawPanel(D2D1::RectF(12, 82, 1908, 1008), 4.0f);
    DrawText(L"RADIATORS — ENDPOINTS THAT ACTUALLY REACH THE LISTENER",
             D2D1::RectF(28, 94, 1300, 132), fontTitle_.Get(), brushText_.Get());
    DrawText(L"Select an endpoint to monitor its wave before the final mix.",
             D2D1::RectF(28, 132, 1100, 160), fontBody_.Get(), brushMuted_.Get());

    static const std::array<std::wstring, kAudioBusCount> names{
        L"ENGINE BLOCK", L"INTAKE MOUTH", L"TAILPIPE", L"TURBO HOUSING",
        L"CONVERTER HOUSING", L"TRANSMISSION CASE", L"TIRE / ROAD"};
    static const std::array<std::wstring, kAudioBusCount> paths{
        L"piston force → block mode → air", L"runner pressure → plenum → mouth → air",
        L"exhaust pressure → chambers → tailpipe → air", L"shaft/blade force → housing → air",
        L"fluid ripple → housing → air", L"tooth contact → case → air", L"contact source not implemented"};

    constexpr float cardW = 448.0f;
    constexpr float cardH = 184.0f;
    constexpr float gap = 16.0f;
    for (std::size_t i = 0; i < kAudioBusCount; ++i) {
        const int row = static_cast<int>(i) / 4;
        const int col = static_cast<int>(i) % 4;
        const float x = 28.0f + static_cast<float>(col) * (cardW + gap);
        const float y = 184.0f + static_cast<float>(row) * (cardH + gap);
        const bool selected = selectedAudioBus_ == static_cast<AudioBus>(i);
        DrawPanel(D2D1::RectF(x, y, x + cardW, y + cardH), 4.0f, selected);
        DrawStatusDot(x + 18.0f, y + 22.0f, params.busEnabled[i]);
        DrawText(names[i], D2D1::RectF(x + 34, y + 8, x + cardW - 14, y + 38),
                 fontHeader_.Get(), selected ? brushBronze_.Get() : brushText_.Get());
        DrawText(paths[i], D2D1::RectF(x + 16, y + 48, x + cardW - 16, y + 92),
                 fontSmall_.Get(), brushMuted_.Get(), DWRITE_TEXT_ALIGNMENT_CENTER,
                 DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        const float peak = meters.busPeak[i];
        const D2D1_RECT_F meter = D2D1::RectF(x + 18, y + 108, x + cardW - 18, y + 128);
        renderTarget_->FillRectangle(meter, brushGrid_.Get());
        renderTarget_->FillRectangle(D2D1::RectF(meter.left, meter.top,
            meter.left + (meter.right - meter.left) * std::clamp(peak, 0.0f, 1.0f), meter.bottom),
            peak > 0.92f ? brushRed_.Get() : brushGreen_.Get());
        DrawText(Fixed(LinearToDb(peak), 1) + L" dBFS  •  trim " + Fixed(params.busTrimDb[i], 1) + L" dB",
                 D2D1::RectF(x + 18, y + 138, x + cardW - 18, y + 168), fontSmall_.Get(), brushText_.Get(),
                 DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    }

    DrawWaveform(D2D1::RectF(28, 590, 914, 982));
    DrawSpectrum(D2D1::RectF(930, 590, 1396, 982));
    DrawAudioInspector(D2D1::RectF(1412, 590, 1892, 982));
}

void FairladyApp::DrawAcousticMicroscope() {
    switch (waveLabPage_) {
        case WaveLabPage::EngineSource: DrawEnginePulseStudio(); break;
        case WaveLabPage::WavePath: DrawWavePathLab(); break;
        case WaveLabPage::TurboFlow: DrawTurboFlowLab(); break;
        case WaveLabPage::Radiators: DrawRadiatorLab(); break;
    }
}

void FairladyApp::DrawWavePathLab() {
    DrawWaveform(D2D1::RectF(12, 82, 620, 330));
    DrawSpectrum(D2D1::RectF(12, 342, 620, 610));

    DrawPanel(D2D1::RectF(12, 622, 620, 1008), 4.0f);
    DrawText(L"LIVE MECHANICAL CAUSES", D2D1::RectF(28, 634, 604, 662), fontHeader_.Get(), brushText_.Get());
    const auto& state = simulation_.State();
    DrawInputBar(D2D1::RectF(28, 674, 604, 714), L"LT", L"BRAKE", state.brake);
    DrawInputBar(D2D1::RectF(28, 724, 604, 764), L"RT", L"FUEL DEMAND", state.throttle);
    DrawAudioMeter(D2D1::RectF(28, 780, 604, 818), L"BURNED AIR/FUEL", state.combustionLoad, state.engineRunning);
    DrawAudioMeter(D2D1::RectF(28, 826, 604, 864), L"TURBO SHAFT SPEED", state.turboSpool, state.engineRunning);
    DrawText(L"Turbo " + Fixed(state.turboRpm) + L" RPM   Boost " + Fixed(state.manifoldPressureBar, 2) +
             L" bar   WG " + Fixed(state.wastegateOpen * 100.0f) + L"%",
             D2D1::RectF(28, 878, 604, 906), fontBody_.Get(), brushText_.Get());
    DrawText(L"Turbine " + Fixed(state.turbinePowerW) + L" W → compressor " + Fixed(state.compressorPowerW) +
             L" W + bearings " + Fixed(state.turboBearingPowerW) + L" W",
             D2D1::RectF(28, 908, 604, 936), fontSmall_.Get(), brushMuted_.Get());
    DrawText(input_.StatusText(), D2D1::RectF(28, 958, 604, 992), fontSmall_.Get(),
             input_.ConnectedCount() ? brushGreen_.Get() : brushBronze_.Get(),
             DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);

    DrawWaveStageGraph(D2D1::RectF(632, 82, 1454, 430));
    DrawWaveSourceEditor(D2D1::RectF(632, 442, 1454, 1008));
    DrawAudioInspector(D2D1::RectF(1466, 82, 1908, 1008));
}

void FairladyApp::DrawTurboFlowLab() {
    const auto& st = simulation_.State();
    const auto& cfg = simulation_.Config();
    const auto params = audio_.Parameters();
    const auto meters = audio_.Meters();
    selectedAudioBus_ = AudioBus::TurboHousing;

    DrawWaveform(D2D1::RectF(12, 82, 620, 330));
    DrawSpectrum(D2D1::RectF(12, 342, 620, 610));

    DrawPanel(D2D1::RectF(12, 622, 620, 1008), 4.0f);
    DrawText(L"COMPRESSOR PHYSICAL STATE", D2D1::RectF(28, 634, 604, 666), fontHeader_.Get(), brushText_.Get());
    if (!cfg.turboEnabled) {
        DrawText(L"NO TURBO INSTALLED", D2D1::RectF(44, 700, 588, 780), fontLarge_.Get(), brushMuted_.Get(),
                 DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        DrawText(L"The intake and exhaust remain active, but compressor-flow sources are exactly zero.",
                 D2D1::RectF(44, 790, 588, 856), fontBody_.Get(), brushText_.Get(),
                 DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    } else {
        auto metric = [&](float y, const std::wstring& name, const std::wstring& value, ID2D1Brush* valueBrush = nullptr) {
            DrawText(name, D2D1::RectF(34, y, 300, y + 28), fontBody_.Get(), brushMuted_.Get(),
                     DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
            DrawText(value, D2D1::RectF(300, y, 596, y + 28), fontHeader_.Get(), valueBrush ? valueBrush : brushText_.Get(),
                     DWRITE_TEXT_ALIGNMENT_TRAILING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
            DrawLine({34, y + 30}, {596, y + 30}, brushGrid_.Get());
        };
        metric(678, L"Shaft speed", Fixed(st.turboRpm) + L" RPM", brushBronze_.Get());
        metric(718, L"Corrected mass flow", Fixed(st.compressorCorrectedFlowKgS, 3) + L" kg/s");
        metric(758, L"Flow coefficient φ", Fixed(st.compressorFlowCoefficient, 4));
        metric(798, L"Pressure ratio", Fixed(st.compressorPressureRatio, 3));
        metric(838, L"Tip speed / Mach", Fixed(st.compressorTipSpeedMps) + L" m/s · M " + Fixed(st.compressorTipMach, 2));
        metric(878, L"Surge margin", Fixed(st.compressorSurgeMargin, 2), st.compressorSurgeMargin < 0.10f ? brushRed_.Get() : brushGreen_.Get());
        metric(918, L"Choke margin", Fixed(st.compressorChokeMargin, 2), st.compressorChokeMargin < 0.10f ? brushRed_.Get() : brushGreen_.Get());
        metric(958, L"Turbine → compressor", Fixed(st.turbinePowerW) + L" W → " + Fixed(st.compressorPowerW) + L" W");
    }

    DrawPanel(D2D1::RectF(632, 82, 1454, 522), 4.0f);
    DrawText(L"COMPRESSOR OPERATING MAP — PHYSICAL DIAGNOSTIC", D2D1::RectF(648, 94, 1438, 128),
             fontHeader_.Get(), brushText_.Get());
    DrawText(L"x: flow coefficient φ    y: compressor pressure ratio", D2D1::RectF(648, 128, 1438, 154),
             fontSmall_.Get(), brushMuted_.Get());
    const D2D1_RECT_F plot = D2D1::RectF(690, 166, 1408, 480);
    DrawGrid(plot);
    DrawLine({plot.left, plot.bottom}, {plot.right, plot.bottom}, brushText_.Get(), 1.2f);
    DrawLine({plot.left, plot.bottom}, {plot.left, plot.top}, brushText_.Get(), 1.2f);
    const float phiMax = std::max(0.08f, params.turbo.chokeFlowCoefficient * 1.30f);
    const float prMax = std::max(1.6f, 1.0f + cfg.turboCompressorMapMaxBoostBar * 1.25f);
    auto mapX = [&](float phi) { return plot.left + std::clamp(phi / phiMax, 0.0f, 1.0f) * (plot.right - plot.left); };
    auto mapY = [&](float pr) { return plot.bottom - std::clamp((pr - 1.0f) / (prMax - 1.0f), 0.0f, 1.0f) * (plot.bottom - plot.top); };
    D2D1_POINT_2F previousSurge{};
    D2D1_POINT_2F previousChoke{};
    for (int i = 0; i <= 40; ++i) {
        const float t = static_cast<float>(i) / 40.0f;
        const float pr = 1.0f + (prMax - 1.0f) * t;
        const float surgePhi = params.turbo.surgeFlowCoefficient * (0.88f + 0.24f * t);
        const float chokePhi = params.turbo.chokeFlowCoefficient * (1.02f - 0.10f * t);
        const D2D1_POINT_2F surge{mapX(surgePhi), mapY(pr)};
        const D2D1_POINT_2F choke{mapX(chokePhi), mapY(pr)};
        if (i > 0) {
            DrawLine(previousSurge, surge, brushRed_.Get(), 2.0f);
            DrawLine(previousChoke, choke, brushBlue_.Get(), 2.0f);
        }
        previousSurge = surge;
        previousChoke = choke;
    }
    DrawText(L"SURGE", D2D1::RectF(plot.left + 8, plot.top + 8, plot.left + 110, plot.top + 32), fontSmall_.Get(), brushRed_.Get());
    DrawText(L"CHOKE", D2D1::RectF(plot.right - 110, plot.top + 8, plot.right - 8, plot.top + 32), fontSmall_.Get(), brushBlue_.Get(), DWRITE_TEXT_ALIGNMENT_TRAILING);
    if (cfg.turboEnabled) {
        const float px = mapX(st.compressorFlowCoefficient);
        const float py = mapY(st.compressorPressureRatio);
        renderTarget_->FillEllipse(D2D1::Ellipse({px, py}, 8.0f, 8.0f), brushBronze_.Get());
        renderTarget_->DrawEllipse(D2D1::Ellipse({px, py}, 14.0f, 14.0f), brushBronze_.Get(), 1.5f);
        DrawText(L"LIVE", D2D1::RectF(px + 12, py - 20, px + 90, py + 12), fontSmall_.Get(), brushBronze_.Get());
    }
    DrawText(L"0", D2D1::RectF(plot.left - 24, plot.bottom - 12, plot.left, plot.bottom + 14), fontSmall_.Get(), brushMuted_.Get(), DWRITE_TEXT_ALIGNMENT_TRAILING);
    DrawText(Fixed(phiMax, 3), D2D1::RectF(plot.right - 80, plot.bottom + 4, plot.right, plot.bottom + 28), fontSmall_.Get(), brushMuted_.Get(), DWRITE_TEXT_ALIGNMENT_TRAILING);
    DrawText(Fixed(prMax, 2), D2D1::RectF(plot.left - 60, plot.top - 8, plot.left - 8, plot.top + 18), fontSmall_.Get(), brushMuted_.Get(), DWRITE_TEXT_ALIGNMENT_TRAILING);

    DrawPanel(D2D1::RectF(632, 534, 1454, 1008), 4.0f);
    DrawText(L"FLOW ACOUSTIC PATH — CLICK A PROBE", D2D1::RectF(648, 546, 1438, 578), fontHeader_.Get(), brushText_.Get());
    struct FlowCard { WaveStage stage; D2D1_RECT_F rect; };
    const std::array<FlowCard, 7> cards{{
        {WaveStage::TurboInducer, D2D1::RectF(652, 600, 842, 690)},
        {WaveStage::TurboDiffuser, D2D1::RectF(856, 600, 1046, 690)},
        {WaveStage::TurboVolute, D2D1::RectF(1060, 600, 1250, 690)},
        {WaveStage::TurboChargePipe, D2D1::RectF(1264, 600, 1434, 690)},
        {WaveStage::TurboIntercooler, D2D1::RectF(754, 746, 974, 836)},
        {WaveStage::IntakeMouth, D2D1::RectF(1002, 746, 1222, 836)},
        {WaveStage::TurboHousing, D2D1::RectF(868, 886, 1108, 976)}
    }};
    for (const auto& card : cards) {
        const bool selected = selectedWaveStage_ == card.stage;
        DrawPanel(card.rect, 3.0f, selected);
        DrawStatusDot(card.rect.left + 16, card.rect.top + 18,
                      cfg.turboEnabled && meters.stagePeak[static_cast<std::size_t>(card.stage)] > 1.0e-7f);
        DrawText(WaveStageName(card.stage), D2D1::RectF(card.rect.left + 28, card.rect.top + 5, card.rect.right - 8, card.rect.top + 32),
                 fontSmall_.Get(), selected ? brushBronze_.Get() : brushText_.Get(),
                 DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        DrawText(Fixed(LinearToDb(meters.stagePeak[static_cast<std::size_t>(card.stage)]), 1) + L" dB rel",
                 D2D1::RectF(card.rect.left + 8, card.rect.top + 46, card.rect.right - 8, card.rect.bottom - 8),
                 fontSmall_.Get(), brushMuted_.Get(), DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    }
    DrawFlowArrow({842,645}, {856,645}, animationTime_, st.compressorCorrectedFlowKgS * 8.0f);
    DrawFlowArrow({1046,645}, {1060,645}, animationTime_, st.compressorCorrectedFlowKgS * 8.0f);
    DrawFlowArrow({1250,645}, {1264,645}, animationTime_, st.compressorCorrectedFlowKgS * 8.0f);
    DrawFlowArrow({1348,690}, {974,790}, animationTime_, st.compressorCorrectedFlowKgS * 8.0f);
    DrawFlowArrow({974,790}, {1002,790}, animationTime_, st.compressorCorrectedFlowKgS * 8.0f);
    DrawText(L"Separate structural path: explicit imbalance → bearings → housing → air", D2D1::RectF(1120, 900, 1428, 968),
             fontSmall_.Get(), brushMuted_.Get(), DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);

    DrawPanel(D2D1::RectF(1466, 82, 1908, 1008), 4.0f);
    DrawText(L"TURBO FLOW INSPECTOR", D2D1::RectF(1482, 94, 1892, 126), fontHeader_.Get(), brushText_.Get());
    DrawText(WaveStageName(selectedWaveStage_), D2D1::RectF(1482, 132, 1892, 166), fontTitle_.Get(), brushBronze_.Get());
    DrawText(WaveStageSource(selectedWaveStage_), D2D1::RectF(1482, 174, 1892, 244), fontSmall_.Get(), brushText_.Get());
    DrawText(WaveStageDomain(selectedWaveStage_) + L" → " + WaveStageDestination(selectedWaveStage_),
             D2D1::RectF(1482, 250, 1892, 298), fontSmall_.Get(), brushBlue_.Get());
    DrawText(L"PHYSICAL GEOMETRY / SOURCE COUPLING", D2D1::RectF(1482, 320, 1892, 350), fontSmall_.Get(), brushMuted_.Get());
    for (int i = 0; i < 5; ++i) {
        const int slot = physicalParameterPage_ * 5 + i;
        const auto d = DescribePhysicalParameter(AudioBus::TurboHousing, slot, params);
        const float y = 386.0f + i * 54.0f;
        DrawParameterSlider(D2D1::RectF(1486, y, 1888, y + 30), d.label, d.normalized, d.value, d.active && cfg.turboEnabled);
    }
    const int pageCount = PhysicalParameterPageCount(AudioBus::TurboHousing);
    DrawRoundedButton(D2D1::RectF(1486, 664, 1888, 698),
                      L"PARAMETER PAGE " + std::to_wstring(physicalParameterPage_ + 1) + L" / " + std::to_wstring(pageCount),
                      cfg.turboEnabled, true);
    DrawRoundedButton(D2D1::RectF(1486, 706, 1888, 742),
                      params.monitorSolo ? L"MONITOR SOLO ON" : L"MONITOR SOLO OFF", true, params.monitorSolo);
    DrawText(L"SOURCE PEAKS", D2D1::RectF(1486, 770, 1888, 798), fontSmall_.Get(), brushMuted_.Get());
    DrawText(L"Inducer " + Fixed(LinearToDb(meters.turboInducerPeak), 1) + L" dB   Tip leak " + Fixed(LinearToDb(meters.turboTipLeakagePeak), 1) +
             L" dB\nBlade field " + Fixed(LinearToDb(meters.turboBladeLoadingPeak), 1) + L" dB   Volute " +
             Fixed(LinearToDb(meters.turboVoluteTonguePeak), 1) + L" dB\nSurge " + Fixed(LinearToDb(meters.turboSurgePeak), 1) +
             L" dB   Choke " + Fixed(LinearToDb(meters.turboChokePeak), 1) + L" dB",
             D2D1::RectF(1486, 804, 1888, 884), fontSmall_.Get(), brushText_.Get());
    DrawRoundedButton(D2D1::RectF(1480, 954, 1674, 994), L"SEAL TURBO REFERENCE", true,
                      userLibrary_.HasComponent(ActiveVehicleId(), ReferenceComponent::Turbo));
    DrawRoundedButton(D2D1::RectF(1682, 954, 1792, 994), L"RESTORE", true);
    DrawRoundedButton(D2D1::RectF(1800, 954, 1888, 994), L"MUTE", true, params.muted);
}

void FairladyApp::DrawMixer() {
    const auto params = audio_.Parameters();
    const auto meters = audio_.Meters();
    DrawPanel(D2D1::RectF(12, 82, 1908, 1008), 4.0f);
    DrawText(L"MIX ROOM — POST-PROPAGATION CONTROL",
             D2D1::RectF(28, 94, 900, 128), fontTitle_.Get(), brushText_.Get());
    DrawText(L"Select a radiator or MASTER. EQ, filters and tail damping act only here; physical sources and wave paths are untouched.",
             D2D1::RectF(28, 128, 1888, 154), fontSmall_.Get(), brushMuted_.Get());

    static const std::array<std::wstring, kAudioBusCount> busNames{
        L"BLOCK", L"INTAKE", L"TAILPIPE", L"TURBO", L"CONVERTER", L"TRANS", L"TIRE / ROAD"};
    constexpr float cardX0 = 24.0f;
    constexpr float cardY0 = 164.0f;
    constexpr float cardW = 222.0f;
    constexpr float cardH = 154.0f;
    constexpr float cardGap = 10.0f;

    for (int channel = 0; channel < 8; ++channel) {
        const float x = cardX0 + static_cast<float>(channel) * (cardW + cardGap);
        const bool master = channel == 7;
        const bool selected = master ? mixerMasterSelected_ :
            (!mixerMasterSelected_ && selectedAudioBus_ == static_cast<AudioBus>(channel));
        const float trim = master ? params.masterTrimDb : params.busTrimDb[static_cast<std::size_t>(channel)];
        const float peak = master ? meters.masterPeak : meters.busPeak[static_cast<std::size_t>(channel)];
        const bool enabled = master ? !params.muted : params.busEnabled[static_cast<std::size_t>(channel)];
        DrawPanel(D2D1::RectF(x, cardY0, x + cardW, cardY0 + cardH), 4.0f, selected);
        DrawStatusDot(x + 16.0f, cardY0 + 22.0f, enabled);
        DrawText(master ? L"MASTER" : busNames[static_cast<std::size_t>(channel)],
                 D2D1::RectF(x + 28, cardY0 + 7, x + cardW - 8, cardY0 + 38),
                 fontHeader_.Get(), selected ? brushBronze_.Get() : brushText_.Get(),
                 DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        DrawText(L"PEAK " + Fixed(LinearToDb(peak), 1) + L" dBFS",
                 D2D1::RectF(x + 12, cardY0 + 42, x + cardW - 12, cardY0 + 68),
                 fontSmall_.Get(), peak > 0.70f ? brushRed_.Get() : brushGreen_.Get(),
                 DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);

        const float sliderLeft = x + 18.0f;
        const float sliderRight = x + cardW - 18.0f;
        const float sliderY = cardY0 + 91.0f;
        DrawLine({sliderLeft, sliderY}, {sliderRight, sliderY}, brushBorder_.Get(), 5.0f);
        const float zeroX = sliderLeft + 0.5f * (sliderRight - sliderLeft);
        DrawLine({zeroX, sliderY - 9}, {zeroX, sliderY + 9}, brushBronze_.Get(), 1.0f);
        const float trimNorm = NormalizeRange(trim, -20.0f, 20.0f);
        const float knobX = sliderLeft + trimNorm * (sliderRight - sliderLeft);
        renderTarget_->FillEllipse(D2D1::Ellipse({knobX, sliderY}, 9.0f, 9.0f), brushPanel2_.Get());
        renderTarget_->DrawEllipse(D2D1::Ellipse({knobX, sliderY}, 9.0f, 9.0f), brushBronze_.Get(), 2.0f);
        DrawText(Fixed(trim, 1) + L" dB", D2D1::RectF(x + 12, cardY0 + 103, x + cardW - 12, cardY0 + 128),
                 fontSmall_.Get(), brushBronze_.Get(), DWRITE_TEXT_ALIGNMENT_CENTER,
                 DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        DrawText(enabled ? L"CLICK LOWER BAR TO MUTE" : L"MUTED — CLICK LOWER BAR",
                 D2D1::RectF(x + 8, cardY0 + 128, x + cardW - 8, cardY0 + 150),
                 fontSmall_.Get(), enabled ? brushMuted_.Get() : brushRed_.Get(),
                 DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    }

    const std::size_t selectedIndex = static_cast<std::size_t>(selectedAudioBus_);
    const MixerChannelConfig& selectedConfig = mixerMasterSelected_
        ? params.masterMixer : params.busMixer[std::min(selectedIndex, kAudioBusCount - 1)];
    const std::wstring selectedName = mixerMasterSelected_
        ? L"MASTER OUTPUT" : busNames[std::min(selectedIndex, kAudioBusCount - 1)];

    DrawPanel(D2D1::RectF(24, 336, 1408, 986), 4.0f, true);
    DrawText(L"7-BAND EQ — " + selectedName,
             D2D1::RectF(42, 350, 1000, 386), fontTitle_.Get(), brushBronze_.Get());
    DrawText(L"Each band: -18 dB to +18 dB. Zero is a true bypass.",
             D2D1::RectF(42, 386, 1000, 412), fontSmall_.Get(), brushMuted_.Get());

    constexpr float eqStartX = 66.0f;
    constexpr float eqGap = 188.0f;
    constexpr float eqTop = 450.0f;
    constexpr float eqBottom = 850.0f;
    for (std::size_t band = 0; band < kMixerEqBandCount; ++band) {
        const float x = eqStartX + static_cast<float>(band) * eqGap;
        const float gain = selectedConfig.eqGainDb[band];
        const float norm = NormalizeRange(gain, -18.0f, 18.0f);
        DrawLine({x, eqTop}, {x, eqBottom}, brushBorder_.Get(), 5.0f);
        const float zeroY = eqBottom - 0.5f * (eqBottom - eqTop);
        DrawLine({x - 24, zeroY}, {x + 24, zeroY}, brushBronze_.Get(), 1.0f);
        for (int tick : {-18, -9, 0, 9, 18}) {
            const float tn = NormalizeRange(static_cast<float>(tick), -18.0f, 18.0f);
            const float ty = eqBottom - tn * (eqBottom - eqTop);
            DrawLine({x - 10, ty}, {x + 10, ty}, tick == 0 ? brushBronze_.Get() : brushBorder_.Get(), 1.0f);
        }
        const float knobY = eqBottom - norm * (eqBottom - eqTop);
        renderTarget_->FillRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(x - 30, knobY - 11, x + 30, knobY + 11), 3, 3), brushPanel2_.Get());
        renderTarget_->DrawRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(x - 30, knobY - 11, x + 30, knobY + 11), 3, 3), brushBronze_.Get(), 2.0f);
        const float hz = kMixerEqFrequenciesHz[band];
        const std::wstring frequency = hz >= 1000.0f ? Fixed(hz / 1000.0f, hz < 10000.0f ? 1 : 0) + L" kHz"
                                                     : Fixed(hz, 0) + L" Hz";
        DrawText(frequency, D2D1::RectF(x - 72, 864, x + 72, 892), fontHeader_.Get(), brushText_.Get(),
                 DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        DrawText(Fixed(gain, 1) + L" dB", D2D1::RectF(x - 72, 896, x + 72, 924), fontHeader_.Get(),
                 std::abs(gain) < 0.05f ? brushMuted_.Get() : brushBronze_.Get(),
                 DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    }
    DrawRoundedButton(D2D1::RectF(42, 940, 310, 976), L"FLAT EQ", true);

    DrawPanel(D2D1::RectF(1422, 336, 1892, 986), 4.0f, true);
    DrawText(L"FILTERS / DECAY — " + selectedName,
             D2D1::RectF(1440, 350, 1874, 386), fontHeader_.Get(), brushBronze_.Get(),
             DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);

    const auto drawHorizontal = [&](const std::wstring& label, float valueTextY, float sliderY,
                                    float norm, const std::wstring& value) {
        DrawText(label, D2D1::RectF(1444, valueTextY, 1640, valueTextY + 28), fontHeader_.Get(), brushText_.Get());
        DrawText(value, D2D1::RectF(1640, valueTextY, 1870, valueTextY + 28), fontHeader_.Get(), brushBronze_.Get(), DWRITE_TEXT_ALIGNMENT_TRAILING);
        DrawLine({1460, sliderY}, {1854, sliderY}, brushBorder_.Get(), 6.0f);
        const float knobX = 1460.0f + std::clamp(norm, 0.0f, 1.0f) * (1854.0f - 1460.0f);
        renderTarget_->FillEllipse(D2D1::Ellipse({knobX, sliderY}, 10.0f, 10.0f), brushPanel2_.Get());
        renderTarget_->DrawEllipse(D2D1::Ellipse({knobX, sliderY}, 10.0f, 10.0f), brushBronze_.Get(), 2.0f);
    };
    const auto logNorm = [](float value, float lo, float hi) {
        return std::log(std::clamp(value, lo, hi) / lo) / std::log(hi / lo);
    };
    drawHorizontal(L"HIGH-PASS", 430, 486, logNorm(selectedConfig.highPassHz, 20.0f, 2000.0f),
                   Fixed(selectedConfig.highPassHz, 0) + L" Hz");
    drawHorizontal(L"LOW-PASS", 554, 610, logNorm(selectedConfig.lowPassHz, 500.0f, 20000.0f),
                   selectedConfig.lowPassHz >= 10000.0f ? Fixed(selectedConfig.lowPassHz / 1000.0f, 1) + L" kHz"
                                                        : Fixed(selectedConfig.lowPassHz, 0) + L" Hz");
    drawHorizontal(L"TAIL DAMPING", 678, 734, selectedConfig.tailDamping,
                   Fixed(selectedConfig.tailDamping * 100.0f, 0) + L" %");
    DrawText(L"TAIL DAMPING reduces the post-propagation decay/reverberant return. 0% leaves the current sound untouched.",
             D2D1::RectF(1444, 760, 1872, 818), fontSmall_.Get(), brushMuted_.Get());

    if (!mixerMasterSelected_) {
        DrawRoundedButton(D2D1::RectF(1442, 832, 1872, 870), L"OPEN PHYSICAL SOURCE", true);
    }
    const bool mixerSealed = userLibrary_.HasComponent(ActiveVehicleId(), ReferenceComponent::Mixer);
    DrawRoundedButton(D2D1::RectF(1442, 882, 1580, 922), mixerSealed ? L"RE-SEAL" : L"SEAL MIX", true, mixerSealed);
    DrawRoundedButton(D2D1::RectF(1588, 882, 1696, 922), L"FACTORY", true);
    DrawRoundedButton(D2D1::RectF(1704, 882, 1872, 922), L"RESET ALL", true);
    DrawRoundedButton(D2D1::RectF(1442, 936, 1872, 976), params.muted ? L"MASTER MUTED — ENABLE" : L"MUTE MASTER", true, params.muted, params.muted);
}

void FairladyApp::DrawRoadDyno() {
    const auto& st = simulation_.State();
    const auto& c = simulation_.Config();
    const D2D1_RECT_F root = D2D1::RectF(12, 82, 1908, 1008);
    DrawPanel(root, 4.0f);
    DrawText(L"ROAD / DYNO — AUTORITÉ DE CHARGE", D2D1::RectF(28, 94, 800, 128), fontTitle_.Get(), brushText_.Get());
    DrawText(L"La vitesse provient de F=ma; le moteur reçoit le couple résistant du convertisseur.",
             D2D1::RectF(28, 130, 1050, 158), fontBody_.Get(), brushMuted_.Get());

    DrawPanel(D2D1::RectF(28, 176, 760, 640), 4.0f);
    DrawText(L"VÉHICULE / BANC", D2D1::RectF(44, 188, 740, 220), fontHeader_.Get(), brushText_.Get());
    if (Oasis(activePreset_)) {
        DrawWaveform(D2D1::RectF(44,228,744,548));
    } else if (auto* vehicle = Asset(ActiveVehicleAsset(true))) {
        renderTarget_->DrawBitmap(vehicle, D2D1::RectF(44, 228, 744, 548), 0.90f, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
    }
    DrawText(VehicleCaption() + L" — charge route + frein dyno réglable",
             D2D1::RectF(48, 560, 730, 596), fontBody_.Get(), brushText_.Get());
    DrawText(L"Le dyno ajoute une force résistante sans modifier artificiellement le RPM.",
             D2D1::RectF(48, 598, 730, 626), fontSmall_.Get(), brushMuted_.Get());

    DrawPanel(D2D1::RectF(780, 176, 1260, 640), 4.0f);
    DrawText(L"FORCES LONGITUDINALES", D2D1::RectF(796, 188, 1244, 220), fontHeader_.Get(), brushText_.Get());
    float y = 236.0f;
    auto forceRow = [&](const std::wstring& label, float value, ID2D1Brush* brush) {
        DrawText(label, D2D1::RectF(800, y, 1030, y + 30), fontBody_.Get(), brushMuted_.Get(),
                 DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        DrawText(Fixed(value) + L" N", D2D1::RectF(1030, y, 1236, y + 30), fontHeader_.Get(), brush,
                 DWRITE_TEXT_ALIGNMENT_TRAILING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        const float norm = std::clamp(std::abs(value) / 7000.0f, 0.0f, 1.0f);
        renderTarget_->FillRectangle(D2D1::RectF(800, y + 31, 1236, y + 40), brushGrid_.Get());
        renderTarget_->FillRectangle(D2D1::RectF(800, y + 31, 800 + 436.0f * norm, y + 40), brush);
        y += 56.0f;
    };
    forceRow(L"Motrice", st.driveForceN, brushGreen_.Get());
    forceRow(L"Aérodynamique", st.aeroForceN, brushBlue_.Get());
    forceRow(L"Roulement", st.rollingForceN, brushBronze_.Get());
    forceRow(L"Pente", st.gradeForceN, brushBronze_.Get());
    forceRow(L"Dyno", st.dynoForceN, brushRed_.Get());
    forceRow(L"Frein", st.brakeForceN, brushRed_.Get());

    DrawPanel(D2D1::RectF(1280, 176, 1890, 640), 4.0f);
    DrawText(L"CONVERTISSEUR — DIAGNOSTIC RÉEL", D2D1::RectF(1296, 188, 1874, 220), fontHeader_.Get(), brushText_.Get());
    y = 238.0f;
    auto diag = [&](const std::wstring& label, const std::wstring& value, ID2D1Brush* brush = nullptr) {
        DrawText(label, D2D1::RectF(1300, y, 1570, y + 28), fontBody_.Get(), brushMuted_.Get(),
                 DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        DrawText(value, D2D1::RectF(1570, y, 1868, y + 28), fontHeader_.Get(), brush ? brush : brushText_.Get(),
                 DWRITE_TEXT_ALIGNMENT_TRAILING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        DrawLine({1300, y + 30}, {1868, y + 30}, brushGrid_.Get());
        y += 39.0f;
    };
    diag(L"Pompe", Fixed(st.pumpRpm) + L" RPM");
    diag(L"Turbine", Fixed(st.turbineRpm) + L" RPM");
    diag(L"Slip mathématique", Fixed(st.converterSlip * 100.0f, 2) + L" %", st.converterSlip < 0.02f ? brushGreen_.Get() : brushBronze_.Get());
    diag(L"Commande lock-up", Fixed(st.lockupCommand * 100.0f) + L" %");
    diag(L"Couple lock-up", Fixed(st.lockupTorqueNm) + L" N·m");
    diag(L"État", st.converterLocked ? L"LOCKED" : L"HYDRODYNAMIC", st.converterLocked ? brushGreen_.Get() : brushBronze_.Get());
    diag(L"Masse effective", Fixed(st.effectiveMassKg) + L" kg");
    diag(L"Accélération", Fixed(st.accelerationMps2, 2) + L" m/s²");
    diag(L"Rapport", st.gear == 0 ? L"N" : std::to_wstring(st.gear));

    DrawPanel(D2D1::RectF(28, 660, 930, 944), 4.0f);
    DrawText(L"RÉGLAGES LIVE DU BANC", D2D1::RectF(44, 674, 910, 706), fontHeader_.Get(), brushText_.Get());
    DrawParameterSlider(D2D1::RectF(54, 750, 880, 782), L"FREIN DYNO",
                        std::clamp(c.dynoLoadForceN / 6000.0f, 0.0f, 1.0f), Fixed(c.dynoLoadForceN) + L" N");
    DrawParameterSlider(D2D1::RectF(54, 842, 880, 874), L"PENTE ROUTE",
                        std::clamp((c.roadGradePercent + 10.0f) / 20.0f, 0.0f, 1.0f), Fixed(c.roadGradePercent, 1) + L" %");
    DrawInputBar(D2D1::RectF(54, 894, 456, 930), L"LT", L"BRAKE", st.brake);
    DrawInputBar(D2D1::RectF(470, 894, 872, 930), L"RT", L"THROTTLE", st.throttle);

    DrawPanel(D2D1::RectF(950, 660, 1890, 944), 4.0f);
    DrawText(L"POINT DE FONCTIONNEMENT", D2D1::RectF(966, 674, 1874, 706), fontHeader_.Get(), brushText_.Get());
    DrawTorqueCurve(D2D1::RectF(970, 716, 1420, 924));
    DrawGauge(D2D1::RectF(1440, 716, 1648, 924), L"RPM", st.rpm, GaugeKind::Rpm, Fixed(st.rpm), L"RPM", Asset(ActiveGaugeAsset(GaugeKind::Rpm)));
    DrawGauge(D2D1::RectF(1660, 716, 1870, 924), L"VITESSE", simulation_.SpeedKmh(), GaugeKind::Speed, Fixed(simulation_.SpeedKmh()), L"km/h", Asset(ActiveGaugeAsset(GaugeKind::Speed)));
}

void FairladyApp::DrawReferenceStatus(const D2D1_RECT_F& rect, ReferenceComponent component) {
    const bool sealed = userLibrary_.HasComponent(ActiveVehicleId(), component);
    DrawPanel(rect, 3.0f, sealed);
    DrawStatusDot(rect.left + 18.0f, (rect.top + rect.bottom) * 0.5f, sealed);
    DrawText(UserLibrary::ComponentDisplayName(component),
             D2D1::RectF(rect.left + 34, rect.top, rect.right - 176, rect.bottom), fontSmall_.Get(),
             brushText_.Get(), DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    DrawText(sealed ? L"USER REFERENCE" : L"FACTORY / WORKING",
             D2D1::RectF(rect.right - 170, rect.top, rect.right - 10, rect.bottom), fontSmall_.Get(),
             sealed ? brushGreen_.Get() : brushBronze_.Get(), DWRITE_TEXT_ALIGNMENT_TRAILING,
             DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
}

void FairladyApp::DrawVehicles() {
    DrawPanel(D2D1::RectF(12, 82, 1908, 1008), 4.0f);
    DrawText(L"VEHICLE STUDIO — VEHICLES, ASSETS AND REFERENCES", D2D1::RectF(28, 94, 1100, 132),
             fontTitle_.Get(), brushText_.Get());
    DrawText(L"New releases never overwrite %LOCALAPPDATA%\\FairladyLab. Drop images here; the builder classifies and creates a manifest.",
             D2D1::RectF(28, 132, 1700, 162), fontBody_.Get(), brushMuted_.Get());

    DrawPanel(D2D1::RectF(28, 180, 420, 944), 4.0f);
    DrawText(L"VEHICLE LIBRARY", D2D1::RectF(46, 194, 402, 226), fontHeader_.Get(), brushText_.Get());
    const std::array<std::wstring, 4> builtins{
        L"Z31 · 17 juillet", L"K10 1978 · 350 4BBL", L"K10 SWAP · 6BT 5.9", L"K10 SWAP · GM 6.2 IDI"};
    const std::array<VehiclePreset, 4> presets{
        VehiclePreset::Z31July, VehiclePreset::ChevyK10_1978,
        VehiclePreset::ChevyK10_6BT59, VehiclePreset::ChevyK10_62IDI};
    for (int i = 0; i < 4; ++i) {
        const D2D1_RECT_F r = D2D1::RectF(46, 244.0f + i * 72.0f, 402, 306.0f + i * 72.0f);
        const bool active = activeVisualPackIndex_ < 0 && activePreset_ == presets[static_cast<std::size_t>(i)];
        DrawPanel(r, 3.0f, active);
        DrawStatusDot(r.left + 18, (r.top + r.bottom) * 0.5f, active);
        DrawText(builtins[static_cast<std::size_t>(i)], D2D1::RectF(r.left + 34, r.top + 4, r.right - 12, r.top + 31),
                 fontHeader_.Get(), active ? brushBronze_.Get() : brushText_.Get());
        const std::wstring note = i == 0 ? L"LAB REFERENCE ASSETS" :
                                  i == 1 ? L"4BBL GASOLINE · BUILT-IN K10 ART" :
                                  i == 2 ? L"MECHANICAL I6 TURBO DIESEL" : L"MECHANICAL V8 IDI DIESEL";
        DrawText(note, D2D1::RectF(r.left + 34, r.top + 32, r.right - 12, r.bottom - 4), fontSmall_.Get(),
                 i == 0 ? brushGreen_.Get() : brushMuted_.Get());
    }

    DrawText(L"USER ASSET PACKS", D2D1::RectF(46, 548, 402, 578), fontHeader_.Get(), brushText_.Get());
    float y = 584.0f;
    for (std::size_t i = 0; i < vehicleAssetPacks_.size() && i < 3; ++i) {
        const D2D1_RECT_F r = D2D1::RectF(46, y, 402, y + 70);
        const bool selected = selectedVehiclePackIndex_ == static_cast<int>(i);
        DrawPanel(r, 3.0f, selected);
        DrawText(vehicleAssetPacks_[i].displayName, D2D1::RectF(r.left + 12, r.top + 7, r.right - 12, r.top + 34),
                 fontBody_.Get(), selected ? brushBronze_.Get() : brushText_.Get());
        DrawText(vehicleAssetPacks_[i].quality + L" · BASE " + vehicleAssetPacks_[i].basePreset,
                 D2D1::RectF(r.left + 12, r.top + 36, r.right - 12, r.bottom - 5), fontSmall_.Get(), brushMuted_.Get());
        y += 78.0f;
    }
    if (vehicleAssetPacks_.empty()) {
        DrawText(L"No user pack yet. Drag PNG/JPG files onto this view.", D2D1::RectF(46, 590, 402, 650),
                 fontBody_.Get(), brushMuted_.Get(), DWRITE_TEXT_ALIGNMENT_CENTER,
                 DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    }
    DrawRoundedButton(D2D1::RectF(46, 842, 402, 884), L"OPEN ASSET LIBRARY FOLDER", true);
    DrawRoundedButton(D2D1::RectF(46, 894, 402, 930), L"REFRESH PACKS", true);

    DrawPanel(D2D1::RectF(440, 180, 1250, 944), 4.0f);
    DrawText(L"ACTIVE VEHICLE / VISUAL PACK", D2D1::RectF(458, 194, 1232, 226), fontHeader_.Get(), brushText_.Get());
    if (Oasis(activePreset_) && activeVisualPackIndex_<0) {
        DrawWaveform(D2D1::RectF(458,242,1232,606));
    } else if (auto* hero = Asset(ActiveVehicleAsset(false))) {
        renderTarget_->DrawBitmap(hero, D2D1::RectF(458, 242, 1232, 606), 0.94f, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
    } else {
        DrawText(L"DROP A HERO / REAR / VEHICLE IMAGE", D2D1::RectF(458, 242, 1232, 606), fontLarge_.Get(), brushMuted_.Get(),
                 DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    }
    DrawText(VehicleCaption(), D2D1::RectF(474, 620, 1216, 654), fontTitle_.Get(), brushText_.Get(),
             DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    DrawText(activeVisualPackIndex_ >= 0 ? L"USER VISUAL PACK ACTIVE — mechanics remain tied to its declared base preset"
                                        : (IsK10Preset() ? L"Built-in K10 art is shared by the three mechanical variants; replace it with an imported authentic pack when required."
                                                                                         : L"Built-in lab reference visual pack"),
             D2D1::RectF(474, 658, 1216, 700), fontBody_.Get(),
             IsK10Preset() && activeVisualPackIndex_ < 0 ? brushBronze_.Get() : brushMuted_.Get(),
             DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    if (selectedVehiclePackIndex_ >= 0 && selectedVehiclePackIndex_ < static_cast<int>(vehicleAssetPacks_.size())) {
        DrawRoundedButton(D2D1::RectF(474, 720, 824, 762), L"USE SELECTED VISUAL PACK", true,
                          activeVisualPackIndex_ == selectedVehiclePackIndex_);
        DrawRoundedButton(D2D1::RectF(842, 720, 1216, 762), L"RETURN TO BUILT-IN ASSETS", true);
    }
    DrawText(L"Automatic filename classification", D2D1::RectF(474, 792, 1216, 822), fontHeader_.Get(), brushText_.Get());
    DrawText(L"hero/rear/vehicle → exterior · rpm/tach → tach face · speed/cluster → speed face · dashboard/dash → dashboard · engine/motor → engine",
             D2D1::RectF(474, 826, 1216, 906), fontBody_.Get(), brushMuted_.Get(),
             DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);

    DrawPanel(D2D1::RectF(1270, 180, 1890, 944), 4.0f);
    DrawText(L"ASSET BUILDER", D2D1::RectF(1288, 194, 1872, 226), fontHeader_.Get(), brushText_.Get());
    DrawPanel(D2D1::RectF(1292, 244, 1868, 356), 3.0f, true);
    DrawText(L"DROP PNG / JPG FILES HERE", D2D1::RectF(1310, 256, 1850, 300), fontTitle_.Get(), brushBronze_.Get(),
             DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    DrawText(L"A persistent folder and vehicle.ini are generated automatically.", D2D1::RectF(1310, 304, 1850, 340),
             fontBody_.Get(), brushText_.Get(), DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);

    DrawText(L"GAUGE CALIBRATION — CLICK A COMMAND, THEN THE DIAL", D2D1::RectF(1292, 378, 1868, 410), fontHeader_.Get(), brushText_.Get());
    const bool customSelected = selectedVehiclePackIndex_ >= 0 &&
                                selectedVehiclePackIndex_ < static_cast<int>(vehicleAssetPacks_.size()) &&
                                activeVisualPackIndex_ == selectedVehiclePackIndex_;
    const D2D1_RECT_F rpmCalRect = D2D1::RectF(1292, 418, 1568, 620);
    const D2D1_RECT_F speedCalRect = D2D1::RectF(1592, 418, 1868, 620);
    DrawPanel(rpmCalRect, 3.0f, gaugeCalibrationTarget_ >= 1 && gaugeCalibrationTarget_ <= 3);
    DrawPanel(speedCalRect, 3.0f, gaugeCalibrationTarget_ >= 4 && gaugeCalibrationTarget_ <= 6);
    DrawText(L"RPM FACE", D2D1::RectF(rpmCalRect.left, rpmCalRect.top + 4, rpmCalRect.right, rpmCalRect.top + 28),
             fontSmall_.Get(), brushMuted_.Get(), DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    DrawText(L"SPEED FACE", D2D1::RectF(speedCalRect.left, speedCalRect.top + 4, speedCalRect.right, speedCalRect.top + 28),
             fontSmall_.Get(), brushMuted_.Get(), DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    if (auto* rpmFace = Asset(ActiveGaugeAsset(GaugeKind::Rpm))) {
        renderTarget_->DrawBitmap(rpmFace, D2D1::RectF(1347, 446, 1513, 612),
                                  0.90f, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
    }
    if (auto* speedFace = Asset(ActiveGaugeAsset(GaugeKind::Speed))) {
        renderTarget_->DrawBitmap(speedFace, D2D1::RectF(1647, 446, 1813, 612),
                                  0.90f, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
    }
    DrawRoundedButton(D2D1::RectF(1292, 632, 1470, 668), L"RPM PIVOT", customSelected, gaugeCalibrationTarget_ == 1);
    DrawRoundedButton(D2D1::RectF(1482, 632, 1660, 668), L"RPM MIN", customSelected, gaugeCalibrationTarget_ == 2);
    DrawRoundedButton(D2D1::RectF(1672, 632, 1868, 668), L"RPM MAX", customSelected, gaugeCalibrationTarget_ == 3);
    DrawRoundedButton(D2D1::RectF(1292, 676, 1470, 712), L"SPEED PIVOT", customSelected, gaugeCalibrationTarget_ == 4);
    DrawRoundedButton(D2D1::RectF(1482, 676, 1660, 712), L"SPEED MIN", customSelected, gaugeCalibrationTarget_ == 5);
    DrawRoundedButton(D2D1::RectF(1672, 676, 1868, 712), L"SPEED MAX", customSelected, gaugeCalibrationTarget_ == 6);
    DrawRoundedButton(D2D1::RectF(1292, 720, 1868, 756), L"SAVE GAUGE CALIBRATION", customSelected);

    DrawText(L"PERSISTENT COMPONENT REFERENCES", D2D1::RectF(1292, 770, 1868, 798), fontHeader_.Get(), brushText_.Get());
    DrawReferenceStatus(D2D1::RectF(1292, 804, 1868, 836), ReferenceComponent::EngineSource);
    DrawReferenceStatus(D2D1::RectF(1292, 842, 1868, 874), ReferenceComponent::Exhaust);
    DrawReferenceStatus(D2D1::RectF(1292, 880, 1868, 912), ReferenceComponent::Transmission);
    DrawText(L"Seal an organ from Wave Lab, Powertrain or Mix Room. Saving a muffler never rewrites the cylinder source.",
             D2D1::RectF(1292, 914, 1868, 938), fontSmall_.Get(), brushGreen_.Get(),
             DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
}

void FairladyApp::DrawConfiguration() {
    auto& c = simulation_.Config();
    const auto& st = simulation_.State();
    DrawPanel(D2D1::RectF(12, 82, 1908, 1008), 4.0f);
    DrawText(L"SYSTEM — VEHICLE, INPUT AND TRANSMISSION PARAMETERS", D2D1::RectF(28, 94, 1050, 130), fontTitle_.Get(), brushText_.Get());
    DrawText(L"Paramètres actifs dans PowertrainCore; aucun réglage visuel ne réécrit directement la vitesse ou le RPM.",
             D2D1::RectF(28, 132, 1500, 160), fontBody_.Get(), brushMuted_.Get());

    DrawPanel(D2D1::RectF(28, 184, 930, 930), 4.0f);
    DrawText(L"VÉHICULE / ROUTE", D2D1::RectF(46, 198, 912, 232), fontHeader_.Get(), brushText_.Get());
    DrawParameterSlider(D2D1::RectF(58, 286, 890, 320), L"MASSE VÉHICULE",
                        std::clamp((c.vehicleMassKg - 700.0f) / 1800.0f, 0.0f, 1.0f), Fixed(c.vehicleMassKg) + L" kg");
    DrawParameterSlider(D2D1::RectF(58, 390, 890, 424), L"PRESSION PNEUS",
                        std::clamp((c.tirePressureKpa - 120.0f) / 200.0f, 0.0f, 1.0f), Fixed(c.tirePressureKpa) + L" kPa");
    DrawParameterSlider(D2D1::RectF(58, 494, 890, 528), L"RÉSISTANCE AU ROULEMENT",
                        std::clamp((c.rollingResistanceCoefficient - 0.008f) / 0.022f, 0.0f, 1.0f), Fixed(c.rollingResistanceCoefficient, 4));
    DrawParameterSlider(D2D1::RectF(58, 598, 890, 632), L"ADHÉRENCE LONGITUDINALE",
                        std::clamp((c.tractionCoefficient - 0.40f) / 1.10f, 0.0f, 1.0f), Fixed(c.tractionCoefficient, 2));
    DrawParameterSlider(D2D1::RectF(58, 702, 890, 736), L"RAYON DYNAMIQUE PNEU",
                        std::clamp((c.tireRadiusM - 0.24f) / 0.18f, 0.0f, 1.0f), Fixed(c.tireRadiusM, 3) + L" m");
    DrawText(L"TIRE PACKAGE", D2D1::RectF(58, 774, 260, 802), fontSmall_.Get(), brushMuted_.Get());
    DrawRoundedButton(D2D1::RectF(58, 808, 310, 846), L"31x10.50R15", IsK10Preset(), tirePackageIndex_ == 0);
    DrawRoundedButton(D2D1::RectF(322, 808, 574, 846), L"33x12.50R15", IsK10Preset(), tirePackageIndex_ == 1);
    DrawRoundedButton(D2D1::RectF(586, 808, 838, 846), L"35x12.50R15", IsK10Preset(), tirePackageIndex_ == 2);
    DrawText(L"True " + Fixed(simulation_.SpeedKmh(), 1) + L" km/h   |   indicated " + Fixed(simulation_.IndicatedSpeedKmh(), 1) +
             L" km/h   |   effective radius " + Fixed(c.tireRadiusM, 3) + L" m",
             D2D1::RectF(58, 862, 890, 902), fontBody_.Get(), brushBronze_.Get(),
             DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);

    DrawPanel(D2D1::RectF(950, 184, 1890, 930), 4.0f);
    DrawText(L"TORQUE CONVERTER / TRANSMISSION", D2D1::RectF(968, 198, 1872, 232), fontHeader_.Get(), brushText_.Get());
    DrawParameterSlider(D2D1::RectF(980, 286, 1850, 320), L"CAPACITÉ LOCK-UP",
                        std::clamp((c.lockupCapacityNm - 180.0f) / 620.0f, 0.0f, 1.0f), Fixed(c.lockupCapacityNm) + L" N·m");
    DrawParameterSlider(D2D1::RectF(980, 390, 1850, 424), L"VITESSE D’APPLICATION",
                        std::clamp((c.lockupSpeedKmh - 35.0f) / 55.0f, 0.0f, 1.0f), Fixed(c.lockupSpeedKmh) + L" km/h");
    DrawParameterSlider(D2D1::RectF(980, 494, 1850, 528), L"STALL RPM",
                        std::clamp((c.converterStallRpm - 1400.0f) / 2200.0f, 0.0f, 1.0f), Fixed(c.converterStallRpm) + L" RPM");
    DrawParameterSlider(D2D1::RectF(980, 598, 1850, 632), L"TORQUE RATIO AU STALL",
                        std::clamp((c.converterStallTorqueRatio - 1.2f) / 1.8f, 0.0f, 1.0f), Fixed(c.converterStallTorqueRatio, 2) + L"×");
    DrawParameterSlider(D2D1::RectF(980, 702, 1850, 736), L"TEMPS MINIMUM PAR RAPPORT",
                        std::clamp((c.minimumGearHoldSeconds - 0.4f) / 2.1f, 0.0f, 1.0f), Fixed(c.minimumGearHoldSeconds, 2) + L" s");

    DrawPanel(D2D1::RectF(980, 778, 1850, 902), 3.0f);
    DrawText(L"LOCK-UP LIVE", D2D1::RectF(998, 792, 1250, 824), fontHeader_.Get(), brushText_.Get());
    DrawText(st.converterLocked ? L"LOCKED" : L"OPEN / MODULATING", D2D1::RectF(1250, 792, 1832, 824), fontTitle_.Get(),
             st.converterLocked ? brushGreen_.Get() : brushBronze_.Get(), DWRITE_TEXT_ALIGNMENT_TRAILING);
    DrawText(L"Pompe " + Fixed(st.pumpRpm) + L" RPM  |  Turbine " + Fixed(st.turbineRpm) + L" RPM  |  Slip " + Fixed(st.converterSlip * 100.0f, 2) + L"%",
             D2D1::RectF(998, 842, 1832, 880), fontBody_.Get(), brushText_.Get(), DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
}

void FairladyApp::DrawNode(const NodeVisual& node) {
    if (!simulation_.IsInstalled(node.type)) return;
    const D2D1_RECT_F r = NodeRect(node);
    const bool running = node.type == ModuleType::Engine ? simulation_.State().engineRunning :
                         node.type == ModuleType::TorqueConverter ? simulation_.State().converterCoupled :
                         node.type == ModuleType::Transmission ? simulation_.State().gear > 0 :
                         simulation_.HasCompleteDrivetrain() && simulation_.State().engineRunning;
    renderTarget_->FillRoundedRectangle(D2D1::RoundedRect(r, 5, 5), brushPanel_.Get());
    renderTarget_->DrawRoundedRectangle(D2D1::RoundedRect(r, 5, 5), node.type == selectedModule_ ? brushBronze_.Get() : brushBorder_.Get(),
                                        node.type == selectedModule_ ? 2.0f : 1.0f);
    std::wstring nodeTitle = ModuleName(node.type);
    if (IsK10Preset()) {
        if (node.type == ModuleType::PropShaft) nodeTitle = L"FRONT / REAR SHAFTS";
        if (node.type == ModuleType::RearDifferential) nodeTitle = L"AXLE DIFFS x2";
        if (node.type == ModuleType::WheelLeft) nodeTitle = L"LEFT WHEELS x2";
        if (node.type == ModuleType::WheelRight) nodeTitle = L"RIGHT WHEELS x2";
    }
    DrawText(nodeTitle, D2D1::RectF(r.left + 8, r.top + 8, r.right - 8, r.top + 42),
             fontSmall_.Get(), brushText_.Get(), DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);

    std::wstring moduleAsset;
    if (node.type == ModuleType::Engine && activeVisualPackIndex_ >= 0 &&
        activeVisualPackIndex_ < static_cast<int>(vehicleAssetPacks_.size()) &&
        !vehicleAssetPacks_[static_cast<std::size_t>(activeVisualPackIndex_)].enginePath.empty()) {
        moduleAsset = L"user_engine";
    } else if (node.type == ModuleType::Engine && activePreset_ == VehiclePreset::ChevyK10_6BT59) {
        moduleAsset = L"engine.png";
    } else if (node.type == ModuleType::Engine && IsK10Preset()) {
        moduleAsset = L"engine_v8.png";
    } else {
        moduleAsset = ModuleAssetName(node.type);
    }
    if (auto* bitmap = Asset(moduleAsset)) {
        renderTarget_->DrawBitmap(bitmap, D2D1::RectF(r.left + 10, r.top + 42, r.right - 10, r.bottom - 40),
                                  running ? 0.96f : 0.55f, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
    }
    DrawLine({r.left + 8, r.bottom - 34}, {r.right - 8, r.bottom - 34}, brushBorder_.Get(), 1.0f);
    DrawStatusDot(r.left + 16, r.bottom - 17, running);
    std::wstring label = running ? L"RUNNING" : L"IDLE";
    if (node.type == ModuleType::Transmission) label = simulation_.State().gear == 0 ? L"GEAR N" : L"GEAR " + std::to_wstring(simulation_.State().gear);
    if (node.type == ModuleType::TransferCase) label = L"NP203 HIGH";
    DrawText(label, D2D1::RectF(r.left + 28, r.bottom - 32, r.right - 8, r.bottom - 4), fontSmall_.Get(),
             running ? brushGreen_.Get() : brushMuted_.Get(), DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);

    renderTarget_->FillEllipse(D2D1::Ellipse({r.left, (r.top + r.bottom) * 0.5f}, 6, 6), brushBackground_.Get());
    renderTarget_->DrawEllipse(D2D1::Ellipse({r.left, (r.top + r.bottom) * 0.5f}, 6, 6), brushBorder_.Get(), 1.5f);
    renderTarget_->FillEllipse(D2D1::Ellipse({r.right, (r.top + r.bottom) * 0.5f}, 6, 6), brushBackground_.Get());
    renderTarget_->DrawEllipse(D2D1::Ellipse({r.right, (r.top + r.bottom) * 0.5f}, 6, 6), running ? brushBronze_.Get() : brushBorder_.Get(), 1.5f);
}

void FairladyApp::DrawConnections() {
    const auto connect = [this](ModuleType a, ModuleType b, float intensity = 1.0f) {
        const auto* na = FindNode(a);
        const auto* nb = FindNode(b);
        if (!na || !nb || !simulation_.IsInstalled(a) || !simulation_.IsInstalled(b)) return;
        const auto ra = NodeRect(*na);
        const auto rb = NodeRect(*nb);
        DrawFlowArrow({ra.right, (ra.top + ra.bottom) * 0.5f}, {rb.left, (rb.top + rb.bottom) * 0.5f}, animationTime_, intensity);
    };
    connect(ModuleType::Driver, ModuleType::Engine, simulation_.State().throttle);
    connect(ModuleType::Engine, ModuleType::TorqueConverter, simulation_.State().rpm / simulation_.Config().redlineRpm);
    connect(ModuleType::TorqueConverter, ModuleType::Transmission, simulation_.State().converterCoupled ? 1.0f : 0.15f);
    if (simulation_.Config().transferCaseRequired) {
        connect(ModuleType::Transmission, ModuleType::TransferCase, simulation_.State().gear > 0 ? 1.0f : 0.15f);
        connect(ModuleType::TransferCase, ModuleType::PropShaft, simulation_.State().gear > 0 ? 1.0f : 0.15f);
    } else {
        connect(ModuleType::Transmission, ModuleType::PropShaft, simulation_.State().gear > 0 ? 1.0f : 0.15f);
    }
    connect(ModuleType::PropShaft, ModuleType::RearDifferential, simulation_.State().speedMps > 0.01f ? 1.0f : 0.15f);

    const auto* diff = FindNode(ModuleType::RearDifferential);
    const auto* wl = FindNode(ModuleType::WheelLeft);
    const auto* wr = FindNode(ModuleType::WheelRight);
    if (diff && wl && wr) {
        const auto rd = NodeRect(*diff);
        const auto rl = NodeRect(*wl);
        const auto rr = NodeRect(*wr);
        const D2D1_POINT_2F start{rd.right, (rd.top + rd.bottom) * 0.5f};
        const float branchX = (rd.right + rl.left) * 0.5f;
        const float intensity = simulation_.State().speedMps > 0.01f ? 1.0f : 0.15f;
        DrawFlowArrow(start, {branchX, start.y}, animationTime_, intensity);
        DrawFlowArrow({branchX, start.y}, {branchX, (rl.top + rl.bottom) * 0.5f}, animationTime_, intensity);
        DrawFlowArrow({branchX, (rl.top + rl.bottom) * 0.5f}, {rl.left, (rl.top + rl.bottom) * 0.5f}, animationTime_, intensity);
        DrawFlowArrow({branchX, start.y}, {branchX, (rr.top + rr.bottom) * 0.5f}, animationTime_, intensity);
        DrawFlowArrow({branchX, (rr.top + rr.bottom) * 0.5f}, {rr.left, (rr.top + rr.bottom) * 0.5f}, animationTime_, intensity);
    }
}

void FairladyApp::DrawGauge(const D2D1_RECT_F& rect, const std::wstring& title, float value, GaugeKind kind,
                            const std::wstring& valueText, const std::wstring& unit, ID2D1Bitmap* face) {
    const GaugeCalibration calibration = ActiveGaugeCalibration(kind);


    DrawPanel(rect, 4.0f);
    DrawText(title, D2D1::RectF(rect.left + 10, rect.top + 8, rect.right - 10, rect.top + 30),
             fontSmall_.Get(), brushMuted_.Get(), DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);

    const D2D1_RECT_F available = D2D1::RectF(rect.left + 8, rect.top + 28, rect.right - 8, rect.bottom - 18);
    const float side = std::min(available.right - available.left, available.bottom - available.top);
    const float dialLeft = (available.left + available.right - side) * 0.5f;
    const float dialTop = available.top + 2.0f;
    const D2D1_RECT_F dialRect = D2D1::RectF(dialLeft, dialTop, dialLeft + side, dialTop + side);
    if (face) renderTarget_->DrawBitmap(face, dialRect, 0.82f, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);

    const float normalized = std::clamp((value - calibration.minimum) / std::max(0.0001f, calibration.maximum - calibration.minimum), 0.0f, 1.0f);
    const float angle = (calibration.startDegrees + (calibration.endDegrees - calibration.startDegrees) * normalized) * kPi / 180.0f;
    const float cx = dialRect.left + side * calibration.pivotX;
    const float cy = dialRect.top + side * calibration.pivotY;
    const float radius = side * calibration.radius;
    const D2D1_POINT_2F endPoint{cx + std::cos(angle) * radius, cy - std::sin(angle) * radius};
    DrawLine({cx, cy}, endPoint, brushRed_.Get(), 3.0f);
    renderTarget_->FillEllipse(D2D1::Ellipse({cx, cy}, 7.0f, 7.0f), brushPanel2_.Get());
    renderTarget_->DrawEllipse(D2D1::Ellipse({cx, cy}, 7.0f, 7.0f), brushBorder_.Get(), 1.5f);

    DrawText(valueText, D2D1::RectF(rect.left + 42, rect.bottom - 54, rect.right - 42, rect.bottom - 26),
             fontDigital_.Get(), brushText_.Get(), DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    DrawText(unit, D2D1::RectF(rect.left + 42, rect.bottom - 27, rect.right - 42, rect.bottom - 6),
             fontSmall_.Get(), brushMuted_.Get(), DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
}

void FairladyApp::DrawTorqueCurve(const D2D1_RECT_F& rect) {
    DrawPanel(rect, 4.0f);
    DrawText(L"COURBES COUPLE / PUISSANCE", D2D1::RectF(rect.left + 12, rect.top + 8, rect.right - 12, rect.top + 32),
             fontSmall_.Get(), brushMuted_.Get());
    const D2D1_RECT_F plot = D2D1::RectF(rect.left + 38, rect.top + 40, rect.right - 16, rect.bottom - 28);
    for (int i = 0; i <= 6; ++i) {
        const float x = plot.left + (plot.right - plot.left) * i / 6.0f;
        DrawLine({x, plot.top}, {x, plot.bottom}, brushGrid_.Get(), 1.0f);
    }
    for (int i = 0; i <= 4; ++i) {
        const float y = plot.top + (plot.bottom - plot.top) * i / 4.0f;
        DrawLine({plot.left, y}, {plot.right, y}, brushGrid_.Get(), 1.0f);
    }

    D2D1_POINT_2F prevTorque{};
    D2D1_POINT_2F prevPower{};
    bool first = true;
    for (int i = 0; i <= 80; ++i) {
        const float rpm = 700.0f + (simulation_.Config().redlineRpm - 700.0f) * i / 80.0f;
        const float x = plot.left + (rpm / simulation_.Config().redlineRpm) * (plot.right - plot.left);
        const float torqueNorm = simulation_.TorqueAtRpm(rpm) / 430.0f;
        const float powerNorm = simulation_.PowerAtRpmKw(rpm) / 230.0f;
        const D2D1_POINT_2F ptTorque{x, plot.bottom - torqueNorm * (plot.bottom - plot.top)};
        const D2D1_POINT_2F ptPower{x, plot.bottom - powerNorm * (plot.bottom - plot.top)};
        if (!first) {
            DrawLine(prevTorque, ptTorque, brushBronze_.Get(), 2.0f);
            DrawLine(prevPower, ptPower, brushBlue_.Get(), 2.0f);
        }
        prevTorque = ptTorque;
        prevPower = ptPower;
        first = false;
    }

    const float markerX = plot.left + std::clamp(simulation_.State().rpm / simulation_.Config().redlineRpm, 0.0f, 1.0f) * (plot.right - plot.left);
    DrawLine({markerX, plot.top}, {markerX, plot.bottom}, brushGreen_.Get(), 1.5f);
    DrawText(L"TORQUE", D2D1::RectF(rect.left + 14, rect.bottom - 24, rect.left + 100, rect.bottom - 5), fontSmall_.Get(), brushBronze_.Get());
    DrawText(L"POWER", D2D1::RectF(rect.left + 105, rect.bottom - 24, rect.left + 190, rect.bottom - 5), fontSmall_.Get(), brushBlue_.Get());
    DrawText(Fixed(simulation_.State().rpm) + L" RPM", D2D1::RectF(rect.right - 140, rect.bottom - 24, rect.right - 12, rect.bottom - 5),
             fontSmall_.Get(), brushGreen_.Get(), DWRITE_TEXT_ALIGNMENT_TRAILING);
}

void FairladyApp::DrawInputBar(const D2D1_RECT_F& rect, const std::wstring& label,
                               const std::wstring& assignment, float value) {
    DrawPanel(rect, 3.0f);
    DrawText(label, D2D1::RectF(rect.left + 8, rect.top, rect.left + 48, rect.bottom), fontHeader_.Get(), brushText_.Get(),
             DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    DrawText(assignment, D2D1::RectF(rect.left + 56, rect.top, rect.left + 230, rect.bottom), fontSmall_.Get(), brushText_.Get(),
             DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    const D2D1_RECT_F track = D2D1::RectF(rect.left + 238, rect.top + 11, rect.right - 48, rect.bottom - 11);
    renderTarget_->FillRectangle(track, brushGrid_.Get());
    renderTarget_->FillRectangle(D2D1::RectF(track.left, track.top, track.left + (track.right - track.left) * value, track.bottom), brushGreen_.Get());
    DrawText(Fixed(value * 100.0f) + L"%", D2D1::RectF(rect.right - 48, rect.top, rect.right - 8, rect.bottom), fontSmall_.Get(), brushMuted_.Get(),
             DWRITE_TEXT_ALIGNMENT_TRAILING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
}

void FairladyApp::DrawPanel(const D2D1_RECT_F& rect, float radius, bool highlighted) {
    renderTarget_->FillRoundedRectangle(D2D1::RoundedRect(rect, radius, radius), highlighted ? brushPanel2_.Get() : brushPanel_.Get());
    renderTarget_->DrawRoundedRectangle(D2D1::RoundedRect(rect, radius, radius), highlighted ? brushBronze_.Get() : brushBorder_.Get(), highlighted ? 1.5f : 1.0f);
}

void FairladyApp::DrawText(const std::wstring& text, const D2D1_RECT_F& rect, IDWriteTextFormat* format,
                           ID2D1Brush* brush, DWRITE_TEXT_ALIGNMENT align, DWRITE_PARAGRAPH_ALIGNMENT valign) {
    if (!format || !brush) return;
    const auto oldAlign = format->GetTextAlignment();
    const auto oldParagraph = format->GetParagraphAlignment();
    format->SetTextAlignment(align);
    format->SetParagraphAlignment(valign);
    renderTarget_->DrawText(text.c_str(), static_cast<UINT32>(text.size()), format, rect, brush,
                             D2D1_DRAW_TEXT_OPTIONS_CLIP);
    format->SetTextAlignment(oldAlign);
    format->SetParagraphAlignment(oldParagraph);
}

void FairladyApp::DrawLine(D2D1_POINT_2F a, D2D1_POINT_2F b, ID2D1Brush* brush, float width) {
    renderTarget_->DrawLine(a, b, brush, width);
}

void FairladyApp::DrawRoundedButton(const D2D1_RECT_F& rect, const std::wstring& text, bool enabled,
                                    bool active, bool danger) {
    ID2D1Brush* fill = enabled ? (danger ? brushRed_.Get() : (active ? brushPanel2_.Get() : brushPanel_.Get())) : brushPanel_.Get();
    ID2D1Brush* border = enabled ? (danger ? brushRed_.Get() : brushBronze_.Get()) : brushBorder_.Get();
    renderTarget_->FillRoundedRectangle(D2D1::RoundedRect(rect, 3, 3), fill);
    renderTarget_->DrawRoundedRectangle(D2D1::RoundedRect(rect, 3, 3), border, enabled ? 1.5f : 1.0f);
    DrawText(text, rect, fontHeader_.Get(), enabled ? brushText_.Get() : brushMuted_.Get(),
             DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
}

void FairladyApp::DrawStatusDot(float x, float y, bool active, bool warning) {
    ID2D1Brush* brush = active ? (warning ? brushBronze_.Get() : brushGreen_.Get()) : brushMuted_.Get();
    renderTarget_->FillEllipse(D2D1::Ellipse({x, y}, 5.0f, 5.0f), brush);
}

void FairladyApp::DrawGrid(const D2D1_RECT_F& rect) {
    for (float x = rect.left; x <= rect.right; x += 20.0f) DrawLine({x, rect.top}, {x, rect.bottom}, brushGrid_.Get(), 0.65f);
    for (float y = rect.top; y <= rect.bottom; y += 20.0f) DrawLine({rect.left, y}, {rect.right, y}, brushGrid_.Get(), 0.65f);
    for (float x = rect.left; x <= rect.right; x += 100.0f) DrawLine({x, rect.top}, {x, rect.bottom}, brushBorder_.Get(), 0.45f);
    for (float y = rect.top; y <= rect.bottom; y += 100.0f) DrawLine({rect.left, y}, {rect.right, y}, brushBorder_.Get(), 0.45f);
}

void FairladyApp::DrawFlowArrow(D2D1_POINT_2F from, D2D1_POINT_2F to, float phase, float intensity) {
    const bool active = simulation_.State().engineRunning && intensity > 0.12f;
    ID2D1Brush* lineBrush = active ? brushBronze_.Get() : brushBorder_.Get();
    DrawLine(from, to, lineBrush, active ? 2.0f : 1.2f);
    const float dx = to.x - from.x;
    const float dy = to.y - from.y;
    const float len = std::sqrt(dx * dx + dy * dy);
    if (len < 2.0f) return;
    const float nx = dx / len;
    const float ny = dy / len;
    const float speed = 0.4f + intensity * 1.8f;
    for (int i = 0; i < 4; ++i) {
        float t = std::fmod(phase * speed + i * 0.25f, 1.0f);
        const D2D1_POINT_2F p{from.x + dx * t, from.y + dy * t};
        const D2D1_POINT_2F left{p.x - nx * 8.0f - ny * 4.0f, p.y - ny * 8.0f + nx * 4.0f};
        const D2D1_POINT_2F right{p.x - nx * 8.0f + ny * 4.0f, p.y - ny * 8.0f - nx * 4.0f};
        DrawLine(left, p, active ? brushBronze_.Get() : brushMuted_.Get(), 1.5f);
        DrawLine(right, p, active ? brushBronze_.Get() : brushMuted_.Get(), 1.5f);
    }
}

void FairladyApp::UpdateMouseLogical() {
    GetCursorPos(&mouseClient_);
    ScreenToClient(hwnd_, &mouseClient_);
    mouseLogicalX_ = (static_cast<float>(mouseClient_.x) - uiOffsetX_) / std::max(uiScale_, 0.0001f);
    mouseLogicalY_ = (static_cast<float>(mouseClient_.y) - uiOffsetY_) / std::max(uiScale_, 0.0001f);
    if (studioDrag_>=0 || labDrag_>=0 || (draggingNode_ && draggedNode_) || audioSliderDragging_ >= 0 || configSliderDragging_ >= 0) {
        OnMouseMove(mouseLogicalX_, mouseLogicalY_);
    }
}

void FairladyApp::OnLeftButtonDown(float x, float y) {
    mouseDown_ = true;
    if(activeView_==AppView::Studio){StudioScreen(false,x,y);return;}

    if (PointInRect(x, y, D2D1::RectF(268, 8, 374, 62))) { activeView_ = AppView::Drive; return; }
    if (PointInRect(x, y, D2D1::RectF(378, 8, 520, 62))) { activeView_ = AppView::Workbench; return; }
    if (PointInRect(x, y, D2D1::RectF(524, 8, 650, 62))) { activeView_ = AppView::WaveLab; return; }
    if (PointInRect(x, y, D2D1::RectF(654, 8, 754, 62))) { activeView_ = AppView::RoadDyno; return; }
    if (PointInRect(x, y, D2D1::RectF(758, 8, 880, 62))) { activeView_ = AppView::Mixer; return; }
    if (PointInRect(x, y, D2D1::RectF(884, 8, 1004, 62))) { activeView_ = AppView::Bank; return; }
    if (PointInRect(x, y, D2D1::RectF(1116, 8, 1228, 62))) { activeView_ = AppView::Vehicles; return; }
    if (PointInRect(x, y, D2D1::RectF(1008, 8, 1112, 62))) { activeView_ = AppView::System; return; }
    if(Devil(activePreset_)&&activeView_!=AppView::WaveLab&&PointInRect(x,y,D2D1::RectF(1233,12,1314,58))){
        activeView_=AppView::DevilLab;return;
    }
    if (activeView_ == AppView::WaveLab && !Oasis(activePreset_)) {
        if (PointInRect(x, y, D2D1::RectF(1240, 14, 1372, 56))) { waveLabPage_ = WaveLabPage::EngineSource; return; }
        if (PointInRect(x, y, D2D1::RectF(1376, 14, 1508, 56))) { waveLabPage_ = WaveLabPage::WavePath; return; }
        if (!July(activePreset_) && PointInRect(x, y, D2D1::RectF(1512, 14, 1644, 56))) { waveLabPage_ = WaveLabPage::TurboFlow; selectedAudioBus_ = AudioBus::TurboHousing; physicalParameterPage_ = 0; return; }
        if (PointInRect(x, y, D2D1::RectF(1648, 14, 1780, 56))) { waveLabPage_ = WaveLabPage::Radiators; return; }
    } else if (PointInRect(x, y, D2D1::RectF(1318, 14, 1780, 56))) {
        activeView_ = AppView::Bank;
        return;
    }
    if (PointInRect(x,y,D2D1::RectF(1790,14,1846,56))) { ToggleFullscreen(); return; }
    if (PointInRect(x, y, D2D1::RectF(1852, 14, 1908, 56))) { DestroyWindow(hwnd_); return; }

    const auto drag=[&](int slider) {labDrag_=slider;SetCapture(hwnd_);DriveSlider(x);};
    if(y>=1018) {
        if (x>=22 && x<=447) drag(0);
        else if (x>=458 && x<=658) pedal_=0.f;
        else if (x>=689 && x<=1109) drag(1);
        else if (x>=1120 && x<=1225) simulation_.Config().roadGradePercent=0.f;
        return;
    }
    if(activeView_==AppView::DevilLab&&Devil(activePreset_)){ClickDevil(x,y);return;}
    if(activeView_==AppView::Bank) {
        if(PointInRect(x,y,RecipeCard(int(std::size(cards))))||PointInRect(x,y,D2D1::RectF(618,102,1084,152))){OpenStudio(true);return;}
        if(PointInRect(x,y,D2D1::RectF(1128,106,1460,161)))usePersonal_=false;
        if(PointInRect(x,y,D2D1::RectF(1480,106,1878,161)))usePersonal_=true;
        for(int i=0;i<int(std::size(cards));++i) {
            if(PointInRect(x,y,RecipeCard(i))) {Choose(cards[i]);return;}
        }
        return;
    }
    if(Oasis(activePreset_) && (activeView_==AppView::WaveLab || activeView_==AppView::Mixer)) {
        for(int i=0;i<8;++i) {
            auto track=MixTrack(i);
            track.top-=16;
            track.bottom+=12;
            if(PointInRect(x,y,track)){drag(i+2);return;}
        }
        if(PointInRect(x,y,D2D1::RectF(60,897,465,959)))SealCurrentReference();
        if(PointInRect(x,y,D2D1::RectF(490,897,905,959)))RestoreFactoryComponent();
        return;
    }
    if (activeView_ == AppView::Drive) {
        if (PointInRect(x, y, D2D1::RectF(48, 892, 310, 930))) { simulation_.StartEngine(); return; }
        if (PointInRect(x, y, D2D1::RectF(326, 892, 588, 930))) { pedal_=0; simulation_.StopEngine(); return; }
        if (PointInRect(x, y, D2D1::RectF(604, 892, 852, 930))) { activeView_ = AppView::Workbench; return; }
        if (PointInRect(x, y, D2D1::RectF(868, 892, 1118, 930))) { activeView_ = AppView::RoadDyno; return; }
        return;
    }

    if (activeView_ == AppView::Vehicles) {
        const std::array<VehiclePreset, 4> builtInPresets{
            VehiclePreset::Z31July, VehiclePreset::ChevyK10_1978,
            VehiclePreset::ChevyK10_6BT59, VehiclePreset::ChevyK10_62IDI};
        for (int i = 0; i < 4; ++i) {
            const D2D1_RECT_F r = D2D1::RectF(46, 244.0f + i * 72.0f, 402, 306.0f + i * 72.0f);
            if (PointInRect(x, y, r)) {
                activeVisualPackIndex_ = -1;
                userLibrary_.SaveLastVisualPack(L"");
                ApplyPreset(builtInPresets[static_cast<std::size_t>(i)]);
                LoadActiveVisualPack();
                return;
            }
        }
        float packY = 584.0f;
        for (std::size_t i = 0; i < vehicleAssetPacks_.size() && i < 3; ++i) {
            if (PointInRect(x, y, D2D1::RectF(46, packY, 402, packY + 70))) { selectedVehiclePackIndex_ = static_cast<int>(i); return; }
            packY += 78.0f;
        }
        if (PointInRect(x, y, D2D1::RectF(46, 842, 402, 884))) { OpenVehicleAssetsFolder(); return; }
        if (PointInRect(x, y, D2D1::RectF(46, 894, 402, 930))) { RefreshVehicleAssetPacks(); return; }
        if (PointInRect(x, y, D2D1::RectF(474, 720, 824, 762)) && selectedVehiclePackIndex_ >= 0) { ActivateVehicleAssetPack(selectedVehiclePackIndex_); return; }
        if (PointInRect(x, y, D2D1::RectF(842, 720, 1216, 762))) {
            activeVisualPackIndex_ = -1;
            userLibrary_.SaveLastVisualPack(L"");
            ApplyPreset(activePreset_);
            LoadActiveVisualPack();
            return;
        }
        if (PointInRect(x, y, D2D1::RectF(1292, 632, 1470, 668))) { gaugeCalibrationTarget_ = 1; return; }
        if (PointInRect(x, y, D2D1::RectF(1482, 632, 1660, 668))) { gaugeCalibrationTarget_ = 2; return; }
        if (PointInRect(x, y, D2D1::RectF(1672, 632, 1868, 668))) { gaugeCalibrationTarget_ = 3; return; }
        if (PointInRect(x, y, D2D1::RectF(1292, 676, 1470, 712))) { gaugeCalibrationTarget_ = 4; return; }
        if (PointInRect(x, y, D2D1::RectF(1482, 676, 1660, 712))) { gaugeCalibrationTarget_ = 5; return; }
        if (PointInRect(x, y, D2D1::RectF(1672, 676, 1868, 712))) { gaugeCalibrationTarget_ = 6; return; }
        if (PointInRect(x, y, D2D1::RectF(1292, 720, 1868, 756))) { SaveActiveGaugeCalibration(); return; }
        if (activeVisualPackIndex_ >= 0 && activeVisualPackIndex_ < static_cast<int>(vehicleAssetPacks_.size()) && gaugeCalibrationTarget_ != 0) {
            const bool rpmTarget = gaugeCalibrationTarget_ >= 1 && gaugeCalibrationTarget_ <= 3;
            const D2D1_RECT_F imageRect = rpmTarget ? D2D1::RectF(1347, 446, 1513, 612)
                                                    : D2D1::RectF(1647, 446, 1813, 612);
            if (PointInRect(x, y, imageRect)) {
                auto& pack = vehicleAssetPacks_[static_cast<std::size_t>(activeVisualPackIndex_)];
                auto& gauge = rpmTarget ? pack.rpmGauge : pack.speedGauge;
                const float nx = std::clamp((x - imageRect.left) / (imageRect.right - imageRect.left), 0.0f, 1.0f);
                const float ny = std::clamp((y - imageRect.top) / (imageRect.bottom - imageRect.top), 0.0f, 1.0f);
                if (gaugeCalibrationTarget_ == 1 || gaugeCalibrationTarget_ == 4) {
                    gauge.pivotX = nx;
                    gauge.pivotY = ny;
                } else {
                    const float angle = std::atan2(gauge.pivotY - ny, nx - gauge.pivotX) * 180.0f / kPi;
                    const float radius = std::sqrt((nx - gauge.pivotX) * (nx - gauge.pivotX) +
                                                   (ny - gauge.pivotY) * (ny - gauge.pivotY));
                    gauge.radius = std::clamp(radius, 0.10f, 0.49f);
                    if (gaugeCalibrationTarget_ == 2 || gaugeCalibrationTarget_ == 5) gauge.startDegrees = angle;
                    else gauge.endDegrees = angle;
                }
                gaugeCalibrationTarget_ = 0;
                referenceToast_ = L"Gauge point captured. Press SAVE GAUGE CALIBRATION to persist it.";
                referenceToastSeconds_ = 5.0f;
                return;
            }
        }
        return;
    }

    if (activeView_ == AppView::Mixer) {
        constexpr float cardX0 = 24.0f;
        constexpr float cardY0 = 164.0f;
        constexpr float cardW = 222.0f;
        constexpr float cardH = 154.0f;
        constexpr float cardGap = 10.0f;
        for (int channel = 0; channel < 8; ++channel) {
            const float sx = cardX0 + static_cast<float>(channel) * (cardW + cardGap);
            const bool master = channel == 7;
            if (PointInRect(x, y, D2D1::RectF(sx + 10, cardY0 + 70, sx + cardW - 10, cardY0 + 112))) {
                audioSliderDragging_ = master ? 300 : 200 + channel;
                if (master) mixerMasterSelected_ = true;
                else { mixerMasterSelected_ = false; selectedAudioBus_ = static_cast<AudioBus>(channel); }
                SetCapture(hwnd_);
                OnMouseMove(x, y);
                return;
            }
            if (PointInRect(x, y, D2D1::RectF(sx, cardY0 + 118, sx + cardW, cardY0 + cardH))) {
                if (master) audio_.ToggleMute();
                else audio_.ToggleBus(static_cast<AudioBus>(channel));
                return;
            }
            if (PointInRect(x, y, D2D1::RectF(sx, cardY0, sx + cardW, cardY0 + cardH))) {
                if (master) mixerMasterSelected_ = true;
                else { mixerMasterSelected_ = false; selectedAudioBus_ = static_cast<AudioBus>(channel); }
                return;
            }
        }

        constexpr float eqStartX = 66.0f;
        constexpr float eqGap = 188.0f;
        for (int band = 0; band < static_cast<int>(kMixerEqBandCount); ++band) {
            const float ex = eqStartX + static_cast<float>(band) * eqGap;
            if (PointInRect(x, y, D2D1::RectF(ex - 65, 430, ex + 65, 860))) {
                audioSliderDragging_ = 400 + band;
                SetCapture(hwnd_);
                OnMouseMove(x, y);
                return;
            }
        }
        if (PointInRect(x, y, D2D1::RectF(42, 940, 310, 976))) {
            for (int band = 0; band < static_cast<int>(kMixerEqBandCount); ++band) {
                audio_.SetMixerEqGainDb(mixerMasterSelected_, selectedAudioBus_, band, 0.0f);
            }
            return;
        }
        if (PointInRect(x, y, D2D1::RectF(1440, 458, 1872, 514))) {
            audioSliderDragging_ = 410; SetCapture(hwnd_); OnMouseMove(x, y); return;
        }
        if (PointInRect(x, y, D2D1::RectF(1440, 582, 1872, 638))) {
            audioSliderDragging_ = 411; SetCapture(hwnd_); OnMouseMove(x, y); return;
        }
        if (PointInRect(x, y, D2D1::RectF(1440, 706, 1872, 762))) {
            audioSliderDragging_ = 412; SetCapture(hwnd_); OnMouseMove(x, y); return;
        }
        if (!mixerMasterSelected_ && PointInRect(x, y, D2D1::RectF(1442, 832, 1872, 870))) {
            const std::size_t i = static_cast<std::size_t>(selectedAudioBus_);
            selectedWaveStage_ = i == static_cast<std::size_t>(AudioBus::BlockRadiation) ? WaveStage::BlockRadiation :
                i == static_cast<std::size_t>(AudioBus::IntakeMouth) ? WaveStage::IntakeMouth :
                i == static_cast<std::size_t>(AudioBus::Tailpipe) ? WaveStage::Tailpipe :
                i == static_cast<std::size_t>(AudioBus::TurboHousing) ? WaveStage::TurboHousing :
                i == static_cast<std::size_t>(AudioBus::ConverterHousing) ? WaveStage::ConverterHousing :
                i == static_cast<std::size_t>(AudioBus::TransmissionCase) ? WaveStage::TransmissionCase : WaveStage::TireRoad;
            audio_.SetMonitorStage(selectedWaveStage_);
            activeView_ = AppView::WaveLab;
            waveLabPage_ = WaveLabPage::Radiators;
            return;
        }
        if (PointInRect(x, y, D2D1::RectF(1442, 882, 1580, 922))) { SealCurrentReference(); return; }
        if (PointInRect(x, y, D2D1::RectF(1588, 882, 1696, 922))) { RestoreFactoryComponent(); return; }
        if (PointInRect(x, y, D2D1::RectF(1704, 882, 1872, 922))) { audio_.ResetMixer(); return; }
        if (PointInRect(x, y, D2D1::RectF(1442, 936, 1872, 976))) { audio_.ToggleMute(); return; }
        return;
    }

    if (activeView_ == AppView::WaveLab) {
        if (waveLabPage_ == WaveLabPage::EngineSource) {
            const auto params = audio_.Parameters();
            const int count = std::clamp(simulation_.Config().cylinderCount, 1, static_cast<int>(kMaxCylinders));

            if (PointInRect(x, y, D2D1::RectF(24, 188, 1316, 666))) {
                const float gap = 4.0f;
                const float rowH = (666.0f - 188.0f - gap * static_cast<float>(count - 1)) / static_cast<float>(count);
                selectedCylinder_ = std::clamp(static_cast<int>((y - 188.0f) / (rowH + gap)), 0, count - 1);
                return;
            }
            const D2D1_RECT_F harmonicPlot = D2D1::RectF(528, 734, 1314, 950);
            if (PointInRect(x, y, harmonicPlot)) {
                const float barW = (harmonicPlot.right - harmonicPlot.left) / static_cast<float>(kMaxHarmonics);
                selectedHarmonic_ = std::clamp(static_cast<int>((x - harmonicPlot.left) / barW),
                                               0, static_cast<int>(kMaxHarmonics) - 1);
                return;
            }
            if (PointInRect(x, y, D2D1::RectF(30, 960, 654, 992))) {
                audioSliderDragging_ = 100; SetCapture(hwnd_); OnMouseMove(x, y); return;
            }
            if (PointInRect(x, y, D2D1::RectF(674, 960, 1310, 992))) {
                audioSliderDragging_ = 101; SetCapture(hwnd_); OnMouseMove(x, y); return;
            }
            if (PointInRect(x, y, D2D1::RectF(1360, 280, 1888, 312))) {
                audioSliderDragging_ = 102; SetCapture(hwnd_); OnMouseMove(x, y); return;
            }
            if (PointInRect(x, y, D2D1::RectF(1360, 574, 1888, 606))) {
                audioSliderDragging_ = 103; SetCapture(hwnd_); OnMouseMove(x, y); return;
            }

            constexpr int columns = 4;
            const float boxGap = 8.0f;
            const float boxW = (532.0f - boxGap * 3.0f) / 4.0f;
            for (int sequence = 0; sequence < count; ++sequence) {
                const int row = sequence / columns;
                const int column = sequence % columns;
                const float bx = 1358.0f + static_cast<float>(column) * (boxW + boxGap);
                const float by = 356.0f + static_cast<float>(row) * 62.0f;
                if (PointInRect(x, y, D2D1::RectF(bx, by, bx + boxW, by + 54.0f))) {
                    selectedCylinder_ = std::clamp(params.engine.firingOrder[static_cast<std::size_t>(sequence)] - 1,
                                                   0, count - 1);
                    audio_.CycleFiringOrderSlot(sequence, count);
                    return;
                }
            }

            const std::array<CylinderWaveform, 5> shapes{
                CylinderWaveform::Sine, CylinderWaveform::Square, CylinderWaveform::Saw,
                CylinderWaveform::PressurePulse, CylinderWaveform::HarmonicBank};
            for (int i = 0; i < static_cast<int>(shapes.size()); ++i) {
                const float bx = 1358.0f + static_cast<float>(i) * 106.4f;
                if (PointInRect(x, y, D2D1::RectF(bx, 522, bx + 98.0f, 558))) {
                    audio_.SetCylinderWaveform(shapes[static_cast<std::size_t>(i)]);
                    return;
                }
            }
            if (PointInRect(x, y, D2D1::RectF(1358, 940, 1608, 990))) { SealCurrentReference(); return; }
            if (PointInRect(x, y, D2D1::RectF(1618, 940, 1762, 990))) { RestoreFactoryComponent(); return; }
            if (PointInRect(x, y, D2D1::RectF(1772, 940, 1890, 990))) { audio_.ToggleMute(); return; }
            return;
        }

        if (waveLabPage_ == WaveLabPage::TurboFlow) {
            struct TurboHit { WaveStage stage; D2D1_RECT_F rect; };
            const std::array<TurboHit, 7> hits{{
                {WaveStage::TurboInducer, D2D1::RectF(652,600,842,690)},
                {WaveStage::TurboDiffuser, D2D1::RectF(856,600,1046,690)},
                {WaveStage::TurboVolute, D2D1::RectF(1060,600,1250,690)},
                {WaveStage::TurboChargePipe, D2D1::RectF(1264,600,1434,690)},
                {WaveStage::TurboIntercooler, D2D1::RectF(754,746,974,836)},
                {WaveStage::IntakeMouth, D2D1::RectF(1002,746,1222,836)},
                {WaveStage::TurboHousing, D2D1::RectF(868,886,1108,976)}
            }};
            for (const auto& hit : hits) {
                if (PointInRect(x, y, hit.rect)) {
                    selectedWaveStage_ = hit.stage;
                    selectedAudioBus_ = AudioBus::TurboHousing;
                    audio_.SetMonitorStage(hit.stage);
                    return;
                }
            }
            const std::array<D2D1_RECT_F, 5> physicalSliders{
                D2D1::RectF(1486,386,1888,416), D2D1::RectF(1486,440,1888,470),
                D2D1::RectF(1486,494,1888,524), D2D1::RectF(1486,548,1888,578),
                D2D1::RectF(1486,602,1888,632)};
            for (int i = 0; i < 5; ++i) {
                if (PointInRect(x, y, physicalSliders[static_cast<std::size_t>(i)])) {
                    audioSliderDragging_ = i; SetCapture(hwnd_); OnMouseMove(x, y); return;
                }
            }
            if (PointInRect(x, y, D2D1::RectF(1486,664,1888,698))) {
                const int pageCount = PhysicalParameterPageCount(AudioBus::TurboHousing);
                physicalParameterPage_ = (physicalParameterPage_ + 1) % std::max(1, pageCount); return;
            }
            if (PointInRect(x, y, D2D1::RectF(1486,706,1888,742))) { audio_.ToggleMonitorSolo(); return; }
            if (PointInRect(x, y, D2D1::RectF(1480,954,1674,994))) { SealCurrentReference(); return; }
            if (PointInRect(x, y, D2D1::RectF(1682,954,1792,994))) { RestoreFactoryComponent(); return; }
            if (PointInRect(x, y, D2D1::RectF(1800,954,1888,994))) { audio_.ToggleMute(); return; }
            return;
        }

        if (waveLabPage_ == WaveLabPage::Radiators) {
            constexpr float cardW = 448.0f;
            constexpr float cardH = 184.0f;
            constexpr float gap = 16.0f;
            for (std::size_t i = 0; i < kAudioBusCount; ++i) {
                const int row = static_cast<int>(i) / 4;
                const int col = static_cast<int>(i) % 4;
                const float bx = 28.0f + static_cast<float>(col) * (cardW + gap);
                const float by = 184.0f + static_cast<float>(row) * (cardH + gap);
                if (PointInRect(x, y, D2D1::RectF(bx, by, bx + cardW, by + cardH))) {
                    selectedAudioBus_ = static_cast<AudioBus>(i);
                    selectedWaveStage_ = i == static_cast<std::size_t>(AudioBus::BlockRadiation) ? WaveStage::BlockRadiation :
                        i == static_cast<std::size_t>(AudioBus::IntakeMouth) ? WaveStage::IntakeMouth :
                        i == static_cast<std::size_t>(AudioBus::Tailpipe) ? WaveStage::Tailpipe :
                        i == static_cast<std::size_t>(AudioBus::TurboHousing) ? WaveStage::TurboHousing :
                        i == static_cast<std::size_t>(AudioBus::ConverterHousing) ? WaveStage::ConverterHousing :
                        i == static_cast<std::size_t>(AudioBus::TransmissionCase) ? WaveStage::TransmissionCase : WaveStage::TireRoad;
                    audio_.SetMonitorStage(selectedWaveStage_);
                    return;
                }
            }
            return;
        }

        struct StageHit { WaveStage stage; D2D1_RECT_F rect; };
        const std::array<StageHit, 17> stages{{
            {WaveStage::CylinderSource, D2D1::RectF(650,128,792,186)},
            {WaveStage::BlockForce, D2D1::RectF(810,128,952,186)},
            {WaveStage::BlockRadiation, D2D1::RectF(970,128,1130,186)},
            {WaveStage::IntakeRunner, D2D1::RectF(650,205,792,263)},
            {WaveStage::IntakeMouth, D2D1::RectF(810,205,952,263)},
            {WaveStage::ExhaustRunner, D2D1::RectF(650,282,760,340)},
            {WaveStage::ExhaustManifold, D2D1::RectF(772,282,882,340)},
            {WaveStage::TurbineOutlet, D2D1::RectF(894,282,994,340)},
            {WaveStage::Downpipe, D2D1::RectF(1006,282,1100,340)},
            {WaveStage::MufflerChamber1, D2D1::RectF(1112,282,1216,340)},
            {WaveStage::MufflerChamber2, D2D1::RectF(1228,282,1332,340)},
            {WaveStage::Tailpipe, D2D1::RectF(1344,282,1436,340)},
            {WaveStage::TurboHousing, D2D1::RectF(650,359,792,417)},
            {WaveStage::ConverterHousing, D2D1::RectF(810,359,970,417)},
            {WaveStage::TransmissionCase, D2D1::RectF(988,359,1154,417)},
            {WaveStage::TireRoad, D2D1::RectF(1172,359,1298,417)},
            {WaveStage::FinalMix, D2D1::RectF(1316,359,1436,417)}
        }};
        for (const auto& hit : stages) {
            if (PointInRect(x, y, hit.rect)) {
                selectedWaveStage_ = hit.stage;
                if (hit.stage != WaveStage::FinalMix) selectedAudioBus_ = BusForStage(hit.stage);
                physicalParameterPage_ = 0;
                audio_.SetMonitorStage(hit.stage);
                return;
            }
        }

        if (selectedAudioBus_ == AudioBus::BlockRadiation) {
            const D2D1_RECT_F harmonicPlot = D2D1::RectF(652, 518, 1434, 694);
            if (PointInRect(x, y, harmonicPlot)) {
                const float barW = (harmonicPlot.right - harmonicPlot.left) / 16.0f;
                selectedHarmonic_ = std::clamp(static_cast<int>((x - harmonicPlot.left) / barW), 0, 15);
                return;
            }
            if (PointInRect(x, y, D2D1::RectF(656, 712, 1430, 744))) {
                audioSliderDragging_ = 100;
                SetCapture(hwnd_);
                OnMouseMove(x, y);
                return;
            }
            if (PointInRect(x, y, D2D1::RectF(656, 760, 1430, 792))) {
                audioSliderDragging_ = 101;
                SetCapture(hwnd_);
                OnMouseMove(x, y);
                return;
            }
            const auto params = audio_.Parameters();
            const int count = std::clamp(simulation_.Config().cylinderCount, 1, static_cast<int>(kMaxCylinders));
            const float usable = 782.0f;
            const float gap = 5.0f;
            const float boxW = (usable - gap * static_cast<float>(count - 1)) / static_cast<float>(count);
            for (int sequence = 0; sequence < count; ++sequence) {
                const float bx = 652.0f + sequence * (boxW + gap);
                if (PointInRect(x, y, D2D1::RectF(bx, 836, bx + boxW, 886))) {
                    selectedCylinder_ = std::clamp(params.engine.firingOrder[static_cast<std::size_t>(sequence)] - 1, 0, count - 1);
                    audio_.CycleFiringOrderSlot(sequence, count);
                    return;
                }
            }
            if (PointInRect(x, y, D2D1::RectF(656, 924, 1430, 956))) {
                audioSliderDragging_ = 102;
                SetCapture(hwnd_);
                OnMouseMove(x, y);
                return;
            }
        }

        const std::array<D2D1_RECT_F, 5> physicalSliders{
            D2D1::RectF(1486, 386, 1888, 416),
            D2D1::RectF(1486, 440, 1888, 470),
            D2D1::RectF(1486, 494, 1888, 524),
            D2D1::RectF(1486, 548, 1888, 578),
            D2D1::RectF(1486, 602, 1888, 632)};
        for (int i = 0; i < static_cast<int>(physicalSliders.size()); ++i) {
            if (PointInRect(x, y, physicalSliders[static_cast<std::size_t>(i)])) {
                audioSliderDragging_ = i;
                SetCapture(hwnd_);
                OnMouseMove(x, y);
                return;
            }
        }
        if (PointInRect(x, y, D2D1::RectF(1486, 664, 1888, 698))) {
            const int pageCount = PhysicalParameterPageCount(selectedAudioBus_);
            if (pageCount > 1) physicalParameterPage_ = (physicalParameterPage_ + 1) % pageCount;
            return;
        }
        if (PointInRect(x, y, D2D1::RectF(1486, 706, 1888, 742))) {
            audio_.ToggleMonitorSolo();
            return;
        }
        if (PointInRect(x, y, D2D1::RectF(1494, 824, 1880, 854))) {
            audioSliderDragging_ = 5;
            SetCapture(hwnd_);
            OnMouseMove(x, y);
            return;
        }
        if (PointInRect(x, y, D2D1::RectF(1494, 868, 1880, 904))) {
            audio_.ToggleBus(selectedAudioBus_);
            return;
        }
        if (PointInRect(x, y, D2D1::RectF(1480, 954, 1674, 994))) { SealCurrentReference(); return; }
        if (PointInRect(x, y, D2D1::RectF(1682, 954, 1792, 994))) { RestoreFactoryComponent(); return; }
        if (PointInRect(x, y, D2D1::RectF(1800, 954, 1888, 994))) { audio_.ToggleMute(); return; }
        return;

    }
    if (activeView_ == AppView::RoadDyno) {
        if (PointInRect(x, y, D2D1::RectF(54, 750, 880, 782))) configSliderDragging_ = 0;
        else if (PointInRect(x, y, D2D1::RectF(54, 842, 880, 874))) configSliderDragging_ = 1;
        if (configSliderDragging_ >= 0) {
            SetCapture(hwnd_);
            OnMouseMove(x, y);
        }
        return;
    }

    if (activeView_ == AppView::System) {
        if (IsK10Preset()) {
            if (PointInRect(x, y, D2D1::RectF(58,808,310,846))) { tirePackageIndex_ = 0; ApplyTirePackage(31.0f, 10.50f, 15.0f, 0.960f, false); return; }
            if (PointInRect(x, y, D2D1::RectF(322,808,574,846))) { tirePackageIndex_ = 1; ApplyTirePackage(33.0f, 12.50f, 15.0f, 0.960f, false); return; }
            if (PointInRect(x, y, D2D1::RectF(586,808,838,846))) { tirePackageIndex_ = 2; ApplyTirePackage(35.0f, 12.50f, 15.0f, 0.960f, false); return; }
        }
        const std::array<D2D1_RECT_F, 10> sliders{
            D2D1::RectF(58, 286, 890, 320), D2D1::RectF(58, 390, 890, 424),
            D2D1::RectF(58, 494, 890, 528), D2D1::RectF(58, 598, 890, 632),
            D2D1::RectF(58, 702, 890, 736), D2D1::RectF(980, 286, 1850, 320),
            D2D1::RectF(980, 390, 1850, 424), D2D1::RectF(980, 494, 1850, 528),
            D2D1::RectF(980, 598, 1850, 632), D2D1::RectF(980, 702, 1850, 736)};
        for (int i = 0; i < static_cast<int>(sliders.size()); ++i) {
            if (PointInRect(x, y, sliders[static_cast<std::size_t>(i)])) {
                configSliderDragging_ = 10 + i;
                SetCapture(hwnd_);
                OnMouseMove(x, y);
                return;
            }
        }
        return;
    }

    for (int i = 0; i < 9; ++i) {
        if (!PointInRect(x, y, LibraryRowRect(i))) continue;
        const std::array<ModuleType, 9> types{
            ModuleType::Driver, ModuleType::Engine, ModuleType::TorqueConverter, ModuleType::Transmission,
            ModuleType::TransferCase, ModuleType::PropShaft, ModuleType::RearDifferential,
            ModuleType::WheelLeft, ModuleType::WheelRight};
        const ModuleType type = types[static_cast<std::size_t>(i)];
        if (!simulation_.IsInstalled(type)) AddModule(type);
        SelectModule(type);
        return;
    }

    if (PointInRect(x, y, D2D1::RectF(1554, 548, 1888, 596))) {
        simulation_.StartEngine();
        SelectModule(ModuleType::Engine);
        return;
    }
    if (PointInRect(x, y, D2D1::RectF(1554, 604, 1888, 644))) {
        simulation_.StopEngine();
        return;
    }
    if (PointInRect(x, y, D2D1::RectF(1554, 650, 1694, 684))) { SealCurrentReference(); return; }
    if (PointInRect(x, y, D2D1::RectF(1702, 650, 1818, 684))) { RestoreFactoryComponent(); return; }
    if (PointInRect(x, y, D2D1::RectF(1826, 650, 1888, 684)) && selectedModule_ == ModuleType::Engine) {
        RemoveSelectedModule();
        return;
    }

    if (NodeVisual* node = HitNode(x, y)) {
        SelectModule(node->type);
        draggingNode_ = true;
        draggedNode_ = node;
        dragOffsetX_ = x - node->x;
        dragOffsetY_ = y - node->y;
        SetCapture(hwnd_);
    }
}

void FairladyApp::OnLeftButtonUp(float, float) {
    studioDrag_=-1;
    labDrag_ = -1;
    mouseDown_ = false;
    draggingNode_ = false;
    audioSliderDragging_ = -1;
    configSliderDragging_ = -1;
    draggedNode_ = nullptr;
    ReleaseCapture();
}

void FairladyApp::OnMouseMove(float x, float y) {
    if(activeView_==AppView::Studio){StudioDrag(x,y);return;}
    if (labDrag_ >= 0) { DriveSlider(x); return; }
    if (audioSliderDragging_ >= 0) {
        if (audioSliderDragging_ >= 200 && audioSliderDragging_ < 300) {
            const int busIndex = audioSliderDragging_ - 200;
            const float cardX = 24.0f + static_cast<float>(busIndex) * (222.0f + 10.0f);
            const float normalized = std::clamp((x - (cardX + 18.0f)) / (222.0f - 36.0f), 0.0f, 1.0f);
            audio_.SetBusTrimDb(static_cast<AudioBus>(busIndex), -20.0f + normalized * 40.0f);
            return;
        }
        if (audioSliderDragging_ == 300) {
            const float cardX = 24.0f + 7.0f * (222.0f + 10.0f);
            const float normalized = std::clamp((x - (cardX + 18.0f)) / (222.0f - 36.0f), 0.0f, 1.0f);
            audio_.SetMasterTrimDb(-20.0f + normalized * 40.0f);
            return;
        }
        if (audioSliderDragging_ >= 400 && audioSliderDragging_ < 407) {
            const int band = audioSliderDragging_ - 400;
            const float normalized = std::clamp((850.0f - y) / (850.0f - 450.0f), 0.0f, 1.0f);
            audio_.SetMixerEqGainDb(mixerMasterSelected_, selectedAudioBus_, band,
                                    -18.0f + normalized * 36.0f);
            return;
        }
        if (audioSliderDragging_ == 410) {
            const float normalized = std::clamp((x - 1460.0f) / (1854.0f - 1460.0f), 0.0f, 1.0f);
            audio_.SetMixerHighPassHz(mixerMasterSelected_, selectedAudioBus_,
                20.0f * std::pow(2000.0f / 20.0f, normalized));
            return;
        }
        if (audioSliderDragging_ == 411) {
            const float normalized = std::clamp((x - 1460.0f) / (1854.0f - 1460.0f), 0.0f, 1.0f);
            audio_.SetMixerLowPassHz(mixerMasterSelected_, selectedAudioBus_,
                500.0f * std::pow(20000.0f / 500.0f, normalized));
            return;
        }
        if (audioSliderDragging_ == 412) {
            const float normalized = std::clamp((x - 1460.0f) / (1854.0f - 1460.0f), 0.0f, 1.0f);
            audio_.SetMixerTailDamping(mixerMasterSelected_, selectedAudioBus_, normalized);
            return;
        }
        if (audioSliderDragging_ >= 100) {
            if (activeView_ == AppView::WaveLab && waveLabPage_ == WaveLabPage::EngineSource) {
                if (audioSliderDragging_ == 100) {
                    const float normalized = std::clamp((x - 30.0f) / (654.0f - 30.0f), 0.0f, 1.0f);
                    audio_.SetHarmonicAmplitude(selectedHarmonic_, -2.0f + normalized * 4.0f);
                } else if (audioSliderDragging_ == 101) {
                    const float normalized = std::clamp((x - 674.0f) / (1310.0f - 674.0f), 0.0f, 1.0f);
                    audio_.SetHarmonicPhase(selectedHarmonic_, -180.0f + normalized * 360.0f);
                } else if (audioSliderDragging_ == 102) {
                    const float normalized = std::clamp((x - 1360.0f) / (1888.0f - 1360.0f), 0.0f, 1.0f);
                    audio_.SetCylinderPhaseTrim(selectedCylinder_, -90.0f + normalized * 180.0f);
                } else if (audioSliderDragging_ == 103) {
                    const float normalized = std::clamp((x - 1360.0f) / (1888.0f - 1360.0f), 0.0f, 1.0f);
                    audio_.SetHarmonicCount(1 + static_cast<int>(std::lround(normalized * static_cast<float>(kMaxHarmonics - 1))));
                }
            } else {
                const float normalized = std::clamp((x - 656.0f) / (1430.0f - 656.0f), 0.0f, 1.0f);
                if (audioSliderDragging_ == 100) {
                    audio_.SetHarmonicAmplitude(selectedHarmonic_, -2.0f + normalized * 4.0f);
                } else if (audioSliderDragging_ == 101) {
                    audio_.SetHarmonicPhase(selectedHarmonic_, -180.0f + normalized * 360.0f);
                } else if (audioSliderDragging_ == 102) {
                    audio_.SetCylinderPhaseTrim(selectedCylinder_, -90.0f + normalized * 180.0f);
                }
            }
            return;
        }

        const float normalized = std::clamp((x - 1486.0f) / (1888.0f - 1486.0f), 0.0f, 1.0f);
        if (audioSliderDragging_ == 5) {
            audio_.SetBusTrimDb(selectedAudioBus_, -20.0f + normalized * 40.0f);
        } else {
            const int slot = physicalParameterPage_ * 5 + audioSliderDragging_;
            audio_.SetPhysicalParameter(selectedAudioBus_, slot, normalized);
            if(Devil(activePreset_)){
                auto p=audio_.Parameters();
                SyncEngine(p,simulation_.Config());
            }
        }
        return;
    }

    if (configSliderDragging_ >= 0) {
        auto& c = simulation_.Config();
        if (configSliderDragging_ == 0) {
            const float n = std::clamp((x - 54.0f) / (880.0f - 54.0f), 0.0f, 1.0f);
            c.dynoLoadForceN = n * 6000.0f;
        } else if (configSliderDragging_ == 1) {
            const float n = std::clamp((x - 54.0f) / (880.0f - 54.0f), 0.0f, 1.0f);
            c.roadGradePercent = -10.0f + n * 20.0f;
        } else {
            const bool left = configSliderDragging_ < 15;
            const float x0 = left ? 58.0f : 980.0f;
            const float x1 = left ? 890.0f : 1850.0f;
            const float n = std::clamp((x - x0) / (x1 - x0), 0.0f, 1.0f);
            switch (configSliderDragging_) {
                case 10: c.vehicleMassKg = 700.0f + n * 1800.0f; break;
                case 11: c.tirePressureKpa = 120.0f + n * 200.0f; break;
                case 12: c.rollingResistanceCoefficient = 0.008f + n * 0.022f; break;
                case 13: c.tractionCoefficient = 0.40f + n * 1.10f; break;
                case 14: c.tireRadiusM = 0.24f + n * 0.18f; break;
                case 15: c.lockupCapacityNm = 180.0f + n * 620.0f; break;
                case 16: c.lockupSpeedKmh = 35.0f + n * 55.0f; break;
                case 17: c.converterStallRpm = 1400.0f + n * 2200.0f; break;
                case 18: c.converterStallTorqueRatio = 1.2f + n * 1.8f; break;
                case 19: c.minimumGearHoldSeconds = 0.4f + n * 2.1f; break;
                default: break;
            }
        }
        return;
    }

    if (!draggingNode_ || !draggedNode_) return;
    const D2D1_RECT_F bounds = D2D1::RectF(340, 126, 1514, 678);
    draggedNode_->x = Snap(std::clamp(x - dragOffsetX_, bounds.left, bounds.right - draggedNode_->w), 10.0f);
    draggedNode_->y = Snap(std::clamp(y - dragOffsetY_, bounds.top, bounds.bottom - draggedNode_->h), 10.0f);
}

void FairladyApp::OnMouseWheel(short delta) {
    graphPanY_ += static_cast<float>(delta) / WHEEL_DELTA * 10.0f;
}

NodeVisual* FairladyApp::HitNode(float x, float y) {
    for (auto it = nodes_.rbegin(); it != nodes_.rend(); ++it) {
        if (simulation_.IsInstalled(it->type) && PointInRect(x, y, NodeRect(*it))) return &(*it);
    }
    return nullptr;
}

const NodeVisual* FairladyApp::FindNode(ModuleType type) const {
    const auto it = std::find_if(nodes_.begin(), nodes_.end(), [type](const NodeVisual& n) { return n.type == type; });
    return it == nodes_.end() ? nullptr : &(*it);
}

NodeVisual* FairladyApp::FindNode(ModuleType type) {
    const auto it = std::find_if(nodes_.begin(), nodes_.end(), [type](const NodeVisual& n) { return n.type == type; });
    return it == nodes_.end() ? nullptr : &(*it);
}

D2D1_RECT_F FairladyApp::NodeRect(const NodeVisual& node) const {
    return D2D1::RectF(node.x + graphPanX_, node.y + graphPanY_, node.x + node.w + graphPanX_, node.y + node.h + graphPanY_);
}

D2D1_RECT_F FairladyApp::LibraryRowRect(int index) const {
    const float top = 170.0f + index * 55.0f;
    return D2D1::RectF(24, top, 306, top + 49.0f);
}

void FairladyApp::AddModule(ModuleType type) {
    if (type == ModuleType::TransferCase) {
        simulation_.Config().transferCaseRequired = true;
        simulation_.Config().drivenWheelCount = 4;
    }
    simulation_.SetInstalled(type, true);
    if (type == ModuleType::TransferCase) {
        BuildInitialNodes();
        return;
    }
    if (!FindNode(type)) {
        float x = 500.0f;
        float y = 205.0f;
        if (type == ModuleType::Engine) { x = 500.0f; y = 205.0f; }
        else if (type == ModuleType::TransferCase) { x = 970.0f; y = 205.0f; }
        else if (type == ModuleType::WheelLeft) { x = 1360.0f; y = 125.0f; }
        else if (type == ModuleType::WheelRight) { x = 1360.0f; y = 355.0f; }
        nodes_.push_back(NodeVisual{type, x, y, type == ModuleType::Transmission ? 150.0f : 136.0f, 180.0f, true});
    }
}

void FairladyApp::RemoveSelectedModule() {
    if (selectedModule_ == ModuleType::Driver) return;
    if (selectedModule_ == ModuleType::TransferCase) {
        simulation_.Config().transferCaseRequired = false;
        simulation_.Config().drivenWheelCount = 2;
    }
    simulation_.SetInstalled(selectedModule_, false);
    nodes_.erase(std::remove_if(nodes_.begin(), nodes_.end(), [this](const NodeVisual& n) {
        return n.type == selectedModule_;
    }), nodes_.end());
    selectedModule_ = ModuleType::TorqueConverter;
}

void FairladyApp::SelectModule(ModuleType type) {
    selectedModule_ = type;
    for (auto& n : nodes_) n.selected = n.type == type;
}

std::wstring FairladyApp::PresetName() const {
    if (activeVisualPackIndex_ >= 0 && activeVisualPackIndex_ < static_cast<int>(vehicleAssetPacks_.size()))
        return vehicleAssetPacks_[static_cast<std::size_t>(activeVisualPackIndex_)].displayName;
    return Entry(activePreset_).name;
}

std::wstring FairladyApp::VehicleCaption() const {
    std::wstring base = std::wstring(Entry(activePreset_).name) + L"  ·  " + Entry(activePreset_).detail;
    if (activeVisualPackIndex_ >= 0 && activeVisualPackIndex_ < static_cast<int>(vehicleAssetPacks_.size()))
        return vehicleAssetPacks_[static_cast<std::size_t>(activeVisualPackIndex_)].displayName + L" · " + base;
    return base;
}

bool FairladyApp::IsK10Preset() const {
    return activePreset_ == VehiclePreset::ChevyK10_1978 ||
           activePreset_ == VehiclePreset::ChevyK10_6BT59 ||
           activePreset_ == VehiclePreset::ChevyK10_62IDI;
}

bool FairladyApp::IsTurboPreset() const {
    return simulation_.Config().turboEnabled;
}

void FairladyApp::ApplyTirePackage(float nominalDiameterIn, float widthIn, float wheelDiameterIn,
                                   float loadedRadiusFactor, bool recalibrateSpeedometer) {
    auto& c = simulation_.Config();
    c.tireNominalDiameterIn = nominalDiameterIn;
    c.tireSectionWidthIn = widthIn;
    c.wheelDiameterIn = wheelDiameterIn;
    c.tireLoadedRadiusFactor = loadedRadiusFactor;
    c.tireRadiusM = nominalDiameterIn * 0.0254f * 0.5f * loadedRadiusFactor;
    if (recalibrateSpeedometer) c.speedometerCalibrationRadiusM = c.tireRadiusM;
    const float sizeScale = nominalDiameterIn / 31.0f;
    c.tireMassKg = 20.0f * sizeScale * sizeScale;
    c.wheelMassKg = 12.0f + std::max(0.0f, wheelDiameterIn - 15.0f) * 0.8f;
    c.wheelInertiaKgM2 = 2.75f * sizeScale * sizeScale * sizeScale * sizeScale;
}

const wchar_t* FairladyApp::ActiveGaugeAsset(GaugeKind kind) const {
    if (activeVisualPackIndex_ >= 0 && activeVisualPackIndex_ < static_cast<int>(vehicleAssetPacks_.size())) {
        const auto& pack = vehicleAssetPacks_[static_cast<std::size_t>(activeVisualPackIndex_)];
        if (kind == GaugeKind::Rpm && !pack.rpmGaugePath.empty()) return L"user_gauge_rpm";
        if (kind == GaugeKind::Speed && !pack.speedGaugePath.empty()) return L"user_gauge_speed";
    }
    const bool k10 = IsK10Preset();
    switch (kind) {
        case GaugeKind::Rpm: return k10 ? L"gauge_k10_rpm.png" : L"gauge_rpm.png";
        case GaugeKind::Speed: return k10 ? L"gauge_k10_speed.png" : L"gauge_speed.png";
        case GaugeKind::ConverterSlip: return k10 ? L"gauge_k10_slip.png" : L"gauge_tc_slip.png";
        case GaugeKind::Boost: return L"gauge_boost.png";
    }
    return L"gauge_rpm.png";
}

const wchar_t* FairladyApp::ActiveVehicleAsset(bool brick) const {
    if (activeVisualPackIndex_ >= 0 && activeVisualPackIndex_ < static_cast<int>(vehicleAssetPacks_.size()) &&
        !vehicleAssetPacks_[static_cast<std::size_t>(activeVisualPackIndex_)].heroPath.empty()) return L"user_hero";
    if (IsK10Preset()) return brick ? L"vehicle_k10_brick.png" : L"vehicle_k10_waterfront.png";
    return brick ? L"vehicle_rear_brick.png" : L"vehicle_rear_waterfront.png";
}

void FairladyApp::ApplyPreset(VehiclePreset preset) {
    activePreset_ = preset;
    selection_=0;
    for(int i=0;i<int(std::size(cards));i++)if(cards[i]==preset)selection_=i;
    reprise_=-1;devilSlot_=0;
    pedal_ = 0.f;
    labDrag_ = -1;
    selectedCylinder_ = 0;
    waveLabPage_ = WaveLabPage::EngineSource;
    referenceToastSeconds_ = 0.f;
    tirePackageIndex_ = 0;
    simulation_.StopEngine();
    PowertrainConfig config{};
    AudioParameters audioParams{};
    BuildFactoryPreset(preset, config, audioParams);
    const bool loadedUserDefaults=usePersonal_ &&
        ((Devil(preset)&&userLibrary_.LoadWorkshop(ActiveVehicleId(),0,audioParams,config))||
         userLibrary_.ApplyDefaults(ActiveVehicleId(),audioParams));
    if(Devil(preset))SyncEngine(audioParams,config);

    simulation_.Config() = config;
    simulation_.Reset();
    simulation_.SetInstalled(ModuleType::Engine, true);
    simulation_.SetInstalled(ModuleType::TransferCase, config.transferCaseRequired);
    audio_.Select(preset,audioParams);
    selectedModule_ = ModuleType::Engine;
    selectedAudioBus_ = AudioBus::BlockRadiation;
    mixerMasterSelected_ = false;
    selectedWaveStage_ = WaveStage::CylinderSource;
    physicalParameterPage_ = 0;
    BuildInitialNodes();
    if (loadedUserDefaults) {
        referenceToast_ = L"Persistent user references loaded without replacing factory sources.";
        referenceToastSeconds_ = 5.0f;
    }
}

std::wstring FairladyApp::ActiveVehicleId() const {
    if (activeVisualPackIndex_ >= 0 && activeVisualPackIndex_ < static_cast<int>(vehicleAssetPacks_.size())) {
        return vehicleAssetPacks_[static_cast<std::size_t>(activeVisualPackIndex_)].id;
    }
    return Entry(activePreset_).key;
}

ReferenceComponent FairladyApp::CurrentReferenceComponent() const {
    if (Oasis(activePreset_) || activeView_ == AppView::Mixer) return ReferenceComponent::Mixer;
    if (activeView_ == AppView::WaveLab) {
        switch (selectedAudioBus_) {
            case AudioBus::BlockRadiation: return ReferenceComponent::EngineSource;
            case AudioBus::IntakeMouth: return ReferenceComponent::Intake;
            case AudioBus::Tailpipe: return ReferenceComponent::Exhaust;
            case AudioBus::TurboHousing: return ReferenceComponent::Turbo;
            case AudioBus::ConverterHousing: return ReferenceComponent::Converter;
            case AudioBus::TransmissionCase: return ReferenceComponent::Transmission;
            case AudioBus::TireRoad:
            case AudioBus::Count: return ReferenceComponent::Mixer;
        }
    }
    switch (selectedModule_) {
        case ModuleType::Engine: return ReferenceComponent::EngineSource;
        case ModuleType::TorqueConverter: return ReferenceComponent::Converter;
        case ModuleType::Transmission:
        case ModuleType::TransferCase:
        case ModuleType::PropShaft:
        case ModuleType::RearDifferential: return ReferenceComponent::Transmission;
        default: return ReferenceComponent::Mixer;
    }
}

void FairladyApp::SealCurrentReference() {
    const auto component = CurrentReferenceComponent();
    if (userLibrary_.SaveComponent(ActiveVehicleId(), component, audio_.Parameters())) {
        referenceToast_ = L"Réglage enregistré. Retrouve-le dans Banque / Mes réglages enregistrés.";
    } else {
        referenceToast_ = L"Unable to write the user reference.";
    }
    referenceToastSeconds_ = 5.0f;
}

void FairladyApp::RestoreFactoryComponent() {
    PowertrainConfig factoryConfig{};
    AudioParameters factory{};
    BuildFactoryPreset(activePreset_, factoryConfig, factory);
    auto current = audio_.Parameters();
    const auto component = CurrentReferenceComponent();
    switch (component) {
        case ReferenceComponent::EngineSource: current.engine = factory.engine; break;
        case ReferenceComponent::Intake: current.intake = factory.intake; break;
        case ReferenceComponent::Exhaust: current.exhaust = factory.exhaust; break;
        case ReferenceComponent::Turbo: current.turbo = factory.turbo; break;
        case ReferenceComponent::Converter: current.converter = factory.converter; break;
        case ReferenceComponent::Transmission: current.transmission = factory.transmission; break;
        case ReferenceComponent::Mixer:
            current.outputReferenceAmplitude = factory.outputReferenceAmplitude;
            current.masterTrimDb = factory.masterTrimDb;
            current.busTrimDb = factory.busTrimDb;
            current.busEnabled = factory.busEnabled;
            current.busMixer = factory.busMixer;
            current.masterMixer = factory.masterMixer;
            break;
    }
    if(Devil(activePreset_))SyncEngine(current,simulation_.Config());
    audio_.SetParameters(current);
    // Reverting an audition must not delete the saved reference.
    referenceToast_ = std::wstring(UserLibrary::ComponentDisplayName(component)) + L" restored to immutable factory reference.";
    referenceToastSeconds_ = 5.0f;
}

void FairladyApp::RefreshVehicleAssetPacks() {
    const std::wstring previousId = activeVisualPackIndex_ >= 0 && activeVisualPackIndex_ < static_cast<int>(vehicleAssetPacks_.size())
        ? vehicleAssetPacks_[static_cast<std::size_t>(activeVisualPackIndex_)].id
        : userLibrary_.LoadLastVisualPack();
    vehicleAssetPacks_ = userLibrary_.ScanVehicleAssetPacks();
    activeVisualPackIndex_ = -1;
    selectedVehiclePackIndex_ = vehicleAssetPacks_.empty() ? -1 : 0;
    for (std::size_t i = 0; i < vehicleAssetPacks_.size(); ++i) {
        if (vehicleAssetPacks_[i].id == previousId) {
            activeVisualPackIndex_ = static_cast<int>(i);
            selectedVehiclePackIndex_ = static_cast<int>(i);
            break;
        }
    }
}

void FairladyApp::LoadActiveVisualPack() {
    assets_.erase(L"user_hero");
    assets_.erase(L"user_dashboard");
    assets_.erase(L"user_gauge_rpm");
    assets_.erase(L"user_gauge_speed");
    assets_.erase(L"user_engine");
    if (activeVisualPackIndex_ < 0 || activeVisualPackIndex_ >= static_cast<int>(vehicleAssetPacks_.size())) return;
    const auto& pack = vehicleAssetPacks_[static_cast<std::size_t>(activeVisualPackIndex_)];
    auto load = [this](const std::wstring& key, const std::filesystem::path& path) {
        if (path.empty()) return;
        auto bitmap = LoadBitmap(path);
        if (bitmap) assets_[key] = std::move(bitmap);
    };
    load(L"user_hero", pack.heroPath);
    load(L"user_dashboard", pack.dashboardPath);
    load(L"user_gauge_rpm", pack.rpmGaugePath);
    load(L"user_gauge_speed", pack.speedGaugePath);
    load(L"user_engine", pack.enginePath);
}

void FairladyApp::ActivateVehicleAssetPack(int index) {
    if (index < 0 || index >= static_cast<int>(vehicleAssetPacks_.size())) return;
    activeVisualPackIndex_ = index;
    selectedVehiclePackIndex_ = index;
    const auto& pack = vehicleAssetPacks_[static_cast<std::size_t>(index)];
    VehiclePreset base = VehiclePreset::Z31July;
    if (pack.basePreset.find(L"6BT") != std::wstring::npos) base = VehiclePreset::ChevyK10_6BT59;
    else if (pack.basePreset.find(L"6.2") != std::wstring::npos || pack.basePreset.find(L"62IDI") != std::wstring::npos) base = VehiclePreset::ChevyK10_62IDI;
    else if (pack.basePreset.find(L"K10") != std::wstring::npos) base = VehiclePreset::ChevyK10_1978;
    for (const auto& r:bank) if (pack.basePreset==r.key) base=r.preset;
    ApplyPreset(base);
    LoadActiveVisualPack();
    userLibrary_.SaveLastVisualPack(pack.id);
    referenceToast_ = L"User vehicle asset pack activated. Mechanical baseline: " + pack.basePreset;
    referenceToastSeconds_ = 5.0f;
}

void FairladyApp::HandleDroppedFiles(HDROP drop) {
    const UINT count = DragQueryFileW(drop, 0xFFFFFFFFu, nullptr, 0);
    std::vector<std::filesystem::path> files;
    for (UINT i = 0; i < count; ++i) {
        const UINT length = DragQueryFileW(drop, i, nullptr, 0);
        std::wstring path(length + 1u, L'\0');
        DragQueryFileW(drop, i, path.data(), length + 1u);
        path.resize(length);
        files.emplace_back(path);
    }
    DragFinish(drop);
    if(files.size()==1 && files[0].extension()==L".flrig"){
        studio::Spec spec;
        if(studio::Load(files.front(),spec,studioNote_)){
            OpenStudio(spec.diesel);rig_.rig=spec;
            audio_.PublishStudio(rig_,true);
            studioNote_=L"Fiche importée en A  ·  B garde la référence";
        }else if(activeView_!=AppView::Studio){referenceToast_=studioNote_;referenceToastSeconds_=4;}
        return;
    }
    if(activeView_==AppView::Studio){studioNote_=L"Déposer une seule fiche .flrig";return;}
    VehicleAssetPack created{};
    if (userLibrary_.ImportVehicleAssets(files,
        Entry(activePreset_).key, created)) {
        RefreshVehicleAssetPacks();
        for (std::size_t i = 0; i < vehicleAssetPacks_.size(); ++i) {
            if (vehicleAssetPacks_[i].id == created.id) {
                selectedVehiclePackIndex_ = static_cast<int>(i);
                ActivateVehicleAssetPack(static_cast<int>(i));
                break;
            }
        }
        activeView_ = AppView::Vehicles;
        referenceToast_ = L"Asset pack imported and classified. Calibrate gauge pivot/min/max before production use.";
    } else {
        referenceToast_ = L"Asset import failed. Use readable PNG or JPG files.";
    }
    referenceToastSeconds_ = 6.0f;
}

void FairladyApp::OpenVehicleAssetsFolder() {
    const auto folder = userLibrary_.VehiclesRoot();
    ShellExecuteW(hwnd_, L"open", folder.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
}

void FairladyApp::SaveActiveGaugeCalibration() {
    if (activeVisualPackIndex_ < 0 || activeVisualPackIndex_ >= static_cast<int>(vehicleAssetPacks_.size())) return;
    if (userLibrary_.SaveVehicleManifest(vehicleAssetPacks_[static_cast<std::size_t>(activeVisualPackIndex_)])) {
        referenceToast_ = L"Gauge calibration saved in the persistent vehicle manifest.";
    } else {
        referenceToast_ = L"Gauge calibration could not be saved.";
    }
    gaugeCalibrationTarget_ = 0;
    referenceToastSeconds_ = 5.0f;
}

GaugeCalibration FairladyApp::ActiveGaugeCalibration(GaugeKind kind) const {
    if (activeVisualPackIndex_ >= 0 && activeVisualPackIndex_ < static_cast<int>(vehicleAssetPacks_.size())) {
        const auto& pack = vehicleAssetPacks_[static_cast<std::size_t>(activeVisualPackIndex_)];
        if (kind == GaugeKind::Rpm && !pack.rpmGaugePath.empty()) return pack.rpmGauge;
        if (kind == GaugeKind::Speed && !pack.speedGaugePath.empty()) return pack.speedGauge;
    }
    const bool k10 = IsK10Preset();
    switch (kind) {
        case GaugeKind::Rpm: return k10 ? GaugeCalibration{0.0f, 5000.0f, 210.0f, -30.0f, 0.5f, 0.5f, 0.39f}
                                        : GaugeCalibration{0.0f, 8000.0f, 190.0f, -10.0f, 0.492f, 0.493f, 0.421f};
        case GaugeKind::Speed: return k10 ? GaugeCalibration{0.0f, 160.0f, 210.0f, -30.0f, 0.5f, 0.5f, 0.39f}
                                          : GaugeCalibration{0.0f, 320.0f, 190.0f, -10.0f, 0.492f, 0.493f, 0.421f};
        case GaugeKind::ConverterSlip: return k10 ? GaugeCalibration{0.0f, 100.0f, 210.0f, -30.0f, 0.5f, 0.5f, 0.39f}
                                                  : GaugeCalibration{0.0f, 100.0f, 207.0f, -24.0f, 0.493f, 0.529f, 0.416f};
        case GaugeKind::Boost: return GaugeCalibration{-1.0f, 2.0f, 180.0f, -43.0f, 0.492f, 0.526f, 0.414f};
    }
    return {};
}

bool FairladyApp::LoadAssets() {
    assets_.clear();
    const auto base = ExecutableDirectory() / L"assets";
    const std::array<std::wstring, 22> files{
        L"driver.png", L"engine.png", L"engine_v8.png", L"torque_converter.png", L"transmission.png",
        L"transfer_case.png", L"propshaft.png", L"rear_diff.png", L"wheel.png", L"gauge_rpm.png",
        L"gauge_speed.png", L"gauge_tc_slip.png", L"gauge_boost.png",
        L"gauge_k10_rpm.png", L"gauge_k10_speed.png", L"gauge_k10_slip.png",
        L"vehicle_rear_waterfront.png", L"vehicle_rear_brick.png",
        L"vehicle_k10_waterfront.png", L"vehicle_k10_brick.png",
        L"source_mechanical_asset_sheet.png", L"source_instrument_asset_sheet.png"};
    for (const auto& file : files) {
        auto bmp = LoadBitmap(base / file);
        if (bmp) assets_.emplace(file, std::move(bmp));
    }
    return !assets_.empty();
}

Microsoft::WRL::ComPtr<ID2D1Bitmap> FairladyApp::LoadBitmap(const std::filesystem::path& path) {
    Microsoft::WRL::ComPtr<IWICBitmapDecoder> decoder;
    Microsoft::WRL::ComPtr<IWICBitmapFrameDecode> frame;
    Microsoft::WRL::ComPtr<IWICFormatConverter> converter;
    Microsoft::WRL::ComPtr<ID2D1Bitmap> bitmap;
    if (FAILED(wicFactory_->CreateDecoderFromFilename(path.c_str(), nullptr, GENERIC_READ,
                                                       WICDecodeMetadataCacheOnLoad, decoder.GetAddressOf()))) return bitmap;
    if (FAILED(decoder->GetFrame(0, frame.GetAddressOf()))) return bitmap;
    if (FAILED(wicFactory_->CreateFormatConverter(converter.GetAddressOf()))) return bitmap;
    if (FAILED(converter->Initialize(frame.Get(), GUID_WICPixelFormat32bppPBGRA,
                                     WICBitmapDitherTypeNone, nullptr, 0.0,
                                     WICBitmapPaletteTypeMedianCut))) return bitmap;
    if (FAILED(renderTarget_->CreateBitmapFromWicBitmap(converter.Get(), nullptr, bitmap.GetAddressOf()))) return {};
    return bitmap;
}

ID2D1Bitmap* FairladyApp::Asset(const std::wstring& name) const {
    const auto it = assets_.find(name);
    return it == assets_.end() ? nullptr : it->second.Get();
}

std::filesystem::path FairladyApp::ExecutableDirectory() const {
    std::wstring buffer(32768, L'\0');
    const DWORD len = GetModuleFileNameW(nullptr, buffer.data(), static_cast<DWORD>(buffer.size()));
    buffer.resize(len);
    return std::filesystem::path(buffer).parent_path();
}

std::wstring FairladyApp::ModuleName(ModuleType type) {
    switch (type) {
        case ModuleType::Driver: return L"DRIVER DEMAND";
        case ModuleType::Engine: return L"ENGINE";
        case ModuleType::TorqueConverter: return L"TORQUE CONVERTER";
        case ModuleType::Transmission: return L"AUTO TRANSMISSION";
        case ModuleType::TransferCase: return L"TRANSFER CASE";
        case ModuleType::PropShaft: return L"PROPSHAFT";
        case ModuleType::RearDifferential: return L"REAR DIFF";
        case ModuleType::WheelLeft: return L"WHEEL RL";
        case ModuleType::WheelRight: return L"WHEEL RR";
        default: return L"MODULE";
    }
}

std::wstring FairladyApp::ModuleAssetName(ModuleType type) {
    switch (type) {
        case ModuleType::Driver: return L"driver.png";
        case ModuleType::Engine: return L"engine.png";
        case ModuleType::TorqueConverter: return L"torque_converter.png";
        case ModuleType::Transmission: return L"transmission.png";
        case ModuleType::TransferCase: return L"transfer_case.png";
        case ModuleType::PropShaft: return L"propshaft.png";
        case ModuleType::RearDifferential: return L"rear_diff.png";
        case ModuleType::WheelLeft:
        case ModuleType::WheelRight: return L"wheel.png";
        default: return L"";
    }
}

LRESULT FairladyApp::HandleMessage(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam) {
    switch (message) {
        case WM_SIZE:
            if (wParam != SIZE_MINIMIZED) Resize(LOWORD(lParam), HIWORD(lParam));
            return 0;
        case WM_CAPTURECHANGED:
            studioDrag_=-1;
            labDrag_ = -1;
            return 0;
        case WM_LBUTTONDOWN:
            SetFocus(hwnd);
            UpdateMouseLogical();
            OnLeftButtonDown(mouseLogicalX_, mouseLogicalY_);
            return 0;
        case WM_LBUTTONUP:
            UpdateMouseLogical();
            OnLeftButtonUp(mouseLogicalX_, mouseLogicalY_);
            return 0;
        case WM_MOUSEMOVE:
            UpdateMouseLogical();
            return 0;
        case WM_MOUSEWHEEL:
            OnMouseWheel(GET_WHEEL_DELTA_WPARAM(wParam));
            return 0;
        case WM_DROPFILES:
            HandleDroppedFiles(reinterpret_cast<HDROP>(wParam));
            return 0;
        case WM_KEYDOWN:
            if (wParam == VK_F11) { ToggleFullscreen(); return 0; }
            if (wParam == VK_ESCAPE && fullscreen_) { LeaveFullscreen(); return 0; }
            if(activeView_==AppView::Studio){
                if(wParam==VK_F2||wParam==VK_F4||wParam==VK_F5)studioDrag_=-1;
                if(wParam==VK_F6||wParam==VK_ESCAPE)LeaveStudio();
                else if(wParam==VK_F5)studioPage_=7;
                else if(wParam==VK_F4)studioPage_=6;
                else if(wParam==VK_F2)studioPage_=0;
                else if(wParam==VK_SPACE)studioGas_=studioBrake_=0;
                else if(wParam=='M')audio_.ToggleMute();
                return 0;
            }
            if(wParam==VK_F10){OpenStudio(true);return 0;}
            if (wParam == VK_F1) { activeView_ = AppView::Drive; return 0; }
            if (wParam == VK_F2) { activeView_ = AppView::Workbench; return 0; }
            if (wParam == VK_F3) { activeView_ = AppView::WaveLab; return 0; }
            if (wParam == VK_F4) { activeView_ = AppView::RoadDyno; return 0; }
            if (wParam == VK_F5) { activeView_ = AppView::Mixer; return 0; }
            if (wParam == VK_F6) { activeView_ = AppView::Bank; return 0; }
            if (wParam == VK_F8) { activeView_ = AppView::Vehicles; return 0; }
            if(wParam==VK_F9 && Devil(activePreset_)){activeView_=AppView::DevilLab;return 0;}
            if (wParam == VK_SPACE) { reprise_=-1;pedal_ = 0; return 0; }
            if (activeView_ == AppView::Bank) {
                if (wParam == VK_RETURN) {
                    if(selection_==int(std::size(cards)))OpenStudio(true);
                    else Choose(cards[selection_]);
                    return 0;
                }
                if (wParam == VK_LEFT || wParam == VK_RIGHT || wParam == VK_UP || wParam == VK_DOWN) {
                    const int delta = wParam == VK_LEFT ? -1 : wParam == VK_RIGHT ? 1 : wParam == VK_UP ? -4 : 4;
                    selection_ = std::clamp(selection_+delta,0,int(std::size(cards)));
                    return 0;
                }
            }
            if (wParam == VK_F7) { activeView_ = AppView::System; return 0; }
            if (wParam == 'M') { audio_.ToggleMute(); return 0; }
            if (wParam == VK_DELETE && activeView_ == AppView::Workbench) { RemoveSelectedModule(); return 0; }
            if (wParam == VK_RETURN && simulation_.CanStart()) { simulation_.StartEngine(); return 0; }
            return 0;
        case WM_SYSKEYDOWN:
            if(wParam==VK_F10){if(activeView_!=AppView::Studio)OpenStudio(true);return 0;}
            if (wParam == VK_RETURN && (lParam & (1 << 29))) { ToggleFullscreen(); return 0; }
            break;
        case WM_CLOSE:
            DestroyWindow(hwnd);
            return 0;
        case WM_DESTROY:
            running_ = false;
            PostQuitMessage(0);
            return 0;
        default:
            break;
    }
    return DefWindowProcW(hwnd, message, wParam, lParam);
}

} // namespace fairlady
