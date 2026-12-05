#include "ForestRenderer.h"
#include <cstring>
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
VkAccelerationStructureGeometryKHR GeometryInstances(VkDeviceAddress address){
    VkAccelerationStructureGeometryKHR geom{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_KHR};
    geom.geometryType=VK_GEOMETRY_TYPE_INSTANCES_KHR;
    geom.geometry.instances={VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_INSTANCES_DATA_KHR};
    geom.geometry.instances.arrayOfPointers=VK_FALSE;geom.geometry.instances.data.deviceAddress=address;
    return geom;
}
VkAccelerationStructureBuildGeometryInfoKHR BuildInfo(const VkAccelerationStructureGeometryKHR& geom){
    VkAccelerationStructureBuildGeometryInfoKHR info{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_GEOMETRY_INFO_KHR};
    info.type=VK_ACCELERATION_STRUCTURE_TYPE_TOP_LEVEL_KHR;
    info.flags=VK_BUILD_ACCELERATION_STRUCTURE_PREFER_FAST_BUILD_BIT_KHR;
    info.mode=VK_BUILD_ACCELERATION_STRUCTURE_MODE_BUILD_KHR;
    info.geometryCount=1;info.pGeometries=&geom;return info;
}
}
void Renderer::InitTlas(std::span<const Geometry> geometries){
    // NVIDIA vk_lod_clusters: classify shared BLAS, assign their device
    // addresses into VkAccelerationStructureInstanceKHR, then build the TLAS.
    // This stage uses the conventional KHR TLAS; partitioned TLAS comes next.
    static_assert(sizeof(VkAccelerationStructureInstanceKHR)==64);
    createAs_=Proc<PFN_vkCreateAccelerationStructureKHR>(device_,"vkCreateAccelerationStructureKHR");
    destroyAs_=Proc<PFN_vkDestroyAccelerationStructureKHR>(device_,"vkDestroyAccelerationStructureKHR");
    getAsSizes_=Proc<PFN_vkGetAccelerationStructureBuildSizesKHR>(device_,"vkGetAccelerationStructureBuildSizesKHR");
    buildAs_=Proc<PFN_vkCmdBuildAccelerationStructuresKHR>(device_,"vkCmdBuildAccelerationStructuresKHR");
    VkPhysicalDeviceAccelerationStructurePropertiesKHR p{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ACCELERATION_STRUCTURE_PROPERTIES_KHR};
    VkPhysicalDeviceProperties2 props{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2};props.pNext=&p;
    vkGetPhysicalDeviceProperties2(xr_.PhysicalDevice(),&props);
    if(header_.instanceCount>p.maxInstanceCount||header_.instanceCount>0x1000000u)Fail("Forest TLAS instance limit");
    if(!p.minAccelerationStructureScratchOffsetAlignment||buffers_[7].address%16)Fail("Forest TLAS address alignment");
    auto geom=GeometryInstances(buffers_[7].address);auto info=BuildInfo(geom);
    VkAccelerationStructureBuildSizesInfoKHR sizes{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_SIZES_INFO_KHR};
    getAsSizes_(device_,VK_ACCELERATION_STRUCTURE_BUILD_TYPE_DEVICE_KHR,&info,&header_.instanceCount,&sizes);
    if(!sizes.accelerationStructureSize)Fail("Forest TLAS size unavailable");
    constexpr auto local=VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT;
    constexpr auto address=VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT;
    tlasStorage_=Create(sizes.accelerationStructureSize,address|VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_STORAGE_BIT_KHR,local);
    VkAccelerationStructureCreateInfoKHR ci{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_CREATE_INFO_KHR};
    ci.buffer=tlasStorage_.buffer;ci.size=sizes.accelerationStructureSize;ci.type=VK_ACCELERATION_STRUCTURE_TYPE_TOP_LEVEL_KHR;
    Vk(createAs_(device_,&ci,nullptr,&tlas_),"Forest TLAS create");
    const auto alignment=VkDeviceSize(p.minAccelerationStructureScratchOffsetAlignment);
    tlasScratch_=Create(std::max<VkDeviceSize>(1,sizes.buildScratchSize)+alignment-1,address|VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,local);
    tlasScratchAddress_=(tlasScratch_.address+alignment-1)/alignment*alignment;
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
    // The assignment pass produces the entire instance table on the GPU.
    // BLAS and CLAS writes and the instance table must all precede the build.
    Barrier(cmd,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT|VK_PIPELINE_STAGE_ACCELERATION_STRUCTURE_BUILD_BIT_KHR,
        VK_PIPELINE_STAGE_ACCELERATION_STRUCTURE_BUILD_BIT_KHR,
        VK_ACCESS_SHADER_WRITE_BIT|VK_ACCESS_ACCELERATION_STRUCTURE_WRITE_BIT_KHR,
        VK_ACCESS_ACCELERATION_STRUCTURE_READ_BIT_KHR|VK_ACCESS_ACCELERATION_STRUCTURE_WRITE_BIT_KHR|VK_ACCESS_SHADER_READ_BIT);
    auto geom=GeometryInstances(buffers_[7].address);auto info=BuildInfo(geom);
    info.dstAccelerationStructure=tlas_;info.scratchData.deviceAddress=tlasScratchAddress_;
    VkAccelerationStructureBuildRangeInfoKHR range{};range.primitiveCount=header_.instanceCount;
    const VkAccelerationStructureBuildRangeInfoKHR* ranges[]={&range};
    buildAs_(cmd,1,&info,ranges);
    Barrier(cmd,VK_PIPELINE_STAGE_ACCELERATION_STRUCTURE_BUILD_BIT_KHR,VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
        VK_ACCESS_ACCELERATION_STRUCTURE_WRITE_BIT_KHR,VK_ACCESS_ACCELERATION_STRUCTURE_READ_BIT_KHR|VK_ACCESS_SHADER_READ_BIT);
    ++tlasBuilds_;
}
void Renderer::DestroyTlas(){
    if(tlas_)destroyAs_(device_,tlas_,nullptr);tlas_=VK_NULL_HANDLE;
    Destroy(tlasStorage_);Destroy(tlasScratch_);
}
}
