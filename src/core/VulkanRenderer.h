#pragma once
#include "XR.h"
#include <filesystem>
#include <memory>
#include "ForestTelemetry.h"
#include "ForestFireflies.h"
#include "ScenePresence.h"
#include "OasisCampus.h"
#include "ShuttleLights.h"

namespace OASIS {
std::filesystem::path RuntimeFile(const wchar_t* relative);

namespace Forest {class Renderer;}
class VulkanBike;
class VulkanShuttle;
class VulkanRenderer {
    std::unique_ptr<Forest::Renderer> forest_;
    struct Vertex {XMFLOAT3 position,normal;XMFLOAT4 color;XMFLOAT3 emission;XMFLOAT2 optics{1.f,0.f};};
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
    struct SceneLight { XMFLOAT4 light,viewer,lamp,bikeLamp,bikeAxis,fogLayer,fogTint,atcLamp,atcAxis; ShuttleLights shuttle; };
    static_assert(sizeof(SceneLight)==224);
    VkBuffer lightBuffer_{};
    VkDeviceMemory lightMemory_{};
    SceneLight* lightMap_{};
    std::array<Model,2> exterior_;
    std::array<VulkanBike*,2> vehicles_;
    std::array<std::vector<Model>,2> vehicleModels_;
    VulkanShuttle& shuttle_;
    Model shuttleHull_;
    std::array<std::vector<std::array<XMFLOAT3,3>>,2> shuttleCanopies_;
    std::array<Model,29> shuttleModules_;
    XMFLOAT3 lampSocket_{.886f,3.565f,0.f};
    VkPipeline solid_{},glass_{};
    VkCommandPool commands_{};
    VkCommandBuffer command_{};
    VkFence fence_{};
    VkBuffer geometry_{};
    VkDeviceMemory memory_{};
    VkDeviceSize indexOffset_{};
    std::vector<VkImageView> colorViews_,depthViews_;
    std::vector<VkFramebuffer> framebuffers_;
    std::array<Range,2> ground_;
    enum class Furniture { Monitor, DeskChair, Armchair, CoffeeTable, Count };
    struct Prop { XMFLOAT3 position; float yaw; Furniture type; };
    struct CampusSite { Range distant; Model rooms; std::vector<Prop> props; };
    std::array<CampusSite,Campus::Sites.size()> campus_;
    std::array<Model,size_t(Furniture::Count)> furniture_;
    bool curvedWasDrawn_{};
    Model tool_,left_,right_;
    ForestTelemetry telemetry_;
    PresenceMenu displayedMenu_;
    bool forestWasDrawn_{true};
    CycleLight cycleLight_{};
    XMFLOAT3 toolViewer_{};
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
    void UpdateFireflies(const XRFrame&,bool curved);
    void DrawFireflies(FXMMATRIX vp);
    void ReadTiming();
    void CollectForestMeasurement(bool enabled);

    uint32_t MemoryType(uint32_t,VkMemoryPropertyFlags) const;
    void Buffer(VkDeviceSize,VkBufferUsageFlags,VkMemoryPropertyFlags,VkBuffer&,VkDeviceMemory&);
    void BeginCommands();
    void SubmitAndWait();
    void CreateGeometry();
    void AppendCampus(std::vector<Vertex>&,std::vector<uint32_t>&);
    void AppendCampusRooms(std::vector<Vertex>&,std::vector<uint32_t>&);
    void CreateTargets();
    void CreatePipelines();
    VkShaderModule Shader(const wchar_t*);
    enum class BlendMode {Opaque,Alpha,Additive};
    VkPipeline Pipeline(VkShaderModule,VkShaderModule,BlendMode);
    void Draw(const Range&,FXMMATRIX model,CXMMATRIX vp);
public:
    VulkanRenderer(XR&,const Forest::CanopyLibrary&,VulkanBike&,VulkanBike&,VulkanShuttle&);
    ~VulkanRenderer();
    VulkanRenderer(const VulkanRenderer&)=delete;
    VulkanRenderer& operator=(const VulkanRenderer&)=delete;
    void Render(XRFrame&,const WorldSettings&,CycleLight);
    void ObserveFrame(const XRFrame&,const PresenceMenu&);
    void FinishTelemetry();
    void RequestScreenshot(){captureRequested_=true;}
    void SaveScreenshot();
};
}
