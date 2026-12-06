#pragma once
#include "InputSystem.h"
#include "TreeClimbing.h"
#include "ScenePresence.h"
#include <filesystem>
namespace OASIS {
struct VrInputActions {
    ActionSetId navigationSet{},interactionSet{},trackingSet{};
    ActionId move{},turn{},recenter{},heightUp{},heightDown{},gravity{},noclip{};
    ActionId quit{},handPose{},run{},capture{},grab{},toolPage{},toolChange{},aimPose{},basaltEquip{};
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
    PresenceMenu tool_;
    bool anchored_{},anchorPending_{true},focused_{},freeFlight_{};
    unsigned posture_{};
    float heightOffset_{};
    XMFLOAT3 lastHead_{0.f,1.72f,0.f};
    int64_t previousTime_{},menuTime_{};
    uint64_t revision_{};
public:
    explicit StandardVrInput(const Forest::CanopyLibrary& canopy):climbing_(canopy){}
    bool LoadConfiguration(const std::wstring&,const std::filesystem::path& user={});
    TrackingMapping Mapping();
    void SetSectionedTree(uint64_t id){climbing_.SetSectionedTree(id);}
    bool Climbing()const{return climbing_.Active();}
    const PresenceMenu& Tool()const{return tool_;}
    bool Frame(FrameInput&,const Pose*,bool,XMFLOAT4X4&);
    void Event(TrackingEvent);
    void ApplyGloves(std::array<std::optional<Pose>,InputSourceCount>& gloves)const{climbing_.ApplyGloves(gloves);}
};
}
