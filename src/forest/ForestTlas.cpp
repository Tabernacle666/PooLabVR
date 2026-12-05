#include "ForestRenderer.h"
#include <cstring>
#include <cmath>
#include <cstddef>

namespace OASIS::Forest {
namespace {
template<typename T> T Proc(VkDevice device,const char* name){
    auto p=reinterpret_cast<T>(vkGetDeviceProcAddr(device,name));if(!p)Fail(name);return p;
}
void Barrier(VkCommandBuffer cmd,VkPipelineStageFlags src,VkPipelineStageFlags dst,VkAccessFlags from,VkAccessFlags to){
    VkMemoryBarrier m{VK_STRUCTURE_TYPE_MEMORY_BARRIER};m.srcAccessMask=from;m.dstAccessMask=to;
    vkCmdPipelineBarrier(cmd,src,dst,0,1,&m,0,nullptr,0,nullptr);
}
VkDeviceAddress Align(VkDeviceAddress a){return (a+255u)&~VkDeviceAddress(255u);}
}
void Renderer::InitTlas(std::span<const Geometry> geometries,std::span<Instance> instances){
    // NVIDIA vk_lod_clusters docs/partitions_and_ptlas.md and
    // src/partitioned_acceleration_structures.cpp, 5da505b45074243de8656f8f05ae63b64cec2211.
    // Derived spatial grid; membership is fixed for this static forest.
    static_assert(sizeof(VkPartitionedAccelerationStructureWriteInstanceDataNV)==104);
    static_assert(offsetof(VkPartitionedAccelerationStructureWriteInstanceDataNV,explicitAABB)==48);
    static_assert(offsetof(VkPartitionedAccelerationStructureWriteInstanceDataNV,instanceID)==72);
    static_assert(offsetof(VkPartitionedAccelerationStructureWriteInstanceDataNV,partitionIndex)==92);
    static_assert(offsetof(VkPartitionedAccelerationStructureWriteInstanceDataNV,accelerationStructure)==96);
    static_assert(sizeof(VkPartitionedAccelerationStructureUpdateInstanceDataNV)==16);
    static_assert(offsetof(VkPartitionedAccelerationStructureUpdateInstanceDataNV,accelerationStructure)==8);
    static_assert(sizeof(VkBuildPartitionedAccelerationStructureIndirectCommandNV)==24);
    auto getSizes=Proc<PFN_vkGetPartitionedAccelerationStructuresBuildSizesNV>(device_,"vkGetPartitionedAccelerationStructuresBuildSizesNV");
    buildPtlas_=Proc<PFN_vkCmdBuildPartitionedAccelerationStructuresNV>(device_,"vkCmdBuildPartitionedAccelerationStructuresNV");
    VkPhysicalDevicePartitionedAccelerationStructurePropertiesNV p{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PARTITIONED_ACCELERATION_STRUCTURE_PROPERTIES_NV};
    VkPhysicalDeviceProperties2 props{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2};props.pNext=&p;
    vkGetPhysicalDeviceProperties2(xr_.PhysicalDevice(),&props);
    if(!p.maxPartitionCount||header_.instanceCount>0x1000000u)Fail("Forest PTLAS instance/partition limit");
    constexpr uint32_t target=1024;
    const uint32_t limit=uint32_t(std::sqrt(double(p.maxPartitionCount)));
    const uint32_t side=std::max(1u,std::min(limit,uint32_t(std::ceil(std::sqrt(double(instances.size())/target)))));
    std::vector<uint32_t> counts(size_t(side)*side,0u);
    for(auto& i:instances){
        auto cell=[&](float v){return uint32_t(std::clamp(int((v+5000.f)*(float(side)/10000.f)),0,int(side)-1));};
        i.pad[0]=cell(i.z)*side+cell(i.x);++counts[i.pad[0]];
    }
    std::vector<uint32_t> remap(counts.size(),Invalid);
    uint32_t largest=0;
    for(uint32_t i=0;i<counts.size();++i)if(counts[i]){
        remap[i]=partitionCount_++;largest=std::max(largest,counts[i]);
    }
    for(auto& i:instances)i.pad[0]=remap[i.pad[0]];
    ptlasInput_.flags=VK_BUILD_ACCELERATION_STRUCTURE_PREFER_FAST_TRACE_BIT_KHR;
    ptlasInput_.instanceCount=header_.instanceCount;
    ptlasInput_.partitionCount=partitionCount_;
    ptlasInput_.maxInstancePerPartitionCount=largest;
    ptlasInput_.maxInstanceInGlobalPartitionCount=0;
    VkAccelerationStructureBuildSizesInfoKHR sizes{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_SIZES_INFO_KHR};
    getSizes(device_,&ptlasInput_,&sizes);
    if(!sizes.accelerationStructureSize)Fail("Forest PTLAS size unavailable");
    constexpr auto local=VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT;
    constexpr auto address=VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT;
    constexpr auto storage=VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;
    constexpr auto transfer=VK_BUFFER_USAGE_TRANSFER_DST_BIT|VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
    tlasStorage_=Create(sizes.accelerationStructureSize+255,address|storage|VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_STORAGE_BIT_KHR,local);
    tlasScratch_=Create(std::max<VkDeviceSize>({1,sizes.buildScratchSize,sizes.updateScratchSize})+255,address|storage,local);
    tlasAddress_=Align(tlasStorage_.address);tlasScratchAddress_=Align(tlasScratch_.address);
    previousBlas_=Create(VkDeviceSize(header_.instanceCount)*sizeof(VkDeviceAddress),storage,local);
    ptlasOps_=Create(32,address|storage|transfer|VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT|VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT_KHR,local);
    if(buffers_[7].address%8||ptlasOps_.address%8)Fail("Forest PTLAS argument alignment");
    // Cluster IDs identify the global Cluster record. The owning group maps
    // to its original material; preserve masked foliage in candidate tests.
    std::vector<uint32_t> groupGeometry(header_.groupCount,Invalid);
    for(uint32_t i=0;i<geometries.size();++i){
        const auto& g=geometries[i];
        if(uint64_t(g.firstGroup)+g.groupCount>groupGeometry.size())Fail("Forest hit material range");
        for(uint32_t j=g.firstGroup;j<g.firstGroup+g.groupCount;++j)groupGeometry[j]=i;
    }
    if(std::find(groupGeometry.begin(),groupGeometry.end(),Invalid)!=groupGeometry.end())Fail("Forest hit material mapping");
    void* mapped{};Vk(vkMapMemory(device_,buffers_[11].memory,0,VK_WHOLE_SIZE,0,&mapped),"Forest hit material map");
    std::memcpy(mapped,groupGeometry.data(),size_t(buffers_[11].size));vkUnmapMemory(device_,buffers_[11].memory);
    requests_.resize(header_.groupCount);
}
void Renderer::BuildTlas(VkCommandBuffer cmd){
    // All instance changes are GPU-generated. The old PTLAS is the source
    // after the initial build; no full rewrite of stable instances.
    Barrier(cmd,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT|VK_PIPELINE_STAGE_TRANSFER_BIT|VK_PIPELINE_STAGE_ACCELERATION_STRUCTURE_BUILD_BIT_KHR,
        VK_PIPELINE_STAGE_ACCELERATION_STRUCTURE_BUILD_BIT_KHR,
        VK_ACCESS_SHADER_WRITE_BIT|VK_ACCESS_TRANSFER_WRITE_BIT|VK_ACCESS_ACCELERATION_STRUCTURE_WRITE_BIT_KHR,
        VK_ACCESS_ACCELERATION_STRUCTURE_READ_BIT_KHR|VK_ACCESS_ACCELERATION_STRUCTURE_WRITE_BIT_KHR|VK_ACCESS_SHADER_READ_BIT|VK_ACCESS_INDIRECT_COMMAND_READ_BIT);
    VkBuildPartitionedAccelerationStructureInfoNV info{VK_STRUCTURE_TYPE_BUILD_PARTITIONED_ACCELERATION_STRUCTURE_INFO_NV};
    info.input=ptlasInput_;info.srcAccelerationStructureData=ptlasBuilt_?tlasAddress_:0;
    info.dstAccelerationStructureData=tlasAddress_;info.scratchData=tlasScratchAddress_;
    info.srcInfos=ptlasOps_.address;info.srcInfosCount=ptlasOps_.address+24;
    buildPtlas_(cmd,&info);
    Barrier(cmd,VK_PIPELINE_STAGE_ACCELERATION_STRUCTURE_BUILD_BIT_KHR,VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
        VK_ACCESS_ACCELERATION_STRUCTURE_WRITE_BIT_KHR,VK_ACCESS_ACCELERATION_STRUCTURE_READ_BIT_KHR|VK_ACCESS_SHADER_READ_BIT);
    ptlasBuilt_=true;++tlasBuilds_;
}
void Renderer::ReleaseRetired(){
    // Previous PTLAS contents can still reference old BLAS/CLAS during the
    // incremental update. Keep their allocations until the update + trace fence.
    for(auto& b:retiredBlas_)Destroy(b);retiredBlas_.clear();
    // GPU ranges cannot be returned before the old PTLAS is no longer used.
    freeClasGroups_.insert(freeClasGroups_.end(),retiredClasGroups_.begin(),retiredClasGroups_.end());retiredClasGroups_.clear();
}
void Renderer::DestroyTlas(){
    Destroy(tlasStorage_);Destroy(tlasScratch_);Destroy(previousBlas_);Destroy(ptlasOps_);
    ReleaseRetired();
}
}
