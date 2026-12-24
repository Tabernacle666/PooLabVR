#pragma once
#include <future>
#include <optional>
#include "XR.h"
#include "RenderContributions.h"
#include <memory>
#include <functional>
#include <span>
#include <cstddef>
#include <string>
#include <vector>
#include <array>
#include "GpuPublication.h"
#include "Assets.h"
#include "MaterialTuning.h"
#include "Jobs.h"
#include "RuntimeConfig.h"
#include "PortalFilmLimits.h"
#include "ForestAltitudeCurve.h"
namespace OASIS {
namespace Forest::Grass {struct Contact;}
struct GpuProducerCoordinator {
    std::shared_ptr<GpuSubmissionProgress> progress;
    std::function<bool()> fallbackSubmitted;
    std::function<void()> finishFallback;
};
// One 64-grain procedural draw block. No per-grain CPU object or state.
struct SoilSprayBlock {
    XMFLOAT4 positionRadius,velocityAge,tintFloor;
    XMUINT4 identityCountKind{};
};
static_assert(sizeof(SoilSprayBlock)==64);
struct SurfaceSettings {
    uint32_t material{};
    XMFLOAT3 color{};
    float roughness{},normalAmplitude{},normalFrequency{},junctionWidth{},junctionContrast{};
};
struct BuildingImpact {
    static constexpr uint32_t GroundCraterHit=0xfffffffeu;
    XMFLOAT3 position{};
    uint32_t renderId{};
    XMFLOAT3 direction{};
    uint32_t projectile{};
    XMFLOAT3 origin{};
    float hitTime{};
    uint64_t geometryRevision{},reserved{};
};
static_assert(sizeof(BuildingImpact)==64);
// Authoritative triangle soup copied from the committed cut cache, never
// regenerated or clipped by the CPU. Material and source provenance retained.
struct NativeLampCutTriangle {
    Vertex a,b,c;
    uint32_t material,instanceId,padding0,padding1;
};
static_assert(sizeof(NativeLampCutTriangle)==136);
struct NativeLampCutSnapshot {
    uint32_t generation{};
    uint64_t strokeRevision{};
    std::vector<NativeLampCutTriangle> triangles;
};
struct OrbitGpuMetrics {
    uint64_t frame{};
    float queueMaxMs{-1.f},directMs{-1.f},computeMs{-1.f};
    // First GPU batch start to last GPU batch end, across calibrated queues.
    // Independent of submitted-frame cadence; includes intra-frame queue gaps.
    float frameSpanMs{-1.f};
};
struct GraphicsMetrics {
    float fps{-1};
    uint64_t vramUsed{},vramBudget{};
    uint32_t width{},height{};
};
enum class DlssPreset { Default, E };
enum class SceneReflections : uint32_t { Full, Selective, Ambient };
// Preserve diagnostic enum IDs; LOW is not the diagnostic bypass.
enum class SceneSolarVisibility : uint32_t { Adaptive, Exact, NoShadows, Low };
enum class SceneAntialiasing : uint32_t { Native, FxaaLight, FxaaStrong, Msaa4 };
enum class PeripheralShading : uint32_t { Auto, FullRate };
enum class DlssRenderStatus : uint32_t { Pending, Disabled, Unavailable, SceneBlocked, MsaaBlocked, Active, EvaluationFailed };

struct RenderingOptions {
    SceneReflections reflections{SceneReflections::Full};
    SceneAntialiasing antialiasing{SceneAntialiasing::Native};
    PeripheralShading peripheral{PeripheralShading::Auto};
    SceneSolarVisibility solarVisibility{SceneSolarVisibility::Adaptive};
    bool shaderReordering{}; // requested, independent of RT effect selection
    std::array<uint32_t,3> microModes{2u,2u,0u}; // emissive, direct PBR, optional DXR
};

struct RenderingState {
    uint64_t frame{};
    uint32_t width{},height{},outputWidth{},outputHeight{};
    RenderingOptions applied;
    DlssRenderStatus dlss{DlssRenderStatus::Pending};
    bool canAdjustDlss{},msaa4Supported{},msaa4AllocationFailed{};
    uint32_t opticalCacheBytes{};
    // Actual submitted render plan, not just requested diagnostic settings.
    bool dxrEnabled{true},dxrQueries{},dxrTlasWork{},dxrDynamicBlasWork{},dxrForestBuildPending{};
    uint32_t dxrRaySlots{},dxrProbeDispatches{};
    uint32_t ptlasCapacity{},ptlasWrites{},ptlasAddressUpdates{};
    bool ptlasActive{};
    uint32_t solarHistoryRejectMask{};
    bool solarDisplayGap{},solarPrepassActive{};
    bool serSupported{},solarRayGenActive{};
};

struct DlssScaleControl {
    float value{1.f},minimum{},maximum{};
    bool available{};
};

enum class DirectGpuPass : uint32_t {
    Present,Membrane,OpaqueTail,Transparent,ResolveColor,ReflectionPost,ReflectionComposite,
    TlasBuild,TlasUpdate,Opaque,OpaqueResident,CpuDepth,DepthRemaining,DepthCut,DepthOccluders,SolarVisibility,RasterCull,RasterTotal,DynamicBlas,CutLocal,CutSnapshot,DebrisUpdate,DebrisDraw,ReviewShadows,ReviewVisibility,Count
};
constexpr uint32_t DirectGpuPassBit(DirectGpuPass pass){return 1u<<static_cast<uint32_t>(pass);}

struct SphereGpuTimings {
    uint64_t frame{};
    float directMs{-1.f},computeMs{-1.f};
    // Existing batch timestamps: first begin to last end on each queue.
    // Includes gaps; not a cross-queue critical path or GPU-present latency.
    float directSpanMs{-1.f},computeSpanMs{-1.f};
    // Calibrated GPU batch intervals: full graph span, first batch to final
    // direct batch, and intersection of direct/compute batch windows.
    float gpuFrameSpanMs{-1.f},gpuImageSpanMs{-1.f},directComputeOverlapMs{-1.f};
    std::array<float,static_cast<size_t>(DirectGpuPass::Count)> directPassMs=[]{
        std::array<float,static_cast<size_t>(DirectGpuPass::Count)> values{};
        values.fill(-1.f);
        return values;
    }();
    float PassMs(DirectGpuPass pass)const{return directPassMs[static_cast<size_t>(pass)];}
};
struct DlssDiagnosticState {
    float requestedScale{},gpuScale{};
    bool initialized{},fencePending{},reconstructed{};
    uint32_t releaseResult{},shutdownResult{};
    uint64_t gpuFrame{};
    float directMs{-1.f},computeMs{-1.f},dlssGpuMs{-1.f},dlssCpuMs{-1.f};
    float directPeakMs{-1.f},computePeakMs{-1.f};
    std::array<char,64> directPeakBatch{},computePeakBatch{};
};
struct MembraneSettings {
    float patternSpeed{.8f},opacity{.05f},deformation{8.f},glitter{1.55f};
    float glitterWidth{28.f},waveStrength{1.f},waveSpeed{1.f},waveDuration{1.05f};
    XMFLOAT3 tint{1,1,1};
};
struct AtmosphereSettings {
    XMFLOAT3 center{};
    float radius{};
    XMFLOAT3 color{1,1,1};
    float density{};
    float emissionReferencePower{};
    bool membrane{};
    MembraneSettings film;
    // Negative values retain intensity while the effect is off.
    float forestFog{.20f},forestDew{.35f},forestInsects{.40f};
    float forestFogTone{.50f},forestFogContrast{.75f}; // unsigned appearance controls
    float soilCohesion{1.f}; // local material calibration, no rendering policy
    float mossReliefMm{3.5f}; // additional apparent height on source-classified moss, 0 restores prior SPOM
    float barkSpom{1.f}; // live binary switch: original forest PSO when disabled
    float forestBarkSpecular{.20f}; // unsigned multiplier of the complete bark specular lobe
    bool forestAtmosphere{};
    // BETA territorial flora; no GPU allocation or render pass.
    float treeReach{112.f};
    ForestAltitudeCurve forestAltitude{};
    float fernReach{350.f},fernDensity{1.f};
    float fruitReach{112.f};
    float treeMin{0.35f};
    float treeMax{4.f};
    float fruitMin{0.4f};
    float fruitMax{2.2f};
    float treeDensity{1.f};
    float firShare{},spruceShare{},fruitDensity{1.f};
    float mg2PixelError{1.1f}; // live reference threshold, internal render pixels
    float vehicleCoat{0.85f};
    float vehicleSky{0.85f};
    float wheelShine{0.8f};
    float tyreSheen{0.75f};
    float testClouds{0.0f};
    float cloudCover{0.55f};
    // CPU vehicle mix, persisted by ORBIT.
    float mixBlock{1.f},mixIntake{1.f},mixTurbo{1.f},mixTail{1.f},mixBox{1.f},mixTyres{1.f},mixWind{1.f},mixBody{1.f},mixCabin{};
    float randomGreen{.45f}; // tree crown pigment variation only
    float weatherRadius{42.f},weatherIntensity{.18f};
    float weatherRain{},weatherSnow{}; // 0 = off; 0..1 = precipitation density
    float forestFogAltitude{},moonTint{.5f}; // BETA: metres, ash to pale blue
    // Unit multipliers preserve the existing weather/audio defaults.
    float weatherCycle{1.f},windVolume{1.f},rainVolume{1.f},audioTail{17.f};
    float skyCycle{1.f},skyHour{12.f};
    float dryCycle{1.f},faunaCycle{1.f},floraCycle{1.f},seasonCycle{1.f};
    float skyMode{}; // 0 cycle, 1 day, 2 lunar night, 3 moonless, 4 freeze
    float flySize{1.f};
    float flyHeight{1.15f};
    float fireflyDuty{0.15f};
    float fireflyPower{1.f};
    float fireflyGuide{1.f};
    float fireflyBodyGain{.35f}; // readable local insect, independent of surface power
    float fireflySurfaceRadius{0.75f};
    float fireflyFogRadius{0.6f};
    float fireflySurfaceGain{0.38f};
    float fireflyFogGain{0.65f};
    float microFireflyGain{1.f},microVehicleGain{1.f};
    float microFireflyRange{.75f},microTailRange{2.5f},microTailNearBoost{1.f},microBarkBoost{2.f};
    std::array<XMFLOAT4,5> weatherCenters{},weatherHalves{};
    float organicCrystals{1.f},organicFog{1.f}; // fraction of transmitting facets; V18.2 fog multiplier
    // Independent from the historical spherical membrane.
    float organicFilmOpacity{.05f},organicFilmRefraction{8.f},organicFilmPattern{.8f};
    float organicRippleStrength{1.f},organicRippleDuration{1.05f};
    float organicFilmTintR{1.f},organicFilmTintG{1.f},organicFilmTintB{1.f};
    bool organicPortalEnabled{};
    bool betaDayNight{};
    bool mg2ReviewSun{}; // isolated review, explicit overhead light // Product-only horizon, local fog and nocturnal sky.
};
struct OutputSurface {
    uint32_t width{},height{},viewCount{};
    DXGI_FORMAT format{DXGI_FORMAT_UNKNOWN};
    bool desktop{};
    std::vector<ID3D12Resource*> colors,depths;
};
struct DepthDiagnosticSample {
    uint64_t frame{};
    // Eligible candidates, dispatched instances, native meshlets, MG2 meshlets,
    // meshlets rejected by instance frustum before indirect dispatch.
    std::array<uint64_t,14> counts{};
};
struct OpticalDiagnosticSample {
    uint64_t frame{};
    // Actual sampled invocations, not extrapolated whole-frame ray totals.
    std::array<uint64_t,42> counts{};
};
struct CutDiagnosticSample {
    uint64_t frame{};
    uint32_t generation{},flags{},cacheError{},triangles{},removed{},blocks{},status{};
    uint32_t needed{},poolCapacity{},poolFree{},largestRange{};
    bool laser{};
};
struct Mg2ClusterStatus {
    Mg2RayBackend configured{},lastPublished{};
    const char* request{"auto"};
    const char* capability{"aucune_geometrie"};
    const char* lastFailure{"aucune"};
    int32_t code{},buildCode{};
    uint32_t driver{},adapterVendor{},adapterDevice{},meshes{},sourcePages{},publications{};
    uint64_t clasBytes{},blasBytes{},buildRequiredBytes{},buildAvailableBytes{};
    uint32_t ommMaterials{},ommNativeTriangles{},ommClasClusters{},ommClasTriangles{};
    uint64_t ommArrayBytes{};
    uint32_t variants{},routedInstances{},selectionCandidates{},routeOnlyPublications{},rasterMeshlets{};
    uint32_t publishedBlas{},publishedClusterRefs{}; // current MG2 geometry generation, not cumulative builds
    // Last completed selection snapshot, not the currently published generation.
    uint32_t selectionEligible{},selectionRouted{};
    uint32_t clasBuilt{},clasReused{},clasDuplicate{},generationReusePublications{};
    uint64_t blasBuilt{},blasReused{},clasSkippedByBlasReuse{};
    uint64_t accelerationCacheBytes{},accelerationCacheClas{},accelerationCacheBlas{},accelerationCacheEvictions{};
    float clasMs{-1.f},blasMs{-1.f};
    float selectWorkerMs{},packWorkerMs{},gpuSelectWorkerMs{};
    uint32_t gpuSelectDispatches{};
    uint64_t gpuSelectReadbackBytes{},gpuSelectCompactBytes{},gpuSelectUniqueCuts{},gpuSelectVisitedNodes{},gpuSelectPrunedNodes{};
    uint64_t immutableGeometryBytes{},geometryUploadBytes{},immutableGeometryUploads{};
    uint64_t sourceGeometryBytes{},rasterCacheBytes{},rasterCacheHits{},rasterCacheMisses{},
        rasterCacheEvictions{},rasterCacheEntries{};
    float buildWorkerMs{},allocateWorkerMs{},uploadWorkerMs{},submitWorkerMs{};
    float waitWorkerMs{},validateWorkerMs{},cleanupWorkerMs{};
    float candidateWorkerMs{},retireWorkerMs{},generationAgeMs{};
    uint64_t inputTilesChanged{},inputObjectsScanned{},inputStaticsScanned{};
    bool inputFullRebuild{};
    uint64_t registryUploadBytes{},registryGpuBytes{},registryInstances{};
    uint32_t retiredGenerations{},retireBacklog{},unchangedSelections{},discardedSelections{};
    uint64_t scheduleRequests{},scheduleIdleSkips{},scheduleRetries{},scheduleFailureSkips{};
    uint64_t floraRevision{}; // accepted MG2 snapshot, not requested UI value
    float scheduleIntervalMs{},scheduleMinIntervalMs{},scheduleLeadMs{},schedulePredictionMs{};
    // CPU timings of the last render invocation, no GPU wait or query.
    uint64_t traceRenderFrame{};
    float traceResidentMs{},traceForestMs{},traceRayMs{},traceGraphMs{};
    float traceForestPublishMs{},traceForestRetireMs{},traceForestRequestMs{};
    uint32_t traceForestRayDirty{},traceForestRayCompared{},traceForestShadowDirty{};
    uint32_t tracePtlasDirtyPartitions{},tracePtlasLeaseRelocations{};
     uint32_t traceSceneInstances{},traceResidentBuckets{},traceShadowSlots{};
    bool traceHudTick{};
};
class Graphics {
    struct Impl;std::unique_ptr<Impl> impl_;
public:
    RenderingOptions GetRenderingOptions()const;
    RenderingState GetRenderingState()const;
    bool SetRenderingOptions(const RenderingOptions&);
    void SetPrismProfile(uint32_t profile);
    void SetPrismSceneMask(uint32_t mask);
    bool SetMultisampling(uint32_t samples);
    bool SetAntialiasing(uint32_t mode);
    bool SetSurfaceSettings(const SurfaceSettings&);
    void SetMaterialTuning(std::span<const MaterialTuning>);
    void QueueOfficePcFrame(std::vector<std::byte> pixels);
    void UpdateDlss(int direction);
    bool PrepareDlss(DlssPreset preset);
    bool SetDlssScale(float scale);
    DlssScaleControl GetDlssScaleControl()const;
    void SetDlssDiagnostic(bool enabled);
    void EnableSphereBaselineTiming(bool scenePasses=false);
    // Before Configure: disable timestamp command injection, not CPU observation.
    void SetGpuTimestampTiming(bool enabled);
    void EnableDepthDiagnostics();
    enum class DepthMode { Baseline, Selective, Hybrid };
    DepthMode RequestedDepthMode()const;
    DepthMode ActiveDepthMode()const;
    size_t ReadDepthDiagnostics(std::array<DepthDiagnosticSample,6>& samples);
    void SetDiagnosticRayTracing(bool enabled);
    void EnableMg2Diagnostic();
    Mg2ClusterStatus GetMg2ClusterStatus()const;
    void SetBuildingRevision(uint64_t revision,std::span<const SceneLight> lights);
    std::vector<BuildingImpact> DrainBuildingImpacts();
    void EnableSpherePair(const AtmosphereSettings& companion,uint32_t count=SpectaclePairCount);
    size_t ReadSphereGpuTimings(std::array<SphereGpuTimings,12>& output);
    void SetCutDiagnostic(bool enabled);
    void SetOpticalDiagnostic(bool enabled);
    size_t ReadCutDiagnostics(std::array<CutDiagnosticSample,6>& samples);
    size_t ReadOpticalDiagnostics(std::array<OpticalDiagnosticSample,6>& samples);
    DlssDiagnosticState GetDlssDiagnostic()const;
    void SetDeveloperMode(bool enabled);
    void SetAtmosphere(const AtmosphereSettings& settings);
    void SetForestSpomTargets(const std::array<uint32_t,2>& ids);
    // Session-thread API: stable continental identity, root rotation in radians.
    bool SetContinentalOrientation(uint32_t id,float yaw,float pitch,float roll);
    bool CrushContinentalGrass(uint32_t id,std::span<const Forest::Grass::Contact> contacts);
    bool CrushContinentalTuft(uint32_t id,uint16_t tuft,uint8_t direction);
    Graphics();~Graphics();
    void Initialize(const XrGraphicsRequirementsD3D12KHR&);
    void InitializeDesktop();
    void EnableOrganicTube();
    void Configure(const XR&,const SceneData&,JobSystem&,RenderContributions={});
    void ConfigureOutput(const OutputSurface&,const SceneData&,JobSystem&,RenderContributions={});
    const char* StartupCacheReport() const noexcept;
    void ReleaseOutput();

    void ReplaceScene(const SceneData&,RenderContributions={});
    void UnloadScene();
    bool SceneLoaded()const;
    // Submit an immutable triangle-soup mesh into a free local page. Publish
    // WorldRegistry routes only after RuntimeMeshReady. No scene replacement.
    void SetSoilSpray(std::span<const SoilSprayBlock> blocks);
    void BeginRuntimeMeshBatch();
    // Queue serial remains valid after the last mesh of a batch is retired.
    uint64_t EndRuntimeMeshBatch();
    uint64_t CompletedRuntimeMeshBatch()const;
    bool HasDedicatedRuntimeMeshQueue()const;
    std::optional<uint32_t> CreateRuntimeMesh(std::span<const Vertex> triangles);
    bool RuntimeMeshReady(uint32_t mesh);
    // The caller must first retire every live route using this page.
    void ReleaseRuntimeMesh(uint32_t mesh);
    // Non-blocking idle maintenance; retire completed slots and discard
    // producer-only staging/scratch. Live geometry and BLAS remain intact.
    bool TrimRuntimeMeshWork();
    // Nonblocking; no value until a complete committed GPU snapshot is ready.
    std::optional<NativeLampCutSnapshot> TakeNativeLampCutSnapshot();
    bool NativeLampSnapshotCurrent(uint64_t strokeRevision)const;
    bool CommitNativeLampHandoff(uint64_t strokeRevision);

    void RegisterDomain(std::unique_ptr<GpuDomain>);
    void RegisterSharedDomain(std::shared_ptr<GpuDomain>);
    void InitializeDomain(GpuDomain&);
    bool UnregisterDomain(GpuWorldDomain id);
    void AttachStream(GpuStream&);
    void DetachStream(GpuStream&);
    void ReserveStreams();
    void CancelReservedStreams();

    bool Prepare(const FrameInput&);
    void Render(XRFrame&,const GpuProducerCoordinator& coordinator={});
    void WaitIdle();
    void WaitBootstrapFrame(); // BETA startup-only full queue completion, checked and bounded.
    void WaitVrPresent(const XRFrame&); // Wait only for the submitted stereo output, not every queue.
    // Optional desktop witness; no additional scene camera.
    bool SetSpectator(HWND window,unsigned mode);
    void PresentSpectator(bool submitted);
    void RequestCapture(const std::wstring& path,const std::string& legend={},const std::string& csv={});
    bool CaptureDone()const;
    bool CaptureFailed()const;
    bool SaveCapture();
    bool CapturePending()const;
    std::future<bool> FinishCaptureAsync();
    GraphicsMetrics GetMetrics()const;
    OrbitGpuMetrics GetOrbitGpuMetrics()const;

    ID3D12Device* Device()const;
    ID3D12RootSignature* BindlessRootSignature()const;
    ID3D12DescriptorHeap* BindlessResourceHeap()const;
    ID3D12DescriptorHeap* BindlessSamplerHeap()const;
    GpuResourceLease CreateManagedBuffer(const GpuBufferDesc&);
    GpuResourceLease CreateManagedTexture2D(const GpuTextureDesc&);
    GpuResourceLease CreateManagedTexture3D(const GpuTextureDesc&);
    GpuResourceLease UploadStaticBuffer(std::span<const std::byte> bytes,uint32_t stride,const wchar_t* name);
    GpuResourceLease UploadStaticTexture2D(const GpuTextureDesc&,std::span<const GpuSubresourceUpload> subresources);
    uint32_t DescriptorIndex(GpuResourceHandle)const;
    uint32_t DescriptorGeneration(GpuResourceHandle)const;
    ID3D12CommandQueue* Queue()const;
};
}
