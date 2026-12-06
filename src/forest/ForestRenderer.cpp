#include "ForestRenderer.h"
#include "VulkanRenderer.h"
#include <fstream>
#include <limits>
#include <cstring>
#include <cstddef>
#include <span>

namespace OASIS::Forest {
namespace {
std::vector<char> Read(const wchar_t* path){
    std::ifstream file(RuntimeFile(path),std::ios::binary|std::ios::ate);
    if(!file)Fail("Forest runtime file missing");
    const auto size=file.tellg();if(size<=0)Fail("Forest runtime file empty");
    std::vector<char> bytes(static_cast<size_t>(size));
    file.seekg(0);if(!file.read(bytes.data(),std::streamsize(bytes.size())))Fail("Forest runtime file read");
    return bytes;
}
void Barrier(VkCommandBuffer cmd,VkPipelineStageFlags src,VkPipelineStageFlags dst,VkAccessFlags from,VkAccessFlags to){
    VkMemoryBarrier b{VK_STRUCTURE_TYPE_MEMORY_BARRIER};b.srcAccessMask=from;b.dstAccessMask=to;
    vkCmdPipelineBarrier(cmd,src,dst,0,1,&b,0,nullptr,0,nullptr);
}
}
Renderer::Renderer(XR& xr,VkRenderPass pass,VkCommandPool pool,VkCommandBuffer cmd,VkFence fence,bool night,VkDescriptorBufferInfo engraving):xr_(xr),device_(xr.Device()),engravingBuffer_(engraving){
    Upload(pool,cmd,fence);CreateDescriptors();CreatePipelines(pass,night);
}
uint32_t Renderer::MemoryType(uint32_t bits,VkMemoryPropertyFlags flags)const{
    VkPhysicalDeviceMemoryProperties props{};vkGetPhysicalDeviceMemoryProperties(xr_.PhysicalDevice(),&props);
    if(flags&VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT)for(uint32_t i=0;i<props.memoryTypeCount;++i)
        if((bits&(1u<<i))&&(props.memoryTypes[i].propertyFlags&flags)==flags&&!(props.memoryTypes[i].propertyFlags&VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT))return i;
    for(uint32_t i=0;i<props.memoryTypeCount;++i)if((bits&(1u<<i))&&(props.memoryTypes[i].propertyFlags&flags)==flags)return i;
    Fail("Forest memory type unavailable");
}
Renderer::Buffer Renderer::Create(VkDeviceSize size,VkBufferUsageFlags usage,VkMemoryPropertyFlags flags){
    if(!size)Fail("Forest empty buffer");
    Buffer b{};b.size=size;
    VkBufferCreateInfo c{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};c.size=size;c.usage=usage;c.sharingMode=VK_SHARING_MODE_EXCLUSIVE;
    Vk(vkCreateBuffer(device_,&c,nullptr,&b.buffer),"Forest buffer");
    VkMemoryRequirements r{};vkGetBufferMemoryRequirements(device_,b.buffer,&r);
    b.allocated=r.size;
    VkMemoryAllocateFlagsInfo addressFlags{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_FLAGS_INFO};
    addressFlags.flags=VK_MEMORY_ALLOCATE_DEVICE_ADDRESS_BIT;
    VkMemoryAllocateInfo a{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};a.allocationSize=r.size;a.memoryTypeIndex=MemoryType(r.memoryTypeBits,flags);
    if(usage&VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT)a.pNext=&addressFlags;
    Vk(vkAllocateMemory(device_,&a,nullptr,&b.memory),"Forest buffer memory");
    Vk(vkBindBufferMemory(device_,b.buffer,b.memory,0),"Forest buffer bind");
    if(usage&VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT){
        VkBufferDeviceAddressInfo ai{VK_STRUCTURE_TYPE_BUFFER_DEVICE_ADDRESS_INFO};ai.buffer=b.buffer;
        b.address=vkGetBufferDeviceAddress(device_,&ai);
        if(!b.address)Fail("Forest buffer device address");
    }
    return b;
}
void Renderer::Destroy(Buffer& b){
    if(b.buffer)vkDestroyBuffer(device_,b.buffer,nullptr);
    if(b.memory)vkFreeMemory(device_,b.memory,nullptr);b={};
}
void Renderer::Upload(VkCommandPool pool,VkCommandBuffer cmd,VkFence fence){
    auto bytes=Read(L"forest.clod");
    if(bytes.size()<sizeof(Header))Fail("Forest cache truncated");
    std::memcpy(&header_,bytes.data(),sizeof(Header));
    if(header_.magic!=Magic||header_.version!=Version||!header_.geometryCount||!header_.groupCount||!header_.clusterCount||
        !header_.nodeCount||!header_.vertexCount||!header_.indexCount||!header_.instanceCount||
        header_.textureSize!=256||header_.mipCount!=9)Fail("Forest cache version or layout");
    const VkDeviceSize sizes[]={
        VkDeviceSize(header_.geometryCount)*sizeof(Geometry),
        VkDeviceSize(header_.groupCount)*sizeof(Group),
        VkDeviceSize(header_.clusterCount)*sizeof(Cluster),
        VkDeviceSize(header_.nodeCount)*sizeof(Node),
        VkDeviceSize(header_.vertexCount)*sizeof(Vertex),
        VkDeviceSize(header_.indexCount)*sizeof(uint32_t),
        VkDeviceSize(header_.instanceCount)*sizeof(Instance)
    };
    VkDeviceSize textureOffset=sizeof(Header);for(auto n:sizes)textureOffset+=n;
    VkDeviceSize layerSize=0;for(uint32_t dim=header_.textureSize;dim;dim/=2)layerSize+=VkDeviceSize(dim)*dim*4;
    const uint32_t textureLayers=header_.textureLayers;
    if(textureLayers<=header_.geometryCount||textureOffset+layerSize*textureLayers!=bytes.size())Fail("Forest cache length mismatch");
    VkPhysicalDeviceProperties props{};vkGetPhysicalDeviceProperties(xr_.PhysicalDevice(),&props);
    if(textureLayers>props.limits.maxImageArrayLayers||(header_.instanceCount+127u)/128u>props.limits.maxComputeWorkGroupCount[0])Fail("Forest device dimensions");
    // Parse the small DAG metadata before allocating the resident storage.
    std::vector<Geometry> geometryData(header_.geometryCount);
    std::memcpy(geometryData.data(),bytes.data()+sizeof(Header),size_t(sizes[0]));
    std::vector<Group> groupData(header_.groupCount);
    std::vector<Cluster> clusterData(header_.clusterCount);
    std::memcpy(groupData.data(),bytes.data()+sizeof(Header)+sizes[0],size_t(sizes[1]));
    std::memcpy(clusterData.data(),bytes.data()+sizeof(Header)+sizes[0]+sizes[1],size_t(sizes[2]));
    residency_.Init(groupData,clusterData,header_.vertexCount,header_.indexCount);
    const VkDeviceSize vertexPool=VkDeviceSize(residency_.VertexCapacity())*sizeof(Vertex);
    const VkDeviceSize indexPool=VkDeviceSize(residency_.IndexCapacity())*sizeof(uint32_t);
    const VkDeviceSize tableSize=VkDeviceSize(header_.groupCount)*sizeof(ResidentGroup);
    const VkDeviceSize groupMapSize=VkDeviceSize(header_.groupCount)*sizeof(uint32_t);
    for(uint32_t i=0;i<7;++i)if(i!=4&&i!=5&&sizes[i]>props.limits.maxStorageBufferRange)Fail("Forest storage range");
    if(std::max({vertexPool,indexPool,tableSize,groupMapSize})>props.limits.maxStorageBufferRange)Fail("Forest resident storage range");
    if(VkDeviceSize(header_.instanceCount)*sizeof(VkPartitionedAccelerationStructureWriteInstanceDataNV)>props.limits.maxStorageBufferRange)Fail("Forest TLAS instance storage range");
    const auto local=VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT;
    const auto host=VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
    for(uint32_t i=0;i<7;++i){
        const auto n=i==4?vertexPool:(i==5?indexPool:sizes[i]);
        VkBufferUsageFlags usage=VK_BUFFER_USAGE_STORAGE_BUFFER_BIT|VK_BUFFER_USAGE_TRANSFER_DST_BIT;
        if(i==4||i==5)usage|=VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT|VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT_KHR;
        buffers_[i]=Create(n,usage,local);
    }
    buffers_[7]=Create(VkDeviceSize(header_.instanceCount)*sizeof(VkPartitionedAccelerationStructureWriteInstanceDataNV),VK_BUFFER_USAGE_STORAGE_BUFFER_BIT|VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT|VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT_KHR,local);
    buffers_[8]=Create(sizeof(Status),VK_BUFFER_USAGE_STORAGE_BUFFER_BIT|VK_BUFFER_USAGE_TRANSFER_DST_BIT|VK_BUFFER_USAGE_TRANSFER_SRC_BIT,local);
    buffers_[9]=Create(sizeof(Frame),VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,host);
    buffers_[10]=Create(tableSize,VK_BUFFER_USAGE_STORAGE_BUFFER_BIT|VK_BUFFER_USAGE_TRANSFER_DST_BIT,local);
    buffers_[11]=Create(groupMapSize,VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,host);
    readback_=Create(sizeof(Status)+VkDeviceSize(header_.speciesCount+1+2ull*header_.groupCount)*sizeof(uint32_t),VK_BUFFER_USAGE_TRANSFER_DST_BIT,host);
    tableUpload_=Create(tableSize,VK_BUFFER_USAGE_TRANSFER_SRC_BIT,host);
    Vk(vkMapMemory(device_,tableUpload_.memory,0,VK_WHOLE_SIZE,0,&tableMap_),"Forest residency table map");
    // Host-visible source transfer buffer stores the original vertex/index
    // payload once. Prefer system RAM rather than a device-local BAR heap.
    sourceVertexOffset_=0;sourceIndexOffset_=sizes[4];
    source_=Create(sizes[4]+sizes[5],VK_BUFFER_USAGE_TRANSFER_SRC_BIT,host);
    const VkDeviceSize srcOffset=sizeof(Header)+sizes[0]+sizes[1]+sizes[2]+sizes[3];
    void* sourceMap{};Vk(vkMapMemory(device_,source_.memory,0,VK_WHOLE_SIZE,0,&sourceMap),"Forest source map");
    std::memcpy(sourceMap,bytes.data()+srcOffset,size_t(sizes[4]+sizes[5]));vkUnmapMemory(device_,source_.memory);
    Vk(vkMapMemory(device_,buffers_[9].memory,0,VK_WHOLE_SIZE,0,&frameMap_),"Forest frame map");
    Vk(vkMapMemory(device_,readback_.memory,0,VK_WHOLE_SIZE,0,&statusMap_),"Forest status map");

    VkImageCreateInfo image{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    image.imageType=VK_IMAGE_TYPE_2D;image.format=VK_FORMAT_R8G8B8A8_SRGB;
    image.extent={header_.textureSize,header_.textureSize,1};image.mipLevels=header_.mipCount;image.arrayLayers=textureLayers;
    image.samples=VK_SAMPLE_COUNT_1_BIT;image.tiling=VK_IMAGE_TILING_OPTIMAL;
    image.usage=VK_IMAGE_USAGE_TRANSFER_DST_BIT|VK_IMAGE_USAGE_SAMPLED_BIT;image.sharingMode=VK_SHARING_MODE_EXCLUSIVE;image.initialLayout=VK_IMAGE_LAYOUT_UNDEFINED;
    Vk(vkCreateImage(device_,&image,nullptr,&texture_),"Forest texture array");
    VkMemoryRequirements req{};vkGetImageMemoryRequirements(device_,texture_,&req);
    imageAllocation_=req.size;
    VkMemoryAllocateInfo allocation{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};allocation.allocationSize=req.size;allocation.memoryTypeIndex=MemoryType(req.memoryTypeBits,local);
    Vk(vkAllocateMemory(device_,&allocation,nullptr,&textureMemory_),"Forest texture memory");
    Vk(vkBindImageMemory(device_,texture_,textureMemory_,0),"Forest texture bind");
    VkImageViewCreateInfo view{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};view.image=texture_;view.viewType=VK_IMAGE_VIEW_TYPE_2D_ARRAY;view.format=image.format;
    view.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,header_.mipCount,0,textureLayers};
    Vk(vkCreateImageView(device_,&view,nullptr,&textureView_),"Forest texture view");
    VkSamplerCreateInfo sampler{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};sampler.magFilter=sampler.minFilter=VK_FILTER_LINEAR;
    sampler.mipmapMode=VK_SAMPLER_MIPMAP_MODE_LINEAR;sampler.addressModeU=sampler.addressModeV=sampler.addressModeW=VK_SAMPLER_ADDRESS_MODE_REPEAT;
    sampler.maxLod=float(header_.mipCount-1);sampler.maxAnisotropy=1.f;
    Vk(vkCreateSampler(device_,&sampler,nullptr,&sampler_),"Forest sampler");

    InitClas(geometryData,groupData,clusterData);
    InitBlas(geometryData,groupData,clusterData);
    InitHitStreaming(groupData,clusterData);
    std::vector<Instance> instanceData(header_.instanceCount);
    const auto instanceOffset=textureOffset-sizes[6];
    std::memcpy(instanceData.data(),bytes.data()+instanceOffset,size_t(sizes[6]));
    InitTlas(geometryData,std::span(bytes.data()+srcOffset,size_t(sizes[4])),instanceData);
    std::memcpy(bytes.data()+instanceOffset,instanceData.data(),size_t(sizes[6]));
    auto staging=Create(bytes.size(),VK_BUFFER_USAGE_TRANSFER_SRC_BIT,host);
    void* mapped{};Vk(vkMapMemory(device_,staging.memory,0,VK_WHOLE_SIZE,0,&mapped),"Forest staging map");
    std::memcpy(mapped,bytes.data(),bytes.size());vkUnmapMemory(device_,staging.memory);
    Vk(vkWaitForFences(device_,1,&fence,VK_TRUE,UINT64_MAX),"Forest upload wait");
    Vk(vkResetFences(device_,1,&fence),"Forest upload fence");
    Vk(vkResetCommandPool(device_,pool,0),"Forest upload command pool");
    VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};begin.flags=VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    Vk(vkBeginCommandBuffer(cmd,&begin),"Forest upload begin");
    VkDeviceSize offset=sizeof(Header);
    for(uint32_t i=0;i<7;++i){
        if(i!=4&&i!=5){const VkBufferCopy copy{offset,0,sizes[i]};vkCmdCopyBuffer(cmd,staging.buffer,buffers_[i].buffer,1,&copy);}
        offset+=sizes[i];
    }
    const VkBufferCopy partitionCopy{0,0,partitionData_.size};vkCmdCopyBuffer(cmd,partitionUpload_.buffer,partitionData_.buffer,1,&partitionCopy);
    vkCmdFillBuffer(cmd,treeSection_.buffer,0,VK_WHOLE_SIZE,0);
    vkCmdFillBuffer(cmd,hitHistory_.buffer,0,VK_WHOLE_SIZE,0);
    vkCmdFillBuffer(cmd,clasRanges_.buffer,0,VK_WHOLE_SIZE,0);
    vkCmdFillBuffer(cmd,clasAddresses_.buffer,0,VK_WHOLE_SIZE,0);
    vkCmdFillBuffer(cmd,clasSizes_.buffer,0,VK_WHOLE_SIZE,0);
    Barrier(cmd,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_ACCELERATION_STRUCTURE_BUILD_BIT_KHR,
        VK_ACCESS_TRANSFER_WRITE_BIT,VK_ACCESS_ACCELERATION_STRUCTURE_WRITE_BIT_KHR);
    Barrier(cmd,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,VK_ACCESS_TRANSFER_WRITE_BIT,VK_ACCESS_SHADER_READ_BIT|VK_ACCESS_SHADER_WRITE_BIT);
    PublishResidency(cmd); // persistent terminal groups only at startup
    VkImageMemoryBarrier transition{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
    transition.oldLayout=VK_IMAGE_LAYOUT_UNDEFINED;transition.newLayout=VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    transition.srcQueueFamilyIndex=transition.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;transition.image=texture_;transition.subresourceRange=view.subresourceRange;
    transition.dstAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;
    vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT,0,0,nullptr,0,nullptr,1,&transition);
    std::vector<VkBufferImageCopy> copies;
    for(uint32_t layer=0;layer<textureLayers;++layer)for(uint32_t mip=0,dim=header_.textureSize;mip<header_.mipCount;++mip,dim/=2){
        VkBufferImageCopy c{};c.bufferOffset=offset;c.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,mip,layer,1};c.imageExtent={dim,dim,1};
        copies.push_back(c);offset+=VkDeviceSize(dim)*dim*4;
    }
    vkCmdCopyBufferToImage(cmd,staging.buffer,texture_,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,uint32_t(copies.size()),copies.data());
    transition.oldLayout=VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;transition.newLayout=VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    transition.srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;transition.dstAccessMask=VK_ACCESS_SHADER_READ_BIT;
    vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,0,0,nullptr,0,nullptr,1,&transition);
    Barrier(cmd,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT|VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
        VK_ACCESS_TRANSFER_WRITE_BIT,VK_ACCESS_SHADER_READ_BIT);
    ReadClasAllocator(cmd);
    Vk(vkEndCommandBuffer(cmd),"Forest upload end");
    VkSubmitInfo submit{VK_STRUCTURE_TYPE_SUBMIT_INFO};submit.commandBufferCount=1;submit.pCommandBuffers=&cmd;
    Vk(vkQueueSubmit(xr_.Queue(),1,&submit,fence),"Forest upload submit");
    Vk(vkWaitForFences(device_,1,&fence,VK_TRUE,UINT64_MAX),"Forest upload complete");CheckClasAllocator();Destroy(staging);Destroy(partitionUpload_);
}
bool Renderer::PublishResidency(VkCommandBuffer cmd){
    builtClas_=builtBlas_=builtMerged_=0;
    if(!residency_.Dirty()){
        if(!freeClasGroups_.empty())PrepareClasWork(cmd);
        if(!hitCutChanged_)return false;
        hitCutChanged_=false;
        return PublishBlas(cmd);
    }
    EnsureClasBacking(); // previous render fence has completed; bind only new pages
    const bool retired=RetireBlas(cmd); // retire references before releasing any CLAS
    // Transfers and table publication occur in the same submission. Neither
    // eye nor the traversal can observe a partially uploaded group.
    for(const auto& t:residency_.Pending()){
        const VkBufferCopy v{sourceVertexOffset_+VkDeviceSize(t.mapping.vertexSource)*sizeof(Vertex),
            VkDeviceSize(t.mapping.vertexBase)*sizeof(Vertex),VkDeviceSize(t.vertices)*sizeof(Vertex)};
        const VkBufferCopy i{sourceIndexOffset_+VkDeviceSize(t.mapping.indexSource)*sizeof(uint32_t),
            VkDeviceSize(t.mapping.indexBase)*sizeof(uint32_t),VkDeviceSize(t.indices)*sizeof(uint32_t)};
        vkCmdCopyBuffer(cmd,source_.buffer,buffers_[4].buffer,1,&v);
        vkCmdCopyBuffer(cmd,source_.buffer,buffers_[5].buffer,1,&i);
    }
    // The same resident vertex/index ranges feed the NVIDIA CLAS builds.
    // Complete them before publishing the new resident group table.
    PublishClas(cmd);
    const bool changed=PublishBlas(cmd);
    std::memcpy(tableMap_,residency_.Table().data(),size_t(tableUpload_.size));
    const VkBufferCopy table{0,0,tableUpload_.size};vkCmdCopyBuffer(cmd,tableUpload_.buffer,buffers_[10].buffer,1,&table);
    Barrier(cmd,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT|VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
        VK_ACCESS_TRANSFER_WRITE_BIT,VK_ACCESS_SHADER_READ_BIT);
    residency_.Published();hitCutChanged_=false;
    return retired||changed;
}
void Renderer::CreateDescriptors(){
    std::array<VkDescriptorSetLayoutBinding,30> bindings{};
    for(uint32_t i=0;i<bindings.size();++i){
        auto& b=bindings[i];b.binding=i;b.descriptorCount=1;
        b.descriptorType=i==9?VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER:(i==10?VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER:VK_DESCRIPTOR_TYPE_STORAGE_BUFFER);
        b.stageFlags=VK_SHADER_STAGE_COMPUTE_BIT;
        if(i==0||i==1||i==2||i==4||i==5||i==6||i==10||i==11||i==12||i==23)b.stageFlags|=VK_SHADER_STAGE_FRAGMENT_BIT;
        if(i==27)b.stageFlags|=VK_SHADER_STAGE_FRAGMENT_BIT;
        if(i==29)b.stageFlags=VK_SHADER_STAGE_FRAGMENT_BIT;
        if(i==9)b.stageFlags|=VK_SHADER_STAGE_VERTEX_BIT|VK_SHADER_STAGE_FRAGMENT_BIT;
    }
    VkDescriptorSetLayoutCreateInfo lc{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};lc.bindingCount=uint32_t(bindings.size());lc.pBindings=bindings.data();
    Vk(vkCreateDescriptorSetLayout(device_,&lc,nullptr,&setLayout_),"Forest descriptor layout");
    const VkDescriptorPoolSize sizes[]={{VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,28},{VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,1},{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,1}};
    VkDescriptorPoolCreateInfo pc{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};pc.maxSets=1;pc.poolSizeCount=3;pc.pPoolSizes=sizes;
    Vk(vkCreateDescriptorPool(device_,&pc,nullptr,&pool_),"Forest descriptor pool");
    VkDescriptorSetAllocateInfo ai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};ai.descriptorPool=pool_;ai.descriptorSetCount=1;ai.pSetLayouts=&setLayout_;
    Vk(vkAllocateDescriptorSets(device_,&ai,&set_),"Forest descriptor set");
    std::array<VkDescriptorBufferInfo,30> info{};
    std::array<VkWriteDescriptorSet,30> writes{};
    for(uint32_t i=0;i<bindings.size();++i){
        if(i==10)continue;
        const auto slot=i>10?i-1:i;
        const auto& buffer=i==29?treeSection_:i==28?treeWrites_:i==27?treeSection_:i==26?hitDemand_:i==25?hitLinks_:i==24?hitHistory_:i==23?hitSamples_:i==22?partitionDispatch_:i==21?activeBlocks_:i==20?partitionData_:i==19?mergeDemand_:i==18?ptlasOps_:i==17?previousBlas_:i==16?blasAddresses_:buffers_[slot];
        info[i]=i==29?engravingBuffer_:VkDescriptorBufferInfo{buffer.buffer,0,buffer.size};
        writes[i]={VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};writes[i].dstSet=set_;writes[i].dstBinding=i;writes[i].descriptorCount=1;
        writes[i].descriptorType=bindings[i].descriptorType;writes[i].pBufferInfo=&info[i];
    }
    VkDescriptorImageInfo image{sampler_,textureView_,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
    writes[10]={VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};writes[10].dstSet=set_;writes[10].dstBinding=10;writes[10].descriptorCount=1;
    writes[10].descriptorType=VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;writes[10].pImageInfo=&image;
    vkUpdateDescriptorSets(device_,uint32_t(writes.size()),writes.data(),0,nullptr);
    const VkPushConstantRange push{VK_SHADER_STAGE_VERTEX_BIT|VK_SHADER_STAGE_FRAGMENT_BIT,0,sizeof(uint32_t)};
    VkPipelineLayoutCreateInfo layout{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};layout.setLayoutCount=1;layout.pSetLayouts=&setLayout_;
    layout.pushConstantRangeCount=1;layout.pPushConstantRanges=&push;
    Vk(vkCreatePipelineLayout(device_,&layout,nullptr,&layout_),"Forest pipeline layout");
}
VkShaderModule Renderer::Shader(const wchar_t* path){
    const auto bytes=Read(path);if(bytes.size()%4)Fail("Forest SPIR-V alignment");
    std::vector<uint32_t> words(bytes.size()/4);std::memcpy(words.data(),bytes.data(),bytes.size());
    if(words.empty()||words[0]!=0x07230203u)Fail("Forest SPIR-V header");
    VkShaderModuleCreateInfo c{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};c.codeSize=bytes.size();c.pCode=words.data();
    VkShaderModule module{};Vk(vkCreateShaderModule(device_,&c,nullptr,&module),"Forest shader module");return module;
}
VkPipeline Renderer::Compute(const wchar_t* path){
    auto module=Shader(path);
    VkComputePipelineCreateInfo c{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};c.layout=layout_;
    c.stage={VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO};c.stage.stage=VK_SHADER_STAGE_COMPUTE_BIT;c.stage.module=module;c.stage.pName="main";
    VkPipeline pipeline{};Vk(vkCreateComputePipelines(device_,VK_NULL_HANDLE,1,&c,nullptr,&pipeline),"Forest compute pipeline");
    vkDestroyShaderModule(device_,module,nullptr);return pipeline;
}
void Renderer::CreatePipelines(VkRenderPass pass,bool night){
    hitPropagate_=Compute(L"shaders/forest_hit_propagate.comp.spv");hitResolve_=Compute(L"shaders/forest_hit_resolve.comp.spv");
    partitionSetup_=Compute(L"shaders/forest_partition_setup.comp.spv");partitionAggregate_=Compute(L"shaders/forest_partition_aggregate.comp.spv");
    select_=Compute(L"shaders/forest_select.comp.spv");assign_=Compute(L"shaders/forest_assign_blas.comp.spv");ptlasFinalize_=Compute(L"shaders/forest_ptlas_finalize.comp.spv");
    auto vertex=Shader(L"shaders/forest_ray.vert.spv"),fragment=Shader(L"shaders/forest_ray.frag.spv");
    VkPipelineShaderStageCreateInfo stages[2]{};
    stages[0].sType=stages[1].sType=VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stages[0].stage=VK_SHADER_STAGE_VERTEX_BIT;stages[0].module=vertex;stages[0].pName="main";
    stages[1].stage=VK_SHADER_STAGE_FRAGMENT_BIT;stages[1].module=fragment;stages[1].pName="main";
    const uint32_t nightValue=night;
    const VkSpecializationMapEntry entry{0,0,sizeof(nightValue)};
    const VkSpecializationInfo specialization{1,&entry,sizeof(nightValue),&nightValue};
    stages[1].pSpecializationInfo=&specialization;
    const VkViewport viewport{0,0,float(xr_.Width()),float(xr_.Height()),0,1};
    const VkRect2D scissor{{0,0},{xr_.Width(),xr_.Height()}};
    VkPipelineViewportStateCreateInfo vp{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};vp.viewportCount=1;vp.pViewports=&viewport;vp.scissorCount=1;vp.pScissors=&scissor;
    VkPipelineRasterizationStateCreateInfo rs{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};rs.polygonMode=VK_POLYGON_MODE_FILL;rs.cullMode=VK_CULL_MODE_NONE;rs.frontFace=VK_FRONT_FACE_COUNTER_CLOCKWISE;rs.lineWidth=1;
    VkPipelineMultisampleStateCreateInfo ms{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};ms.rasterizationSamples=VK_SAMPLE_COUNT_1_BIT;
    VkPipelineDepthStencilStateCreateInfo ds{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};ds.depthTestEnable=VK_TRUE;ds.depthWriteEnable=VK_TRUE;ds.depthCompareOp=VK_COMPARE_OP_GREATER_OR_EQUAL;
    VkPipelineColorBlendAttachmentState attachment{};attachment.colorWriteMask=VK_COLOR_COMPONENT_R_BIT|VK_COLOR_COMPONENT_G_BIT|VK_COLOR_COMPONENT_B_BIT|VK_COLOR_COMPONENT_A_BIT;
    VkPipelineColorBlendStateCreateInfo blend{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};blend.attachmentCount=1;blend.pAttachments=&attachment;
    VkPipelineVertexInputStateCreateInfo vi{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
    VkPipelineInputAssemblyStateCreateInfo ia{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};ia.topology=VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    VkGraphicsPipelineCreateInfo c{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};c.stageCount=2;c.pStages=stages;c.pVertexInputState=&vi;c.pInputAssemblyState=&ia;c.pViewportState=&vp;
    c.pRasterizationState=&rs;c.pMultisampleState=&ms;c.pDepthStencilState=&ds;c.pColorBlendState=&blend;c.layout=layout_;c.renderPass=pass;
    Vk(vkCreateGraphicsPipelines(device_,VK_NULL_HANDLE,1,&c,nullptr,&draw_),"Forest primary ray query pipeline");
    vkDestroyShaderModule(device_,vertex,nullptr);vkDestroyShaderModule(device_,fragment,nullptr);
}
void Renderer::Update(const XRFrame& frame,bool blasChanged){
    Frame f{};
    for(uint32_t i=0;i<2;++i){f.vp[i]=frame.vp[i];f.eyes[i]=frame.eyePixels[i];}
    f.counts[0]=header_.instanceCount;f.counts[1]=header_.geometryCount;f.counts[2]=uint32_t(blasVariants_.size());
    f.params[0]=2.f; f.params[1]=float(header_.speciesCount);f.params[2]=frame.input.farClipMeters; // projected error in pixels; a quality setting, not a distance ring.
    f.counts[3]=ptlasBuilt_?0u:1u;
    f.ptlas[0]=uint32_t(tlasAddress_);f.ptlas[1]=uint32_t(tlasAddress_>>32);
    f.ptlas[2]=partitionCount_;f.ptlas[3]=++partitionFrame_;
    // Invalidate only when the set of assignable BLAS or an address changed.
    // Raw feedback can change without changing the rendered cuts.
    f.params[3]=(!ptlasBuilt_||blasChanged)?1.f:0.f;
    std::memcpy(frameMap_,&f,sizeof(f));
}
void Renderer::SetTreeSection(uint32_t source,float scale,const Pose& pose){
    if(source>=header_.instanceCount||scale<=0.f)return;
    section_.source=source;
    section_.active=1;
    ++section_.serial;
    XMFLOAT4X4 transform{};
    XMStoreFloat4x4(&transform,XMMatrixScaling(scale,scale,scale)*Matrix(pose));
    section_.rows[0]={transform._11,transform._21,transform._31,transform._41};
    section_.rows[1]={transform._12,transform._22,transform._32,transform._42};
    section_.rows[2]={transform._13,transform._23,transform._33,transform._43};
    sectionDirty_=true;
}

void Renderer::Select(VkCommandBuffer cmd,const XRFrame& frame,bool forceClassification){
    const bool blasChanged=PublishResidency(cmd);
    Update(frame,blasChanged||forceClassification);
    if(sectionDirty_){
        vkCmdUpdateBuffer(cmd,treeSection_.buffer,0,sizeof(section_),&section_);
        Barrier(cmd,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT|VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                VK_ACCESS_TRANSFER_WRITE_BIT,VK_ACCESS_SHADER_READ_BIT);
        sectionDirty_=false;
    }
    vkCmdFillBuffer(cmd,buffers_[8].buffer,0,sizeof(Status),0);
    vkCmdFillBuffer(cmd,buffers_[14].buffer,0,VK_WHOLE_SIZE,0);
    vkCmdFillBuffer(cmd,mergeDemand_.buffer,0,VK_WHOLE_SIZE,0);
    vkCmdFillBuffer(cmd,hitSamples_.buffer,0,VK_WHOLE_SIZE,0xffffffffu);
    Barrier(cmd,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,VK_ACCESS_TRANSFER_WRITE_BIT,VK_ACCESS_SHADER_READ_BIT|VK_ACCESS_SHADER_WRITE_BIT);
    const VkDispatchIndirectCommand dispatch{0,1,1};vkCmdUpdateBuffer(cmd,partitionDispatch_.buffer,0,sizeof(dispatch),&dispatch);
    // Persisted partition state and previous BLAS references were written by
    // earlier submissions. Explicitly make them visible to this frame.
    Barrier(cmd,VK_PIPELINE_STAGE_TRANSFER_BIT|VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
        VK_ACCESS_TRANSFER_WRITE_BIT|VK_ACCESS_SHADER_WRITE_BIT,VK_ACCESS_SHADER_READ_BIT|VK_ACCESS_SHADER_WRITE_BIT);
    vkCmdBindDescriptorSets(cmd,VK_PIPELINE_BIND_POINT_COMPUTE,layout_,0,1,&set_,0,nullptr);
    vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_COMPUTE,partitionSetup_);
    vkCmdDispatch(cmd,(partitionCount_+127)/128,1,1);
    Barrier(cmd,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT|VK_PIPELINE_STAGE_DRAW_INDIRECT_BIT,
        VK_ACCESS_SHADER_WRITE_BIT,VK_ACCESS_SHADER_READ_BIT|VK_ACCESS_SHADER_WRITE_BIT|VK_ACCESS_INDIRECT_COMMAND_READ_BIT);
    vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_COMPUTE,select_);
    vkCmdDispatchIndirect(cmd,partitionDispatch_.buffer,0);
    Barrier(cmd,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,VK_ACCESS_SHADER_WRITE_BIT,VK_ACCESS_SHADER_READ_BIT|VK_ACCESS_SHADER_WRITE_BIT);
    // Requests and reference totals from skipped cached partitions remain
    // present in the aggregate; only merged/pending work must run every frame.
    vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_COMPUTE,partitionAggregate_);
    vkCmdDispatch(cmd,(partitionCount_+127)/128,1,1);
    // Prepare one indirect operation. The initial write uses all instances;
    // subsequent UPDATE_INSTANCE arguments are compacted on the device.
    struct Operations {VkBuildPartitionedAccelerationStructureIndirectCommandNV op,section;uint32_t count,pad;};
    static_assert(sizeof(Operations)==56&&offsetof(Operations,count)==48);
    Operations ops{};
    ops.op.opType=ptlasBuilt_?VK_PARTITIONED_ACCELERATION_STRUCTURE_OP_TYPE_UPDATE_INSTANCE_NV:VK_PARTITIONED_ACCELERATION_STRUCTURE_OP_TYPE_WRITE_INSTANCE_NV;
    ops.op.argCount=ptlasBuilt_?0u:header_.instanceCount;
    ops.op.argData={buffers_[7].address,ptlasBuilt_?sizeof(VkPartitionedAccelerationStructureUpdateInstanceDataNV):sizeof(VkPartitionedAccelerationStructureWriteInstanceDataNV)};
    ops.section.opType=VK_PARTITIONED_ACCELERATION_STRUCTURE_OP_TYPE_WRITE_INSTANCE_NV;
    ops.section.argData={treeWrites_.address,sizeof(VkPartitionedAccelerationStructureWriteInstanceDataNV)};
    ops.count=1;
    vkCmdUpdateBuffer(cmd,ptlasOps_.buffer,0,sizeof(ops),&ops);
    Barrier(cmd,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,VK_ACCESS_TRANSFER_WRITE_BIT,VK_ACCESS_SHADER_READ_BIT|VK_ACCESS_SHADER_WRITE_BIT);
    vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_COMPUTE,assign_);
    vkCmdDispatchIndirect(cmd,partitionDispatch_.buffer,0);
    Barrier(cmd,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,VK_ACCESS_SHADER_WRITE_BIT,VK_ACCESS_SHADER_READ_BIT|VK_ACCESS_SHADER_WRITE_BIT);
    vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_COMPUTE,ptlasFinalize_);vkCmdDispatch(cmd,1,1,1);
    BuildTlas(cmd);
}
void Renderer::Draw(VkCommandBuffer cmd,uint32_t eye){
    vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,draw_);
    vkCmdBindDescriptorSets(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,layout_,0,1,&set_,0,nullptr);
    vkCmdPushConstants(cmd,layout_,VK_SHADER_STAGE_VERTEX_BIT|VK_SHADER_STAGE_FRAGMENT_BIT,0,sizeof(eye),&eye);
    vkCmdDraw(cmd,3,1,0,0);
}
void Renderer::ReadStatus(VkCommandBuffer cmd){
    ResolveHits(cmd);
    ReadClasAllocator(cmd);
    Barrier(cmd,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT|VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_ACCESS_SHADER_WRITE_BIT|VK_ACCESS_TRANSFER_WRITE_BIT,VK_ACCESS_TRANSFER_READ_BIT);
    VkBufferCopy copy{0,0,sizeof(Status)};vkCmdCopyBuffer(cmd,buffers_[8].buffer,readback_.buffer,1,&copy);
    const VkBufferCopy blasDemand{0,sizeof(Status),buffers_[14].size};vkCmdCopyBuffer(cmd,buffers_[14].buffer,readback_.buffer,1,&blasDemand);
    const VkBufferCopy updated{52,sizeof(Status)+buffers_[14].size,sizeof(uint32_t)};vkCmdCopyBuffer(cmd,ptlasOps_.buffer,readback_.buffer,1,&updated);
    const VkBufferCopy merged{0,sizeof(Status)+buffers_[14].size+sizeof(uint32_t),mergeDemand_.size};vkCmdCopyBuffer(cmd,mergeDemand_.buffer,readback_.buffer,1,&merged);
    const VkBufferCopy hits{0,merged.dstOffset+merged.size,hitDemand_.size};vkCmdCopyBuffer(cmd,hitDemand_.buffer,readback_.buffer,1,&hits);
    Barrier(cmd,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_HOST_BIT,VK_ACCESS_TRANSFER_WRITE_BIT,VK_ACCESS_HOST_READ_BIT);
}
void Renderer::CheckStatus(){
    // This recording's fence has completed. Only compact BLAS updates need
    // argument storage after the initial full instance write.
    if(buffers_[7].size==VkDeviceSize(header_.instanceCount)*sizeof(VkPartitionedAccelerationStructureWriteInstanceDataNV))
        ReleaseTlasInitArgs();
    Status s{};std::memcpy(&s,statusMap_,sizeof(s));
    selectedClusters_=s.count;activePartitions_=s.activePartitions;activeInstances_=s.activeInstances;
    std::memcpy(&ptlasUpdates_,static_cast<const char*>(statusMap_)+sizeof(Status)+buffers_[14].size,sizeof(uint32_t));
    CheckClasAllocator();
    ReleaseRetired();
    if(s.overflow)Fail("Forest TLAS cluster reference counter overflow");
    // Existing render fence has completed. Requests are acted upon only for
    // the next frame, after the previous resident cut is no longer in use.
    const auto* demand=reinterpret_cast<const uint32_t*>(static_cast<const char*>(statusMap_)+sizeof(Status));
    const auto* merged=demand+header_.speciesCount+1;
    std::copy_n(merged,header_.groupCount,requests_.begin());
    // The classified ray instances request complete cached cuts, including
    // off-frustum trees. Translate that GPU demand into whole-group requests.
    MarkBlasRequests(requests_,std::span<const uint32_t>(demand,header_.speciesCount));
    const auto* hits=merged+header_.groupCount;
    hitGroups_=hitEligibleGroups_=0;
    for(uint32_t g=0;g<header_.groupCount;++g){
        hitGroups_+=(hits[g]&2u)!=0u;hitEligibleGroups_+=(hits[g]&1u)!=0u;
        // Camera demand AND recent, cone-qualified hit demand. The GPU
        // computes the eligibility using the same object-space error units
        // as the baked hierarchy; preserve complete coarser closure.
        requests_[g]&=hits[g]&1u;
    }
    residency_.CompleteDemand(requests_);
    if(hitCut_!=requests_){hitCut_=requests_;hitCutChanged_=true;}
    residency_.Advance(requests_);
}
VkDeviceSize Renderer::ResidentBytes()const{
    VkDeviceSize bytes=imageAllocation_+clasAllocation_+clasAddresses_.allocated+clasSizes_.allocated+clasScratch_.allocated+
        blasAllocation_+blasRefs_.allocated+blasAddresses_.allocated+blasSizes_.allocated+blasScratch_.allocated+tlasStorage_.allocated+tlasScratch_.allocated+previousBlas_.allocated+ptlasOps_.allocated+mergeDemand_.allocated;
    for(uint32_t i=0;i<buffers_.size();++i)if(i!=9)bytes+=buffers_[i].allocated;
    bytes+=clasTemporary_.allocated+clasTemporaryAddresses_.allocated+clasRanges_.allocated+clasGaps_.allocated+partitionData_.allocated+activeBlocks_.allocated+partitionDispatch_.allocated+hitSamples_.allocated+hitHistory_.allocated+hitLinks_.allocated+hitDemand_.allocated;
    for(const auto& b:retiredBlas_)bytes+=b.allocated;return bytes;
}
Renderer::~Renderer(){
    DestroyHitStreaming();
    if(partitionSetup_)vkDestroyPipeline(device_,partitionSetup_,nullptr);if(partitionAggregate_)vkDestroyPipeline(device_,partitionAggregate_,nullptr);
    if(draw_)vkDestroyPipeline(device_,draw_,nullptr);if(select_)vkDestroyPipeline(device_,select_,nullptr);if(assign_)vkDestroyPipeline(device_,assign_,nullptr);if(ptlasFinalize_)vkDestroyPipeline(device_,ptlasFinalize_,nullptr);
    if(layout_)vkDestroyPipelineLayout(device_,layout_,nullptr);if(pool_)vkDestroyDescriptorPool(device_,pool_,nullptr);if(setLayout_)vkDestroyDescriptorSetLayout(device_,setLayout_,nullptr);
    if(sampler_)vkDestroySampler(device_,sampler_,nullptr);if(textureView_)vkDestroyImageView(device_,textureView_,nullptr);
    if(texture_)vkDestroyImage(device_,texture_,nullptr);if(textureMemory_)vkFreeMemory(device_,textureMemory_,nullptr);
    if(frameMap_)vkUnmapMemory(device_,buffers_[9].memory);if(statusMap_)vkUnmapMemory(device_,readback_.memory);
    DestroyTlas();
    DestroyBlas();
    DestroyClas();
    if(tableMap_)vkUnmapMemory(device_,tableUpload_.memory);
    for(auto& b:buffers_)Destroy(b);Destroy(readback_);Destroy(tableUpload_);Destroy(source_);
}
}
