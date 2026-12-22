#pragma once
#include <volk.h>
#include "Probe.h"
#include <cstring>
#include <fstream>
#include <functional>
#include <filesystem>
#include "vert.inc"
#include "frag.inc"

namespace OASIS::Raster {
// Synchronous offscreen probe. A single submission in flight keeps timestamps
// separate from the CPU simulation and from the readback used for verification.
struct Stereo {
    VkInstance instance{};
    VkPhysicalDevice physical{};
    VkDevice device{};
    VkQueue queue{};
    uint32_t family{}, bits{}, width=1680, height=1760;
    float period{};
    bool software{};
    VkCommandBuffer cmd{};
    VkQueryPool queries{};
    VkRenderPass pass{};
    VkFramebuffer fb{};
    VkPipelineLayout layout{};
    VkPipeline pipeline{};
    VkImage color{};
    VkImageView depthView{};
    struct Buffer { VkBuffer handle{}; void* map{}; VkDeviceSize size{}; };
    Buffer geometry, indices, poses, readback;
    VkDeviceSize tail{};
    std::vector<std::function<void()>> cleanup;
    Stereo() = default;
    Stereo(const Stereo&) = delete;
    void releaseResources(){
        if(device) vkDeviceWaitIdle(device);
        for(auto it=cleanup.rbegin(); it!=cleanup.rend(); ++it) (*it)();
        cleanup.clear();
    }
    ~Stereo(){
        releaseResources();
        if(device) vkDestroyDevice(device,nullptr);
        if(instance) vkDestroyInstance(instance,nullptr);
    }
    static void ok(VkResult result, const char* op){
        if(result!=VK_SUCCESS) throw std::runtime_error(std::string(op)+" VkResult="+std::to_string(result));
    }
    struct Runtime {
        virtual void create(VkInstanceCreateInfo&,VkInstance&,VkPhysicalDevice&)=0;
        virtual void createDevice(VkPhysicalDevice,VkDeviceCreateInfo&,VkDevice&)=0;
    };
    void open(Runtime* xr=nullptr){
        ok(volkInitialize(),"loader");
        VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO};
        app.pApplicationName="OASIS MG2";
        app.apiVersion=VK_API_VERSION_1_1;
        VkInstanceCreateInfo ci{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
        ci.pApplicationInfo=&app;
        VkPhysicalDevice required{};
        if(xr) xr->create(ci,instance,required);
        else ok(vkCreateInstance(&ci,nullptr,&instance),"instance");
        volkLoadInstance(instance);
        uint32_t count=0;
        ok(vkEnumeratePhysicalDevices(instance,&count,nullptr),"enumeration");
        std::vector<VkPhysicalDevice> list(count);
        if(count) ok(vkEnumeratePhysicalDevices(instance,&count,list.data()),"devices");
        int best=-1;
        for(auto d:list){
            if(xr && d!=required) continue;
            VkPhysicalDeviceProperties prop{};
            vkGetPhysicalDeviceProperties(d,&prop);
            if(prop.apiVersion<VK_API_VERSION_1_1) continue;
            VkPhysicalDeviceMultiviewFeatures mv{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MULTIVIEW_FEATURES};
            VkPhysicalDeviceFeatures2 features{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2,&mv};
            vkGetPhysicalDeviceFeatures2(d,&features);
            if(!mv.multiview) continue;
            uint32_t n=0;
            vkGetPhysicalDeviceQueueFamilyProperties(d,&n,nullptr);
            std::vector<VkQueueFamilyProperties> queues(n);
            vkGetPhysicalDeviceQueueFamilyProperties(d,&n,queues.data());
            for(uint32_t j=0;j<n;++j){
                if(!(queues[j].queueFlags&VK_QUEUE_GRAPHICS_BIT)) continue;
                int score=prop.deviceType==VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU ? 4 :
                          prop.deviceType==VK_PHYSICAL_DEVICE_TYPE_CPU ? 0 : 2;
                score+=queues[j].timestampValidBits!=0;
                if(score<=best) continue;
                best=score; family=j; physical=d; bits=queues[j].timestampValidBits;
                period=prop.limits.timestampPeriod;
            }
        }
        if(!physical) throw std::runtime_error("Vulkan 1.1 multiview unavailable");
        VkPhysicalDeviceProperties prop{};
        vkGetPhysicalDeviceProperties(physical,&prop);
        software=prop.deviceType==VK_PHYSICAL_DEVICE_TYPE_CPU;

        if(software && !xr){width=420; height=440; bits=0;}
        std::cout<<"Vulkan "<<prop.deviceName<<" multiview "<<width<<"x"<<height
                 <<" x2, timestamp bits="<<bits<<(software?" (software validation)":"")<<std::endl;
        VkDeviceQueueCreateInfo q{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
        float priority=1;
        q.queueFamilyIndex=family; q.queueCount=1; q.pQueuePriorities=&priority;
        VkPhysicalDeviceMultiviewFeatures mv{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MULTIVIEW_FEATURES};
        mv.multiview=VK_TRUE;
        VkDeviceCreateInfo dc{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO,&mv};
        dc.queueCreateInfoCount=1; dc.pQueueCreateInfos=&q;
        if(xr) xr->createDevice(physical,dc,device);
        else ok(vkCreateDevice(physical,&dc,nullptr,&device),"device");
        volkLoadDevice(device);
        vkGetDeviceQueue(device,family,0,&queue);
        VkCommandPoolCreateInfo pc{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
        pc.queueFamilyIndex=family; pc.flags=VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
        VkCommandPool pool{};
        ok(vkCreateCommandPool(device,&pc,nullptr,&pool),"command pool");
        cleanup.push_back([this,pool]{vkDestroyCommandPool(device,pool,nullptr);});
        VkCommandBufferAllocateInfo alloc{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
        alloc.commandPool=pool; alloc.commandBufferCount=1;
        ok(vkAllocateCommandBuffers(device,&alloc,&cmd),"command buffer");
        if(bits){
            VkQueryPoolCreateInfo qc{VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO};
            qc.queryType=VK_QUERY_TYPE_TIMESTAMP; qc.queryCount=3;
            if(vkCreateQueryPool(device,&qc,nullptr,&queries)==VK_SUCCESS)
                cleanup.push_back([this]{vkDestroyQueryPool(device,queries,nullptr);});
            else bits=0;
        }
    }
    VkDeviceMemory allocate(VkMemoryRequirements req,VkMemoryPropertyFlags flags){
        VkPhysicalDeviceMemoryProperties props{};
        vkGetPhysicalDeviceMemoryProperties(physical,&props);
        for(uint32_t i=0;i<props.memoryTypeCount;i++){
            if(!(req.memoryTypeBits&(1u<<i)) || (props.memoryTypes[i].propertyFlags&flags)!=flags) continue;
            VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
            ai.memoryTypeIndex=i; ai.allocationSize=req.size;
            VkDeviceMemory mem{};
            ok(vkAllocateMemory(device,&ai,nullptr,&mem),"allocate");
            return mem;
        }
        throw std::runtime_error("memory type unavailable");
    }
    Buffer buffer(VkDeviceSize bytes,VkBufferUsageFlags usage,bool host){
        VkBufferCreateInfo bi{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
        bi.size=bytes; bi.usage=usage;
        VkBuffer b{};
        ok(vkCreateBuffer(device,&bi,nullptr,&b),"buffer");
        VkMemoryRequirements req{};
        vkGetBufferMemoryRequirements(device,b,&req);
        VkDeviceMemory m{};
        try {m=allocate(req,host?VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT:
                                  VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);}
        catch(...){vkDestroyBuffer(device,b,nullptr);throw;}
        cleanup.push_back([this,b,m]{vkDestroyBuffer(device,b,nullptr);vkFreeMemory(device,m,nullptr);});
        ok(vkBindBufferMemory(device,b,m,0),"bind buffer");
        void* ptr=nullptr;
        if(host){
            ok(vkMapMemory(device,m,0,bytes,0,&ptr),"map");
            cleanup.push_back([this,m]{vkUnmapMemory(device,m);});
        }
        return {b,ptr,bytes};
    }
    void begin(){
        ok(vkResetCommandBuffer(cmd,0),"reset");
        VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
        ok(vkBeginCommandBuffer(cmd,&bi),"begin");
    }
    void submit(){
        VkSubmitInfo info{VK_STRUCTURE_TYPE_SUBMIT_INFO};
        info.commandBufferCount=1; info.pCommandBuffers=&cmd;
        ok(vkQueueSubmit(queue,1,&info,VK_NULL_HANDLE),"submit");
        ok(vkQueueWaitIdle(queue),"wait");
    }
    void upload(const Pack& pack,bool live=false){
        const auto& c=pack.catalog;
        struct Vertex {float p[3],n[3],rgba[4];};
        static_assert(sizeof(Vertex)==40);
        tail=pack.indices.size()*4;
        geometry=buffer(c.vertices.size()*sizeof(Vertex),VK_BUFFER_USAGE_VERTEX_BUFFER_BIT|VK_BUFFER_USAGE_TRANSFER_DST_BIT,false);
        indices=buffer(tail+c.indices.size()*4,VK_BUFFER_USAGE_INDEX_BUFFER_BIT|VK_BUFFER_USAGE_TRANSFER_DST_BIT,false);
        const auto saved=cleanup.size();
        auto staging=buffer(std::max(geometry.size,tail),VK_BUFFER_USAGE_TRANSFER_SRC_BIT,true);
        auto copy=[&](Buffer dst,size_t bytes){
            begin();
            VkBufferCopy region{0,0,bytes};
            vkCmdCopyBuffer(cmd,staging.handle,dst.handle,1,&region);
            VkMemoryBarrier barrier{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
            barrier.srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;
            barrier.dstAccessMask=VK_ACCESS_INDEX_READ_BIT|VK_ACCESS_VERTEX_ATTRIBUTE_READ_BIT;
            vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_VERTEX_INPUT_BIT,0,1,&barrier,0,nullptr,0,nullptr);
            ok(vkEndCommandBuffer(cmd),"upload"); submit();
        };
        auto v=static_cast<Vertex*>(staging.map);
        for(size_t i=0;i<c.vertices.size();++i){
            auto geo=pack.material[i];
            if(geo==MG2::Invalid) continue;
            std::memcpy(v[i].p,c.vertices[i].position,12);
            std::memcpy(v[i].n,c.vertices[i].normal,12);
            std::memcpy(v[i].rgba,c.geometry.at(geo).baseColor,16);
        }
        copy(geometry,geometry.size);
        std::memcpy(staging.map,pack.indices.data(),tail);
        copy(indices,tail);
        while(cleanup.size()>saved){cleanup.back()();cleanup.pop_back();}
        poses=buffer(sizeof(MG2::Instance)*65536,VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,true);
        if(!live) readback=buffer(width*height*8,VK_BUFFER_USAGE_TRANSFER_DST_BIT,true);
    }
    VkImageView makeView(VkImage image,VkFormat format,bool depth){
        VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
        vi.image=image; vi.format=format; vi.viewType=VK_IMAGE_VIEW_TYPE_2D_ARRAY;
        const auto aspect=static_cast<VkImageAspectFlags>(depth?VK_IMAGE_ASPECT_DEPTH_BIT:VK_IMAGE_ASPECT_COLOR_BIT);
        vi.subresourceRange={aspect,0,1,0,2};
        VkImageView view{};
        ok(vkCreateImageView(device,&vi,nullptr,&view),"view");
        cleanup.push_back([this,view]{vkDestroyImageView(device,view,nullptr);});
        return view;
    }
    std::vector<VkFramebuffer> frames;
    void targets(const std::vector<VkImage>& external={},VkFormat format=VK_FORMAT_R8G8B8A8_UNORM){
        VkImageView views[2]{};
        VkAttachmentDescription at[2]{};
        for(int k=0;k<2;++k){
            VkImageCreateInfo ci{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
            ci.imageType=VK_IMAGE_TYPE_2D; ci.extent={width,height,1};
            ci.arrayLayers=2; ci.mipLevels=1; ci.samples=VK_SAMPLE_COUNT_1_BIT;
            ci.format=k?VK_FORMAT_D32_SFLOAT:format;
            ci.usage=k?VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT:
                       VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT|VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
            if(k || external.empty()){
                VkImage image{};
                ok(vkCreateImage(device,&ci,nullptr,&image),"image");
                if(!k) color=image;
                VkMemoryRequirements req{};
                vkGetImageMemoryRequirements(device,image,&req);
                VkDeviceMemory m{};
                try {m=allocate(req,VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);}
                catch(...){vkDestroyImage(device,image,nullptr);throw;}
                cleanup.push_back([this,image,m]{vkDestroyImage(device,image,nullptr);vkFreeMemory(device,m,nullptr);});
                ok(vkBindImageMemory(device,image,m,0),"bind image");
                views[k]=makeView(image,ci.format,k!=0);
            }
            at[k].format=ci.format; at[k].samples=ci.samples; at[k].loadOp=VK_ATTACHMENT_LOAD_OP_CLEAR;
            at[k].storeOp=k?VK_ATTACHMENT_STORE_OP_DONT_CARE:VK_ATTACHMENT_STORE_OP_STORE;
            at[k].stencilLoadOp=VK_ATTACHMENT_LOAD_OP_DONT_CARE; at[k].stencilStoreOp=VK_ATTACHMENT_STORE_OP_DONT_CARE;
            at[k].finalLayout=k?VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL:VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        }
        depthView=views[1];
        VkAttachmentReference rgb{0,at[0].finalLayout},depth{1,at[1].finalLayout};
        VkSubpassDescription sub{};
        sub.colorAttachmentCount=1; sub.pColorAttachments=&rgb; sub.pDepthStencilAttachment=&depth;
        uint32_t mask=3;
        VkRenderPassMultiviewCreateInfo mv{VK_STRUCTURE_TYPE_RENDER_PASS_MULTIVIEW_CREATE_INFO};
        mv.subpassCount=1; mv.pViewMasks=&mask; mv.correlationMaskCount=1; mv.pCorrelationMasks=&mask;
        VkRenderPassCreateInfo rp{VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO,&mv};
        rp.attachmentCount=2; rp.pAttachments=at; rp.subpassCount=1; rp.pSubpasses=&sub;
        ok(vkCreateRenderPass(device,&rp,nullptr,&pass),"render pass");
        cleanup.push_back([this]{vkDestroyRenderPass(device,pass,nullptr);});
        VkFramebufferCreateInfo fc{VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO};
        fc.renderPass=pass; fc.attachmentCount=2; fc.pAttachments=views;
        fc.width=width; fc.height=height; fc.layers=1;
        for(size_t j=0;j<std::max<size_t>(1,external.size());++j){
            if(!external.empty()) views[0]=makeView(external[j],format,false);
            ok(vkCreateFramebuffer(device,&fc,nullptr,&fb),"framebuffer");
            frames.push_back(fb);
            cleanup.push_back([this,target=fb]{vkDestroyFramebuffer(device,target,nullptr);});
        }
    }
    void shaders(VkDescriptorSetLayout panelLayout={},const uint32_t* vert=nullptr,size_t vs=0,
                 const uint32_t* frag=nullptr,size_t fs=0,bool panel=false,int art=0,VkRenderPass destination={}){
        VkPipelineShaderStageCreateInfo stages[2]{};
        for(int k=0;k<2;++k){
            VkShaderModuleCreateInfo sc{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
            sc.pCode=k?fragCode:vertCode; sc.codeSize=k?sizeof(fragCode):sizeof(vertCode);
            if(vert){ sc.pCode=k?frag:vert; sc.codeSize=k?fs:vs; }
            stages[k].sType=VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
            stages[k].stage=k?VK_SHADER_STAGE_FRAGMENT_BIT:VK_SHADER_STAGE_VERTEX_BIT;
            stages[k].pName="main";
            ok(vkCreateShaderModule(device,&sc,nullptr,&stages[k].module),"shader");
            cleanup.push_back([this,m=stages[k].module]{vkDestroyShaderModule(device,m,nullptr);});
        }
        VkPushConstantRange range{VK_SHADER_STAGE_VERTEX_BIT,0,vert?128u:64u};
        VkPipelineLayoutCreateInfo lc{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
        lc.pushConstantRangeCount=1; lc.pPushConstantRanges=&range;
        if(panelLayout){ lc.setLayoutCount=1; lc.pSetLayouts=&panelLayout; }
        if(!layout || (!panel && !art)){
            ok(vkCreatePipelineLayout(device,&lc,nullptr,&layout),"layout");
            cleanup.push_back([this]{vkDestroyPipelineLayout(device,layout,nullptr);});
        }
        VkVertexInputBindingDescription bind[]={{0,40,VK_VERTEX_INPUT_RATE_VERTEX},{1,sizeof(MG2::Instance),VK_VERTEX_INPUT_RATE_INSTANCE}};
        VkVertexInputAttributeDescription attr[]={
            {0,0,VK_FORMAT_R32G32B32_SFLOAT,0},{1,0,VK_FORMAT_R32G32B32_SFLOAT,12},
            {2,0,VK_FORMAT_R32G32B32A32_SFLOAT,24},{3,1,VK_FORMAT_R32G32B32A32_SFLOAT,0},
            {4,1,VK_FORMAT_R32_UINT,offsetof(MG2::Instance,attribute)},
            {5,1,VK_FORMAT_R32G32B32_SFLOAT,offsetof(MG2::Instance,y)}};
        VkPipelineVertexInputStateCreateInfo vi{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
        vi.vertexBindingDescriptionCount=2; vi.pVertexBindingDescriptions=bind;
        vi.vertexAttributeDescriptionCount=6; vi.pVertexAttributeDescriptions=attr;
        VkPipelineInputAssemblyStateCreateInfo ia{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
        ia.topology=VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
        VkViewport viewport{0,0,float(width),float(height),0,1};
        VkRect2D scissor{{0,0},{width,height}};
        VkPipelineViewportStateCreateInfo vp{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
        vp.viewportCount=vp.scissorCount=1; vp.pViewports=&viewport; vp.pScissors=&scissor;
        VkPipelineRasterizationStateCreateInfo rs{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
        rs.lineWidth=1;
        VkPipelineMultisampleStateCreateInfo ms{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
        ms.rasterizationSamples=VK_SAMPLE_COUNT_1_BIT;
        VkPipelineDepthStencilStateCreateInfo ds{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
        ds.depthTestEnable=ds.depthWriteEnable=VK_TRUE; ds.depthCompareOp=VK_COMPARE_OP_GREATER;
        VkPipelineColorBlendAttachmentState blend{};
        blend.colorWriteMask=15;
        VkPipelineColorBlendStateCreateInfo cb{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
        cb.attachmentCount=1; cb.pAttachments=&blend;
        VkGraphicsPipelineCreateInfo pc{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
        pc.stageCount=2; pc.pStages=stages; pc.pVertexInputState=&vi; pc.pInputAssemblyState=&ia;
        pc.pViewportState=&vp; pc.pRasterizationState=&rs; pc.pMultisampleState=&ms;
        pc.pDepthStencilState=&ds; pc.pColorBlendState=&cb; pc.layout=layout; pc.renderPass=destination?destination:pass;
        VkDynamicState dynamicStates[]{VK_DYNAMIC_STATE_VIEWPORT,VK_DYNAMIC_STATE_SCISSOR};
        VkPipelineDynamicStateCreateInfo dynamic{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
        if(vert){
            dynamic.dynamicStateCount=2;
            dynamic.pDynamicStates=dynamicStates;
            pc.pDynamicState=&dynamic;
            blend.blendEnable=VK_TRUE;
            blend.srcColorBlendFactor=VK_BLEND_FACTOR_SRC_ALPHA;
            blend.dstColorBlendFactor=VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
            blend.srcAlphaBlendFactor=VK_BLEND_FACTOR_ONE;
            blend.dstAlphaBlendFactor=VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
        }
        if(art==1 || art==2){
            vi.vertexBindingDescriptionCount=1;
            vi.vertexAttributeDescriptionCount=3;
            if(art==2)ds.depthTestEnable=ds.depthWriteEnable=VK_FALSE;
        }
        if(art==6){vi.vertexBindingDescriptionCount=vi.vertexAttributeDescriptionCount=0;blend.blendEnable=VK_FALSE;}
        if(art==5){ // Procedural MG2 calibration grid, one instance per blended sheet.
            vi.vertexBindingDescriptionCount=vi.vertexAttributeDescriptionCount=0;
            ds.depthTestEnable=ds.depthWriteEnable=VK_FALSE;
        }
        if(art==4){
            vi.vertexBindingDescriptionCount=vi.vertexAttributeDescriptionCount=0;
            ds.depthTestEnable=ds.depthWriteEnable=blend.blendEnable=VK_FALSE;
        }
        if(panel){
            vi.vertexBindingDescriptionCount=vi.vertexAttributeDescriptionCount=0;
            ds.depthTestEnable=ds.depthWriteEnable=VK_FALSE;
            ia.topology=VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP;
        }
        ok(vkCreateGraphicsPipelines(device,VK_NULL_HANDLE,1,&pc,nullptr,&pipeline),"pipeline");
        cleanup.push_back([this,p=pipeline]{vkDestroyPipeline(device,p,nullptr);});
    }
    void capture(unsigned series){
        begin();
        VkImageMemoryBarrier barrier{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
        barrier.srcAccessMask=VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT; barrier.dstAccessMask=VK_ACCESS_TRANSFER_READ_BIT;
        barrier.oldLayout=VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL; barrier.newLayout=VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
        barrier.srcQueueFamilyIndex=barrier.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;
        barrier.image=color; barrier.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,2};
        vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT,
                             0,0,nullptr,0,nullptr,1,&barrier);
        VkBufferImageCopy region{};
        region.imageExtent={width,height,1}; region.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,2};
        vkCmdCopyImageToBuffer(cmd,color,barrier.newLayout,readback.handle,1,&region);
        VkMemoryBarrier cpu{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
        cpu.srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT; cpu.dstAccessMask=VK_ACCESS_HOST_READ_BIT;
        vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_HOST_BIT,0,1,&cpu,0,nullptr,0,nullptr);
        ok(vkEndCommandBuffer(cmd),"capture"); submit();
        auto pixels=static_cast<const uint32_t*>(readback.map);
        uint32_t area=width*height,different=0,lit[2]{};
        for(uint32_t i=0;i<area;++i){
            different+=pixels[i]!=pixels[area+i];
            for(int k=0;k<2;k++) lit[k]+=pixels[k*area+i]>>24;
        }
        std::cout<<"Stereo pixels L="<<lit[0]/255<<" R="<<lit[1]/255<<" diff="<<different;
        if(!lit[0]||!lit[1]||!different) std::cout<<" WARNING: inspect stereo";
        std::cout<<std::endl;
        // Keep one side-by-side preview of the initial view, outside the timed draw.
        if(series!=1) return;
        std::filesystem::create_directories("build");
        std::ofstream file("build/vulkan-stereo.bmp",std::ios::binary);
        auto word=[&](uint32_t x,int n=4){for(int j=0;j<n;++j) file.put(char(x>>(j*8)));};
        file<<"BM"; word(54+area*8); word(0); word(54); word(40); word(width*2); word(height);
        word(1,2); word(32,2); word(0); word(area*8); for(int i=0;i<4;++i) word(0);
        std::vector<uint32_t> row(2*width);
        for(uint32_t y=height;y-->0;){
            for(uint32_t x=0;x<width*2;++x){
                auto p=pixels[(x/width)*area+y*width+x%width];
                row[x]=0xff000000u|((p&255)<<16)|(p&65280)|((p>>16)&255);
            }
            file.write(reinterpret_cast<const char*>(row.data()),row.size()*4);
        }
        file.close();
        std::cout<<(file?"Preview build/vulkan-stereo.bmp":"Preview write failed")<<std::endl;
    }
    void draw(const Frame& frame,const Game& g,unsigned series,bool verify){
        if(software&&!verify) return;
        const size_t size=frame.instances.size()*sizeof(MG2::Instance);
        if(size>poses.size||!size||tail+frame.ground.size()*4>indices.size)
            throw std::runtime_error("invalid draw buffer range");
        std::memcpy(poses.map,frame.instances.data(),size);
        // Transfer new terrain indices before recording any timestamp.
        if(!frame.ground.empty()){
            begin();
            for(size_t i=0;i<frame.ground.size();i+=16384){
                size_t bytes=4*std::min<size_t>(16384,frame.ground.size()-i);
                vkCmdUpdateBuffer(cmd,indices.handle,tail+i*4,bytes,frame.ground.data()+i);
            }
            VkMemoryBarrier b{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
            b.srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT; b.dstAccessMask=VK_ACCESS_INDEX_READ_BIT;
            vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_VERTEX_INPUT_BIT,0,1,&b,0,nullptr,0,nullptr);
            ok(vkEndCommandBuffer(cmd),"ground"); submit();
        }
        begin();
        if(bits){
            vkCmdResetQueryPool(cmd,queries,0,2);
            vkCmdWriteTimestamp(cmd,VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,queries,0);
        }
        VkClearValue clear[2]{};
        clear[0].color={{.035f,.075f,.135f,0}};
        VkRenderPassBeginInfo rp{VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO};
        rp.renderPass=pass; rp.framebuffer=fb; rp.renderArea.extent={width,height};
        rp.clearValueCount=2; rp.pClearValues=clear;
        vkCmdBeginRenderPass(cmd,&rp,VK_SUBPASS_CONTENTS_INLINE);
        vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,pipeline);
        VkBuffer streams[]={geometry.handle,poses.handle};
        VkDeviceSize offsets[]={0,0};
        vkCmdBindVertexBuffers(cmd,0,2,streams,offsets);
        vkCmdBindIndexBuffer(cmd,indices.handle,0,VK_INDEX_TYPE_UINT32);
        V r=g.rig.turn({1,0,0}),u=g.rig.turn(up),f=g.rig.turn({0,0,-1});
        float camera[]={g.camera.x,g.camera.y,g.camera.z,.032f*g.scale,r.x,r.y,r.z,0,
                        u.x,u.y,u.z,0,f.x,f.y,f.z,.01f*g.scale};
        vkCmdPushConstants(cmd,layout,VK_SHADER_STAGE_VERTEX_BIT,0,sizeof(camera),camera);
        frame.record(cmd,vkCmdDrawIndexed);
        vkCmdEndRenderPass(cmd);
        if(bits) vkCmdWriteTimestamp(cmd,VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT,queries,1);
        ok(vkEndCommandBuffer(cmd),"draw");
        if(bits){
            for(int j=0;j<3;j++) submit();
            std::array<double,20> times{};
            for(auto& t:times){
                submit();
                uint64_t stamp[2]{};
                ok(vkGetQueryPoolResults(device,queries,0,2,sizeof(stamp),stamp,8,
                                         VK_QUERY_RESULT_64_BIT|VK_QUERY_RESULT_WAIT_BIT),"query");
                uint64_t mask=UINT64_MAX>>(64-bits);
                t=double((stamp[1]-stamp[0])&mask)*period/1e6;
            }
            std::sort(times.begin(),times.end());
            std::cout<<"GPU draw x2 n=20 median="<<(times[9]+times[10])*.5
                     <<" p95="<<times[18]<<" max="<<times.back()<<" ms"<<std::endl;
        }else {
            submit();
            std::cout<<"Draw without GPU timestamps"<<std::endl;
        }
        if(verify) capture(series);
    }
};
}
