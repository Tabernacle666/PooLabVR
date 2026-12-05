#pragma once
#include "XR.h"
#include "ForestData.h"
#include "ForestResidency.h"
#include "WorldClock.h"
#include "ShuttleLights.h"
namespace OASIS::Forest {
class Renderer {
    struct Buffer {VkBuffer buffer{};VkDeviceMemory memory{};VkDeviceSize size{},allocated{};VkDeviceAddress address{};};
    struct Frame {
        XMFLOAT4X4 vp[2];XMFLOAT4 eyes[2];uint32_t counts[4];float params[4];uint32_t ptlas[4];float ground[4];XMFLOAT4 lamp,bikeLamp,bikeAxis,fogLayer,fogTint,atcLamp,atcAxis;ShuttleLights shuttle;
    };
    struct Status {uint32_t count,overflow,activePartitions,activeInstances;};
    static_assert(sizeof(Frame)==416&&sizeof(Status)==16);
    XR& xr_;VkDevice device_{};
    Header header_{};
    uint32_t selectedClusters_{};
    VkDeviceSize imageAllocation_{};
    std::array<Buffer,15> buffers_{};
    Buffer readback_,source_,tableUpload_;
    Residency residency_;
    struct ClasGroup {
        Group group{};
        uint32_t alphaMask{};
        VkClusterAccelerationStructureTriangleClusterInputNV triangles{};
        VkDeviceSize storageBytes{};
        bool resident{};
    };
    std::vector<ClasGroup> clasGroups_;
    std::vector<Cluster> clasClusters_;
    Buffer clasInfos_,clasAddresses_,clasSizes_,clasScratch_;
    Buffer clasArena_,clasTemporary_,clasTemporaryAddresses_,clasRanges_,clasStats_,clasGaps_,clasWork_;
    uint32_t* clasWorkMap_{};
    VkDeviceSize clasTemporaryStride_{};
    static constexpr uint32_t ClasBatch=32;
    VkDeviceAddress clasArenaAddress_{},clasTemporaryAddress_{};
    uint32_t clasUnit_{},clasArenaUnits_{},clasUsedUnits_{},clasEffectiveUnits_{},clasHighWater_{};
    VkDeviceSize clasSparseAlignment_{},clasSparseLimit_{},clasSparsePrefix_{};
    uint32_t clasSparseMemoryType_{};
    VkFence clasSparseFence_{};
    std::vector<VkDeviceMemory> clasSparseMemory_;
    void InitSparseClas(VkDeviceSize);
    void EnsureClasBacking();
    void DestroySparseClas();
    VkDescriptorSetLayout clasAllocatorSetLayout_{};
    VkDescriptorPool clasAllocatorPool_{};
    VkDescriptorSet clasAllocatorSet_{};
    VkPipelineLayout clasAllocatorLayout_{};
    VkPipeline clasAllocator_{};
    const uint32_t* clasStatsMap_{};
    std::vector<uint32_t> retiredClasGroups_,freeClasGroups_;
    void InitClasAllocator(VkDeviceSize,VkDeviceSize);
    uint32_t PrepareClasWork(VkCommandBuffer);
    void BuildClasGaps(VkCommandBuffer);
    void DispatchClasAllocator(VkCommandBuffer,uint32_t mode,uint32_t offset,uint32_t count);
    void ReadClasAllocator(VkCommandBuffer);
    void CheckClasAllocator();
    void DestroyClasAllocator();
    VkClusterAccelerationStructureBuildTriangleClusterInfoNV* clasInfoMap_{};
    VkPhysicalDeviceClusterAccelerationStructurePropertiesNV clasProps_{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_CLUSTER_ACCELERATION_STRUCTURE_PROPERTIES_NV};
    PFN_vkGetClusterAccelerationStructureBuildSizesNV clasGetSizes_{};
    PFN_vkCmdBuildClusterAccelerationStructureIndirectNV clasBuild_{};
    uint32_t residentClas_{},builtClas_{};
    VkDeviceSize clasAllocation_{};
    void InitClas(std::span<const Geometry>,std::span<const Group>,std::span<const Cluster>);
    void PublishClas(VkCommandBuffer);
    void DestroyClas();
    // NVIDIA discrete cached BLAS, shared by all compatible tree instances.
    struct BlasVariant {
        std::vector<uint32_t> clusters,groups;
        VkClusterAccelerationStructureClustersBottomLevelInputNV input{};
        Buffer storage;
        VkDeviceSize storageBytes{};
        float error{};
        uint32_t species{},level{};bool merged{};
    };
    struct BlasSpecies {
        XMFLOAT4 sphere{};
        uint32_t first{},count{},mergedIndex{Invalid};
        std::vector<uint32_t> groups;
    };
    std::vector<BlasVariant> blasVariants_;
    std::vector<BlasSpecies> blasSpecies_;
    Buffer blasInfos_,blasRefs_,blasAddresses_,blasSizes_,blasScratch_;
    uint32_t* blasMetaMap_{};
    VkClusterAccelerationStructureBuildClustersBottomLevelInfoNV* blasInfoMap_{};
    Buffer mergeDemand_;
    // Hit-driven streaming: per-frame cone samples, double-buffered
    // propagated history, persistent reverse DAG links and eligibility.
    Buffer hitSamples_,hitHistory_,hitLinks_,hitDemand_;
    VkPipeline hitPropagate_{},hitResolve_{};
    uint32_t hitGroups_{},hitEligibleGroups_{};
    // Cone-qualified camera demand, closed over all coarser DAG parents.
    std::vector<uint32_t> hitCut_;
    bool hitCutChanged_{};
    void InitHitStreaming(std::span<const Group>,std::span<const Cluster>);
    void ResolveHits(VkCommandBuffer);
    void DestroyHitStreaming();
    uint32_t residentMerged_{},builtMerged_{};
    void RefreshMergedCuts(VkCommandBuffer);
    uint32_t residentBlas_{},builtBlas_{};
    VkDeviceSize blasAllocation_{};
    void InitBlas(std::span<const Geometry>,std::span<const Group>,std::span<const Cluster>);
    bool RetireBlas(VkCommandBuffer);
    bool PublishBlas(VkCommandBuffer);
    void MarkBlasRequests(std::span<uint32_t>,std::span<const uint32_t>);
    void DestroyBlas();
    std::array<Buffer,2> tlasStorage_;
    Buffer tlasScratch_,previousBlas_,ptlasOps_;
    std::array<VkDeviceAddress,2> tlasAddress_{};
    VkDeviceAddress tlasScratchAddress_{};
    VkPartitionedAccelerationStructureInstancesInputNV ptlasInput_{VK_STRUCTURE_TYPE_PARTITIONED_ACCELERATION_STRUCTURE_INSTANCES_INPUT_NV};
    PFN_vkCmdBuildPartitionedAccelerationStructuresNV buildPtlas_{};
    // Contiguous partition-sorted instance ranges; active 1024-instance
    // blocks are compacted on-device for indirect classification/assignment.
    struct Partition {
        XMFLOAT4 lo,hi;
        uint32_t range[4]{},demand[4]{},state[4]{};
    };
    struct Bounds {XMFLOAT4 lo,hi;};
    static_assert(sizeof(Bounds)==32);
    static_assert(sizeof(Partition)==80);
    Buffer partitionData_,partitionUpload_,activeBlocks_,partitionDispatch_;
    VkPipeline partitionSetup_{},partitionAggregate_{};
    uint32_t partitionFrame_{},activePartitions_{},activeInstances_{};
    void InitPartitions(std::span<Instance>,std::span<const Bounds>);
    bool ptlasBuilt_{};
    uint32_t ptlasUpdates_{},partitionCount_{};
    std::vector<Buffer> retiredBlas_;
    void ReleaseRetired();
    VkPipeline assign_{},ptlasFinalize_{};
    uint32_t tlasBuilds_{};
    std::vector<uint32_t> requests_;
    void InitTlas(std::span<const Geometry>,std::span<const char> vertices,std::span<Instance>);
    void ReleaseTlasInitArgs();
    void BuildTlas(VkCommandBuffer,bool curved);
    void DestroyTlas();
    VkDeviceSize sourceVertexOffset_{},sourceIndexOffset_{};
    void* tableMap_{};
    void* frameMap_{};void* statusMap_{};
    VkImage texture_{};VkDeviceMemory textureMemory_{};VkImageView textureView_{};VkSampler sampler_{};
    VkDescriptorSetLayout setLayout_{};VkDescriptorPool pool_{};VkDescriptorSet set_{};
    VkPipelineLayout layout_{};
    VkPipeline select_{},draw_{};
    uint32_t MemoryType(uint32_t,VkMemoryPropertyFlags)const;
    Buffer Create(VkDeviceSize,VkBufferUsageFlags,VkMemoryPropertyFlags);
    void Destroy(Buffer&);
    VkShaderModule Shader(const wchar_t*);
    VkPipeline Compute(const wchar_t*);
    void CreateDescriptors();
    void CreatePipelines(VkRenderPass);
    void Upload(VkCommandPool,VkCommandBuffer,VkFence);
    bool PublishResidency(VkCommandBuffer);
    void Update(const XRFrame&,bool reclassify,bool curved,CycleLight light,XMFLOAT4 lamp,XMFLOAT4 bikeLamp,XMFLOAT4 bikeAxis,XMFLOAT4 fogLayer,XMFLOAT4 fogTint,XMFLOAT4 atcLamp,XMFLOAT4 atcAxis,const ShuttleLights& shuttle);
public:
    VkDescriptorSetLayout SetLayout()const{return setLayout_;}
    VkDescriptorSet Set()const{return set_;}
    VkDescriptorImageInfo SurfaceAtlas() const {return {sampler_,textureView_,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};}
    Renderer(XR&,VkRenderPass,VkCommandPool,VkCommandBuffer,VkFence);
    ~Renderer();
    Renderer(const Renderer&)=delete;Renderer& operator=(const Renderer&)=delete;
    void Select(VkCommandBuffer,const XRFrame&,bool refreshView,bool curved,CycleLight light,XMFLOAT4 lamp,XMFLOAT4 bikeLamp,XMFLOAT4 bikeAxis,XMFLOAT4 fogLayer,XMFLOAT4 fogTint,XMFLOAT4 atcLamp,XMFLOAT4 atcAxis,const ShuttleLights& shuttle);
    void Draw(VkCommandBuffer,uint32_t eye);
    void ReadStatus(VkCommandBuffer);
    void CheckStatus();
    const Header& Info()const{return header_;}
    uint32_t SelectedClusters()const{return selectedClusters_;}
    VkDeviceSize ResidentBytes()const;
    uint32_t ResidentGroups()const{return residency_.Resident();}
    uint32_t PersistentGroups()const{return residency_.Persistent();}
    uint32_t GroupsLoaded()const{return residency_.Loaded();}
    uint32_t GroupsUnloaded()const{return residency_.Unloaded();}
    uint64_t ResidentPayloadBytes()const{return residency_.PayloadBytes();}
    uint64_t UploadedGroupBytes()const{return residency_.UploadedBytes();}
    uint32_t ResidentClas()const{return residentClas_;}
    uint32_t BuiltClas()const{return builtClas_;}
    VkDeviceSize ClasAllocationBytes()const{return clasAllocation_;}
    VkDeviceSize ClasUsedBytes()const{return VkDeviceSize(clasUsedUnits_)*clasUnit_;}
    VkDeviceSize ClasVirtualBytes()const{return VkDeviceSize(clasArenaUnits_)*clasUnit_;}
    VkDeviceAddress ClasAddressTable()const{return clasAddresses_.address;}
    uint32_t ResidentBlas()const{return residentBlas_;}
    uint32_t BuiltBlas()const{return builtBlas_;}
    uint32_t HitGroups()const{return hitGroups_;}
    uint32_t HitEligibleGroups()const{return hitEligibleGroups_;}
    uint32_t ResidentMerged()const{return residentMerged_;}
    uint32_t BuiltMerged()const{return builtMerged_;}
    VkDeviceSize BlasAllocationBytes()const{return blasAllocation_;}
    VkDeviceAddress BlasAddressTable()const{return blasAddresses_.address;}
    VkBuffer BlasAssignments()const{return buffers_[13].buffer;}
    uint32_t TlasInstances()const{return header_.instanceCount;}
    uint32_t TlasBuilds()const{return tlasBuilds_;}
    uint32_t PtlasUpdates()const{return ptlasUpdates_;}
    uint32_t Partitions()const{return partitionCount_;}
    uint32_t ActivePartitions()const{return activePartitions_;}
    uint32_t ActiveInstances()const{return activeInstances_;}
    VkDeviceSize TlasAllocationBytes()const{return tlasStorage_[0].allocated+tlasStorage_[1].allocated+tlasScratch_.allocated+buffers_[7].allocated+previousBlas_.allocated+ptlasOps_.allocated;}
};
}
