#pragma once
#include "Mg2Ptlas.h"
#include <functional>
#include <array>
#include <memory>
#include <map>
#include <unordered_set>
namespace OASIS::MG2 {
using ShaderLoader=std::function<std::vector<std::byte>(const wchar_t*)>;

struct Publication {
    std::vector<ComPtr<ID3D12Resource>> uploads,retiredBlas;
    ComPtr<ID3D12Resource> renderCenters,traceTranslations;
    ComPtr<ID3D12Resource> previousInstances,previousPartitions;
    std::vector<uint32_t> retiredBlocks;
    uint32_t translationCount{};
    uint64_t writeSlots{},operationSlots{};
    float lightSpan{};
    ObjectStream::Clock::time_point requested{};
    bool forceClassification{};
    std::array<uint32_t,ModelSlots> changedFixedFrom{};
    uint32_t changedMergedModels{};
};
struct ComputePasses {
    ComPtr<ID3D12RootSignature> root;
    std::vector<ComPtr<ID3D12PipelineState>> pso;
};
struct Mg2Frame {
    float vp[2][16]{},eyes[2][4]{};
    uint32_t counts[4]{};
    float params[4]{};
    uint32_t ptlas[4]{};
    uint32_t changedFixedFrom[ModelSlots]{},changedMergedModels[4]{};
    float fogAir[4]{},fogOptics[4]{};
};
static_assert(sizeof(Mg2Frame)==384);
struct Mg2RayFrame {
    float vp[2][16]{},eyes[2][4]{};
    uint32_t dimensions[4]{};
    float params[4]{},sunPosition[4]{},illumination[4]{};
    float traceOrigin[4]{};
    float fogAir[4]{},fogOptics[4]{};
};
static_assert(sizeof(Mg2RayFrame)==272);
struct FrameWork {
    Publication publication;
    ComPtr<ID3D12Resource> feedback;
    uint64_t serial{};
    uint32_t selected{};
    bool readbackPending{},publishDue{};
    UINT64 rayConstants{},hitConstants{};
};
class Engine {
    ID3D12Device5* device_{};
    Catalog catalog_;
    Residency residency_;
    Cuts cuts_;
    PartitionedPopulation population_;
    WorldPoint accelerationOrigin_{};
    std::shared_ptr<const Population> source_;
    std::vector<uint32_t> dirtyPoses_;
    void AdvancePages(Publication&,WorldPoint,const Mg2RayFrame&);
    void PublishPages(ID3D12GraphicsCommandList4*,Publication&);
    AccelerationPlan acceleration_;
    PtlasPlan ptlas_;
    SparseClasArena arena_;
    SparseGpuArena vertexArena_,indexArena_;
    std::vector<uint32_t> hitCut_;
    std::vector<std::array<uint32_t,4>> publishedBlasMetadata_;
    std::vector<ComPtr<ID3D12Resource>> sharedBlas_;
    ComputePasses allocator_,select_,assign_,hit_;
    ComPtr<ID3D12Resource> scratch_,temporary_,sizes_,temporaryAddresses_,clasAddresses_,ranges_,gaps_,refs_,
        blasScratch_,blasAddresses_,blasSizes_;
    ComPtr<ID3D12Resource> geometry_,groups_,clusters_,nodes_,vertices_,indices_,instances_,resident_,groupGeometry_,
        partitions_,metadata_,blocks_,dispatch_,status_,assignments_,groupDemand_,speciesDemand_,mergedDemand_,previous_,
        ptlasStorage_,ptlasScratch_,ptlasArgs_,operations_,samples_,history_,eligible_,links_;
    ComPtr<ID3D12CommandSignature> dispatchSignature_;
    bool built_{};
    uint64_t lastPublicationSerial_{},lastFeedbackSerial_{};
    uint32_t highWater_{};
    float lastError_{};
    bool cutChanged_{};
    ClasBuffers Clas()const;
    void PublishPoses(ID3D12GraphicsCommandList4*,Publication&);
public:

    Publication Initialize(ID3D12Device5*,ID3D12CommandQueue*,ID3D12GraphicsCommandList4*,
        const SceneData&,std::shared_ptr<const Population>,const ShaderLoader&);

    bool SetOrientation(uint32_t id,float yaw,float pitch,float roll);

    Publication Publish(ID3D12CommandQueue*,ID3D12GraphicsCommandList4*,uint32_t highWater);
    void SelectAndBuild(ID3D12GraphicsCommandList4*,const Mg2Frame&,Publication&);

    void CollectFeedback(FrameWork&);

    void CollectFrame(FrameWork&);

    bool PrepareFrame(FrameWork&,const Mg2RayFrame&,WorldPoint player);
    void BeginFrame(ID3D12CommandQueue*,ID3D12GraphicsCommandList4*,FrameWork&,
        const Mg2RayFrame&);
    void BindRay(ID3D12GraphicsCommandList4*,FrameWork&,ID3D12RootSignature*,
        D3D12_GPU_DESCRIPTOR_HANDLE extension);
    void FinishFrame(ID3D12GraphicsCommandList4*,FrameWork&);
    const Catalog& Source()const{return catalog_;}
    const PartitionedPopulation& PopulationData()const{return population_;}
    const Cuts& SharedCuts()const{return cuts_;}
    ID3D12Resource* Tlas()const{return ptlasStorage_.Get();}
    bool Built()const{return built_;}
};
}
