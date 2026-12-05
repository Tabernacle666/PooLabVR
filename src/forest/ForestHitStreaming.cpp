#include "ForestRenderer.h"
#include <cstring>

namespace OASIS::Forest {
namespace {
void Barrier(VkCommandBuffer cmd,VkPipelineStageFlags src,VkPipelineStageFlags dst,VkAccessFlags from,VkAccessFlags to){
    VkMemoryBarrier m{VK_STRUCTURE_TYPE_MEMORY_BARRIER};m.srcAccessMask=from;m.dstAccessMask=to;
    vkCmdPipelineBarrier(cmd,src,dst,0,1,&m,0,nullptr,0,nullptr);
}
}
void Renderer::InitHitStreaming(std::span<const Group> groups,std::span<const Cluster> clusters){
    // The baked DAG provides exact coarser/finer dependency links. Store
    // reverse adjacency once, including for nonresident geometry.
    std::vector<std::vector<uint32_t>> parents(groups.size());
    for(uint32_t g=0;g<groups.size();++g){
        const auto& group=groups[g];
        for(uint32_t j=0;j<group.clusterCount;++j){
            auto finer=clusters[group.firstCluster+j].refinedGroup;
            if(finer!=Invalid)parents.at(finer).push_back(g);
        }
    }
    std::vector<uint32_t> links(groups.size()*2);
    for(uint32_t g=0;g<groups.size();++g){
        auto& p=parents[g];std::sort(p.begin(),p.end());p.erase(std::unique(p.begin(),p.end()),p.end());
        links[g*2]=uint32_t(links.size());links[g*2+1]=uint32_t(p.size());
        links.insert(links.end(),p.begin(),p.end());
    }
    constexpr auto local=VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT;
    constexpr auto host=VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
    constexpr auto storage=VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;
    hitSamples_=Create(VkDeviceSize(groups.size())*4,storage|VK_BUFFER_USAGE_TRANSFER_DST_BIT,local);
    hitHistory_=Create(VkDeviceSize(groups.size())*32,storage|VK_BUFFER_USAGE_TRANSFER_DST_BIT,local);
    hitDemand_=Create(VkDeviceSize(groups.size())*4,storage|VK_BUFFER_USAGE_TRANSFER_SRC_BIT,local);
    hitLinks_=Create(VkDeviceSize(links.size())*4,storage,host);
    hitCut_.assign(groups.size(),0u);residency_.CompleteDemand(hitCut_);
    void* mapped{};Vk(vkMapMemory(device_,hitLinks_.memory,0,VK_WHOLE_SIZE,0,&mapped),"Forest hit links map");
    std::memcpy(mapped,links.data(),size_t(hitLinks_.size));vkUnmapMemory(device_,hitLinks_.memory);
}
void Renderer::ResolveHits(VkCommandBuffer cmd){
    // Both eye passes are complete; consume their joint closest-hit signal.
    // The previous propagation buffer is immutable during the first pass.
    Barrier(cmd,VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT|VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT|VK_PIPELINE_STAGE_TRANSFER_BIT,
        VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,VK_ACCESS_SHADER_WRITE_BIT|VK_ACCESS_TRANSFER_WRITE_BIT,VK_ACCESS_SHADER_READ_BIT|VK_ACCESS_SHADER_WRITE_BIT);
    vkCmdBindDescriptorSets(cmd,VK_PIPELINE_BIND_POINT_COMPUTE,layout_,0,1,&set_,0,nullptr);
    vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_COMPUTE,hitPropagate_);
    vkCmdDispatch(cmd,(header_.groupCount+127)/128,1,1);
    Barrier(cmd,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
        VK_ACCESS_SHADER_WRITE_BIT,VK_ACCESS_SHADER_READ_BIT|VK_ACCESS_SHADER_WRITE_BIT);
    vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_COMPUTE,hitResolve_);
    vkCmdDispatch(cmd,(header_.groupCount+127)/128,1,1);
    Barrier(cmd,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_ACCESS_SHADER_WRITE_BIT,VK_ACCESS_TRANSFER_READ_BIT);
}
void Renderer::DestroyHitStreaming(){
    if(hitPropagate_)vkDestroyPipeline(device_,hitPropagate_,nullptr);
    if(hitResolve_)vkDestroyPipeline(device_,hitResolve_,nullptr);
    Destroy(hitSamples_);Destroy(hitHistory_);Destroy(hitLinks_);Destroy(hitDemand_);
}
}
