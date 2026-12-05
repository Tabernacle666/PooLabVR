#include "ForestRenderer.h"
#include <algorithm>
#include <cstring>
#include <limits>

namespace OASIS::Forest {
namespace {
// NVIDIA vk_lod_clusters scene_streaming.cpp, 5da505b45074243de8656f8f05ae63b64cec2211:
// Build into temporary storage, allocate using the reported sizes on the
// GPU, and MOVE_OBJECTS once to a persistent address. No resident moves.
// See docs/clas_allocation.md in the pinned NVIDIA sample.
constexpr auto BuildStage=VK_PIPELINE_STAGE_ACCELERATION_STRUCTURE_BUILD_BIT_KHR;
constexpr auto BuildRead=VK_ACCESS_ACCELERATION_STRUCTURE_READ_BIT_KHR;
constexpr auto BuildWrite=VK_ACCESS_ACCELERATION_STRUCTURE_WRITE_BIT_KHR;
VkDeviceAddress AlignAddress(VkDeviceAddress value,VkDeviceSize alignment){
    if(!alignment)Fail("CLAS invalid alignment");
    return ((value+alignment-1)/alignment)*alignment;
}
void Sync(VkCommandBuffer cmd,VkPipelineStageFlags src,VkPipelineStageFlags dst,VkAccessFlags from,VkAccessFlags to){
    VkMemoryBarrier m{VK_STRUCTURE_TYPE_MEMORY_BARRIER};m.srcAccessMask=from;m.dstAccessMask=to;
    vkCmdPipelineBarrier(cmd,src,dst,0,1,&m,0,nullptr,0,nullptr);
}
VkClusterAccelerationStructureInputInfoNV Input(VkClusterAccelerationStructureTriangleClusterInputNV& triangles,uint32_t count){
    VkClusterAccelerationStructureInputInfoNV info{VK_STRUCTURE_TYPE_CLUSTER_ACCELERATION_STRUCTURE_INPUT_INFO_NV};
    info.maxAccelerationStructureCount=count;
    info.flags=VK_BUILD_ACCELERATION_STRUCTURE_PREFER_FAST_TRACE_BIT_KHR;
    info.opType=VK_CLUSTER_ACCELERATION_STRUCTURE_OP_TYPE_BUILD_TRIANGLE_CLUSTER_NV;
    info.opMode=VK_CLUSTER_ACCELERATION_STRUCTURE_OP_MODE_IMPLICIT_DESTINATIONS_NV;
    info.opInput.pTriangleClusters=&triangles;
    return info;
}
}
void Renderer::InitClas(std::span<const Geometry> geometries,std::span<const Group> groups,std::span<const Cluster> clusters){
    clasGetSizes_=reinterpret_cast<PFN_vkGetClusterAccelerationStructureBuildSizesNV>(vkGetDeviceProcAddr(device_,"vkGetClusterAccelerationStructureBuildSizesNV"));
    clasBuild_=reinterpret_cast<PFN_vkCmdBuildClusterAccelerationStructureIndirectNV>(vkGetDeviceProcAddr(device_,"vkCmdBuildClusterAccelerationStructureIndirectNV"));
    if(!clasGetSizes_||!clasBuild_)Fail("NVIDIA CLAS entry points unavailable");
    VkPhysicalDeviceProperties2 props{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2};props.pNext=&clasProps_;
    vkGetPhysicalDeviceProperties2(xr_.PhysicalDevice(),&props);
    if(!clasProps_.clusterByteAlignment||!clasProps_.clusterScratchByteAlignment)Fail("NVIDIA CLAS alignment unavailable");
    clasGroups_.resize(groups.size());clasClusters_.assign(clusters.begin(),clusters.end());
    std::vector<uint8_t> seen(groups.size());
    VkDeviceSize maxScratch=0,maxTemporary=0,maxGroupUnits=0,totalUnits=0;
    if(clasProps_.clusterByteAlignment>UINT32_MAX)Fail("CLAS alignment range");
    clasUnit_=uint32_t(std::max<VkDeviceSize>(128,clasProps_.clusterByteAlignment));
    if(clasUnit_%clasProps_.clusterByteAlignment)Fail("CLAS allocation granularity");
    for(const auto& geo:geometries){
        if(uint64_t(geo.firstGroup)+geo.groupCount>groups.size())Fail("CLAS geometry group range");
        for(uint32_t g=geo.firstGroup;g<geo.firstGroup+geo.groupCount;++g){
            if(seen[g]++)Fail("CLAS group geometry overlap");
            auto& out=clasGroups_[g];out.group=groups[g];out.alphaMask=geo.alphaMask;
            auto& ti=out.triangles;ti={VK_STRUCTURE_TYPE_CLUSTER_ACCELERATION_STRUCTURE_TRIANGLE_CLUSTER_INPUT_NV};
            ti.vertexFormat=VK_FORMAT_R32G32B32_SFLOAT;ti.maxClusterUniqueGeometryCount=1;
            ti.maxGeometryIndexValue=0;ti.minPositionTruncateBitCount=0;
            for(uint32_t j=0;j<out.group.clusterCount;++j){
                const auto& c=clusters[out.group.firstCluster+j];
                if(c.indexCount%3||c.vertexCount>clasProps_.maxVerticesPerCluster||c.indexCount/3>clasProps_.maxTrianglesPerCluster)Fail("CLAS cluster dimensions");
                ti.maxClusterVertexCount=std::max(ti.maxClusterVertexCount,c.vertexCount);
                ti.maxClusterTriangleCount=std::max(ti.maxClusterTriangleCount,c.indexCount/3);
                ti.maxTotalVertexCount+=c.vertexCount;ti.maxTotalTriangleCount+=c.indexCount/3;
            }
            auto input=Input(ti,out.group.clusterCount);
            VkAccelerationStructureBuildSizesInfoKHR sizes{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_SIZES_INFO_KHR};
            clasGetSizes_(device_,&input,&sizes);
            if(!sizes.accelerationStructureSize)Fail("CLAS group size unavailable");
            out.storageBytes=sizes.accelerationStructureSize;
            maxScratch=std::max(maxScratch,sizes.buildScratchSize);
            maxTemporary=std::max(maxTemporary,sizes.accelerationStructureSize);
            // Round each cluster independently. The query bounds the entire
            // group; at most one extra unit per cluster covers padding.
            const auto units=(sizes.accelerationStructureSize+clasUnit_-1)/clasUnit_+out.group.clusterCount;
            maxGroupUnits=std::max(maxGroupUnits,units);totalUnits+=units;
            if(sizes.accelerationStructureSize>UINT32_MAX)Fail("CLAS move byte range");
            VkClusterAccelerationStructureMoveObjectsInputNV move{VK_STRUCTURE_TYPE_CLUSTER_ACCELERATION_STRUCTURE_MOVE_OBJECTS_INPUT_NV};
            move.type=VK_CLUSTER_ACCELERATION_STRUCTURE_TYPE_TRIANGLE_CLUSTER_NV;
            move.noMoveOverlap=VK_TRUE;move.maxMovedBytes=uint32_t(sizes.accelerationStructureSize);
            auto mi=input;mi.flags=0;mi.opType=VK_CLUSTER_ACCELERATION_STRUCTURE_OP_TYPE_MOVE_OBJECTS_NV;
            mi.opMode=VK_CLUSTER_ACCELERATION_STRUCTURE_OP_MODE_EXPLICIT_DESTINATIONS_NV;mi.opInput.pMoveObjects=&move;
            VkAccelerationStructureBuildSizesInfoKHR ms{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_SIZES_INFO_KHR};
            clasGetSizes_(device_,&mi,&ms);
            maxScratch=std::max({maxScratch,ms.buildScratchSize,ms.updateScratchSize});
        }
    }
    if(std::find(seen.begin(),seen.end(),uint8_t(0))!=seen.end())Fail("CLAS group without geometry");
    constexpr auto host=VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
    constexpr auto local=VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT;
    constexpr auto address=VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT;
    constexpr auto indirect=VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT;
    constexpr auto storage=VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;
    clasInfos_=Create(VkDeviceSize(clusters.size())*sizeof(VkClusterAccelerationStructureBuildTriangleClusterInfoNV),
        address|indirect|storage|VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT_KHR,host);
    void* mapped{};Vk(vkMapMemory(device_,clasInfos_.memory,0,VK_WHOLE_SIZE,0,&mapped),"CLAS build input map");
    clasInfoMap_=static_cast<VkClusterAccelerationStructureBuildTriangleClusterInfoNV*>(mapped);
    const auto tableUsage=address|indirect|storage|VK_BUFFER_USAGE_TRANSFER_DST_BIT|VK_BUFFER_USAGE_TRANSFER_SRC_BIT|VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_STORAGE_BIT_KHR|VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT_KHR;
    clasAddresses_=Create(VkDeviceSize(clusters.size())*sizeof(VkDeviceAddress),tableUsage,local);
    clasSizes_=Create(VkDeviceSize(clusters.size())*sizeof(uint32_t),tableUsage,local);
    clasScratch_=Create(std::max<VkDeviceSize>(1,maxScratch)+clasProps_.clusterScratchByteAlignment-1,address|storage,local);
    clasTemporaryAddresses_=Create(clasAddresses_.size,tableUsage,local);
    // Virtual address capacity only; physical backing grows on demand.
    // A free gap at full capacity is guaranteed even under worst-case
    // fragmentation: at most N occupied group ranges
    // and N+1 gaps. Include all groups (including fence-retired groups).
    // If all gaps were smaller than the largest possible request, their
    // total would be smaller than this reserved fragmentation allowance.
    const VkDeviceSize units=totalUnits+(VkDeviceSize(groups.size())+1)*maxGroupUnits;
    if(!units||units>UINT32_MAX)Fail("CLAS arena unit range");
    clasArenaUnits_=uint32_t(units);
    clasTemporaryStride_=AlignAddress(maxTemporary,clasProps_.clusterByteAlignment);
    InitClasAllocator(units*clasUnit_,clasTemporaryStride_*std::min<uint32_t>(ClasBatch,header_.groupCount));
}
void Renderer::PublishClas(VkCommandBuffer cmd){
    // Residency::Advance runs after the previous frame fence. No BLAS or
    // traversal is allowed to outlive that fence in this renderer.
    const auto& table=residency_.Table();
    const uint32_t workOffset=PrepareClasWork(cmd);
    for(uint32_t g=0;g<clasGroups_.size();++g){
        auto& group=clasGroups_[g];
        if(table[g].Loaded()||!group.resident)continue;
        residentClas_-=group.group.clusterCount;
        retiredClasGroups_.push_back(g);group.resident=false;
        const auto first=group.group.firstCluster,count=group.group.clusterCount;
        vkCmdFillBuffer(cmd,clasAddresses_.buffer,VkDeviceSize(first)*sizeof(VkDeviceAddress),VkDeviceSize(count)*sizeof(VkDeviceAddress),0);
        vkCmdFillBuffer(cmd,clasSizes_.buffer,VkDeviceSize(first)*sizeof(uint32_t),VkDeviceSize(count)*sizeof(uint32_t),0);
    }
    const auto& pending=residency_.Pending();
    if(!pending.empty()){
        Sync(cmd,VK_PIPELINE_STAGE_TRANSFER_BIT,BuildStage,VK_ACCESS_TRANSFER_WRITE_BIT,BuildRead|BuildWrite|VK_ACCESS_SHADER_READ_BIT);
        const auto scratch=AlignAddress(clasScratch_.address,clasProps_.clusterScratchByteAlignment);
        for(uint32_t batch=0;batch<pending.size();batch+=ClasBatch){
            const uint32_t batchCount=std::min<uint32_t>(ClasBatch,uint32_t(pending.size())-batch);
            // Build a batch into disjoint temporary ranges. The scratch
            // buffer is shared, so driver builds remain ordered.
            for(uint32_t k=0;k<batchCount;++k){
            const auto& transfer=pending[batch+k];
            auto& group=clasGroups_[transfer.group];if(group.resident)Fail("Duplicate resident CLAS build");
            const auto first=group.group.firstCluster,count=group.group.clusterCount;
            group.resident=true;residentClas_+=count;builtClas_+=count;
            for(uint32_t j=0;j<count;++j){
                const auto id=first+j;const auto& c=clasClusters_[id];
                auto& b=clasInfoMap_[id];b={};
                b.clusterID=id;b.triangleCount=c.indexCount/3;b.vertexCount=c.vertexCount;
                b.indexType=VK_CLUSTER_ACCELERATION_STRUCTURE_INDEX_FORMAT_32BIT_NV;
                b.opacityMicromapIndexType=VK_CLUSTER_ACCELERATION_STRUCTURE_INDEX_FORMAT_32BIT_NV;
                b.indexBufferStride=sizeof(uint32_t);b.vertexBufferStride=sizeof(Vertex);
                b.vertexBuffer=buffers_[4].address+VkDeviceSize(transfer.mapping.vertexBase+c.firstVertex-transfer.mapping.vertexSource)*sizeof(Vertex);
                b.indexBuffer=buffers_[5].address+VkDeviceSize(transfer.mapping.indexBase+c.firstIndex-transfer.mapping.indexSource)*sizeof(uint32_t);
                // One material per source geometry. Masked foliage must remain
                // nonopaque so the future ray pipeline can resolve alpha hits.
                b.baseGeometryIndexAndGeometryFlags.geometryIndex=0;
                b.baseGeometryIndexAndGeometryFlags.geometryFlags=VK_CLUSTER_ACCELERATION_STRUCTURE_GEOMETRY_CULL_DISABLE_BIT_NV;
                if(!group.alphaMask)b.baseGeometryIndexAndGeometryFlags.geometryFlags|=VK_CLUSTER_ACCELERATION_STRUCTURE_GEOMETRY_OPAQUE_BIT_NV;
            }
            VkClusterAccelerationStructureCommandsInfoNV cmdInfo{VK_STRUCTURE_TYPE_CLUSTER_ACCELERATION_STRUCTURE_COMMANDS_INFO_NV};
            cmdInfo.input=Input(group.triangles,count);cmdInfo.scratchData=scratch;
            cmdInfo.dstImplicitData=clasTemporaryAddress_+VkDeviceSize(k)*clasTemporaryStride_;
            constexpr auto stride=sizeof(VkClusterAccelerationStructureBuildTriangleClusterInfoNV);
            cmdInfo.srcInfosArray={clasInfos_.address+VkDeviceSize(first)*stride,stride,VkDeviceSize(count)*stride};
            cmdInfo.dstAddressesArray={clasTemporaryAddresses_.address+VkDeviceSize(first)*sizeof(VkDeviceAddress),sizeof(VkDeviceAddress),VkDeviceSize(count)*sizeof(VkDeviceAddress)};
            cmdInfo.dstSizesArray={clasSizes_.address+VkDeviceSize(first)*sizeof(uint32_t),sizeof(uint32_t),VkDeviceSize(count)*sizeof(uint32_t)};
            // srcInfosCount=0: use exactly maxAccelerationStructureCount.
            clasBuild_(cmd,&cmdInfo);
            Sync(cmd,BuildStage,BuildStage,BuildRead|BuildWrite,BuildRead|BuildWrite);
            }
            // Reconstruct disjoint free gaps on GPU. One thread per newly
            // built group claims space using actual driver-reported sizes.
            Sync(cmd,BuildStage,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,BuildWrite,VK_ACCESS_SHADER_READ_BIT|VK_ACCESS_SHADER_WRITE_BIT);
            BuildClasGaps(cmd);
            DispatchClasAllocator(cmd,2,workOffset+batch,batchCount);
            Sync(cmd,BuildStage|VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,BuildStage,
                BuildWrite|VK_ACCESS_SHADER_WRITE_BIT,BuildRead|BuildWrite|VK_ACCESS_INDIRECT_COMMAND_READ_BIT|VK_ACCESS_SHADER_READ_BIT);
            for(uint32_t k=0;k<batchCount;++k){
            const auto& group=clasGroups_[pending[batch+k].group];
            const auto first=group.group.firstCluster,count=group.group.clusterCount;
            VkClusterAccelerationStructureMoveObjectsInputNV move{VK_STRUCTURE_TYPE_CLUSTER_ACCELERATION_STRUCTURE_MOVE_OBJECTS_INPUT_NV};
            move.type=VK_CLUSTER_ACCELERATION_STRUCTURE_TYPE_TRIANGLE_CLUSTER_NV;
            move.noMoveOverlap=VK_TRUE;move.maxMovedBytes=uint32_t(group.storageBytes);
            VkClusterAccelerationStructureCommandsInfoNV mi{VK_STRUCTURE_TYPE_CLUSTER_ACCELERATION_STRUCTURE_COMMANDS_INFO_NV};
            mi.input=Input(group.triangles,count);mi.input.flags=0;
            mi.input.opType=VK_CLUSTER_ACCELERATION_STRUCTURE_OP_TYPE_MOVE_OBJECTS_NV;
            mi.input.opMode=VK_CLUSTER_ACCELERATION_STRUCTURE_OP_MODE_EXPLICIT_DESTINATIONS_NV;mi.input.opInput.pMoveObjects=&move;
            mi.scratchData=scratch;
            mi.srcInfosArray={clasTemporaryAddresses_.address+VkDeviceSize(first)*8,8,VkDeviceSize(count)*8};
            mi.dstAddressesArray={clasAddresses_.address+VkDeviceSize(first)*8,8,VkDeviceSize(count)*8};
            clasBuild_(cmd,&mi);
            // Both the temporary output and scratch can be reused only after
            // the move has finished reading them.
            Sync(cmd,BuildStage,BuildStage,BuildRead|BuildWrite,BuildRead|BuildWrite|VK_ACCESS_INDIRECT_COMMAND_READ_BIT);
            }
        }
    }
    Sync(cmd,BuildStage|VK_PIPELINE_STAGE_TRANSFER_BIT|VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
        BuildStage|VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT|VK_PIPELINE_STAGE_TRANSFER_BIT,
        BuildWrite|VK_ACCESS_TRANSFER_WRITE_BIT|VK_ACCESS_SHADER_WRITE_BIT,
        BuildRead|VK_ACCESS_INDIRECT_COMMAND_READ_BIT|VK_ACCESS_SHADER_READ_BIT|VK_ACCESS_TRANSFER_READ_BIT);
}
void Renderer::DestroyClas(){
    DestroyClasAllocator();
    Destroy(clasTemporaryAddresses_);
    if(clasInfoMap_)vkUnmapMemory(device_,clasInfos_.memory);
    Destroy(clasInfos_);Destroy(clasAddresses_);Destroy(clasSizes_);Destroy(clasScratch_);
}
}
