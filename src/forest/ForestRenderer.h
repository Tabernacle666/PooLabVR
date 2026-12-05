#pragma once
#include "XR.h"
#include "ForestData.h"
namespace OASIS::Forest {
class Renderer {
    struct Buffer {VkBuffer buffer{};VkDeviceMemory memory{};VkDeviceSize size{},allocated{};};
    struct Frame {
        XMFLOAT4X4 vp[2];XMFLOAT4 eyes[2];uint32_t counts[4];float params[4];
    };
    struct Status {uint32_t count,overflow,x,y,z,reserved;};
    static_assert(sizeof(Frame)==192&&sizeof(Status)==24);
    XR& xr_;VkDevice device_{};
    Header header_{};
    uint32_t capacity_{},dispatchWidth_{},selectedClusters_{};
    VkDeviceSize imageAllocation_{};
    std::array<Buffer,10> buffers_{};
    Buffer readback_;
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
};
}
