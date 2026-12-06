#include "VulkanRenderer.h"
#include "ForestRenderer.h"
#define CGLTF_IMPLEMENTATION
#include "PropSurface.h"
#include <fstream>
#include <memory>
#include <functional>
#include <cstddef>
#include <cstring>
#include <iterator>
#include <limits>

namespace OASIS {
std::filesystem::path RuntimeFile(const wchar_t* relative){
    wchar_t path[32768];const auto n=GetModuleFileNameW(nullptr,path,DWORD(std::size(path)));
    if(!n||n>=std::size(path))Fail("Executable path");
    return std::filesystem::path(std::wstring(path,n)).parent_path()/relative;
}
namespace {
std::vector<char> Bytes(const std::filesystem::path& path){
    std::ifstream stream(path,std::ios::binary|std::ios::ate);
    if(!stream)Fail("Missing Vulkan runtime file");
    const auto end=stream.tellg();if(end<=0)Fail("Empty Vulkan runtime file");
    std::vector<char> bytes(static_cast<size_t>(end));stream.seekg(0);
    if(!stream.read(bytes.data(),std::streamsize(bytes.size())))Fail("Read Vulkan runtime file");
    return bytes;
}
}
VulkanRenderer::VulkanRenderer(XR& xr,const Forest::CanopyLibrary& canopy,bool night)
    :xr_(xr),device_(xr.Device()),night_(night),fireflies_(canopy),canopy_(canopy){
    VkCommandPoolCreateInfo cp{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};cp.queueFamilyIndex=xr_.QueueFamily();
    Vk(vkCreateCommandPool(device_,&cp,nullptr,&commands_),"Vulkan command pool");
    VkCommandBufferAllocateInfo ca{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};ca.commandPool=commands_;ca.level=VK_COMMAND_BUFFER_LEVEL_PRIMARY;ca.commandBufferCount=1;
    Vk(vkAllocateCommandBuffers(device_,&ca,&command_),"Vulkan command buffer");
    VkFenceCreateInfo fc{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};fc.flags=VK_FENCE_CREATE_SIGNALED_BIT;
    Vk(vkCreateFence(device_,&fc,nullptr,&fence_),"Vulkan fence");
    CreateGeometry();CreateTargets();
    forest_=std::make_unique<Forest::Renderer>(xr_,pass_,commands_,command_,fence_,night_,VkDescriptorBufferInfo{engravingState_,0,engravingBytes_});
    if(forest_->Info().geometryCount!=Forest::SpeciesCount*2||forest_->Info().textureLayers!=textureLayers_)
        Fail("BASALT texture atlas mismatch");
    CreatePipelines();
    CreateEngravingPipelines();
    if(night_){
        Buffer(Fireflies::Count*6*sizeof(Vertex),VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,fireflyBuffer_,fireflyMemory_);
        void* mapped{};
        Vk(vkMapMemory(device_,fireflyMemory_,0,VK_WHOLE_SIZE,0,&mapped),"Firefly vertex map");
        fireflyMap_=static_cast<Vertex*>(mapped);
    }
    CreateTelemetry();
}
uint32_t VulkanRenderer::MemoryType(uint32_t bits,VkMemoryPropertyFlags flags)const{
    VkPhysicalDeviceMemoryProperties props{};vkGetPhysicalDeviceMemoryProperties(xr_.PhysicalDevice(),&props);
    for(uint32_t i=0;i<props.memoryTypeCount;++i)
        if((bits&(1u<<i))&&(props.memoryTypes[i].propertyFlags&flags)==flags)return i;
    Fail("Vulkan memory type unavailable");
}
void VulkanRenderer::Buffer(VkDeviceSize size,VkBufferUsageFlags usage,VkMemoryPropertyFlags flags,VkBuffer& buffer,VkDeviceMemory& memory){
    VkBufferCreateInfo ci{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};ci.size=size;ci.usage=usage;ci.sharingMode=VK_SHARING_MODE_EXCLUSIVE;
    Vk(vkCreateBuffer(device_,&ci,nullptr,&buffer),"Vulkan buffer");
    VkMemoryRequirements req{};vkGetBufferMemoryRequirements(device_,buffer,&req);
    VkMemoryAllocateInfo a{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};a.allocationSize=req.size;a.memoryTypeIndex=MemoryType(req.memoryTypeBits,flags);
    Vk(vkAllocateMemory(device_,&a,nullptr,&memory),"Vulkan buffer memory");
    Vk(vkBindBufferMemory(device_,buffer,memory,0),"Vulkan bind buffer");
}
void VulkanRenderer::BeginCommands(){
    Vk(vkWaitForFences(device_,1,&fence_,VK_TRUE,UINT64_MAX),"Wait frame fence");
    Vk(vkResetFences(device_,1,&fence_),"Reset frame fence");
    Vk(vkResetCommandPool(device_,commands_,0),"Reset Vulkan command pool");
    VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};bi.flags=VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    Vk(vkBeginCommandBuffer(command_,&bi),"Begin Vulkan commands");
}
void VulkanRenderer::SubmitAndWait(){
    Vk(vkEndCommandBuffer(command_),"End Vulkan commands");
    VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};si.commandBufferCount=1;si.pCommandBuffers=&command_;
    Vk(vkQueueSubmit(xr_.Queue(),1,&si,fence_),"Submit Vulkan frame");
    // The XR runtime owns the images again after release. Finish the submitted
    // work before returning them; no queue-wide idle in the frame loop.
    Vk(vkWaitForFences(device_,1,&fence_,VK_TRUE,UINT64_MAX),"Finish Vulkan frame");
}
void VulkanRenderer::CreateGeometry(){
    constexpr float half=Forest::TerritoryHalf;
    std::vector<Vertex> vertices={
        {{-half,0,-half},{0,1,0},{.19f,.22f,.19f,-1.f},{}},
        {{-half,0, half},{0,1,0},{.19f,.22f,.19f,-1.f},{}},
        {{ half,0, half},{0,1,0},{.19f,.22f,.19f,-1.f},{}},
        {{ half,0,-half},{0,1,0},{.19f,.22f,.19f,-1.f},{}}
    };
    std::vector<uint32_t> indices={0,1,2,0,2,3};ground_={0,6};
    constexpr uint32_t groundLayer=Forest::SpeciesCount*2;
    for(auto& vertex:vertices)vertex.layer=int32_t(groundLayer);
    textureLayers_=groundLayer+1;
    auto load=[&](const wchar_t* file,Model& model,bool target=false){
        const auto bytes=Bytes(RuntimeFile(file));
        cgltf_options options{};cgltf_data* raw{};
        if(cgltf_parse(&options,bytes.data(),bytes.size(),&raw)!=cgltf_result_success)Fail("GLB parse");
        std::unique_ptr<cgltf_data,decltype(&cgltf_free)> data(raw,cgltf_free);
        if(cgltf_load_buffers(&options,data.get(),nullptr)!=cgltf_result_success)Fail("GLB buffer load");
        std::vector<int32_t> layers(data->materials_count,-1);
        if(target)for(size_t m=0;m<data->materials_count;++m)
            if(HasEmbeddedBaseColor(data->materials[m]))layers[m]=int32_t(textureLayers_++);
        std::vector<uint32_t> opaque,transparent;
        auto appendNode=[&](const cgltf_node* node){
            if(!node->mesh)return;
            float matrix[16];cgltf_node_transform_world(node,matrix);
            XMFLOAT4X4 gltfMatrix{};std::memcpy(&gltfMatrix,matrix,sizeof(matrix));
            // Preserve the original OASIS model basis: glTF RH -> world LH.
            const auto world=XMLoadFloat4x4(&gltfMatrix)*XMMatrixScaling(1,1,-1);
            const auto normals=XMMatrixTranspose(XMMatrixInverse(nullptr,world));
            for(cgltf_size i=0;i<node->mesh->primitives_count;++i){
                const auto& p=node->mesh->primitives[i];
                if(p.type!=cgltf_primitive_type_triangles)Fail("GLB primitive is not triangles");
                const cgltf_accessor* pos=nullptr;const cgltf_accessor* normal=nullptr;const cgltf_accessor* uv=nullptr;
                for(cgltf_size a=0;a<p.attributes_count;++a){
                    if(p.attributes[a].type==cgltf_attribute_type_position)pos=p.attributes[a].data;
                    if(p.attributes[a].type==cgltf_attribute_type_normal)normal=p.attributes[a].data;
                    if(p.attributes[a].type==cgltf_attribute_type_texcoord&&p.attributes[a].index==0)uv=p.attributes[a].data;
                }
                if(!pos||pos->count==0)Fail("GLB positions missing");
                const auto* material=p.material;
                XMFLOAT4 color{.7f,.7f,.7f,1.f};XMFLOAT3 emission{};
                const bool blend=material&&material->alpha_mode==cgltf_alpha_mode_blend;
                if(material){
                    if(material->has_pbr_metallic_roughness){
                        const auto* c=material->pbr_metallic_roughness.base_color_factor;color={c[0],c[1],c[2],c[3]};
                    }
                    emission={material->emissive_factor[0],material->emissive_factor[1],material->emissive_factor[2]};
                }
                if(!blend)color.w=1.f;
                const int32_t layer=material?layers[size_t(material-data->materials)]:-1;
                if(layer>=0&&!uv)Fail("Textured BASALT target requires UVs");
                const uint32_t base=uint32_t(vertices.size());
                if(pos->count>UINT32_MAX-base)Fail("GLB vertex count");
                for(cgltf_size v=0;v<pos->count;++v){
                    float xyz[3]{},n[3]{0,1,0};
                    if(!cgltf_accessor_read_float(pos,v,xyz,3))Fail("GLB vertex read");
                    if(normal&&!cgltf_accessor_read_float(normal,v,n,3))Fail("GLB normal read");
                    float tex[2]{};
                    if(layer>=0&&!cgltf_accessor_read_float(uv,v,tex,2))Fail("BASALT target UV read");
                    vertices.push_back({TransformPoint({xyz[0],xyz[1],xyz[2]},world),
                        Unit(TransformDirection({n[0],n[1],n[2]},normals)),color,emission,{tex[0],tex[1]},layer});
                }
                auto& out=blend?transparent:opaque;
                const auto count=p.indices?p.indices->count:pos->count;
                if(count%3!=0)Fail("GLB triangle indices");
                for(cgltf_size j=0;j<count;++j){
                    const auto index=p.indices?cgltf_accessor_read_index(p.indices,j):j;
                    if(index>=pos->count)Fail("GLB index out of range");
                    out.push_back(base+uint32_t(index));
                }
            }
        };
        std::function<void(const cgltf_node*)> visit=[&](const cgltf_node* node){
            appendNode(node);for(cgltf_size i=0;i<node->children_count;++i)visit(node->children[i]);
        };
        const auto* scene=data->scene?data->scene:(data->scenes_count?data->scenes:nullptr);
        if(scene)for(cgltf_size i=0;i<scene->nodes_count;++i)visit(scene->nodes[i]);
        else for(cgltf_size i=0;i<data->nodes_count;++i)if(!data->nodes[i].parent)visit(&data->nodes[i]);
        if(opaque.empty()&&transparent.empty())Fail("GLB has no renderable geometry");
        model.solid={uint32_t(indices.size()),uint32_t(opaque.size())};indices.insert(indices.end(),opaque.begin(),opaque.end());
        model.glass={uint32_t(indices.size()),uint32_t(transparent.size())};indices.insert(indices.end(),transparent.begin(),transparent.end());
    };
    load(L"phosphor_orbit.glb",tool_);load(L"glove_left.glb",left_);load(L"glove_right.glb",right_);
    load(L"basalt_equipped.glb",basalt_);
    for(size_t i=0;i<targets_.size();++i)load(BasaltYard::Targets[i].file,targets_[i],true);
    std::array<EngravingProp,BasaltYard::Targets.size()> props{};
    std::vector<EngravingTriangle> triangles;
    for(size_t i=0;i<props.size();++i){
        auto& prop=props[i];
        const auto p=BasaltYard::Targets[i].position;
        prop.pose={p.x,p.y,p.z,0};
        constexpr float max=std::numeric_limits<float>::max();
        prop.low={max,max,max,0};
        prop.high={-max,-max,-max,0};
        prop.range[0]=uint32_t(triangles.size());
        for(auto range:{targets_[i].solid,targets_[i].glass}){
            for(uint32_t j=0;j<range.count;j+=3){
                EngravingTriangle triangle{};
                for(uint32_t k=0;k<3;++k){
                    const auto v=vertices[indices[range.first+j+k]].position;
                    triangle[k]={v.x,v.y,v.z,0};
                    prop.low.x=std::min(prop.low.x,v.x);prop.high.x=std::max(prop.high.x,v.x);
                    prop.low.y=std::min(prop.low.y,v.y);prop.high.y=std::max(prop.high.y,v.y);
                    prop.low.z=std::min(prop.low.z,v.z);prop.high.z=std::max(prop.high.z,v.z);
                }
                triangles.push_back(triangle);
            }
        }
        prop.range[1]=uint32_t(triangles.size())-prop.range[0];
    }
    CreateEngravingTargets(props,triangles);
    const VkDeviceSize vertexBytes=vertices.size()*sizeof(Vertex),indexBytes=indices.size()*sizeof(uint32_t);
    indexOffset_=(vertexBytes+3u)&~VkDeviceSize(3u);const auto total=indexOffset_+indexBytes;
    VkBuffer staging{};VkDeviceMemory stagingMemory{};
    Buffer(total,VK_BUFFER_USAGE_TRANSFER_SRC_BIT,VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,staging,stagingMemory);
    void* mapped{};Vk(vkMapMemory(device_,stagingMemory,0,total,0,&mapped),"Map geometry staging");
    std::memcpy(mapped,vertices.data(),size_t(vertexBytes));std::memcpy(static_cast<char*>(mapped)+indexOffset_,indices.data(),size_t(indexBytes));
    vkUnmapMemory(device_,stagingMemory);
    Buffer(total,VK_BUFFER_USAGE_TRANSFER_DST_BIT|VK_BUFFER_USAGE_VERTEX_BUFFER_BIT|VK_BUFFER_USAGE_INDEX_BUFFER_BIT,VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,geometry_,memory_);
    BeginCommands();
    const VkBufferCopy copy{0,0,total};vkCmdCopyBuffer(command_,staging,geometry_,1,&copy);
    VkBufferMemoryBarrier barrier{VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER};barrier.srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;
    barrier.dstAccessMask=VK_ACCESS_VERTEX_ATTRIBUTE_READ_BIT|VK_ACCESS_INDEX_READ_BIT;barrier.srcQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;barrier.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;
    barrier.buffer=geometry_;barrier.offset=0;barrier.size=VK_WHOLE_SIZE;
    vkCmdPipelineBarrier(command_,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_VERTEX_INPUT_BIT,0,0,nullptr,1,&barrier,0,nullptr);
    SubmitAndWait();vkDestroyBuffer(device_,staging,nullptr);vkFreeMemory(device_,stagingMemory,nullptr);
}
void VulkanRenderer::CreateTargets(){
    VkAttachmentDescription attachments[2]{};
    attachments[0].format=xr_.Format();attachments[0].samples=VK_SAMPLE_COUNT_1_BIT;
    attachments[0].loadOp=VK_ATTACHMENT_LOAD_OP_CLEAR;attachments[0].storeOp=VK_ATTACHMENT_STORE_OP_STORE;
    attachments[0].stencilLoadOp=VK_ATTACHMENT_LOAD_OP_DONT_CARE;attachments[0].stencilStoreOp=VK_ATTACHMENT_STORE_OP_DONT_CARE;
    attachments[0].initialLayout=attachments[0].finalLayout=VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    attachments[1].format=xr_.DepthFormat();attachments[1].samples=VK_SAMPLE_COUNT_1_BIT;
    attachments[1].loadOp=VK_ATTACHMENT_LOAD_OP_CLEAR;attachments[1].storeOp=VK_ATTACHMENT_STORE_OP_STORE;
    attachments[1].stencilLoadOp=VK_ATTACHMENT_LOAD_OP_DONT_CARE;attachments[1].stencilStoreOp=VK_ATTACHMENT_STORE_OP_DONT_CARE;
    attachments[1].initialLayout=attachments[1].finalLayout=VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
    const VkAttachmentReference color{0,VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL},depth{1,VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL};
    VkSubpassDescription sub{};sub.pipelineBindPoint=VK_PIPELINE_BIND_POINT_GRAPHICS;sub.colorAttachmentCount=1;sub.pColorAttachments=&color;sub.pDepthStencilAttachment=&depth;
    VkSubpassDependency dependency{};dependency.srcSubpass=VK_SUBPASS_EXTERNAL;dependency.dstSubpass=0;
    dependency.srcStageMask=dependency.dstStageMask=VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT|VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT|VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
    dependency.dstAccessMask=VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT|VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;dependency.dependencyFlags=VK_DEPENDENCY_BY_REGION_BIT;
    VkRenderPassCreateInfo rp{VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO};rp.attachmentCount=2;rp.pAttachments=attachments;
    rp.subpassCount=1;rp.pSubpasses=&sub;rp.dependencyCount=1;rp.pDependencies=&dependency;
    Vk(vkCreateRenderPass(device_,&rp,nullptr,&pass_),"Vulkan render pass");
    auto views=[&](const auto& images,VkFormat format,VkImageAspectFlags aspect,std::vector<VkImageView>& output){
        for(const auto& image:images)for(uint32_t eye=0;eye<xr_.ViewCount();++eye){
            VkImageViewCreateInfo ci{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};ci.image=image.image;ci.viewType=VK_IMAGE_VIEW_TYPE_2D;ci.format=format;
            ci.subresourceRange={aspect,0,1,eye,1};
            VkImageView v{};Vk(vkCreateImageView(device_,&ci,nullptr,&v),"Vulkan eye image view");output.push_back(v);
        }
    };
    views(xr_.Colors(),xr_.Format(),VK_IMAGE_ASPECT_COLOR_BIT,colorViews_);
    views(xr_.Depths(),xr_.DepthFormat(),VK_IMAGE_ASPECT_DEPTH_BIT,depthViews_);
    for(size_t c=0;c<xr_.Colors().size();++c)for(size_t d=0;d<xr_.Depths().size();++d)for(uint32_t e=0;e<xr_.ViewCount();++e){
        const VkImageView pair[]={colorViews_[c*xr_.ViewCount()+e],depthViews_[d*xr_.ViewCount()+e]};
        VkFramebufferCreateInfo f{VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO};f.renderPass=pass_;f.attachmentCount=2;f.pAttachments=pair;
        f.width=xr_.Width();f.height=xr_.Height();f.layers=1;VkFramebuffer fb{};
        Vk(vkCreateFramebuffer(device_,&f,nullptr,&fb),"Vulkan eye framebuffer");framebuffers_.push_back(fb);
    }
}
VkShaderModule VulkanRenderer::Shader(const wchar_t* name){
    const auto bytes=Bytes(RuntimeFile(name));if(bytes.size()%4)Fail("Invalid SPIR-V length");
    std::vector<uint32_t> words(bytes.size()/4);std::memcpy(words.data(),bytes.data(),bytes.size());
    if(words.empty()||words[0]!=0x07230203u)Fail("Invalid SPIR-V header");
    VkShaderModuleCreateInfo ci{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};ci.codeSize=bytes.size();ci.pCode=words.data();
    VkShaderModule s{};Vk(vkCreateShaderModule(device_,&ci,nullptr,&s),"Vulkan shader");return s;
}
VkPipeline VulkanRenderer::Pipeline(VkShaderModule vs,VkShaderModule fs,BlendMode mode,VkPipelineLayout customLayout,bool useVertexInput){
    const bool transparent=mode!=BlendMode::Opaque;
    VkPipelineShaderStageCreateInfo stages[2]{};
    stages[0].sType=stages[1].sType=VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stages[0].stage=VK_SHADER_STAGE_VERTEX_BIT;stages[0].module=vs;stages[0].pName="main";
    stages[1].stage=VK_SHADER_STAGE_FRAGMENT_BIT;stages[1].module=fs;stages[1].pName="main";
    const uint32_t nightValue=night_;
    const VkSpecializationMapEntry entry{0,0,sizeof(nightValue)};
    const VkSpecializationInfo specialization{1,&entry,sizeof(nightValue),&nightValue};
    if(mode!=BlendMode::Additive&&useVertexInput)stages[1].pSpecializationInfo=&specialization;
    const VkVertexInputBindingDescription binding{0,sizeof(Vertex),VK_VERTEX_INPUT_RATE_VERTEX};
    const VkVertexInputAttributeDescription attrs[]={
        {0,0,VK_FORMAT_R32G32B32_SFLOAT,uint32_t(offsetof(Vertex,position))},
        {1,0,VK_FORMAT_R32G32B32_SFLOAT,uint32_t(offsetof(Vertex,normal))},
        {2,0,VK_FORMAT_R32G32B32A32_SFLOAT,uint32_t(offsetof(Vertex,color))},
        {3,0,VK_FORMAT_R32G32B32_SFLOAT,uint32_t(offsetof(Vertex,emission))},
        {4,0,VK_FORMAT_R32G32_SFLOAT,uint32_t(offsetof(Vertex,uv))},
        {5,0,VK_FORMAT_R32_SINT,uint32_t(offsetof(Vertex,layer))}
    };
    VkPipelineVertexInputStateCreateInfo vi{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};if(useVertexInput){vi.vertexBindingDescriptionCount=1;vi.pVertexBindingDescriptions=&binding;vi.vertexAttributeDescriptionCount=uint32_t(std::size(attrs));vi.pVertexAttributeDescriptions=attrs;}
    VkPipelineInputAssemblyStateCreateInfo ia{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};ia.topology=VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    const VkViewport viewport{0,0,float(xr_.Width()),float(xr_.Height()),0,1};
    const VkRect2D scissor{{0,0},{xr_.Width(),xr_.Height()}};
    VkPipelineViewportStateCreateInfo vp{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};vp.viewportCount=1;vp.pViewports=&viewport;vp.scissorCount=1;vp.pScissors=&scissor;
    VkPipelineRasterizationStateCreateInfo rs{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};rs.polygonMode=VK_POLYGON_MODE_FILL;rs.cullMode=VK_CULL_MODE_NONE;rs.frontFace=VK_FRONT_FACE_COUNTER_CLOCKWISE;rs.lineWidth=1.f;
    VkPipelineMultisampleStateCreateInfo ms{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};ms.rasterizationSamples=VK_SAMPLE_COUNT_1_BIT;
    VkPipelineDepthStencilStateCreateInfo ds{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};ds.depthTestEnable=VK_TRUE;ds.depthWriteEnable=transparent?VK_FALSE:VK_TRUE;ds.depthCompareOp=VK_COMPARE_OP_GREATER_OR_EQUAL;
    VkPipelineColorBlendAttachmentState ba{};ba.colorWriteMask=VK_COLOR_COMPONENT_R_BIT|VK_COLOR_COMPONENT_G_BIT|VK_COLOR_COMPONENT_B_BIT|VK_COLOR_COMPONENT_A_BIT;
    ba.blendEnable=transparent?VK_TRUE:VK_FALSE;ba.srcColorBlendFactor=VK_BLEND_FACTOR_SRC_ALPHA;
    ba.dstColorBlendFactor=mode==BlendMode::Additive?VK_BLEND_FACTOR_ONE:VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    ba.colorBlendOp=VK_BLEND_OP_ADD;
    ba.srcAlphaBlendFactor=VK_BLEND_FACTOR_ONE;ba.dstAlphaBlendFactor=VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;ba.alphaBlendOp=VK_BLEND_OP_ADD;
    VkPipelineColorBlendStateCreateInfo cb{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};cb.attachmentCount=1;cb.pAttachments=&ba;
    VkGraphicsPipelineCreateInfo ci{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};ci.stageCount=2;ci.pStages=stages;
    ci.pVertexInputState=&vi;ci.pInputAssemblyState=&ia;ci.pViewportState=&vp;ci.pRasterizationState=&rs;ci.pMultisampleState=&ms;ci.pDepthStencilState=&ds;ci.pColorBlendState=&cb;ci.layout=customLayout?customLayout:layout_;ci.renderPass=pass_;ci.subpass=0;
    VkPipeline p{};Vk(vkCreateGraphicsPipelines(device_,VK_NULL_HANDLE,1,&ci,nullptr,&p),"Vulkan graphics pipeline");return p;
}
void VulkanRenderer::CreatePipelines(){
    const VkDescriptorSetLayoutBinding binding{0,VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,1,
        VK_SHADER_STAGE_FRAGMENT_BIT,nullptr};
    VkDescriptorSetLayoutCreateInfo setLayout{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    setLayout.bindingCount=1;setLayout.pBindings=&binding;
    Vk(vkCreateDescriptorSetLayout(device_,&setLayout,nullptr,&surfaceLayout_),"Surface descriptor layout");
    const VkDescriptorPoolSize poolSize{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,1};
    VkDescriptorPoolCreateInfo pool{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
    pool.maxSets=1;pool.poolSizeCount=1;pool.pPoolSizes=&poolSize;
    Vk(vkCreateDescriptorPool(device_,&pool,nullptr,&surfacePool_),"Surface descriptor pool");
    VkDescriptorSetAllocateInfo allocation{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
    allocation.descriptorPool=surfacePool_;allocation.descriptorSetCount=1;allocation.pSetLayouts=&surfaceLayout_;
    Vk(vkAllocateDescriptorSets(device_,&allocation,&surfaceSet_),"Surface descriptor set");
    const auto atlas=forest_->SurfaceAtlas();
    VkWriteDescriptorSet write{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
    write.dstSet=surfaceSet_;write.descriptorCount=1;
    write.descriptorType=VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;write.pImageInfo=&atlas;
    vkUpdateDescriptorSets(device_,1,&write,0,nullptr);


    const VkPushConstantRange push{VK_SHADER_STAGE_VERTEX_BIT,0,sizeof(Push)};
    VkPipelineLayoutCreateInfo lc{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};lc.pushConstantRangeCount=1;lc.pPushConstantRanges=&push;
    lc.setLayoutCount=1;lc.pSetLayouts=&surfaceLayout_;
    Vk(vkCreatePipelineLayout(device_,&lc,nullptr,&layout_),"Vulkan pipeline layout");
    const auto vs=Shader(L"shaders/basic.vert.spv"),fs=Shader(L"shaders/basic.frag.spv");
    solid_=Pipeline(vs,fs,BlendMode::Opaque);glass_=Pipeline(vs,fs,BlendMode::Alpha);
    if(night_){
        const auto glow=Shader(L"shaders/firefly.frag.spv");
        fireflyPipeline_=Pipeline(vs,glow,BlendMode::Additive);
        vkDestroyShaderModule(device_,glow,nullptr);
    }
    vkDestroyShaderModule(device_,vs,nullptr);vkDestroyShaderModule(device_,fs,nullptr);
}
void VulkanRenderer::Draw(const Range& range,FXMMATRIX model,CXMMATRIX vp){
    if(!range.count)return;
    Push p{};XMStoreFloat4x4(&p.mvp,model*vp);XMStoreFloat4x4(&p.model,model);
    // XMMATRIX stores row-vector transforms. GLSL's column-major interpretation
    // of these bytes is their transpose: column-vector GLSL multiplication is equivalent.
    vkCmdPushConstants(command_,layout_,VK_SHADER_STAGE_VERTEX_BIT,0,sizeof(p),&p);
    vkCmdDrawIndexed(command_,range.count,1,range.first,0,0);
}
namespace {
constexpr uint32_t TextRows=8,TextCols=25,TextCapacity=TextRows*TextCols*35*6;
uint64_t Glyph(char ch){
    // 5x7 bitmap; rows packed low to high, leftmost pixel at bit zero.
    switch(ch){
    case '0': return 0x3a33ae62eull;
    case '1': return 0x3884210c4ull;
    case '2': return 0x7c444422eull;
    case '3': return 0x3e107420full;
    case '4': return 0x211f4a988ull;
    case '5': return 0x3e107843full;
    case '6': return 0x3a317842eull;
    case '7': return 0x8422221full;
    case '8': return 0x3a317462eull;
    case '9': return 0x3a10f462eull;
    case 'A': return 0x4631fc62eull;
    case 'B': return 0x3e317c62full;
    case 'C': return 0x78210843eull;
    case 'D': return 0x3e318c62full;
    case 'E': return 0x7c217843full;
    case 'F': return 0x4217843full;
    case 'G': return 0x7a31e843eull;
    case 'H': return 0x4631fc631ull;
    case 'I': return 0x7c842109full;
    case 'J': return 0x19294211cull;
    case 'K': return 0x452519531ull;
    case 'L': return 0x7c2108421ull;
    case 'M': return 0x4631ad771ull;
    case 'N': return 0x4631cd671ull;
    case 'O': return 0x3a318c62eull;
    case 'P': return 0x4217c62full;
    case 'Q': return 0x59358c62eull;
    case 'R': return 0x45257c62full;
    case 'S': return 0x3e107043eull;
    case 'T': return 0x10842109full;
    case 'U': return 0x3a318c631ull;
    case 'V': return 0x11518c631ull;
    case 'W': return 0x4775ac631ull;
    case 'X': return 0x462a22a31ull;
    case 'Y': return 0x108422a31ull;
    case 'Z': return 0x7c222221full;
    case '.': return 0x318000000ull;
    case '-': return 0xf8000ull;
    case '>': return 0x88882082ull;
    case '/': return 0x42222210ull;
    case ':': return 0x8401080ull;
    default:return 0;
    }
}
}
void VulkanRenderer::CreateTelemetry(){
    uint32_t count=0;vkGetPhysicalDeviceQueueFamilyProperties(xr_.PhysicalDevice(),&count,nullptr);
    std::vector<VkQueueFamilyProperties> queues(count);vkGetPhysicalDeviceQueueFamilyProperties(xr_.PhysicalDevice(),&count,queues.data());
    timestampBits_=queues.at(xr_.QueueFamily()).timestampValidBits;
    VkPhysicalDeviceProperties p{};vkGetPhysicalDeviceProperties(xr_.PhysicalDevice(),&p);
    timestampPeriod_=p.limits.timestampPeriod;
    if(timestampBits_&&timestampPeriod_>0.f){
        VkQueryPoolCreateInfo q{VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO};q.queryType=VK_QUERY_TYPE_TIMESTAMP;q.queryCount=3;
        Vk(vkCreateQueryPool(device_,&q,nullptr,&timestamps_),"Forest timestamp pool");
    }
    Buffer(VkDeviceSize(TextCapacity)*sizeof(Vertex),VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,textBuffer_,textMemory_);
    void* mapped{};Vk(vkMapMemory(device_,textMemory_,0,VK_WHOLE_SIZE,0,&mapped),"Tool text map");
    textMap_=static_cast<Vertex*>(mapped);
    const auto& info=forest_->Info();
    telemetry_.Configure(info.instanceCount,info.clusterCount,info.groupCount,forest_->ResidentBytes());
    UpdateTool(displayedMenu_);
}
void VulkanRenderer::UpdateTool(const PresenceMenu& menu){
    auto lines=telemetry_.Lines();
    textVertices_=0;
    constexpr float pitch=.035f,side=.029f,depth=-.565f;
    auto put=[&](float x,float y){
        const XMFLOAT4 black{0,0,0,1};const XMFLOAT3 green{.16f,.9f,.35f};
        const auto vertex=[&](float a,float b){return Vertex{{a,b,depth},{0,0,-1},black,green};};
        const Vertex a=vertex(x,y),b=vertex(x+side,y),c=vertex(x+side,y-side),d=vertex(x,y-side);
        if(textVertices_+6>TextCapacity)return;
        for(const auto& v:{a,b,c,a,c,d})textMap_[textVertices_++]=v;
    };
    for(uint32_t row=0;row<TextRows;++row){
        for(uint32_t col=0;col<TextCols&&lines[row][col];++col){
            const uint64_t glyph=Glyph(lines[row][col]);
            for(uint32_t y=0;y<7;++y)for(uint32_t x=0;x<5;++x)if((glyph>>(y*5+x))&1ull)
                put(-2.57f+(col*6+x)*pitch,1.31f-(row*9+y)*pitch);
        }
    }
}
void VulkanRenderer::DrawToolText(FXMMATRIX model,CXMMATRIX vp){
    if(!textVertices_)return;
    const VkDeviceSize offset=0;
    vkCmdBindVertexBuffers(command_,0,1,&textBuffer_,&offset);
    Push p{};XMStoreFloat4x4(&p.mvp,model*vp);XMStoreFloat4x4(&p.model,model);
    vkCmdPushConstants(command_,layout_,VK_SHADER_STAGE_VERTEX_BIT,0,sizeof(p),&p);
    vkCmdDraw(command_,textVertices_,1,0,0);
    vkCmdBindVertexBuffers(command_,0,1,&geometry_,&offset);
}
void VulkanRenderer::UpdateFireflies(const XRFrame& frame){
    fireflyVertices_=0;
    auto viewer=frame.input.head;
    const auto& l=frame.eyePixels[0];const auto& r=frame.eyePixels[1];
    viewer.p={(l.x+r.x)*.5f,(l.y+r.y)*.5f,(l.z+r.z)*.5f};
    const auto basis=Matrix(viewer);
    const auto right=Scale(TransformDirection({1,0,0},basis),Fireflies::GlowReach);
    const auto up=Scale(TransformDirection({0,1,0},basis),Fireflies::GlowReach);
    constexpr XMFLOAT2 quad[]={{-1,-1},{1,-1},{1,1},{-1,-1},{1,1},{-1,1}};
    for(const auto& fly:fireflies_.Update(viewer,frame.input.time)){
        if(std::abs(fly.w)<=.0001f)continue;
        const XMFLOAT4 color=fly.w<0.f?XMFLOAT4{.66f,.025f,1.f,-fly.w}:XMFLOAT4{.035f,.36f,1.f,fly.w};
        for(const auto uv:quad){
            const auto position=Add(XMFLOAT3{fly.x,fly.y,fly.z},Add(Scale(right,uv.x),Scale(up,uv.y)));
            fireflyMap_[fireflyVertices_++]={position,{0,1,0},color,{uv.x,uv.y,0}};
        }
    }
}
void VulkanRenderer::DrawFireflies(FXMMATRIX vp){
    if(!fireflyVertices_)return;
    const VkDeviceSize offset=0;
    vkCmdBindPipeline(command_,VK_PIPELINE_BIND_POINT_GRAPHICS,fireflyPipeline_);
    vkCmdBindVertexBuffers(command_,0,1,&fireflyBuffer_,&offset);
    Push push{};XMStoreFloat4x4(&push.mvp,vp);XMStoreFloat4x4(&push.model,XMMatrixIdentity());
    vkCmdPushConstants(command_,layout_,VK_SHADER_STAGE_VERTEX_BIT,0,sizeof(push),&push);
    vkCmdDraw(command_,fireflyVertices_,1,0,0);
    vkCmdBindVertexBuffers(command_,0,1,&geometry_,&offset);
}
void VulkanRenderer::ReadTiming(){
    measurement_.gpuMs=measurement_.selectMs=-1.f;
    if(!timestamps_)return;
    uint64_t q[3]{};
    // The existing frame fence has completed: no WAIT_BIT or extra GPU wait.
    if(vkGetQueryPoolResults(device_,timestamps_,0,3,sizeof(q),q,sizeof(uint64_t),VK_QUERY_RESULT_64_BIT)!=VK_SUCCESS)return;
    const uint64_t mask=timestampBits_>=64?UINT64_MAX:((uint64_t(1)<<timestampBits_)-1);
    auto ms=[&](uint64_t a,uint64_t b){return float(double((b-a)&mask)*double(timestampPeriod_)*1e-6);};
    measurement_.selectMs=ms(q[0],q[1]);measurement_.gpuMs=ms(q[0],q[2]);
}
void VulkanRenderer::ObserveFrame(const XRFrame& f,const PresenceMenu& menu){
    const bool refreshed=telemetry_.Observe(f,measurement_,menu.Presence());
    if(refreshed||displayedMenu_!=menu){
        displayedMenu_=menu;
        UpdateTool(displayedMenu_);
    }
}
void VulkanRenderer::FinishTelemetry(){telemetry_.Save();}
void VulkanRenderer::Render(XRFrame& f,const ScenePresence& presence){
    if(!f.ready||!f.tracked)return;
    UpdateYardBodies(f);
    const double start=QpcNowSeconds();
    const bool forest=presence.Has(SceneSet::Forest);
    if(forest&&night_)UpdateFireflies(f);
    BeginCommands();
    if(timestamps_){
        vkCmdResetQueryPool(command_,timestamps_,0,3);
        vkCmdWriteTimestamp(command_,VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,timestamps_,0);
    }
    if(forest)forest_->Select(command_,f,!forestWasDrawn_);
    UpdateEngraving(f,presence);
    if(timestamps_)vkCmdWriteTimestamp(command_,VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT,timestamps_,1);
    const VkDeviceSize offset=0;
    vkCmdBindVertexBuffers(command_,0,1,&geometry_,&offset);vkCmdBindIndexBuffer(command_,geometry_,indexOffset_,VK_INDEX_TYPE_UINT32);
    for(uint32_t eye=0;eye<f.viewCount;++eye){
        VkClearValue clears[2]{};clears[0].color.float32[0]=.20f;clears[0].color.float32[1]=.34f;clears[0].color.float32[2]=.49f;clears[0].color.float32[3]=1.f;
        if(night_)clears[0].color={{.009f,.016f,.035f,1.f}};
        clears[1].depthStencil={0.f,0};
        VkRenderPassBeginInfo begin{VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO};begin.renderPass=pass_;
        begin.framebuffer=framebuffers_.at((size_t(f.color)*xr_.Depths().size()+f.depth)*xr_.ViewCount()+eye);
        begin.renderArea={{0,0},{xr_.Width(),xr_.Height()}};begin.clearValueCount=2;begin.pClearValues=clears;
        vkCmdBeginRenderPass(command_,&begin,VK_SUBPASS_CONTENTS_INLINE);
        const auto vp=XMLoadFloat4x4(&f.vp[eye]);
        const auto handScale=XMMatrixIdentity();
        vkCmdBindPipeline(command_,VK_PIPELINE_BIND_POINT_GRAPHICS,solid_);
        auto bindSurface=[&]{
            vkCmdBindDescriptorSets(command_,VK_PIPELINE_BIND_POINT_GRAPHICS,layout_,0,1,&surfaceSet_,0,nullptr);
        };
        auto drawTargets=[&](bool glass){
            constexpr SceneSet sets[]{SceneSet::Lamp,SceneSet::Hydrant};
            for(size_t i=0;i<targets_.size();++i){
                if(!presence.Has(sets[i]))continue;
                if(yardCuts_[i].capCount){
                    DrawYardCut(i,glass,vp);
                    vkCmdBindPipeline(command_,VK_PIPELINE_BIND_POINT_GRAPHICS,glass?glass_:solid_);
                    bindSurface();
                    continue;
                }
                const auto p=BasaltYard::Targets[i].position;
                const auto& model=targets_[i];
                Draw(glass?model.glass:model.solid,XMMatrixTranslation(p.x,p.y,p.z),vp);
            }
        };
        bindSurface();
        drawTargets(false);
        if(forest){
            forest_->Draw(command_,eye);
            DrawTreeSection(vp);
            vkCmdBindPipeline(command_,VK_PIPELINE_BIND_POINT_GRAPHICS,solid_);
            bindSurface();
        }
        Draw(ground_,XMMatrixIdentity(),vp);
        if(f.glovePoses[0]){
            Draw(left_.solid,handScale*Matrix(*f.glovePoses[0]),vp);
            Draw(tool_.solid,PhosphorOrbitModel(*f.glovePoses[0]),vp);
            DrawToolText(PhosphorOrbitModel(*f.glovePoses[0]),vp);
        }
        if(f.basaltPose)Draw(basalt_.solid,Matrix(*f.basaltPose),vp);
        else if(f.glovePoses[1])Draw(right_.solid,handScale*Matrix(*f.glovePoses[1]),vp);
        vkCmdBindPipeline(command_,VK_PIPELINE_BIND_POINT_GRAPHICS,glass_);
        if(f.glovePoses[0]){
            Draw(left_.glass,handScale*Matrix(*f.glovePoses[0]),vp);
            Draw(tool_.glass,PhosphorOrbitModel(*f.glovePoses[0]),vp);
        }
        if(f.basaltPose)Draw(basalt_.glass,Matrix(*f.basaltPose),vp);
        else if(f.glovePoses[1])Draw(right_.glass,handScale*Matrix(*f.glovePoses[1]),vp);
        drawTargets(true);
        if(forest&&night_)DrawFireflies(vp);
        DrawEngraving(f,eye,presence);
        vkCmdEndRenderPass(command_);
    }
    if(forest)forest_->ReadStatus(command_);
    if(timestamps_)vkCmdWriteTimestamp(command_,VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT,timestamps_,2);
    if(captureRequested_)RecordScreenshot(f);
    const float recordMs=float((QpcNowSeconds()-start)*1000.);
    SubmitAndWait();
    if(engravingFiring_)ReadYardCuts();
    if(captureRequested_){captureRequested_=false;captureReady_=true;}
    measurement_={};
    measurement_.recordMs=recordMs;
    if(forest){
        forest_->CheckStatus();
        measurement_.residentGroups=forest_->ResidentGroups();measurement_.loadedGroups=forest_->GroupsLoaded();measurement_.unloadedGroups=forest_->GroupsUnloaded();
        measurement_.residentPayloadBytes=forest_->ResidentPayloadBytes();measurement_.uploadedGroupBytes=forest_->UploadedGroupBytes();
        measurement_.residentClas=forest_->ResidentClas();measurement_.builtClas=forest_->BuiltClas();measurement_.clasAllocationBytes=forest_->ClasAllocationBytes();
        measurement_.residentBlas=forest_->ResidentBlas();measurement_.builtBlas=forest_->BuiltBlas();measurement_.blasAllocationBytes=forest_->BlasAllocationBytes();
        measurement_.residentMerged=forest_->ResidentMerged();measurement_.builtMerged=forest_->BuiltMerged();
        measurement_.tlasInstances=forest_->TlasInstances();measurement_.tlasBuilds=1;
        measurement_.deviceAllocationBytes=forest_->ResidentBytes();measurement_.tlasAllocationBytes=forest_->TlasAllocationBytes();
        measurement_.clasUsedBytes=forest_->ClasUsedBytes();measurement_.clasVirtualBytes=forest_->ClasVirtualBytes();
        measurement_.ptlasUpdates=forest_->PtlasUpdates();measurement_.partitions=forest_->Partitions();
        measurement_.activePartitions=forest_->ActivePartitions();measurement_.activeInstances=forest_->ActiveInstances();
        measurement_.hitGroups=forest_->HitGroups();measurement_.hitEligibleGroups=forest_->HitEligibleGroups();
        measurement_.selected=forest_->SelectedClusters();
    }
    ReadTiming();
    if(!forest&&measurement_.selectMs>=0.f)measurement_.selectMs=0.f;
    forestWasDrawn_=forest;
    f.submitted=true;
}
VulkanRenderer::~VulkanRenderer(){
    if(!device_)return;vkDeviceWaitIdle(device_);
    if(surfacePool_)vkDestroyDescriptorPool(device_,surfacePool_,nullptr);
    DestroyEngraving();
    forest_.reset();
    if(captureBuffer_)vkDestroyBuffer(device_,captureBuffer_,nullptr);
    if(captureMemory_)vkFreeMemory(device_,captureMemory_,nullptr);
    if(timestamps_)vkDestroyQueryPool(device_,timestamps_,nullptr);
    if(textMap_)vkUnmapMemory(device_,textMemory_);
    if(fireflyMap_)vkUnmapMemory(device_,fireflyMemory_);
    if(fireflyBuffer_)vkDestroyBuffer(device_,fireflyBuffer_,nullptr);
    if(fireflyMemory_)vkFreeMemory(device_,fireflyMemory_,nullptr);
    if(fireflyPipeline_)vkDestroyPipeline(device_,fireflyPipeline_,nullptr);
    if(textBuffer_)vkDestroyBuffer(device_,textBuffer_,nullptr);
    if(textMemory_)vkFreeMemory(device_,textMemory_,nullptr);
    for(auto f:framebuffers_)vkDestroyFramebuffer(device_,f,nullptr);
    for(auto v:colorViews_)vkDestroyImageView(device_,v,nullptr);
    for(auto v:depthViews_)vkDestroyImageView(device_,v,nullptr);
    if(solid_)vkDestroyPipeline(device_,solid_,nullptr);if(glass_)vkDestroyPipeline(device_,glass_,nullptr);
    if(layout_)vkDestroyPipelineLayout(device_,layout_,nullptr);if(pass_)vkDestroyRenderPass(device_,pass_,nullptr);
    if(surfaceLayout_)vkDestroyDescriptorSetLayout(device_,surfaceLayout_,nullptr);
    if(geometry_)vkDestroyBuffer(device_,geometry_,nullptr);if(memory_)vkFreeMemory(device_,memory_,nullptr);
    if(fence_)vkDestroyFence(device_,fence_,nullptr);if(commands_)vkDestroyCommandPool(device_,commands_,nullptr);
}
}
