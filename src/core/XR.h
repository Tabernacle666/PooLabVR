#pragma once
#include "WorldCoordinates.h"
#include "Core.h"
#include "SphereGeometry.h"
#include "InputSystem.h"
#include "PhosphorOrbit.h"
#include "Immersion.h"
#include "LaserSweep.h"
#define XR_USE_PLATFORM_WIN32
#define XR_USE_GRAPHICS_API_D3D12
#include <d3d12.h>
#include <openxr/openxr.h>
#include <openxr/openxr_platform.h>
#include <optional>
#include <string>
#include <vector>

namespace OASIS {
inline constexpr uint32_t MaxViews=RuntimeConfig::MaxViews;
inline constexpr uint32_t HandCount=InputSourceCount;
inline constexpr uint32_t MembranePassagePulseCount=4;
inline constexpr float RequestedHeadsetHz=72.f;
enum class Mg2RayBackend : uint8_t { Standard, DxrClusters, Nvapi };
inline const char* Mg2BackendName(Mg2RayBackend backend){
    switch(backend){
    case Mg2RayBackend::DxrClusters:return "dxr_clas";
    case Mg2RayBackend::Nvapi:return "nvapi_clas";
    default:return "dxr_standard";
    }
}
struct XRShotHand {PoseActionState aim{};bool fired{};};
struct XRCaptureView {
    Pose eye;
    XrFovf fov;
};
enum class XRFrameFailure : uint8_t { None, Prepare, Tracking, SceneResidency, GraphResidency, Render };
enum class SoilProjectorMode : uint8_t { None, Mud, Snow, Water, Moss };
// Local players share the same authored glove and projector meshes.
// A grip or muzzle is placed in the world and projected into both views.
struct CouchHands {
    std::array<std::optional<Pose>,HandCount> hands{};
    SoilProjectorMode projector{SoilProjectorMode::None};
    WorldPoint muzzle{};
};
struct XRFrame {
    std::array<CouchHands,2> couchHands{};
    std::array<XRShotHand,HandCount> shotHands{};
    std::array<std::optional<Pose>,HandCount> glovePoses{};
    std::array<RelativePoint,HandCount> gloveLow{};
    RightHandTool rightTool{RightHandTool::Empty};
    SoilProjectorMode soilProjectorMode{SoilProjectorMode::None};
    std::optional<Pose> toolExit;
    std::optional<Pose> shovelPose;
    bool shovelLoaded{};
    XMFLOAT3 shovelColor{};
    bool headLockedDiagnostic{};
    Pose stableHead{}; // physical head, in the same immersion-mapped space as gameplay
    std::optional<XMFLOAT4X4> observationTracking;
    ImmersionConfig immersion{};
    ImmersionObservation immersionObservation{};
    uint64_t immersionRevision{};
    SphereRepresentation sphereRepresentation{SphereRepresentation::Geometry};
    uint32_t sphereNative{0u};
    std::array<SphereRepresentation,SpectacleSphereCount> sphereLevels{};
    std::array<uint32_t,MaxViews> visibleSpheres{};
    uint32_t cameraTiles{},cameraInstances{};
    XMFLOAT4 orbitSky{-1.f,0.f,0.f,0.f};
    bool sceneRaster{},sphereInView{};
    uint32_t forestPages{},forestClusters{},forestTriangles{},forestGeometryBytes{},forestRayPages{};
    Mg2RayBackend forestRayBackend{};
    bool forestRequestFailed{};
    uint8_t forestRayRouteSample{}; // 0: no sample, 1: clustered address verified, 2: mismatch.
    uint64_t forestDrawSampleFrame{};
    uint32_t forestDrawClusters{};
    std::array<uint32_t,6> prismResidentSample{};
    uint32_t prismResidentRuns{},prismResidentRunCapacity{},prismResidentInstances{},prismTransparentDraws{};
    uint32_t prismResidentOrderedBuckets{},prismResidentPsoSets{},
        prismResidentIndirectCalls{},prismResidentCompactionDispatches{};
    uint32_t prismResidentCpuRejected{},prismResidentOrderBoundaries{},
        prismResidentCacheHits{},prismResidentCacheMisses{};
    float prismResidentRecordMs{};
    uint32_t membraneHandSphere{},membranePassageSphere{};
    std::optional<LaserRay> basaltRay,previousLaserRay;
    bool laserHeld{},laserCut{};
    std::array<LaserAfterimage,LaserAfterimageCount> laserAfterimages{};
    uint32_t laserAfterimageCount{};
    OrbitDisplay orbit;
    std::array<XMFLOAT4,HandCount*2u> membraneHandPulses{};
    std::array<XMFLOAT4,MembranePassagePulseCount> membranePassagePulses{};
    std::array<XMFLOAT4,HandCount> membraneStrokeStart{},membraneStrokeEnd{};
    // Portal-local normalized disk coordinates; one contact state for both eyes.
    std::array<XMFLOAT4,HandCount*2u> organicHandPulses{};
    std::array<XMFLOAT4,HandCount> organicStrokeStart{},organicStrokeEnd{};
    bool begun{},render{},ready{},tracked{},submitted{},captureOnly{},headValid{};
    bool toggleCompositionDepth{}; // live ground-vehicle diagnostic request
    XRFrameFailure presentationFailure{XRFrameFailure::None};
    uint64_t presentationFence{}; // Direct queue completion of this stereo pair (D3D12).
    uint32_t color{},depth{},viewCount{};
    bool flipSides{};
    XrTime displayTime{};
    XrDuration displayPeriod{13888889};
    float headsetTargetHz{RequestedHeadsetHz};
    std::array<XMFLOAT4X4,MaxViews> vp{},inverseVP{};
    std::array<XMFLOAT3,MaxViews> eyes{};
    std::array<WorldPoint,MaxViews> worldEyes{};
    bool worldEyesValid{};
    std::array<XrFovf,MaxViews> fov{};
    std::array<XrRect2Di,MaxViews> presentRects{}; // Native per-eye compositor placement.
    XMFLOAT4 targetOrigin{}; // World ruler origin; w = scene units per metre, zero outside target.
    FrameInput input;
};
struct XRIdentity {const char* application{"Core"};const char* engine{"Core"};uint32_t version{};};
class XR {
    struct SuggestedProfile {std::string path;std::array<std::vector<PhysicalControlId>,HandCount> available;};
    XRIdentity identity_;InputSystem* inputSystem_{};TrackingMapping mapping_;
    XrInstance instance_{};XrSystemId system_{};XrSession session_{};XrSpace space_{},viewSpace_{};XrActionSet physicalActionsSet_{};
    std::array<XrAction,MaxPhysicalControls> physicalActions_{};
    std::array<XrPath,HandCount> hands_{};std::array<std::array<XrSpace,HandCount>,MaxPhysicalControls> poseSpaces_{};
    std::vector<SuggestedProfile> suggestedProfiles_;
    XrSwapchain color_{},depth_{};std::vector<XrSwapchainImageD3D12KHR> colors_,depths_;
    // A20: retain only compositor metadata, never copy or relabel old pixels.
    struct PresentedLayer {
        std::array<XrView,MaxViews> views{};
        uint64_t frame{},trackingRevision{},immersionRevision{};
        float farClipMeters{},sceneUnitsPerMeter{},immersionTrackingScale{1.f};
        uint32_t color{},depth{};
        bool valid{};
    } lastPresented_;
    bool swapchainsHeld_{};
    uint32_t heldColor_{},heldDepth_{};
    uint64_t missedStreak_{},reusedTotal_{},emptyTotal_{},freshTotal_{};
    XRFrameFailure lastFailure_{XRFrameFailure::None};
    bool lastReused_{};
    bool submitCompositionDepth_{true},depthReprojectionKeyHeld_{};
    void ReleaseHeldSwapchains();
    XrGraphicsRequirementsD3D12KHR requirements_{XR_TYPE_GRAPHICS_REQUIREMENTS_D3D12_KHR};
    XrViewConfigurationType viewConfigurationType_{};uint32_t viewCount_{};std::array<XrView,MaxViews> views_{};XrSessionState state_{XR_SESSION_STATE_UNKNOWN};
    uint64_t frameSerial_{};uint32_t width_{},height_{},submitWidth_{},submitHeight_{};DXGI_FORMAT format_{};bool running_{},exit_{},stage_{},touchPlusExtension_{},hapticPcm_{},hapticEnvelope_{};
#ifdef XR_FB_haptic_pcm
    PFN_xrGetDeviceSampleRateFB hapticRate_{};
#endif
    XMFLOAT4X4 trackingToWorld_{},rawToStable_{};
    ImmersionConfig requestedImmersion_{},appliedImmersion_{};
    XMFLOAT3 immersionOffset_{},lastStableHead_{};
    bool haveStableHead_{};
    uint64_t immersionRevision_{};
    XMFLOAT3 MapImmersionPosition(XMFLOAT3 p)const noexcept{
        if(appliedImmersion_.TrackingScale()==1.f&&Length(immersionOffset_)==0.f)return p;
        return Add(Scale(p,appliedImmersion_.TrackingScale()),immersionOffset_);
    }
    std::vector<XrEventDataReferenceSpaceChangePending> pendingSpaceChanges_;
    void ApplyReferenceSpaceChanges(XrTime);
    PFN_xrRequestDisplayRefreshRateFB refresh_{};
    PFN_xrGetDisplayRefreshRateFB getRefresh_{};
    float headsetTargetHz_{RequestedHeadsetHz};PFN_xrConvertTimeToWin32PerformanceCounterKHR timeToQpc_{};
    XrPath Path(const char*);std::string PathString(XrPath)const;void Actions();void SuggestProfile(const char*,uint32_t);void UpdateInteractionProfiles();void Swapchains();void LocateInput(XRFrame&,bool pollControllers);LARGE_INTEGER ToQpc(XrTime)const;
    XrAction Action(const char* name,XrActionType type);
public:
    ~XR();void InitializeInstance(XRIdentity,InputSystem&,TrackingMapping={});void InitializeSession(ID3D12Device*,ID3D12CommandQueue*);void PollEvents();void RequestExit();
    void SetImmersion(ImmersionConfig config)noexcept{requestedImmersion_=config;}
    bool BeginFrame(XRFrame&,double* waitMilliseconds=nullptr,bool pollControllers=true);
    void LocateLate(XRFrame&,const XRCaptureView* capture=nullptr);
    bool AcquireSwapchains(XRFrame&);void EndFrame(const XRFrame&);XrResult Haptic(const HapticEvent&,float frequency=XR_FREQUENCY_UNSPECIFIED);
    XrResult HapticPCM(const HapticEvent&,const float*,uint32_t,float,bool,uint32_t&);
    XrResult HapticEnvelope(const HapticEvent&,const float*,uint32_t);
    float HapticSampleRate(ActionId,uint32_t);
    void StopHaptic(ActionId,uint32_t) noexcept;
    void LogHapticRoute(ActionId,uint32_t);
    bool Running()const{return running_;}bool ExitRequested()const{return exit_;}
    const auto& GraphicsRequirements()const{return requirements_;}const auto& Colors()const{return colors_;}const auto& Depths()const{return depths_;}
    DXGI_FORMAT Format()const{return format_;}uint32_t Width()const{return width_;}uint32_t Height()const{return height_;}uint32_t ViewCount()const{return viewCount_;}
};
}
