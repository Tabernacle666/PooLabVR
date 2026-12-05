#pragma once
#include "InputSystem.h"
#include <filesystem>
namespace OASIS {
struct VrInputActions {
    ActionSetId navigationSet{},interactionSet{},trackingSet{};
    ActionId move{},turn{},recenter{},heightUp{},heightDown{},gravity{},noclip{};
    ActionId grab{},primary{},secondary{},touch{},physical{},proximity{},capture{},quit{},feedback{},handPose{},aimPose{};
};
const VrInputActions& StandardVrActions() noexcept;
void DeclareStandardVrInputActions(InputSystem&);
struct LocomotionSettings {
    enum class Reference {Head,LeftHand,RightHand,World};
    Reference reference{Reference::Head};
    float speed{1.35f},yawSpeed{1.35f},heightSpeed{.55f},heightMin{-1.25f},heightMax{1.25f};
};
class OrbitTool;
class StandardVrInput {
    LocomotionSettings locomotion_;
    OrbitTool* orbit_{};
    bool anchored_{},anchorPending_{true},focused_{},freeFlight_{};
    unsigned posture_{};
    float heightOffset_{};
    XMFLOAT3 lastHead_{0.f,1.72f,0.f};
    int64_t previousTime_{},menuTime_{};
    uint64_t revision_{};
public:
    bool LoadConfiguration(const std::wstring&,const std::filesystem::path& user={});
    void SetOrbitTool(OrbitTool* orbit) noexcept {orbit_=orbit;}
    TrackingMapping Mapping();
    bool Frame(FrameInput&,const Pose*,bool,XMFLOAT4X4&);
    void Event(TrackingEvent);
};
}
