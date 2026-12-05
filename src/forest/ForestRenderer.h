#pragma once
#include "XR.h"
#include "ForestData.h"
#include "ForestResidency.h"
namespace OASIS::Forest {
class Renderer {
    struct Buffer {VkBuffer buffer{};VkDeviceMemory memory{};VkDeviceSize size{},allocated{};VkDeviceAddress address{};};
    struct Frame {
        XMFLOAT4X4 vp[2];XMFLOAT4 eyes[2];uint32_t counts[4];float params[4];
    };
    struct Status {uint32_t count,overflow,x,y,z,reserved;};
    static_assert(sizeof(Frame)==192&&sizeof(Status)==24);
    XR& xr_;VkDevice device_{};
    Header header_{};
    uint32_t capacity_{},dispatchWidth_{},selectedClusters_{};
    VkDeviceSize imageAllocation_{};
    std::array<Buffer,15> buffers_{};
    Buffer readback_,source_,tableUpload_;
    Residency residency_;
    struct ClasGroup {
        Group group{};
        uint32_t alphaMask{};
        VkClusterAccelerationStructureTriangleClusterInputNV triangles{};
        VkDeviceSize storageBytes{};
        Buffer storage;
    };
    std::vector<ClasGroup> clasGroups_;
    std::vector<Cluster> clasClusters_;
    Buffer clasInfos_,clasAddresses_,clasSizes_,clasScratch_;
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
        uint32_t species{},level{};
    };
    struct BlasSpecies {
        XMFLOAT4 sphere{};
        uint32_t first{},count{};
    };
    std::vector<BlasVariant> blasVariants_;
    std::vector<BlasSpecies> blasSpecies_;
    Buffer blasInfos_,blasRefs_,blasAddresses_,blasSizes_,blasScratch_;
    uint32_t* blasMetaMap_{};
    uint32_t residentBlas_{},builtBlas_{};
    VkDeviceSize blasAllocation_{};
    void InitBlas(std::span<const Geometry>,std::span<const Group>,std::span<const Cluster>);
    void RetireBlas(VkCommandBuffer);
    void PublishBlas(VkCommandBuffer);
    void MarkBlasRequests(std::span<uint32_t>,std::span<const uint32_t>);
    void DestroyBlas();
    VkDeviceSize sourceVertexOffset_{},sourceIndexOffset_{};
    void* tableMap_{};
    void* frameMap_{};void* statusMap_{};
    VkImage texture_{};VkDeviceMemory textureMemory_{};VkImageView textureView_{};VkSampler sampler_{};
    VkDescriptorSetLayout setLayout_{};VkDescriptorPool pool_{};VkDescriptorSet set_{};
    VkPipelineLayout layout_{};
    VkPipeline select_{},finalize_{},draw_{};
    PFN_vkCmdDrawMeshTasksIndirectEXT drawMesh_{};
    uint32_t MemoryType(uint32_t,VkMemoryPropertyFlags)const;
    Buffer Create(VkDeviceSize,VkBufferUsageFlags,VkMemoryPropertyFlags);
    void Destroy(Buffer&);
    VkShaderModule Shader(const wchar_t*);
    VkPipeline Compute(const wchar_t*);
    void CreateDescriptors();
    void CreatePipelines(VkRenderPass);
    void Upload(VkCommandPool,VkCommandBuffer,VkFence);
    void PublishResidency(VkCommandBuffer);
public:
    Renderer(XR&,VkRenderPass,VkCommandPool,VkCommandBuffer,VkFence);
    ~Renderer();
    Renderer(const Renderer&)=delete;Renderer& operator=(const Renderer&)=delete;
    void Update(const XRFrame&);
    void Select(VkCommandBuffer);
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
    VkDeviceAddress ClasAddressTable()const{return clasAddresses_.address;}
    uint32_t ResidentBlas()const{return residentBlas_;}
    uint32_t BuiltBlas()const{return builtBlas_;}
    VkDeviceSize BlasAllocationBytes()const{return blasAllocation_;}
    VkDeviceAddress BlasAddressTable()const{return blasAddresses_.address;}
    VkBuffer BlasAssignments()const{return buffers_[13].buffer;}
};
}
