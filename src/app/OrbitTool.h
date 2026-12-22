#pragma once
#include "PhosphorOrbit.h"
#include "Immersion.h"
#include "OrbitShell.h"
#include "HapticLibrary.h"
#include "BigRedTuning.h"
#include "LaserSweep.h"
#include "building/BuildingPlan.h"
#include <filesystem>
#include <string>

namespace OASIS {
class Graphics;
class BuildingSession;
struct AtmosphereSettings;
struct DlssScaleControl;
struct RenderingOptions;
struct RenderingState;
struct XRFrame;

class OrbitProfile {
    std::filesystem::path path_,storagePath_;
    std::array<std::optional<float>,OrbitFeatureCount> values_{},live_{},savedLive_{};
    bool dirty_{};
    uint64_t dirtyAt_{};
    uint32_t shellColor_{};
public:
    const std::filesystem::path& LocalFile() const noexcept {return path_;}
    const std::filesystem::path& StorageFile()const noexcept{return storagePath_;}
    explicit OrbitProfile(const std::wstring& runtimeConfig);
    bool Flush();
    bool FlushIfDue();
    uint32_t ShellColor()const noexcept{return shellColor_;}
    void SetShellColor(uint32_t color)noexcept{if(color!=shellColor_){shellColor_=color;dirty_=true;}}
    std::optional<float> Get(OrbitFeature)const;
    std::optional<float> Effective(OrbitFeature)const;
    void Remember(OrbitFeature,float,bool persist=false);
    bool Set(OrbitFeature,std::optional<float>);
    void RestoreAtmosphere(AtmosphereSettings&)const;
    void RestoreRendering(Graphics&)const;
};

class ShuttlePilot;
class OrbitTool {
    OrbitProfile& profile_;
    OrbitDisplay display_;
    bool immersionAvailable_{};
    ImmersionMethod immersionActive_{ImmersionMethod::Native};
    std::array<std::optional<float>,4> immersionLive_{};
    ImmersionObservation immersionObserved_{};
    std::optional<float> ImmersionFactory(OrbitFeature)const;
    std::optional<float> ImmersionValue(OrbitFeature)const;
    void RestoreImmersion();
    OrbitPreview::Shell shell_;
    HapticLibrary haptics_;
    std::bitset<HapticActions.size()> hapticEvents_{};
    void HapticEvent(HapticAction a){hapticEvents_.set(unsigned(a));}
    unsigned hapticSegment_{},hapticNamePos_{};
    int hapticPreview_{},hapticPreviewHand_{},hapticProbe_{};
    void RefreshHaptics();
    void EditHaptics();
    VehicleLab::BigRedTuning* bigRed_{},*bike_{};
    VehicleLab::BigRedTuning bikeTorqueDraft_{VehicleLab::FactoryBike};
    uint64_t bikeTorqueDue_{};
    static bool BikeTorqueField(OrbitFeature f){return f>=OrbitFeature::BikeTorque1000&&f<=OrbitFeature::BikeTorque7950;}
    VehicleLab::BigRedTuning* VehicleSettings(OrbitFeature f)const{
        if(BikeTorqueField(f))return bike_?const_cast<VehicleLab::BigRedTuning*>(&bikeTorqueDraft_):nullptr;
        return f>=OrbitFeature::BikeIdle&&f<=OrbitFeature::BikeWheelieCg?bike_:bigRed_;
    }
    ShuttlePilot* shuttle_{};
    uint64_t shuttleFactoryUntil_{};
    VehicleLab::BigRedTelemetry bigRedTelemetry_{},bikeTelemetry_{};
    std::array<float,40> bigRedHistory_{},bikeHistory_{};
    unsigned bigRedNext_{},bigRedCount_{},bikeNext_{},bikeCount_{};
    void RefreshShell(const AtmosphereSettings&);
    std::array<XMFLOAT4,80> history_{},gpuHistory_{};
    XMFLOAT4 gpuLatest_{-1.f,-1.f,-1.f,0.f},gpuPeak_{-1.f,-1.f,-1.f,0.f};
    uint32_t cameraInstances_{},cameraTiles_{},forestTriangles_{},forestClusters_{};
    unsigned historyNext_{},historyCount_{},submittedInBin_{};
    int64_t lastSubmit_{},binStart_{};
    float peakInterval_{-1.f},peakRender_{-1.f},physicalWeather_{-1.f},windSpeed_{-1.f};
    bool historyMark_{},mg2Review_{};
    uint64_t mg2BlasBuilt_{},mg2BlasReused_{},mg2ClasBuilt_{},mg2ClasReused_{},mg2Registry_{};
    uint32_t mg2Variants_{},mg2RaySlots_{},mg2PtlasCapacity_{},mg2PtlasWrites_{},mg2RetireBacklog_{},mg2Publications_{};
    bool mg2PtlasActive_{},mg2Pending_{},mg2Failed_{};
    float mg2AgeMs_{};
    // Current, session peak and signed delta/second for four live gauges.
    std::array<uint64_t,4> reviewCurrent_{},reviewPeak_{},reviewPrevious_{};
    std::array<int64_t,4> reviewRate_{};
    int64_t reviewSampleAt_{};
    unsigned floraStatus_{};
    XMFLOAT3 playerPosition_{};
    bool playerValid_{};
    uint64_t residentCount_{},vramUsed_{},vramBudget_{};
    void OpenEditorPage();
    float factoryFog_;
    float dlssMinimum_{},dlssMaximum_{};
    bool logo_{},organicInside_{};
    std::optional<float> pendingDlss_;
    uint32_t factoryAntialiasing_{};
    bool marineTools_{},diveLamp_{};
    RightHandTool rightTool_{RightHandTool::Basalt};
    bool urbanEnabled_{},urbanNeutral_{};
    uint32_t urbanRecipe_{1};
    int urbanDirection_{};
    double urbanRepeat_{},urbanHeldSince_{};
    void RefreshUrban();

    bool soilProjectorEnabled_{};
    SoilProjectorMode projector_{SoilProjectorMode::Mud};
    enum class Direction : uint8_t { None, Up, Down, Left, Right };
    bool awaitNeutral_{},gestureArmed_{};
    Direction heldDirection_{Direction::None};
    double repeatAt_{},heldSince_{},colorReturn_{};
    void ResetDirection(bool armed=false)noexcept;
    void Navigate(Direction);
    bool pauseEnabled_{},pauseArmed_{};
    OrbitControl pauseControl_{OrbitControl::None};
    void RefreshPause(const DlssScaleControl&,const RenderingOptions&,const AtmosphereSettings&);
    int steps_{},snapDirection_{};
    BuildingSession* building_{};
    Buildings::Target shown_{};
    uint64_t shownRevision_{};
    int scope_{},operation_{},variantStep_{1},patchQuality_{2};
    uint64_t jointRevision_{};
    std::optional<Buildings::Joint> joint_;

    void UpdatePointer(const PoseActionState& aim,FXMMATRIX model);
    void Drop();
    void ReadGesture(XMFLOAT2 stick,double time);
    void Refresh(const DlssScaleControl&,const RenderingOptions&,const RenderingState&,
                 const AtmosphereSettings&);
    std::optional<float> UserValue(OrbitFeature)const;
public:
    OrbitTool(OrbitProfile& profile,bool logo,float factoryFog)
        :profile_(profile),factoryFog_(factoryFog),logo_(logo){}
    void SetMg2Review(){mg2Review_=true;shell_.SetTerritoryReview();shell_.Enter();shell_.Move(3);shell_.Enter();}
    void LoadHaptics(const std::filesystem::path& folder){haptics_.Load(folder/"haptic_library.ini");shell_.SetHapticCounts(haptics_.PresetCount()+1,unsigned(HapticActions.size()));}
    HapticLibrary& Haptics(){return haptics_;}
    auto TakeHapticEvents(){auto result=hapticEvents_;hapticEvents_.reset();return result;}
    void RefreshHapticCounts(){shell_.SetHapticCounts(haptics_.PresetCount()+1,unsigned(HapticActions.size()));}
    int ConsumeHapticProbe(){const int n=hapticProbe_;hapticProbe_=0;return n;}
    int ConsumeHapticPreview(int& hand){hand=hapticPreviewHand_;const int p=hapticPreview_;hapticPreview_=0;return p;}
    void BindBigRed(VehicleLab::BigRedTuning& settings){bigRed_=&settings;}
    void BindBike(VehicleLab::BigRedTuning& settings){bike_=&settings;bikeTorqueDraft_=settings;bikeTorqueDue_=0;}
    void BindShuttle(ShuttlePilot& pilot){shuttle_=&pilot;}
    void SetBigRedTelemetry(VehicleLab::BigRedTelemetry state){bigRedTelemetry_=state;}
    void SetBikeTelemetry(VehicleLab::BigRedTelemetry state){bikeTelemetry_=state;}
    void SetFloraStatus(unsigned state,bool applied){floraStatus_=state;if(applied)historyMark_=true;}
    void Restore(Graphics&,AtmosphereSettings&,bool restoreSettings=true);
    void EnableImmersion(bool enabled){immersionAvailable_=enabled;}
    ImmersionConfig Immersion()const noexcept;
    void ObserveImmersion(const ImmersionObservation& value){if(value.valid)immersionObserved_=value;}
    bool ReadInput(const FrameInput&);
    void EnablePauseMenu(bool value){pauseEnabled_=value;shell_.SetPauseAvailable(value&&!organicInside_);}
    bool PauseOpen()const noexcept{return shell_.Advanced();}
    void ReadPauseInput(const FrameInput&);
    void SetBuilding(BuildingSession*);
    void ClearBuildingContext();
    void SetOrganicContext(bool inside);
    void BuildingContext(const FrameInput&);
    bool PlasterPage()const{return display_.plasterPage;}
    void Suspend(){Drop();display_.hover=OrbitControl::None;display_.pointer.reset();}
    bool Apply(Graphics&,AtmosphereSettings&);
    void RecordFrame(Graphics&,const XRFrame&,float renderCpuMs,uint64_t residentCount);
    void MarineHandsFree(){rightTool_=RightHandTool::Empty;diveLamp_=false;projector_=SoilProjectorMode::Mud;}
    void SetMarineTools(bool active){
        if(marineTools_&&!active)diveLamp_=false;
        marineTools_=active;
    }
    bool DiveLamp()const{return diveLamp_;}
    void CycleRightHand();
    bool SoilProjectorSnow()const{return projector_==SoilProjectorMode::Snow;}
    void EnableUrbanTool(bool enable);
    uint32_t UrbanRecipe()const{return urbanRecipe_;}
    void EnableSoilProjector(){soilProjectorEnabled_=true;projector_=SoilProjectorMode::Mud;if(!urbanEnabled_)rightTool_=RightHandTool::Scoria;}
    SoilProjectorMode ProjectorMode()const{return projector_;}
    RightHandTool EquippedTool()const{return rightTool_;}
    const OrbitDisplay& Display()const{return display_;}
};
}
