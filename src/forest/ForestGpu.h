#pragma once
#include "ForestPtlas.h"
#include "RefinementGraph.h"
#include <functional>
#include <array>
#include <memory>
#include <map>
namespace OASIS::Forest {
using ShaderLoader=std::function<std::vector<std::byte>(const wchar_t*)>;
// Submission-owned allocations. Reclaim only after the fence of the
// submission containing the new PTLAS and its consumers has completed.
struct Publication {
    std::vector<ComPtr<ID3D12Resource>> uploads;
    bool forceClassification{};
    uint32_t addedClas{};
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
};
static_assert(sizeof(ForestFrame)==224);
struct ForestRayFrame {
    float vp[2][16]{},inverseVP[2][16]{},eyes[2][4]{};
    uint32_t dimensions[4]{};
    float params[4]{},sunPosition[4]{},illumination[4]{},flora[4]{};
    float reservedRayPadding[4]{}; // preserve the existing ray constant layout
    uint32_t spomNormal[4]{},spomHeight[4]{},spomHero[4]{};
    float spomBlend[4]{};
    float spomMaterial[4]{}; // x: moss relief in metres
};
static_assert(sizeof(ForestRayFrame)==464);
struct FrameWork {
    Publication publication;
    ComPtr<ID3D12Resource> feedback,sourceFeedback;
    ComPtr<ID3D12QueryHeap> timestamps;
    uint64_t serial{},requested{},interval{},gpuOrigin{},cpuOrigin{};
    bool readbackPending{},graph{},sourceFeedbackPending{};
    UINT64 rayConstants{},hitConstants{};
};
class GpuForest {
    ID3D12Device5* device_{};
    Catalog catalog_;
    Residency residency_;
    AccelerationPlan sourceAcceleration_;
    std::vector<uint32_t> sourceDemand_;
    std::vector<uint8_t> sourceLoaded_;
    uint64_t sourceDemandSerial_{},sourceAppliedSerial_{},sourcePublicationSerial_{};
    uint32_t sourceHighWater_{};
    void CollectSourceDemand(FrameWork&);
    void PublishSource(ID3D12CommandQueue*,ID3D12GraphicsCommandList4*,Publication&,uint64_t serial);
    Cuts cuts_;
    PartitionedPopulation population_;
    std::shared_ptr<const Population> source_;
    std::vector<uint32_t> dirtyPoses_,dirtyGrass_;
    struct GrassStand {
        uint32_t id=Invalid,slot=Invalid;
        size_t fragments{};
        std::vector<uint32_t> affected;
    };
    struct Job {
        uint32_t model,slot,first,count;
        uint64_t dest0,dest1;
        uint32_t firstRef,revision,remap,limit;
    };
    static_assert(sizeof(Job)==48);
    std::vector<Job> jobs_;
    std::vector<uint32_t> remap_;
    std::vector<ComPtr<ID3D12Resource>> banks_;
    uint32_t primaryGroups_{},variantBase_{},sharedJobs_{},maxDepth_{},maxRefs_{},totalRefs_{},remapStride_{};
    uint64_t timestampHz_{},lastRequest_{};
    std::map<uint32_t,uint64_t> destinationBytes_;
    ClusterInput build_{};
    RefinementGraph graph_;
    ComputePasses refine_;
    ComPtr<ID3D12Resource> data_,jobsBuffer_,remapBuffer_,open_,control_,args_,cache_;
    bool diagnostics_{},usedGraph_{};
    struct LocalSample {uint32_t id=Invalid;uint64_t start{};};
    std::array<LocalSample,128> local_{};
    ID3D12QueryHeap* currentQueries_{};
    void Stamp(ID3D12GraphicsCommandList4*,uint32_t);
    void ResizeJobs(ID3D12GraphicsCommandList4*,Publication&,bool trim=false);
    void Refine(ID3D12GraphicsCommandList4*,Publication&,ID3D12Resource* sourceFeedback);
    std::vector<GrassStand> grassStands_;
    std::unordered_map<uint32_t,uint32_t> grassRows_;
    std::vector<uint32_t> freeGrassRows_,retiredGrassSlots_;
    uint32_t grassRevision_{};
    bool resetGrassPalette_{};
    void RetireGrassStand(uint32_t id);
    ComPtr<ID3D12Resource> grassOverrides_,grassSizes_,grassRefs_,grassScratch_,grassDemand_,grassDestinations_;
    SparseGpuArena grassAffectedArena_;
    uint32_t GrassAffectedStride()const{return 1u+(catalog_.grassSourceGroupCount+31u)/32u;}
    void MarkGrassAffected(GrassStand&,uint16_t,uint8_t);
    uint32_t RegisterGrassStand(uint32_t id);
    void PublishGrass(ID3D12CommandQueue*,ID3D12GraphicsCommandList4*,Publication&);
    PtlasPlan ptlas_;
    SparseClasArena arena_;
    SparseGpuArena vertexArena_,indexArena_,clusterArena_,addressArena_;
    uint64_t grassClasBytes_{};
    uint32_t nextVertex_{},nextIndex_{},nextCluster_{};
    std::unordered_map<uint32_t,uint32_t> grassSlots_;
    std::vector<ComPtr<ID3D12Resource>> grassClas_;
    std::vector<ComPtr<ID3D12Resource>> sharedBlas_;
    ComputePasses select_,assign_,hit_,sourceAllocator_;
    ComPtr<ID3D12Resource> clasAddresses_,blasAddresses_,sourceSizes_,sourceTemporaryAddresses_,sourceRanges_,sourceGaps_;
    ComPtr<ID3D12Resource> geometry_,groups_,clusters_,nodes_,vertices_,indices_,instances_,resident_,groupGeometry_,
        partitions_,metadata_,blocks_,dispatch_,status_,assignments_,groupDemand_,speciesDemand_,previous_,
        ptlasStorage_,ptlasScratch_,ptlasArgs_,operations_,samples_,history_,eligible_,links_;
    ComPtr<ID3D12CommandSignature> dispatchSignature_;
    bool built_{};
    uint64_t lastFeedbackSerial_{};
    uint64_t poseWrites_{},posePartitions_{},poseRecordNs_{};

    float lastError_{};
    std::array<float,4> lastFlora_{};
    void PublishPoses(ID3D12GraphicsCommandList4*,Publication&);
public:
    // Startup only. Caller submits the list and keeps Publication alive.
    Publication Initialize(ID3D12Device5*,ID3D12CommandQueue*,ID3D12GraphicsCommandList4*,
        const SceneData&,std::shared_ptr<const Population>,const ShaderLoader&);
    // World-space Euler rotation about the existing root: Ry(yaw), then
    // Rx(pitch), then Rz(roll). All angles in radians, botanical ID not slot.
    bool SetOrientation(uint32_t id,float yaw,float pitch,float roll);
    bool CrushTuft(uint32_t id,uint16_t tuft,uint8_t direction);
    void SetTireMarkMode(Grass::TrailMode mode);
    void TouchGrassStand(uint32_t id);
    // All previous users must precede this list on its queue (or via GPU
    // dependencies); NEVER release resources based merely on a CPU frame ID.

    void SelectAndBuild(ID3D12GraphicsCommandList4*,const ForestFrame&,Publication&,ID3D12Resource* sourceFeedback=nullptr);
    // Optional diagnostic copy, consumed only after slot fences.
    void CollectFeedback(FrameWork&);
    // Called only when all owning slot queue fences completed.
    void CollectFrame(FrameWork&);
    // Allocate and fill immutable per-frame inputs before parallel graph recording.
    void PrepareFrame(FrameWork&,const ForestRayFrame&);
    void BeginFrame(ID3D12CommandQueue*,ID3D12GraphicsCommandList4*,FrameWork&,
        const ForestRayFrame&);
    void BindRay(ID3D12GraphicsCommandList4*,FrameWork&,ID3D12RootSignature*,
        ID3D12Resource* materials,D3D12_GPU_DESCRIPTOR_HANDLE extension);
    void RecordConsumption(ID3D12GraphicsCommandList4*,FrameWork&);
    void FinishFrame(ID3D12GraphicsCommandList4*,FrameWork&);
    const Catalog& Source()const{return catalog_;}
    const PartitionedPopulation& PopulationData()const{return population_;}
    const Cuts& SharedCuts()const{return cuts_;}
    ID3D12Resource* Tlas()const{return ptlasStorage_.Get();}
    bool Built()const{return built_;}
};
}
