#pragma once
#include "InputSystem.h"
#include "TreeClimbing.h"
#include "OasisCampus.h"
#include "ScenePresence.h"
#include <filesystem>
namespace OASIS {
class VulkanBike;
class VulkanShuttle;
struct VrInputActions {
    ActionSetId navigationSet{},interactionSet{},trackingSet{};
    ActionId move{},turn{},recenter{},heightUp{},heightDown{},gravity{},noclip{};
    ActionId shuttle{},shuttleBrake{},shuttleCalibrate{},shuttleMixReset{},shuttleOptions{},shuttleOptionsPage{},shuttleSystems{};
    ActionId quit{},handPose{},run{},capture{},grab{},toolPage{},toolChange{},vehicleClutch{},vehicleBrake{},vehicleRearBrake{},vehicleExit{};
};
const VrInputActions& StandardVrActions() noexcept;
void DeclareStandardVrInputActions(InputSystem&);
struct LocomotionSettings {
    enum class Reference {Head,LeftHand,RightHand,World};
    Reference reference{Reference::Head};
    float speed{1.35f},runSpeed{4.5f},yawSpeed{1.35f},heightSpeed{.55f},heightMin{-1.25f},heightMax{1.25f};
};
class StandardVrInput {
    LocomotionSettings locomotion_;
    TreeClimbing climbing_;
    PresenceMenu presence_;
    bool anchored_{},anchorPending_{true},focused_{},freeFlight_{};
    unsigned posture_{};
    float heightOffset_{};
    XMFLOAT3 lastHead_{Campus::SpawnHead};
    int64_t previousTime_{},menuTime_{};
    uint64_t revision_{};
    unsigned hapticGrips_{};
    std::array<VulkanBike*,2> vehicles_{};
    VulkanShuttle* shuttle_{};
public:
    explicit StandardVrInput(const Forest::CanopyLibrary& canopy):climbing_(canopy){}
    bool LoadConfiguration(const std::wstring&,const std::filesystem::path& user={});
    TrackingMapping Mapping();
    bool Frame(FrameInput&,const Pose*,bool,XMFLOAT4X4&);
    void Event(TrackingEvent);
    void ApplyGloves(std::array<std::optional<Pose>,InputSourceCount>& gloves)const{climbing_.ApplyGloves(gloves);}
    void SetWorldSettings(const WorldSettings& settings){presence_.SetSettings(settings);climbing_.SetCurvature(settings.presence.Has(SceneSet::Curvature));}
    void SetShuttle(VulkanShuttle& shuttle){shuttle_=&shuttle;}
    void SetVehicles(VulkanBike& bike,VulkanBike& bigRed){vehicles_={&bike,&bigRed};}
    unsigned HapticGrips()const{return hapticGrips_;}
    const PresenceMenu& Tool()const{return presence_;}
};
}
