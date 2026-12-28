#pragma once
#include "ForestPtlas.h"
#include <functional>
#include <array>
#include <memory>
#include <map>
#include <unordered_set>
namespace OASIS::Forest {
using ShaderLoader=std::function<std::vector<std::byte>(const wchar_t*)>;
// Submission-owned allocations. Reclaim only after the fence of the
// submission containing the new PTLAS and its consumers has completed.
struct Publication {
    std::vector<ComPtr<ID3D12Resource>> uploads,retiredBlas,retiredGrass;
    ComPtr<ID3D12Resource> renderCenters,traceTranslations;
    ComPtr<ID3D12Resource> previousInstances,previousPartitions,previousOverrides;
    std::vector<uint32_t> retiredBlocks,retiredRows;
    uint32_t translationCount{};
    uint64_t writeSlots{},operationSlots{};
    float lightSpan{};
    PlantStream::Clock::time_point requested{};
    bool forceClassification{};
    std::array<uint32_t,ModelSlots> changedFixedFrom{};
    uint32_t changedMergedModels{};
};
struct ComputePasses {
    ComPtr<ID3D12RootSignature> root;
    std::vector<ComPtr<ID3D12PipelineState>> pso;
};
struct ForestFrame {
    float vp[2][16]{},eyes[2][4]{};
    uint32_t counts[4]{};
    float params[4]{};
    uint32_t ptlas[4]{};
    float flora[4]{}; // fern reach, fruit reach, fern density fraction, fruit density
    uint32_t changedFixedFrom[ModelSlots]{},changedMergedModels[4]{};
    float fogAir[4]{},fogOptics[4]{};
    float herd[3][4]{};
};
static_assert(sizeof(ForestFrame)==448);
struct ForestRayFrame {
    float vp[2][16]{},inverseVP[2][16]{},eyes[2][4]{};
    uint32_t dimensions[4]{};
    float params[4]{},sunPosition[4]{},illumination[4]{},flora[4]{};
    float traceOrigin[4]{};
    float fogAir[4]{},fogOptics[4]{};
    uint32_t spomNormal[4]{},spomHeight[4]{},spomHero[4]{};
    float spomBlend[4]{};
    float spomMaterial[4]{}; // x: moss relief in metres
    float herd[3][4]{};
};
static_assert(sizeof(ForestRayFrame)==544);
struct FrameWork {
    std::vector<RigidPacket> parts,formations;
    uint32_t mobileCount{};
    Publication publication;
    ComPtr<ID3D12Resource> feedback,grassFeedback;
    uint32_t grassFeedbackCount{};
    uint64_t serial{};
    bool readbackPending{},publishDue{};
    UINT64 rayConstants{},hitConstants{};
    RelativePoint rayOrigin{};
};
class GpuForest {
    ID3D12Device5* device_{};
    Catalog catalog_;
    Residency residency_;
    Cuts cuts_;
    PartitionedPopulation population_;
    WorldPoint accelerationOrigin_{};
    std::shared_ptr<const Population> source_;
    std::vector<uint32_t> dirtyPoses_,dirtyGrass_;
    struct GrassBlas {
        std::vector<uint32_t> refs;
        ComPtr<ID3D12Resource> storage;
    };
    struct GrassStand {
        uint32_t id{},slot{},desired{},current=Invalid;
        uint64_t firstFeedback=UINT64_MAX;
        bool queued{},poseDirty{true},affectedDirty{true},cutDirty{true};
        std::vector<uint32_t> activeGroups,wantedGroups,affected;
        std::shared_ptr<GrassBlas> blas;
    };
    std::vector<GrassStand> grassStands_;
    std::vector<uint32_t> freeGrassRows_;
    std::unordered_set<uint32_t> waitingGrass_,mergedGrass_;
    void QueueGrass(uint32_t row,bool cutChanged=false);
    void AdvancePages(Publication&,WorldPoint,const ForestRayFrame&);
    void PublishPages(ID3D12GraphicsCommandList4*,Publication&);
    std::unordered_map<uint32_t,uint32_t> grassRows_;
    std::map<std::vector<uint32_t>,std::weak_ptr<GrassBlas>> grassCache_;
    std::multimap<uint64_t,ComPtr<ID3D12Resource>> grassFree_;
    std::vector<uint32_t> grassGroupUse_;
    ComPtr<ID3D12Resource> grassOverrides_,grassSizes_,grassRefs_,grassScratch_,grassDemand_,grassDestinations_;
    SparseGpuArena grassAffectedArena_,grassMergedArena_;
    // One sparse row per edited partition, not per instance or world tile.
    std::vector<uint32_t> freeGrassPartitions_;
    uint32_t grassPartitions_{},lastGrassDemand_{};
    uint64_t lastGrassBinding_{};
    uint64_t GrassMergedStride()const{
        return uint64_t(catalog_.grassSourceGroupCount)+GrassAffectedStride()-1u;
    }
    uint32_t GrassAffectedStride()const{return 1u+(catalog_.grassSourceGroupCount+31u)/32u;}
    void MarkGrassAffected(GrassStand&,uint16_t,uint8_t);
    ComputePasses grassGather_;
    void SetGrassGroups(std::vector<uint32_t>&,std::vector<uint32_t>);
    void RecordGrassBatch(ID3D12GraphicsCommandList4*,Publication&,std::span<const std::shared_ptr<GrassBlas>>);
    void RegisterGrassEdges(GpuTileKey,const PlantPage&);
    uint32_t RegisterGrassStand(uint32_t id);
    void PublishGrass(ID3D12CommandQueue*,ID3D12GraphicsCommandList4*,Publication&,uint64_t);
    AccelerationPlan acceleration_;
    PtlasPlan ptlas_;
    SparseClasArena arena_;
    SparseGpuArena vertexArena_,indexArena_;
    std::vector<uint32_t> hitCut_;
    std::vector<std::array<uint32_t,4>> publishedBlasMetadata_;
    std::vector<uint8_t> loaded_;
    std::vector<ComPtr<ID3D12Resource>> sharedBlas_;
    ComputePasses mobilePass_;
    ComPtr<ID3D12Resource> mobileRecipes_;
    uint32_t mobileCapacity_{},mobilePrevious_{};
    uint32_t DemandSize()const{return std::max(ModelSlots,catalog_.modelCount);}
    void ExpandMobile(ID3D12GraphicsCommandList4*,FrameWork&,uint32_t);
    ComputePasses allocator_,select_,assign_,hit_;
    ComPtr<ID3D12Resource> scratch_,temporary_,sizes_,temporaryAddresses_,clasAddresses_,ranges_,gaps_,refs_,
        blasScratch_,blasAddresses_,blasSizes_;
    ComPtr<ID3D12Resource> geometry_,groups_,clusters_,nodes_,vertices_,indices_,instances_,resident_,groupGeometry_,
        partitions_,metadata_,blocks_,dispatch_,status_,assignments_,groupDemand_,speciesDemand_,mergedDemand_,previous_,
        ptlasStorage_,ptlasScratch_,ptlasArgs_,operations_,samples_,history_,eligible_,links_;
    ComPtr<ID3D12CommandSignature> dispatchSignature_;
    bool built_{};
    uint64_t lastPublicationSerial_{},lastFeedbackSerial_{},lastReportSerial_{};
    uint64_t poseWrites_{},posePartitions_{},poseRecordNs_{};
    uint32_t highWater_{};
    float lastPrairie_=-1.f,lastMeadowMode_{};
    float lastError_{};
    std::array<float,4> lastFlora_{};
    bool cutChanged_{};
    ClasBuffers Clas()const;
    void PublishPoses(ID3D12GraphicsCommandList4*,Publication&);
public:
    // Startup only. Caller submits the list and keeps Publication alive.
    // A null plant population selects the independent mobile catalogue.
    Publication Initialize(ID3D12Device5*,ID3D12CommandQueue*,ID3D12GraphicsCommandList4*,
        const SceneData&,std::shared_ptr<const Population>,const ShaderLoader&);
    // World-space Euler rotation about the existing root: Ry(yaw), then
    // Rx(pitch), then Rz(roll). All angles in radians, botanical ID not slot.
    bool SetOrientation(uint32_t id,float yaw,float pitch,float roll);
    bool CrushGrass(uint32_t id,std::span<const Grass::Contact> contacts);
    // All previous users must precede this list on its queue (or via GPU
    // dependencies); NEVER release resources based merely on a CPU frame ID.
    Publication Publish(ID3D12CommandQueue*,ID3D12GraphicsCommandList4*,uint32_t highWater);
    void SelectAndBuild(ID3D12GraphicsCommandList4*,const ForestFrame&,Publication&);
    // Feedback is copied on Direct before Present. Read after that fence,
    // independently of slot reclamation and without retiring resources.
    void CollectFeedback(FrameWork&);
    // Called only when all owning slot queue fences completed.
    void CollectFrame(FrameWork&);
    // Allocate and fill immutable per-frame inputs before parallel graph recording.
    bool PrepareFrame(FrameWork&,const ForestRayFrame&,WorldPoint player,const WorldPoint* destination=nullptr);
    void BeginFrame(ID3D12CommandQueue*,ID3D12GraphicsCommandList4*,FrameWork&,
        const ForestRayFrame&);
    void BindRay(ID3D12GraphicsCommandList4*,FrameWork&,ID3D12RootSignature*,
        ID3D12Resource* materials,D3D12_GPU_DESCRIPTOR_HANDLE extension,GpuForest* mobile,const FrameWork& mobileWork);
    void FinishFrame(ID3D12GraphicsCommandList4*,FrameWork&);
    const Catalog& Source()const{return catalog_;}
    const PartitionedPopulation& PopulationData()const{return population_;}
    const Cuts& SharedCuts()const{return cuts_;}
    WorldPoint BodyCenter()const{return source_->stock.body.center;}
    ID3D12Resource* Tlas()const{return ptlasStorage_.Get();}
    bool Built()const{return built_;}
};
}
