#include "ForestRenderer.h"
#include <cstring>
#include <cmath>
#include <cstddef>
#include <limits>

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
void Renderer::InitTlas(std::span<const Geometry> geometries,std::span<const char> vertices,std::span<Instance> instances){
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
    if(!p.maxPartitionCount||header_.instanceCount>=0x1000000u)Fail("Forest PTLAS instance/partition limit");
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
    ptlasInput_.instanceCount=header_.instanceCount+1;
    ptlasInput_.partitionCount=partitionCount_;
    ptlasInput_.maxInstancePerPartitionCount=largest;
    ptlasInput_.maxInstanceInGlobalPartitionCount=1;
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
    treeSection_=Create(80,storage|transfer,local);
    treeWrites_=Create(2*sizeof(VkPartitionedAccelerationStructureWriteInstanceDataNV),address|storage|VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT_KHR,local);
    ptlasOps_=Create(56,address|storage|transfer|VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT|VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT_KHR,local);
    if(buffers_[7].address%8||ptlasOps_.address%8)Fail("Forest PTLAS argument alignment");
    // Every BLAS cut of a species fits the box of its baked vertices. Do not
    // turn the LOD sphere into a cube: it inflates empty space around trees.
    constexpr float inf=std::numeric_limits<float>::infinity();
    std::vector<Bounds> bounds(header_.speciesCount,{{inf,inf,inf,0},{-inf,-inf,-inf,0}});
    std::vector<uint32_t> groupGeometry(header_.groupCount,Invalid);
    for(uint32_t i=0;i<geometries.size();++i){
        const auto& g=geometries[i];
        if(uint64_t(g.firstGroup)+g.groupCount>groupGeometry.size())Fail("Forest hit material range");
        auto& b=bounds.at(g.species);
        for(uint32_t j=g.firstGroup;j<g.firstGroup+g.groupCount;++j){
            groupGeometry[j]=i;
            const auto& group=clasGroups_[j].group;
            for(uint32_t k=0;k<group.clusterCount;++k){
                const auto& cluster=clasClusters_[group.firstCluster+k];
                for(uint32_t v=cluster.firstVertex;v<cluster.firstVertex+cluster.vertexCount;++v){
                    float p[3];
                    std::memcpy(p,vertices.data()+size_t(v)*sizeof(Vertex),sizeof(p));
                    b.lo.x=std::min(b.lo.x,p[0]);b.hi.x=std::max(b.hi.x,p[0]);
                    b.lo.y=std::min(b.lo.y,p[1]);b.hi.y=std::max(b.hi.y,p[1]);
                    b.lo.z=std::min(b.lo.z,p[2]);b.hi.z=std::max(b.hi.z,p[2]);
                }
            }
        }
    }
    if(std::find(groupGeometry.begin(),groupGeometry.end(),Invalid)!=groupGeometry.end())Fail("Forest hit material mapping");
    for(const auto& b:bounds)if(!(b.lo.x<=b.hi.x&&b.lo.y<=b.hi.y&&b.lo.z<=b.hi.z))Fail("Forest PTLAS species bounds");
    const size_t boundsOffset=blasSpecies_.size()*8+blasVariants_.size()*4;
    std::memcpy(blasMetaMap_+boundsOffset,bounds.data(),bounds.size()*sizeof(Bounds));
    InitPartitions(instances,bounds);
    void* mapped{};Vk(vkMapMemory(device_,buffers_[11].memory,0,VK_WHOLE_SIZE,0,&mapped),"Forest hit material map");
    std::memcpy(mapped,groupGeometry.data(),size_t(buffers_[11].size));vkUnmapMemory(device_,buffers_[11].memory);
    requests_.resize(header_.groupCount);
}
void Renderer::InitPartitions(std::span<Instance> instances,std::span<const Bounds> bounds){
    // vk_lod_clusters: partition membership is fixed and instances sorted
    // by partition. Sort the actual array; its index is also the RT custom ID.
    std::stable_sort(instances.begin(),instances.end(),[](const Instance& a,const Instance& b){return a.pad[0]<b.pad[0];});
    std::vector<Partition> partitions(partitionCount_);
    for(auto& p:partitions){p.lo={1e30f,1e30f,1e30f,0};p.hi={-1e30f,-1e30f,-1e30f,0};}
    for(uint32_t id=0;id<instances.size();++id){
        const auto& i=instances[id];auto& p=partitions.at(i.pad[0]);
        if(!p.range[1])p.range[0]=id;
        ++p.range[1];
        const auto& b=bounds[i.species];
        const float c=std::cos(i.yaw)*i.scale,s=std::sin(i.yaw)*i.scale;
        const float cx=(b.lo.x+b.hi.x)*.5f,cz=(b.lo.z+b.hi.z)*.5f;
        const float dx=(b.hi.x-b.lo.x)*.5f,dz=(b.hi.z-b.lo.z)*.5f;
        const float x=i.x+c*cx+s*cz,z=i.z-s*cx+c*cz;
        const float ex=std::abs(c)*dx+std::abs(s)*dz+.02f;
        const float ez=std::abs(s)*dx+std::abs(c)*dz+.02f;
        p.lo.x=std::min(p.lo.x,x-ex);p.lo.y=std::min(p.lo.y,b.lo.y*i.scale-.02f);p.lo.z=std::min(p.lo.z,z-ez);
        p.hi.x=std::max(p.hi.x,x+ex);p.hi.y=std::max(p.hi.y,b.hi.y*i.scale+.02f);p.hi.z=std::max(p.hi.z,z+ez);
    }
    uint64_t blocks=0;for(const auto& p:partitions)blocks+=(p.range[1]+1023u)/1024u;
    VkPhysicalDeviceProperties props{};vkGetPhysicalDeviceProperties(xr_.PhysicalDevice(),&props);
    if(!blocks||blocks*8>props.limits.maxComputeWorkGroupCount[0])Fail("Forest partition indirect dispatch limit");
    constexpr auto local=VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT;
    constexpr auto host=VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
    constexpr auto storage=VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;
    const auto bytes=VkDeviceSize(partitions.size())*sizeof(Partition);
    partitionData_=Create(bytes,storage|VK_BUFFER_USAGE_TRANSFER_DST_BIT,local);
    partitionUpload_=Create(bytes,VK_BUFFER_USAGE_TRANSFER_SRC_BIT,host);
    activeBlocks_=Create(blocks*16,storage,local);
    partitionDispatch_=Create(sizeof(VkDispatchIndirectCommand),storage|VK_BUFFER_USAGE_TRANSFER_DST_BIT|VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT,local);
    void* mapped{};Vk(vkMapMemory(device_,partitionUpload_.memory,0,VK_WHOLE_SIZE,0,&mapped),"Forest partitions upload");
    std::memcpy(mapped,partitions.data(),size_t(bytes));vkUnmapMemory(device_,partitionUpload_.memory);
}
void Renderer::ReleaseTlasInitArgs(){
    Destroy(buffers_[7]);
    buffers_[7]=Create(VkDeviceSize(header_.instanceCount)*sizeof(VkPartitionedAccelerationStructureUpdateInstanceDataNV),
        VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT|VK_BUFFER_USAGE_STORAGE_BUFFER_BIT|VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT_KHR,
        VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    if(buffers_[7].address%8)Fail("Forest PTLAS update argument alignment");
    const VkDescriptorBufferInfo buffer{buffers_[7].buffer,0,buffers_[7].size};
    VkWriteDescriptorSet write{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
    write.dstSet=set_;write.dstBinding=7;write.descriptorCount=1;
    write.descriptorType=VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;write.pBufferInfo=&buffer;
    vkUpdateDescriptorSets(device_,1,&write,0,nullptr);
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
    info.srcInfos=ptlasOps_.address;info.srcInfosCount=ptlasOps_.address+48;
    buildPtlas_(cmd,&info);
    Barrier(cmd,VK_PIPELINE_STAGE_ACCELERATION_STRUCTURE_BUILD_BIT_KHR,VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT|VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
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
    Destroy(treeSection_);Destroy(treeWrites_);
    Destroy(tlasStorage_);Destroy(tlasScratch_);Destroy(previousBlas_);Destroy(ptlasOps_);
    Destroy(partitionData_);Destroy(partitionUpload_);Destroy(activeBlocks_);Destroy(partitionDispatch_);
    ReleaseRetired();
}
}
