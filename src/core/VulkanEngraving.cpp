#include "VulkanRenderer.h"
#include "ForestRenderer.h"
#include <cstring>

namespace OASIS {
namespace {
constexpr uint32_t MarkCapacity=4096,SmokeCapacity=24,ContourCapacity=256,CutCapacity=512;
// std430 layout in basalt_engrave.glsl, starting with VkDrawIndirectCommand.
constexpr VkDeviceSize EngravingHeaderBytes=144+80*MarkCapacity+32*SmokeCapacity+48+64*ContourCapacity+16;
constexpr VkDeviceSize CutCandidateBytes=48+16*(2*ContourCapacity+2)+4*12*ContourCapacity;
constexpr VkDeviceSize EngravingBytes=EngravingHeaderBytes+CutCapacity*CutCandidateBytes;

struct Shot {
    XMFLOAT4 origin,direction;
    std::array<uint32_t,4> flags{};
};
struct Eye {
    XMFLOAT4X4 vp;
    XMFLOAT4 eyeTime;
    std::array<uint32_t,4> flags{};
};
static_assert(sizeof(Shot)==48&&sizeof(Eye)==96);

uint32_t PresenceMask(const ScenePresence& presence){
    return (presence.Has(SceneSet::Forest)?1u:0u)|
           (presence.Has(SceneSet::Lamp)?2u:0u)|
           (presence.Has(SceneSet::Hydrant)?4u:0u);
}
}

void VulkanRenderer::CreateEngravingTargets(std::span<const EngravingProp> props,
                                            std::span<const EngravingTriangle> triangles){
    const auto bytes=props.size_bytes()+triangles.size_bytes();
    VkBuffer staging{};
    VkDeviceMemory stagingMemory{};
    Buffer(bytes,VK_BUFFER_USAGE_TRANSFER_SRC_BIT,VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,staging,stagingMemory);
    void* mapped{};
    Vk(vkMapMemory(device_,stagingMemory,0,bytes,0,&mapped),"BASALT target upload");
    std::memcpy(mapped,props.data(),props.size_bytes());
    std::memcpy(static_cast<char*>(mapped)+props.size_bytes(),triangles.data(),triangles.size_bytes());
    vkUnmapMemory(device_,stagingMemory);

    Buffer(bytes,VK_BUFFER_USAGE_TRANSFER_DST_BIT|VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,engravingTargets_,engravingTargetMemory_);
    Buffer(EngravingBytes,VK_BUFFER_USAGE_TRANSFER_DST_BIT|VK_BUFFER_USAGE_STORAGE_BUFFER_BIT|VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT,
           VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,engravingState_,engravingStateMemory_);
    BeginCommands();
    const VkBufferCopy copy{0,0,bytes};
    vkCmdCopyBuffer(command_,staging,engravingTargets_,1,&copy);
    vkCmdFillBuffer(command_,engravingState_,0,EngravingHeaderBytes,0);
    VkMemoryBarrier ready{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
    ready.srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;
    ready.dstAccessMask=VK_ACCESS_SHADER_READ_BIT|VK_ACCESS_SHADER_WRITE_BIT;
    vkCmdPipelineBarrier(command_,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                         0,1,&ready,0,nullptr,0,nullptr);
    SubmitAndWait();
    vkDestroyBuffer(device_,staging,nullptr);
    vkFreeMemory(device_,stagingMemory,nullptr);
}

void VulkanRenderer::CreateEngravingPipelines(){
    const VkDescriptorSetLayoutBinding bindings[]={
        {0,VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,1,VK_SHADER_STAGE_COMPUTE_BIT|VK_SHADER_STAGE_VERTEX_BIT,nullptr},
        {1,VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,1,VK_SHADER_STAGE_COMPUTE_BIT,nullptr}
    };
    VkDescriptorSetLayoutCreateInfo setLayout{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    setLayout.bindingCount=2;
    setLayout.pBindings=bindings;
    Vk(vkCreateDescriptorSetLayout(device_,&setLayout,nullptr,&engravingSetLayout_),"BASALT descriptor layout");
    const VkDescriptorPoolSize size{VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,2};
    VkDescriptorPoolCreateInfo pool{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
    pool.maxSets=1;
    pool.poolSizeCount=1;
    pool.pPoolSizes=&size;
    Vk(vkCreateDescriptorPool(device_,&pool,nullptr,&engravingPool_),"BASALT descriptor pool");
    VkDescriptorSetAllocateInfo set{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
    set.descriptorPool=engravingPool_;
    set.descriptorSetCount=1;
    set.pSetLayouts=&engravingSetLayout_;
    Vk(vkAllocateDescriptorSets(device_,&set,&engravingSet_),"BASALT descriptor set");
    const VkDescriptorBufferInfo infos[]={{engravingState_,0,EngravingBytes},{engravingTargets_,0,VK_WHOLE_SIZE}};
    VkWriteDescriptorSet writes[2]{};
    for(uint32_t i=0;i<2;++i){
        auto& write=writes[i];
        write.sType=VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        write.dstSet=engravingSet_;
        write.dstBinding=i;
        write.descriptorCount=1;
        write.descriptorType=VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        write.pBufferInfo=&infos[i];
    }
    vkUpdateDescriptorSets(device_,2,writes,0,nullptr);

    const VkDescriptorSetLayout layouts[]={forest_->RaySceneLayout(),engravingSetLayout_};
    const VkPushConstantRange shot{VK_SHADER_STAGE_COMPUTE_BIT,0,sizeof(Shot)};
    VkPipelineLayoutCreateInfo layout{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    layout.setLayoutCount=2;
    layout.pSetLayouts=layouts;
    layout.pushConstantRangeCount=1;
    layout.pPushConstantRanges=&shot;
    Vk(vkCreatePipelineLayout(device_,&layout,nullptr,&engravingPickLayout_),"BASALT pick layout");
    const auto cs=Shader(L"shaders/basalt_pick.comp.spv");
    VkComputePipelineCreateInfo pick{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
    pick.stage.sType=VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    pick.stage.stage=VK_SHADER_STAGE_COMPUTE_BIT;
    pick.stage.module=cs;
    pick.stage.pName="main";
    pick.layout=engravingPickLayout_;
    Vk(vkCreateComputePipelines(device_,VK_NULL_HANDLE,1,&pick,nullptr,&engravingPick_),"BASALT pick pipeline");
    vkDestroyShaderModule(device_,cs,nullptr);

    const VkPushConstantRange eye{VK_SHADER_STAGE_VERTEX_BIT,0,sizeof(Eye)};
    layout.setLayoutCount=1;
    layout.pSetLayouts=&engravingSetLayout_;
    layout.pPushConstantRanges=&eye;
    Vk(vkCreatePipelineLayout(device_,&layout,nullptr,&engravingDrawLayout_),"BASALT effect layout");
    const auto vs=Shader(L"shaders/basalt_effect.vert.spv"),fs=Shader(L"shaders/basalt_effect.frag.spv");
    engravingDraw_=Pipeline(vs,fs,BlendMode::Alpha,engravingDrawLayout_);
    vkDestroyShaderModule(device_,vs,nullptr);
    vkDestroyShaderModule(device_,fs,nullptr);
}

void VulkanRenderer::UpdateEngraving(const XRFrame& frame,const ScenePresence& presence){
    const bool firing=frame.basaltFiring&&frame.basaltPose.has_value();
    if(!firing&&!engravingFiring_)return;

    Shot shot{};
    const auto now=frame.input.time;
    if(firing){
        if(!engravingUsed_)engravingEpoch_=now;
        engravingUsed_=true;
        engravingLastShot_=now;
        const auto& pose=*frame.basaltPose;
        const auto axis=Unit(TransformDirection({0,0,1},Matrix(pose)));
        shot.origin={pose.p.x,pose.p.y,pose.p.z,float(now-engravingEpoch_)};
        shot.direction={axis.x,axis.y,axis.z,BasaltYard::BeamReach};
    }
    shot.flags={firing?1u:0u,PresenceMask(presence),uint32_t(frame.input.frameId),uint32_t(frame.input.trackingRevision)};
    engravingFiring_=firing;
    const VkDescriptorSet sets[]={forest_->RaySceneSet(),engravingSet_};
    vkCmdBindPipeline(command_,VK_PIPELINE_BIND_POINT_COMPUTE,engravingPick_);
    vkCmdBindDescriptorSets(command_,VK_PIPELINE_BIND_POINT_COMPUTE,engravingPickLayout_,0,2,sets,0,nullptr);
    vkCmdPushConstants(command_,engravingPickLayout_,VK_SHADER_STAGE_COMPUTE_BIT,0,sizeof(shot),&shot);
    vkCmdDispatch(command_,1,1,1);

    VkMemoryBarrier ready{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
    ready.srcAccessMask=VK_ACCESS_SHADER_WRITE_BIT;
    ready.dstAccessMask=VK_ACCESS_SHADER_READ_BIT|VK_ACCESS_SHADER_WRITE_BIT|VK_ACCESS_INDIRECT_COMMAND_READ_BIT;
    vkCmdPipelineBarrier(command_,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                         VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT|VK_PIPELINE_STAGE_VERTEX_SHADER_BIT|VK_PIPELINE_STAGE_DRAW_INDIRECT_BIT,
                         0,1,&ready,0,nullptr,0,nullptr);
}

void VulkanRenderer::DrawEngraving(const XRFrame& frame,uint32_t eye,const ScenePresence& presence){
    if(!engravingUsed_||(!PresenceMask(presence)&&!engravingFiring_))return;
    const auto& viewer=frame.eyePixels[eye];
    Eye push{frame.vp[eye],{viewer.x,viewer.y,viewer.z,float(frame.input.time-engravingEpoch_)},
             {0,PresenceMask(presence),0,0}};
    vkCmdBindPipeline(command_,VK_PIPELINE_BIND_POINT_GRAPHICS,engravingDraw_);
    vkCmdBindDescriptorSets(command_,VK_PIPELINE_BIND_POINT_GRAPHICS,engravingDrawLayout_,0,1,&engravingSet_,0,nullptr);
    vkCmdPushConstants(command_,engravingDrawLayout_,VK_SHADER_STAGE_VERTEX_BIT,0,sizeof(push),&push);
    vkCmdDrawIndirect(command_,engravingState_,0,1,sizeof(VkDrawIndirectCommand));
    if(presence.Has(SceneSet::Basalt)&&frame.input.time-engravingLastShot_<0.4){
        push.flags[0]=1;
        vkCmdPushConstants(command_,engravingDrawLayout_,VK_SHADER_STAGE_VERTEX_BIT,0,sizeof(push),&push);
        vkCmdDraw(command_,6,SmokeCapacity,0,0);
    }
    if(engravingFiring_){
        push.flags[0]=2;
        vkCmdPushConstants(command_,engravingDrawLayout_,VK_SHADER_STAGE_VERTEX_BIT,0,sizeof(push),&push);
        vkCmdDraw(command_,6,1,0,0);
    }
}

void VulkanRenderer::DestroyEngraving(){
    if(engravingDraw_)vkDestroyPipeline(device_,engravingDraw_,nullptr);
    if(engravingPick_)vkDestroyPipeline(device_,engravingPick_,nullptr);
    if(engravingDrawLayout_)vkDestroyPipelineLayout(device_,engravingDrawLayout_,nullptr);
    if(engravingPickLayout_)vkDestroyPipelineLayout(device_,engravingPickLayout_,nullptr);
    if(engravingPool_)vkDestroyDescriptorPool(device_,engravingPool_,nullptr);
    if(engravingSetLayout_)vkDestroyDescriptorSetLayout(device_,engravingSetLayout_,nullptr);
    if(engravingState_)vkDestroyBuffer(device_,engravingState_,nullptr);
    if(engravingTargets_)vkDestroyBuffer(device_,engravingTargets_,nullptr);
    if(engravingStateMemory_)vkFreeMemory(device_,engravingStateMemory_,nullptr);
    if(engravingTargetMemory_)vkFreeMemory(device_,engravingTargetMemory_,nullptr);
}
}
