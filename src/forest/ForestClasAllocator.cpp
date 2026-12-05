#include "ForestRenderer.h"
#include <cstring>

namespace OASIS::Forest {
namespace {
struct AllocPush {
    uint32_t offset,count,unit,capacity,groups,mode,addressLow,addressHigh;
};
static_assert(sizeof(AllocPush)==32);
VkDeviceAddress Align(VkDeviceAddress a,VkDeviceSize n){return (a+n-1)/n*n;}
void Barrier(VkCommandBuffer cmd,VkPipelineStageFlags src,VkPipelineStageFlags dst,VkAccessFlags from,VkAccessFlags to){
    VkMemoryBarrier m{VK_STRUCTURE_TYPE_MEMORY_BARRIER};m.srcAccessMask=from;m.dstAccessMask=to;
    vkCmdPipelineBarrier(cmd,src,dst,0,1,&m,0,nullptr,0,nullptr);
}
}
void Renderer::InitClasAllocator(VkDeviceSize bytes,VkDeviceSize temporary){
    constexpr auto local=VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT;
    constexpr auto host=VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
    constexpr auto as=VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT|VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_STORAGE_BIT_KHR;
    constexpr auto storage=VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;
    InitSparseClas(bytes);
    clasTemporary_=Create(temporary+clasProps_.clusterByteAlignment-1,as,local);
    clasTemporaryAddress_=Align(clasTemporary_.address,clasProps_.clusterByteAlignment);
    clasRanges_=Create(16+VkDeviceSize(header_.groupCount)*8,storage|VK_BUFFER_USAGE_TRANSFER_DST_BIT|VK_BUFFER_USAGE_TRANSFER_SRC_BIT,local);
    clasStats_=Create(16,VK_BUFFER_USAGE_TRANSFER_DST_BIT,host);
    clasGaps_=Create((VkDeviceSize(header_.groupCount)+1)*8,storage,local);
    clasWork_=Create(VkDeviceSize(header_.groupCount)*2*16,storage,host);
    void* work{};Vk(vkMapMemory(device_,clasWork_.memory,0,VK_WHOLE_SIZE,0,&work),"CLAS work map");clasWorkMap_=static_cast<uint32_t*>(work);
    void* mapped{};Vk(vkMapMemory(device_,clasStats_.memory,0,VK_WHOLE_SIZE,0,&mapped),"CLAS allocator readback");clasStatsMap_=static_cast<const uint32_t*>(mapped);
    std::memset(mapped,0,16);
    std::array<VkDescriptorSetLayoutBinding,5> bindings{};
    for(uint32_t i=0;i<bindings.size();++i)bindings[i]={i,VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,1,VK_SHADER_STAGE_COMPUTE_BIT,nullptr};
    VkDescriptorSetLayoutCreateInfo lc{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};lc.bindingCount=uint32_t(bindings.size());lc.pBindings=bindings.data();
    Vk(vkCreateDescriptorSetLayout(device_,&lc,nullptr,&clasAllocatorSetLayout_),"CLAS allocator descriptor layout");
    VkDescriptorPoolSize size{VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,5};
    VkDescriptorPoolCreateInfo pc{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};pc.maxSets=1;pc.poolSizeCount=1;pc.pPoolSizes=&size;
    Vk(vkCreateDescriptorPool(device_,&pc,nullptr,&clasAllocatorPool_),"CLAS allocator descriptor pool");
    VkDescriptorSetAllocateInfo ai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};ai.descriptorPool=clasAllocatorPool_;ai.descriptorSetCount=1;ai.pSetLayouts=&clasAllocatorSetLayout_;
    Vk(vkAllocateDescriptorSets(device_,&ai,&clasAllocatorSet_),"CLAS allocator descriptor set");
    const Buffer* buffers[]={&clasSizes_,&clasAddresses_,&clasRanges_,&clasGaps_,&clasWork_};
    std::array<VkDescriptorBufferInfo,5> info{};std::array<VkWriteDescriptorSet,5> writes{};
    for(uint32_t i=0;i<5;++i){
        info[i]={buffers[i]->buffer,0,buffers[i]->size};
        writes[i]={VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};writes[i].dstSet=clasAllocatorSet_;writes[i].dstBinding=i;
        writes[i].descriptorCount=1;writes[i].descriptorType=VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;writes[i].pBufferInfo=&info[i];
    }
    vkUpdateDescriptorSets(device_,5,writes.data(),0,nullptr);
    VkPushConstantRange push{VK_SHADER_STAGE_COMPUTE_BIT,0,sizeof(AllocPush)};
    VkPipelineLayoutCreateInfo pl{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};pl.setLayoutCount=1;pl.pSetLayouts=&clasAllocatorSetLayout_;
    pl.pushConstantRangeCount=1;pl.pPushConstantRanges=&push;
    Vk(vkCreatePipelineLayout(device_,&pl,nullptr,&clasAllocatorLayout_),"CLAS allocator pipeline layout");
    auto shader=Shader(L"shaders/forest_clas_allocate.comp.spv");
    VkComputePipelineCreateInfo ci{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
    ci.stage={VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO};ci.stage.stage=VK_SHADER_STAGE_COMPUTE_BIT;ci.stage.module=shader;ci.stage.pName="main";ci.layout=clasAllocatorLayout_;
    Vk(vkCreateComputePipelines(device_,VK_NULL_HANDLE,1,&ci,nullptr,&clasAllocator_),"CLAS allocator pipeline");
    vkDestroyShaderModule(device_,shader,nullptr);
}
uint32_t Renderer::PrepareClasWork(VkCommandBuffer cmd){
    // A single host write after the preceding render fence; the full
    // release/load list remains immutable throughout this submission.
    const uint32_t releaseCount=uint32_t(freeClasGroups_.size());
    const auto& pending=residency_.Pending();
    if(uint64_t(releaseCount)+pending.size()>uint64_t(header_.groupCount)*2)Fail("CLAS work capacity");
    uint32_t slot=0;
    auto append=[&](uint32_t id){
        const auto& g=clasGroups_[id].group;
        auto* dst=clasWorkMap_+slot++*4;dst[0]=id;dst[1]=g.firstCluster;dst[2]=g.clusterCount;dst[3]=0;
    };
    for(auto id:freeClasGroups_)append(id);
    for(const auto& t:pending)append(t.group);
    freeClasGroups_.clear();
    if(releaseCount){
        Barrier(cmd,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,VK_ACCESS_SHADER_WRITE_BIT,VK_ACCESS_SHADER_READ_BIT|VK_ACCESS_SHADER_WRITE_BIT);
        DispatchClasAllocator(cmd,0,0,releaseCount);
        if(pending.empty())BuildClasGaps(cmd); // refresh high water even on release-only frames
    }
    return releaseCount;
}
void Renderer::BuildClasGaps(VkCommandBuffer cmd){
    Barrier(cmd,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_ACCESS_SHADER_WRITE_BIT,VK_ACCESS_TRANSFER_WRITE_BIT);
    vkCmdFillBuffer(cmd,clasRanges_.buffer,8,4,0);
    Barrier(cmd,VK_PIPELINE_STAGE_TRANSFER_BIT|VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
        VK_ACCESS_TRANSFER_WRITE_BIT|VK_ACCESS_SHADER_WRITE_BIT,VK_ACCESS_SHADER_READ_BIT|VK_ACCESS_SHADER_WRITE_BIT);
    DispatchClasAllocator(cmd,1,0,header_.groupCount+1);
}
void Renderer::DispatchClasAllocator(VkCommandBuffer cmd,uint32_t mode,uint32_t offset,uint32_t count){
    if(!count)return;
    AllocPush p{offset,count,clasUnit_,clasEffectiveUnits_,header_.groupCount,mode,
        uint32_t(clasArenaAddress_),uint32_t(clasArenaAddress_>>32)};
    vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_COMPUTE,clasAllocator_);
    vkCmdBindDescriptorSets(cmd,VK_PIPELINE_BIND_POINT_COMPUTE,clasAllocatorLayout_,0,1,&clasAllocatorSet_,0,nullptr);
    vkCmdPushConstants(cmd,clasAllocatorLayout_,VK_SHADER_STAGE_COMPUTE_BIT,0,sizeof(p),&p);
    vkCmdDispatch(cmd,(count+127)/128,1,1);
    Barrier(cmd,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,VK_ACCESS_SHADER_WRITE_BIT,VK_ACCESS_SHADER_READ_BIT|VK_ACCESS_SHADER_WRITE_BIT);
}
void Renderer::ReadClasAllocator(VkCommandBuffer cmd){
    Barrier(cmd,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT|VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT,
        VK_ACCESS_SHADER_WRITE_BIT|VK_ACCESS_TRANSFER_WRITE_BIT,VK_ACCESS_TRANSFER_READ_BIT);
    VkBufferCopy copy{0,0,16};vkCmdCopyBuffer(cmd,clasRanges_.buffer,clasStats_.buffer,1,&copy);
    Barrier(cmd,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_HOST_BIT,VK_ACCESS_TRANSFER_WRITE_BIT,VK_ACCESS_HOST_READ_BIT);
}
void Renderer::CheckClasAllocator(){
    clasUsedUnits_=clasStatsMap_[0];clasHighWater_=clasStatsMap_[2];
    if(clasStatsMap_[1]||clasUsedUnits_>clasHighWater_||clasHighWater_>clasEffectiveUnits_)Fail("CLAS GPU allocator invariant");
}
void Renderer::DestroyClasAllocator(){
    if(clasAllocator_)vkDestroyPipeline(device_,clasAllocator_,nullptr);
    if(clasAllocatorLayout_)vkDestroyPipelineLayout(device_,clasAllocatorLayout_,nullptr);
    if(clasAllocatorPool_)vkDestroyDescriptorPool(device_,clasAllocatorPool_,nullptr);
    if(clasAllocatorSetLayout_)vkDestroyDescriptorSetLayout(device_,clasAllocatorSetLayout_,nullptr);
    if(clasStatsMap_)vkUnmapMemory(device_,clasStats_.memory);
    if(clasWorkMap_)vkUnmapMemory(device_,clasWork_.memory);
    Destroy(clasWork_);Destroy(clasGaps_);
    Destroy(clasStats_);Destroy(clasRanges_);Destroy(clasTemporary_);DestroySparseClas();
}
}
