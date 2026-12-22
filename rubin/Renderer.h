#pragma once
#include "../vulkan/Stereo.h"
#include "../vulkan/panel_vert.inc"
#include "../vulkan/panel_frag.inc"
#include "Geometry.h"
#include "prism_vert.inc"
#include "prism_frag.inc"
#include "rubin_vert.inc"
#include "rubin_frag.inc"

namespace OASIS::Raster {
struct RubinRenderer : Stereo {
    Rubin::Geometry geometryData;
    Buffer ui;
    VkDescriptorSet board{};
    VkPipeline glass{},panel{},prism{};
    VkImage scene{};
    VkFramebuffer source{};
    VkDescriptorImageInfo intermediate(VkFormat format){
        VkImageCreateInfo ci{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
        ci.imageType=VK_IMAGE_TYPE_2D;ci.extent={width,height,1};
        ci.arrayLayers=2;ci.mipLevels=1;ci.samples=VK_SAMPLE_COUNT_1_BIT;
        ci.format=format;ci.usage=VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT|VK_IMAGE_USAGE_SAMPLED_BIT;
        ok(vkCreateImage(device,&ci,nullptr,&scene),"Rubin scene");
        VkMemoryRequirements req{};
        vkGetImageMemoryRequirements(device,scene,&req);
        VkDeviceMemory memory{};
        try{memory=allocate(req,VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);}
        catch(...){vkDestroyImage(device,scene,nullptr);throw;}
        cleanup.push_back([this,memory]{vkDestroyImage(device,scene,nullptr);vkFreeMemory(device,memory,nullptr);});
        ok(vkBindImageMemory(device,scene,memory,0),"Rubin bind scene");
        VkImageView views[]={makeView(scene,format,false),depthView};
        VkFramebufferCreateInfo fc{VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO};
        fc.renderPass=pass;fc.attachmentCount=2;fc.pAttachments=views;
        fc.width=width;fc.height=height;fc.layers=1;
        ok(vkCreateFramebuffer(device,&fc,nullptr,&source),"Rubin source");
        cleanup.push_back([this]{vkDestroyFramebuffer(device,source,nullptr);});
        VkSamplerCreateInfo sampler{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
        sampler.magFilter=sampler.minFilter=VK_FILTER_LINEAR;
        sampler.addressModeU=sampler.addressModeV=sampler.addressModeW=VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        VkSampler handle{};
        ok(vkCreateSampler(device,&sampler,nullptr,&handle),"Rubin sampler");
        cleanup.push_back([this,handle]{vkDestroySampler(device,handle,nullptr);});
        return {handle,views[0],VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
    }
    VkFence fence{};
    bool timed{};
    double gpuMs=-1,postMs=-1,recordMs{};
    void prepare(const std::vector<VkImage>& images,VkFormat format){
        targets(images,format);
        using Point=Rubin::Geometry::Point;
        geometry=buffer((3+Rubin::Geometry::capacity)*sizeof(Point),VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,true);
        Point sky[]={{{-1,-1,0}},{{3,-1,0}},{{-1,3,0}}};
        std::memcpy(geometry.map,sky,sizeof sky);
        ui=buffer(sizeof(Console),VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,true);
        auto image=intermediate(format);
        VkDescriptorSetLayoutBinding bindings[]={
            {0,VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,1,VK_SHADER_STAGE_VERTEX_BIT|VK_SHADER_STAGE_FRAGMENT_BIT,nullptr},
            {1,VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,1,VK_SHADER_STAGE_FRAGMENT_BIT,nullptr}};
        VkDescriptorSetLayoutCreateInfo info{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
        info.bindingCount=2;info.pBindings=bindings;
        VkDescriptorSetLayout set{};
        ok(vkCreateDescriptorSetLayout(device,&info,nullptr,&set),"Rubin layout");
        cleanup.push_back([this,set]{vkDestroyDescriptorSetLayout(device,set,nullptr);});
        VkDescriptorPoolSize sizes[]={{bindings[0].descriptorType,1},{bindings[1].descriptorType,1}};
        VkDescriptorPoolCreateInfo pc{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
        pc.maxSets=1;pc.poolSizeCount=2;pc.pPoolSizes=sizes;
        VkDescriptorPool pool{};
        ok(vkCreateDescriptorPool(device,&pc,nullptr,&pool),"Rubin pool");
        cleanup.push_back([this,pool]{vkDestroyDescriptorPool(device,pool,nullptr);});
        VkDescriptorSetAllocateInfo alloc{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
        alloc.descriptorPool=pool;alloc.descriptorSetCount=1;alloc.pSetLayouts=&set;
        ok(vkAllocateDescriptorSets(device,&alloc,&board),"Rubin set");
        VkDescriptorBufferInfo data{ui.handle,0,ui.size};
        VkWriteDescriptorSet write{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
        write.dstSet=board;write.descriptorCount=1;write.descriptorType=bindings[0].descriptorType;
        write.pBufferInfo=&data;
        vkUpdateDescriptorSets(device,1,&write,0,nullptr);
        write.dstBinding=1;write.descriptorType=bindings[1].descriptorType;
        write.pBufferInfo=nullptr;write.pImageInfo=&image;
        vkUpdateDescriptorSets(device,1,&write,0,nullptr);
        shaders(set,rubin_vert,sizeof rubin_vert,rubin_frag,sizeof rubin_frag,false,1);
        glass=pipeline;
        shaders(set,prism_vert,sizeof prism_vert,prism_frag,sizeof prism_frag,false,4);
        prism=pipeline;
        shaders(set,panel_vert,sizeof panel_vert,panel_frag,sizeof panel_frag,true);
        panel=pipeline;
        VkFenceCreateInfo fc{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
        fc.flags=VK_FENCE_CREATE_SIGNALED_BIT;
        ok(vkCreateFence(device,&fc,nullptr,&fence),"Rubin fence");
        cleanup.push_back([this]{vkDestroyFence(device,fence,nullptr);});
    }
    VkExtent2D extentFor(const Rubin::Race& g)const{
        unsigned s=g.quality().scale;
        return {width*s/100,height*s/100};
    }
    void render(unsigned index,const Eyes& eyes,Rubin::Race& g){
        ok(vkWaitForFences(device,1,&fence,VK_TRUE,UINT64_MAX),"Rubin previous frame");
        auto start=std::chrono::steady_clock::now();
        gpuMs=postMs=-1;
        if(timed){
            uint64_t stamp[3]{};
            if(vkGetQueryPoolResults(device,queries,0,3,sizeof stamp,stamp,8,VK_QUERY_RESULT_64_BIT)==VK_SUCCESS){
                auto ms=[&](int first){return double((stamp[2]-stamp[first])&(UINT64_MAX>>(64-bits)))*period*1.e-6;};
                gpuMs=ms(0);
                postMs=ms(1);
            }
        }
        timed=bits&&g.bench.active;
        const auto& mesh=geometryData.mesh;
        std::memcpy(static_cast<Rubin::Geometry::Point*>(geometry.map)+3,mesh.data(),mesh.size()*sizeof(mesh[0]));
        auto& rows=g.panel.data;
        auto q=geometryData.rig;
        rows[0]={q.turn({1,0,0}),1};rows[1]={q.turn(up),0};
        rows[2]={q.turn({0,0,-1}),0};rows[3]={geometryData.camera,0};
        static constexpr V colors[][2]={
            {{1,.022f,.17f},{.025f,.74f,1}},{{.024f,.25f,1},{.08f,1,.57f}},
            {{1,.16f,.012f},{.78f,1,.04f}},{{.39f,.036f,1},{1,.27f,.54f}}};
        rows[4]={colors[g.colors()][0],g.animation()};
        rows[5]={colors[g.colors()][1],float(g.quality().sky)};
        rows[6]={geometryData.origin.f,g.ship.boost};
        rows[8]={{g.ship.scrape,g.ship.x,float(g.ship.s)},g.ship.roll};
        auto extent=extentFor(g);
        int taps=g.quality().taps;
        rows[10]={{float(extent.width),float(extent.height),float(taps)},g.ship.speed/1200.f};
        rows[7]=g.menu?Console::Row{{0,0,1.55f},606}:Console::Row{{0,-.92f,1.65f},630};
        rows[13].f=rows[14].f=-500;rows[17].f=1;rows[18]={{1080,252,0},0};
        std::memcpy(ui.map,&g.panel,g.bench.active?sizeof(rows):sizeof(Console));
        begin();
        if(timed){
            vkCmdResetQueryPool(cmd,queries,0,3);
            vkCmdWriteTimestamp(cmd,VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,queries,0);
        }
        VkClearValue clear[2]{};
        VkRenderPassBeginInfo rp{VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO};
        rp.renderPass=pass;rp.framebuffer=taps?source:frames.at(index);rp.renderArea.extent=extent;
        rp.clearValueCount=2;rp.pClearValues=clear;
        vkCmdBeginRenderPass(cmd,&rp,VK_SUBPASS_CONTENTS_INLINE);
        VkViewport vp{0,0,float(rp.renderArea.extent.width),float(rp.renderArea.extent.height),0,1};
        vkCmdSetViewport(cmd,0,1,&vp);vkCmdSetScissor(cmd,0,1,&rp.renderArea);
        vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,glass);
        VkDeviceSize offset=0;
        vkCmdBindVertexBuffers(cmd,0,1,&geometry.handle,&offset);
        vkCmdBindDescriptorSets(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,layout,0,1,&board,0,nullptr);
        for(unsigned i=0;i<2;i++)vkCmdPushConstants(cmd,layout,VK_SHADER_STAGE_VERTEX_BIT,64*i,64,&eyes.eye[i]);
        vkCmdDraw(cmd,3+uint32_t(mesh.size()),1,0,0);
        if(taps){
            vkCmdEndRenderPass(cmd);
            if(timed)vkCmdWriteTimestamp(cmd,VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT,queries,1);
            VkImageMemoryBarrier image{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
            image.srcAccessMask=VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
            image.dstAccessMask=VK_ACCESS_SHADER_READ_BIT;
            image.oldLayout=VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
            image.newLayout=VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
            image.srcQueueFamilyIndex=image.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;
            image.image=scene;image.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,2};
            // The passes use the same depth attachment. Order both clears too.
            VkMemoryBarrier depth{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
            depth.srcAccessMask=depth.dstAccessMask=VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
            vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT|VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT,
                VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT|VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT,0,1,&depth,0,nullptr,1,&image);
            rp.framebuffer=frames.at(index);
            vkCmdBeginRenderPass(cmd,&rp,VK_SUBPASS_CONTENTS_INLINE);
            vkCmdSetViewport(cmd,0,1,&vp);vkCmdSetScissor(cmd,0,1,&rp.renderArea);
            vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,prism);
            vkCmdBindDescriptorSets(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,layout,0,1,&board,0,nullptr);
            vkCmdDraw(cmd,3,1,0,0);
        }
        if(!g.bench.active){
            vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,panel);
            vkCmdDraw(cmd,4,1,0,0);
        }
        vkCmdEndRenderPass(cmd);
        if(timed){
            if(!taps)vkCmdWriteTimestamp(cmd,VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT,queries,1);
            vkCmdWriteTimestamp(cmd,VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT,queries,2);
        }
        ok(vkEndCommandBuffer(cmd),"Rubin finish");
        ok(vkResetFences(device,1,&fence),"Rubin reset");
        VkSubmitInfo submit{VK_STRUCTURE_TYPE_SUBMIT_INFO};
        submit.commandBufferCount=1;submit.pCommandBuffers=&cmd;
        ok(vkQueueSubmit(queue,1,&submit,fence),"Rubin submit");
        recordMs=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
    }
};
}
