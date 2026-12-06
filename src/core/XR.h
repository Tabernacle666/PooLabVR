#pragma once
#include "Core.h"
#include "InputSystem.h"
#include "PhosphorOrbit.h"
#define XR_USE_PLATFORM_WIN32
#define XR_USE_GRAPHICS_API_VULKAN
#include <vulkan/vulkan.h>
#include <openxr/openxr.h>
#include <unknwn.h> // Win32 COM types required by OpenXR platform declarations.
#include <openxr/openxr_platform.h>
#include <optional>
#include <string>
#include <vector>

namespace OASIS {
inline constexpr uint32_t MaxViews=2,HandCount=InputSourceCount;
inline constexpr float RequestedHeadsetHz=72.f;
inline void Vk(VkResult r,const char* what){
    if(r!=VK_SUCCESS){char b[512];std::snprintf(b,sizeof(b),"%s (VkResult %d)",what,int(r));Fail(b);}
}
struct XRFrame {
    std::array<std::optional<Pose>,HandCount> glovePoses{};
    std::optional<Pose> basaltPose;
    std::optional<XMFLOAT3> basaltPalm;
    bool basaltFiring{};
    bool begun{},render{},ready{},tracked{},submitted{},headValid{};
    uint32_t color{},depth{},viewCount{};
    XrTime displayTime{};XrDuration displayPeriod{13888889};
    std::array<XMFLOAT4X4,MaxViews> vp{};
    std::array<XMFLOAT4,MaxViews> eyePixels{};
    FrameInput input;
};
struct XRIdentity {const char* application{"OASIS"};const char* engine{"OASIS"};uint32_t version{1};};
class XR {
    struct SuggestedProfile {std::string path;std::array<std::vector<PhysicalControlId>,HandCount> available;};
    XRIdentity identity_;InputSystem* inputSystem_{};TrackingMapping mapping_;
    XrInstance instance_{};XrSystemId system_{};XrSession session_{};XrSpace space_{},viewSpace_{};
    XrActionSet physicalActionsSet_{};
    std::array<XrAction,MaxPhysicalControls> physicalActions_{};
    std::array<XrPath,HandCount> hands_{};
    std::array<std::array<XrSpace,HandCount>,MaxPhysicalControls> poseSpaces_{};
    std::vector<SuggestedProfile> suggestedProfiles_;
    XrSwapchain color_{},depth_{};
    std::vector<XrSwapchainImageVulkan2KHR> colors_,depths_;
    VkInstance vkInstance_{};VkPhysicalDevice physical_{};VkDevice device_{};VkQueue queue_{},sparseQueue_{};uint32_t queueFamily_{},sparseQueueFamily_{};
    VkFormat format_{VK_FORMAT_UNDEFINED},depthFormat_{VK_FORMAT_UNDEFINED};
    XrViewConfigurationType viewConfigurationType_{XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO};
    XrSessionState state_{XR_SESSION_STATE_UNKNOWN};
    std::array<XrView,MaxViews> views_{};
    uint64_t frameSerial_{};
    uint32_t width_{},height_{},viewCount_{},heldColor_{},heldDepth_{};
    bool running_{},exit_{},stage_{},touchPlusExtension_{},swapchainsHeld_{};
    XMFLOAT4X4 trackingToWorld_{},rawToStable_{};
    std::vector<XrEventDataReferenceSpaceChangePending> pendingSpaceChanges_;
    PFN_xrRequestDisplayRefreshRateFB refresh_{};
    PFN_xrGetDisplayRefreshRateFB getRefresh_{};
    PFN_xrConvertTimeToWin32PerformanceCounterKHR timeToQpc_{};
    float headsetTargetHz_{RequestedHeadsetHz};
    XrPath Path(const char*);std::string PathString(XrPath)const;
    XrAction Action(const char*,XrActionType);
    void Actions();void SuggestProfile(const char*,uint32_t);void UpdateInteractionProfiles();
    void ApplyReferenceSpaceChanges(XrTime);void LocateInput(XRFrame&,bool);LARGE_INTEGER ToQpc(XrTime)const;
    void Swapchains();void ReleaseHeldSwapchains();
public:
    ~XR();
    void InitializeInstance(XRIdentity,InputSystem&,TrackingMapping);
    void InitializeSession();
    void PollEvents();void RequestExit();
    bool BeginFrame(XRFrame&,double* waitMilliseconds=nullptr,bool pollControllers=true);
    void LocateLate(XRFrame&);bool AcquireSwapchains(XRFrame&);void EndFrame(const XRFrame&);
    bool Running()const{return running_;}bool ExitRequested()const{return exit_;}
    VkDevice Device()const{return device_;}VkPhysicalDevice PhysicalDevice()const{return physical_;}
    VkQueue Queue()const{return queue_;}uint32_t QueueFamily()const{return queueFamily_;}
    VkQueue SparseQueue()const{return sparseQueue_;}
    const auto& Colors()const{return colors_;}const auto& Depths()const{return depths_;}
    VkFormat Format()const{return format_;}VkFormat DepthFormat()const{return depthFormat_;}
    uint32_t Width()const{return width_;}uint32_t Height()const{return height_;}uint32_t ViewCount()const{return viewCount_;}
};
}
