#pragma once

#include <filesystem>
#include <optional>
#include "SolarPassage.h"
#include "VehicleInteraction.h"
#include "ShuttleWake.h"
#include "FeedbackProfiles.h"
#include "shuttle/ProfilNavette.h"

namespace OASIS {
struct VrInputActions;
class MaterialProfiles;

class ShuttlePilot {
public:
    static constexpr uint32_t PropulsorCount=uint32_t(Vaisseaux::Lunaire::Mounts.size());
    enum class Setting : uint32_t {
        LeftAngle,RightAngle,DeadZone,Color,Calibrate,ReactorLimit,FanRpm,FanRise,Seat,FlameVisual,NightTrim,NightHeadlights,AirImpurity,Count
    };

    enum class Mixer : uint32_t {JetMin,JetMax,FanMin,FanMax,DustImpact,Ignition,DustDensity,Exterior,Count};
    void LoadSettings(const std::filesystem::path&);
    bool SaveSettings();
    void ReadOptions(const FrameInput&,const VrInputActions&);
    const FeedbackProfiles& Profiles() const noexcept {return profiles_;}
    void SetMaterialProfiles(MaterialProfiles& profiles) {materialProfiles_=&profiles;}
    bool MenuChanged() const noexcept {return menuChanged_;}
    float Mix(Mixer channel) const noexcept {return float(mix_[uint32_t(channel)])*.01f;}
    void SetCanopy(std::span<const ShuttleWake::Triangle> canopy);
    const ShuttleWake& Wake() const noexcept {return wake_;}
    bool AvionicsOn() const noexcept {return avionics_;}
    float FlameVisual() const noexcept {return .1f*flameVisual_;}
    float NightTrim() const noexcept {return .01f*nightTrim_;}
    float NightHeadlights() const noexcept {return .01f*nightHeadlights_;}
    float AirImpurity() const noexcept {return .01f*airImpurity_;}
    float BeamSoftness() const noexcept {return .01f*beamSoftness_;}
    float BeamScatterGain() const noexcept {return .01f*beamScatterGain_;}
    int BeamSamples() const noexcept {return beamSamples_;}
    uint32_t Craft() const noexcept {return uint32_t(craft_);}
    bool Sneaking() const noexcept {return unifiedMode_&&lightMode_==LightMode::Sneaking&&!LightbeamActive();}
    bool HighBeam() const noexcept {return unifiedMode_&&lightMode_==LightMode::High;}
    bool DashLightingEnabled() const noexcept {return AvionicsOn()&&!Sneaking();}
    bool LightbeamActive() const noexcept {return Active()&&AvionicsOn()&&optionPage_==OptionPage::Lightbeam;}
    bool LightbeamVision() const noexcept {return Active()&&AvionicsOn()&&(LightbeamActive()||Sneaking());}
    bool LightbeamOptics() const noexcept {return false;}
    bool TravelScreen() const noexcept {return Active()&&AvionicsOn()&&!Sneaking()&&optionPage_==OptionPage::Travel;}
    float HighBeamRange() const noexcept {return float(highBeamRange_);}
    float HighBeamIntensity() const noexcept {return float(highBeamIntensity_);}
    float HighBeamElevation() const noexcept {return float(highBeamElevation_);}
    float CruiseVolume() const noexcept {return .01f*cruiseVolume_;}
    const ShuttleWake::Impact& CondensationImpact() const noexcept {return condensationImpact_;}
    std::span<const ShuttleWake::Impact> CondensationImpacts()const noexcept{return {condensationImpacts_.data(),condensationImpactCount_};}
    float RainPhase()const noexcept{return rainPhase_;}
    void SetFlightWeather(const Planet& body,float intensity,float rain,double clock)noexcept{
        flightWeather_=true;flightBody_=body;weatherIntensity_=intensity;groundRain_=rain;weatherClock_=clock;
    }
    uint32_t CondensationSerial() const noexcept {return condensationSerial_;}
    void WriteCondensation(FrameInput&) const;
    XMFLOAT3 BeamTarget() const noexcept {return beamTarget_;}
    bool BeamWorldLocked() const noexcept {return beamValid_&&beamMoved_;}
    float BeamFocus() const noexcept {return beamFocus_;}
    float BeamWidth() const noexcept {return beamWidth_;}
    float RoadWidth() const noexcept {return roadWidth_;}
    float RoadIntensity() const noexcept {return roadIntensity_;}
    float RoadElevation() const noexcept {return roadElevation_;}
    float Speed() const noexcept {return Length(velocity_);}
    XMFLOAT3 WorldVelocity()const noexcept{return velocity_;}
    float Pitch() const noexcept {return pitchDegrees_;}
    unsigned CruiseState() const noexcept {return cruiseBoost_?2u:cruiseLevel_?1u:0u;}
    float Roll() const noexcept {return rollDegrees_;}
    int ToolValue(unsigned index) const;
    int ToolFactory(unsigned index) const;
    void ToolEdit(unsigned index,int steps,bool reset);
    const char* ToolName(unsigned index) const;
    void ToolOverwriteFactory(){OverwriteFactory();}
    unsigned BeamState() const noexcept {return beamAssist_?2u:beamNeutral_?1u:0u;}
    unsigned BeamField() const noexcept {return unsigned(optionField_);}

    void ReadInput(const FrameInput&,const Pose*,const VrInputActions&,bool nearSeat=false);
    void SetUnifiedInteraction(bool enabled) noexcept {unifiedMode_=enabled;}
    bool UnifiedInteraction() const noexcept {return unifiedMode_;}
    bool SeatReached() const noexcept {return !unifiedMode_||interaction_.Seated();}
    float SeatTravel() const noexcept {return unifiedMode_?interaction_.Travel():1.f;}
    bool NearSeat(WorldPoint head,double time) const noexcept;
    XMMATRIX ParkedRoot(double time) const noexcept;
    XMMATRIX SeatTracking(double time,WorldPoint& origin) const noexcept;
    void ExitTo(SolarPassage&)const noexcept;
    void EnableNightTestLighting() noexcept {lightMode_=LightMode::Low;if(nightHeadlights_==0)nightHeadlights_=100;if(nightTrim_==0)nightTrim_=35;}
    // Vehicle electrical state is independent of the sky clock.
    bool LightingEnabled() const noexcept {
        return LightbeamActive()||(unifiedMode_?(lightMode_==LightMode::Low||lightMode_==LightMode::High):AvionicsOn());
    }
    VrTravel Advance(double seconds,SolarPassage& passage,const Pose& previousHead);
    void Crossed(std::span<const MembraneCrossing>);
    void Reanchor(const Pose& previous,const Pose& head);
    bool ApplyCockpitCalibration(SolarPassage&,const Pose& previous,const Pose& current);
    void Publish(FXMMATRIX trackingToWorld,const FrameInput&);
    void ReleaseForRespawn(){if(occupied_){if(SeatReached())parkedRoot_=modelToWorld_;Leave();}interaction_.ResetSeat();}
    bool Active() const noexcept {return occupied_;}
    bool Ready() const noexcept {return power_==Power::Running;}
    bool ConsumeIgnition() noexcept;
    uint32_t ConsumeRotorReversals() noexcept;
    void SetParkingPosition(XMFLOAT3 position) noexcept { parkingOverride_=position; }
    XMFLOAT4X4 SavedRoot()const noexcept;
    static bool ValidParking(const XMFLOAT4X4&) noexcept;
    WorldPoint RootLow()const noexcept{return rootLow_;}
    void RestoreParking(const XMFLOAT4X4& root,WorldPoint low) noexcept {
        parkedRoot_=root;modelToWorld_=root;rootLow_=low;
    }
    XMFLOAT3 ParkingPosition() const noexcept;
    Pose ParkingPose(double time) const noexcept;
    float DustTravel() const noexcept {return dustTravel_;}
    XMFLOAT3 LocalVelocity() const noexcept {return localVelocity_;}
    XMMATRIX ModelToWorld() const noexcept;
    bool HasValidWorldPose() const noexcept;
    XMFLOAT3 HandleAngles(uint32_t hand) const noexcept;
    uint32_t DisplayData(uint32_t page) const noexcept;
    float Brake(uint32_t side) const noexcept {return brake_[side];}
    const auto& Loads() const noexcept {return loads_;}
    const auto& Map() const noexcept {return map_;}
    void LogSample(uint64_t frame) const noexcept;

private:
    enum class Power { Off,Aligning,Running };

    std::optional<XMFLOAT3> parkingOverride_;
    std::optional<XMFLOAT4X4> parkedRoot_;
    WorldPoint rootLow_{};
    VehicleInteraction interaction_;
    enum class LightMode : unsigned {Sneaking,Off,Low,High};
    bool unifiedMode_{},freeAttitude_{};
    LightMode lightMode_{LightMode::Low}; // short B cycles; long B still exits
    void ReadUnified(const FrameInput&,const Pose*,const VrInputActions&,bool nearSeat);
    bool occupied_{},exitArmed_{},ignition_{},hasAlignedSince_{},requireUpright_{true};
    Power power_{Power::Off};
    bool avionics_{},mixStickLatched_{},menuChanged_{};
    enum class OptionPage : uint32_t {Lightbeam=5,Optics=6,Travel=7};
    float beamFocus_{15.f},beamWidth_{5.f},roadWidth_{40.f},roadIntensity_{50.f},roadElevation_{0.f};
    bool cruiseLevel_{},cruiseBoost_{};
    double cruiseStableSeconds_{};
    float rollDegrees_{};
    XMFLOAT3 beamTarget_{};
    bool beamValid_{},beamAssist_{},beamMoved_{};
    int64_t beamNeutral_{},beamTime_{};
    void InitBeam();
    void CancelBeam() noexcept;
    void ReadBeam(const FrameInput&,const VrInputActions&);
    void AllocateBeam(Vaisseaux::FlightDemand&,FXMMATRIX,XMFLOAT3,XMFLOAT3,double) const;
    OptionPage optionPage_{OptionPage::Travel};
    int optionField_{};
    uint32_t optionCue_{},materialSlot_{};
    MaterialProfiles* materialProfiles_{};
    double factoryConfirmUntil_{},factoryDoneUntil_{};
    bool factoryBlink_{};
    FeedbackProfiles profiles_;
    Mixer mixer_{Mixer::JetMax};
    static constexpr std::array<int,uint32_t(Mixer::Count)> DefaultMix{10,72,8,60,65,72,65,30};
    std::array<int,uint32_t(Mixer::Count)> mix_=DefaultMix;
    ShuttleWake wake_;
    std::span<const ShuttleWake::Triangle> canopy_;
    std::vector<float> canopyArea_;
    struct GlassDrop {XMFLOAT3 point{},tail{},normal{},origin{};float age{},life{},radius{};};
    std::array<GlassDrop,24> condensation_{};
    ShuttleWake::Impact condensationImpact_{};
    std::array<ShuttleWake::Impact,24> condensationImpacts_{};
    unsigned condensationImpactCount_{};
    bool flightWeather_{};
    Planet flightBody_{};
    float weatherIntensity_{},groundRain_{},rainPhase_{};
    double weatherClock_{};
    uint32_t condensationSerial_{},condensationSeed_{0x31bf931du};
    double condensationTime_{-1.};
    float condensationHazard_{},condensationNext_{1.f};
    float CondensationRandom() noexcept;
    void StepCondensation(const FrameInput&,FXMMATRIX);
    void ClearCondensation() noexcept;
    int64_t alignedSince_{},exitHeldSince_{},lastSample_{};
    XMFLOAT4X4 modelToTracking_{},modelToWorld_{};
    std::array<Pose,2> neutral_{};
    std::array<bool,2> neutralPending_{};
    bool cockpitCalibrationPending_{};
    std::array<int,2> offset_{};
    int deadZone_{10};
    int reactorLimit_{100},fanRpmSteps_{77},fanRiseTenths_{8},seat_{5};
    int flameVisual_{30},nightTrim_{35},nightHeadlights_{100},airImpurity_{10};
    int beamSoftness_{35},beamScatterGain_{100},beamSamples_{12};
    int highBeamRange_{180},highBeamIntensity_{80},highBeamElevation_{6},cruiseVolume_{50},condensationRate_{3};
    // Separate airframes share the original flight controls and propulsion model.
    int craft_{1};
    float seatPosition_{5.f};
    Vaisseaux::PropulsionProfile propulsion_{Vaisseaux::Lunaire::Propulsion};
    int theme_{};
    std::filesystem::path settingsPath_;
    bool settingsDirty_{};
    std::array<int,28> factorySettings_{};
    bool factoryReady_{};
    float dustTravel_{};
    std::array<int,2> rotorDirection_{};
    uint32_t rotorReversals_{};
    struct PersistentSetting {const char* key;int& value;int min,max;};
    std::array<PersistentSetting,28> PersistentSettings() noexcept;
    void ApplyPropulsionSettings();
    void OverwriteFactory();
    Setting setting_{Setting::Calibrate};
    bool stickLatched_{};
    std::array<bool,2> aligned_{};
    std::array<float,2> brake_{};
    float heldFraction_{};
    Vaisseaux::FlightDemand demand_{};
    std::array<Vaisseaux::DeviceState,PropulsorCount> devices_{};
    std::array<Vaisseaux::DeviceLoad,PropulsorCount> loads_{};
    XMFLOAT3 velocity_{};
    XMFLOAT3 localVelocity_{};
    float pitchDegrees_{};
    Vaisseaux::Vec3 angularVelocity_{};
    Vaisseaux::SolarMapCache<SolarBodyCount> map_{};
    uint32_t activeBody_{Invalid};

    void Board(const Pose&);
    void Leave();
    void ResetNeutral(bool requireUpright=true);
    void AdjustSettings(const FrameInput&,const VrInputActions&);
    bool Upright(const PoseActionState&,uint32_t hand) const;
    Vaisseaux::HandDemand HandAxes(const PoseActionState&,uint32_t hand) const;
};
}
