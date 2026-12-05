#pragma once
#include "XR.h"
#include <filesystem>
#include <memory>
#include "ForestTelemetry.h"
#include "ForestFireflies.h"
#include "BasaltYard.h"
#include "ScenePresence.h"

namespace OASIS {
std::filesystem::path RuntimeFile(const wchar_t* relative);

namespace Forest {class Renderer;}
class VulkanRenderer {
    std::unique_ptr<Forest::Renderer> forest_;
    struct Vertex {XMFLOAT3 position,normal;XMFLOAT4 color;XMFLOAT3 emission; XMFLOAT2 uv{}; int32_t layer{-1};};
    struct Range {uint32_t first{},count{};};
    struct Model {Range solid,glass;};
    struct Push {XMFLOAT4X4 mvp,model;};
    static_assert(sizeof(Push)==128);
    XR& xr_;
    VkDevice device_{};
    VkRenderPass pass_{};
    VkPipelineLayout layout_{};
    VkDescriptorSetLayout surfaceLayout_{};
    VkDescriptorPool surfacePool_{};
    VkDescriptorSet surfaceSet_{};
    VkPipeline solid_{},glass_{};
    VkCommandPool commands_{};
    VkCommandBuffer command_{};
    VkFence fence_{};
    VkBuffer geometry_{};
    VkDeviceMemory memory_{};
    VkDeviceSize indexOffset_{};
    std::vector<VkImageView> colorViews_,depthViews_;
    std::vector<VkFramebuffer> framebuffers_;
    Range ground_;
    Model tool_,left_,right_,basalt_;
    std::array<Model,BasaltYard::Targets.size()> targets_;
    uint32_t textureLayers_{};
    PresenceMenu displayedMenu_;
    bool forestWasDrawn_{true};
    ForestTelemetry telemetry_;
    const bool night_;
    ForestFireflies fireflies_;
    VkPipeline fireflyPipeline_{};
    VkBuffer fireflyBuffer_{};
    VkDeviceMemory fireflyMemory_{};
    Vertex* fireflyMap_{};
    uint32_t fireflyVertices_{};
    VkQueryPool timestamps_{};
    uint32_t timestampBits_{};
    float timestampPeriod_{};
    VkBuffer textBuffer_{};
    VkDeviceMemory textMemory_{};
    Vertex* textMap_{};
    uint32_t textVertices_{};
    RenderMeasurement measurement_{};
    bool captureRequested_{},captureReady_{};
    VkBuffer captureBuffer_{};VkDeviceMemory captureMemory_{};
    void RecordScreenshot(const XRFrame&);
    void CreateTelemetry();
    void UpdateTool(const PresenceMenu&);
    void DrawToolText(FXMMATRIX model,CXMMATRIX vp);
    void UpdateFireflies(const XRFrame&);
    void DrawFireflies(FXMMATRIX vp);
    void ReadTiming();

    uint32_t MemoryType(uint32_t,VkMemoryPropertyFlags) const;
    void Buffer(VkDeviceSize,VkBufferUsageFlags,VkMemoryPropertyFlags,VkBuffer&,VkDeviceMemory&);
    void BeginCommands();
    void SubmitAndWait();
    void CreateGeometry();
    void CreateTargets();
    void CreatePipelines();
    VkShaderModule Shader(const wchar_t*);
    enum class BlendMode {Opaque,Alpha,Additive};
    VkPipeline Pipeline(VkShaderModule,VkShaderModule,BlendMode);
    void Draw(const Range&,FXMMATRIX model,CXMMATRIX vp);
public:
    VulkanRenderer(XR&,const Forest::CanopyLibrary&,bool night);
    ~VulkanRenderer();
    VulkanRenderer(const VulkanRenderer&)=delete;
    VulkanRenderer& operator=(const VulkanRenderer&)=delete;
    void Render(XRFrame&,const ScenePresence&);
    void ObserveFrame(const XRFrame&,const PresenceMenu&);
    void FinishTelemetry();
    void RequestScreenshot(){captureRequested_=true;}
    void SaveScreenshot();
};
}
