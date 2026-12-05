#include "ForestRenderer.h"
#include <algorithm>

namespace OASIS::Forest {
namespace {
constexpr VkDeviceSize Chunk=128ull*1024*1024;
VkDeviceSize RoundUp(VkDeviceSize v,VkDeviceSize a){return (v+a-1)/a*a;}
}
void Renderer::InitSparseClas(VkDeviceSize bytes){
    // NVIDIA vk_lod_clusters docs/clas_allocation.md / tryGrowClas:
    // reserve a linear virtual buffer once, add physical backing in chunks.
    // No rebinding, relocation, shrinking or defragmenting resident CLAS.
    VkPhysicalDeviceProperties props{};vkGetPhysicalDeviceProperties(xr_.PhysicalDevice(),&props);
    VkBufferCreateInfo ci{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    ci.flags=VK_BUFFER_CREATE_SPARSE_BINDING_BIT|VK_BUFFER_CREATE_SPARSE_RESIDENCY_BIT;
    ci.size=RoundUp(bytes+clasUnit_-1,Chunk);
    ci.usage=VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT|VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_STORAGE_BIT_KHR|VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;
    ci.sharingMode=VK_SHARING_MODE_EXCLUSIVE;
    if(ci.size>props.limits.sparseAddressSpaceSize)Fail("CLAS sparse virtual address space");
    Vk(vkCreateBuffer(device_,&ci,nullptr,&clasArena_.buffer),"CLAS sparse virtual buffer");
    clasArena_.size=ci.size;
    VkMemoryRequirements req{};vkGetBufferMemoryRequirements(device_,clasArena_.buffer,&req);
    if(!req.alignment||!req.size||req.size%req.alignment)Fail("CLAS sparse memory requirements");
    clasSparseAlignment_=req.alignment;clasSparseLimit_=req.size;
    clasSparseChunk_=RoundUp(Chunk,req.alignment);
    clasSparseMemoryType_=MemoryType(req.memoryTypeBits,VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    VkBufferDeviceAddressInfo ai{VK_STRUCTURE_TYPE_BUFFER_DEVICE_ADDRESS_INFO};ai.buffer=clasArena_.buffer;
    clasArena_.address=vkGetBufferDeviceAddress(device_,&ai);
    if(!clasArena_.address)Fail("CLAS sparse virtual address");
    clasArenaAddress_=RoundUp(clasArena_.address,clasUnit_);
    clasSparsePrefix_=clasArenaAddress_-clasArena_.address;
    if(bytes+clasSparsePrefix_>clasArena_.size||bytes+clasSparsePrefix_>clasSparseLimit_)Fail("CLAS sparse capacity");
    const auto allocations=(clasSparseLimit_+clasSparseChunk_-1)/clasSparseChunk_;
    if(allocations+128>props.limits.maxMemoryAllocationCount)Fail("CLAS sparse allocation count");
    clasSparseMemory_.reserve(size_t(allocations));
    VkFenceCreateInfo fi{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
    Vk(vkCreateFence(device_,&fi,nullptr,&clasSparseFence_),"CLAS sparse binding fence");
}
void Renderer::EnsureClasBacking(){
    if(residency_.Pending().empty())return;
    // The prior GPU readback gives the end of its highest occupied range.
    // Reserve worst-case space for every pending group beyond that end.
    // At the virtual limit the original fragmentation guarantee applies.
    // This is conservative admission, not a quality or population budget.
    uint64_t required=clasHighWater_;
    for(const auto& t:residency_.Pending()){
        const auto& g=clasGroups_[t.group];
        required+=(g.storageBytes+clasUnit_-1)/clasUnit_+g.group.clusterCount;
    }
    required=std::min<uint64_t>(required,clasArenaUnits_);
    if(required<=clasEffectiveUnits_)return;
    const auto target=std::min(clasSparseLimit_,RoundUp(clasSparsePrefix_+required*clasUnit_,clasSparseChunk_));
    if(target<=clasAllocation_||target%clasSparseAlignment_)Fail("CLAS sparse growth range");
    std::vector<VkSparseMemoryBind> binds;
    for(VkDeviceSize offset=clasAllocation_;offset<target;){
        const auto bytes=std::min(clasSparseChunk_,target-offset);
        VkMemoryAllocateFlagsInfo flags{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_FLAGS_INFO};flags.flags=VK_MEMORY_ALLOCATE_DEVICE_ADDRESS_BIT;
        VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};ai.pNext=&flags;ai.allocationSize=bytes;ai.memoryTypeIndex=clasSparseMemoryType_;
        VkDeviceMemory memory{};
        Vk(vkAllocateMemory(device_,&ai,nullptr,&memory),"CLAS sparse physical page allocation");
        clasSparseMemory_.push_back(memory);
        binds.push_back({offset,bytes,memory,0,0});offset+=bytes;
    }
    VkSparseBufferMemoryBindInfo bi{clasArena_.buffer,uint32_t(binds.size()),binds.data()};
    VkBindSparseInfo si{VK_STRUCTURE_TYPE_BIND_SPARSE_INFO};si.bufferBindCount=1;si.pBufferBinds=&bi;
    Vk(vkResetFences(device_,1,&clasSparseFence_),"CLAS sparse binding reset");
    Vk(vkQueueBindSparse(xr_.SparseQueue(),1,&si,clasSparseFence_),"CLAS sparse bind");
    // The renderer already waits for its previous frame. Only a growth
    // event waits for sparse binding; ordinary frames add no new wait.
    Vk(vkWaitForFences(device_,1,&clasSparseFence_,VK_TRUE,UINT64_MAX),"CLAS sparse bind complete");
    clasAllocation_=target;
    clasEffectiveUnits_=uint32_t(std::min<uint64_t>(clasArenaUnits_,(target-clasSparsePrefix_)/clasUnit_));
    if(clasEffectiveUnits_<required)Fail("CLAS sparse backing incomplete");
}
void Renderer::DestroySparseClas(){
    // VulkanRenderer has already waited for the device to be idle.
    if(clasSparseFence_)vkDestroyFence(device_,clasSparseFence_,nullptr);
    Destroy(clasArena_);
    for(auto memory:clasSparseMemory_)vkFreeMemory(device_,memory,nullptr);
    clasSparseMemory_.clear();clasAllocation_=0;
}
}
