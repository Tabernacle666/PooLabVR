#pragma once
#include "../vulkan/Stereo.h"
#include "../vulkan/panel_vert.inc"
#include "../vulkan/panel_frag.inc"
#include "Geometry.h"
#include "rubin_vert.inc"
#include "rubin_frag.inc"

namespace OASIS::Raster {
struct RubinRenderer : Stereo {
    Rubin::Geometry geometryData;
    Buffer ui;
    VkDescriptorSet board{};
    VkPipeline glass{},panel{};
    VkFence fence{};
    bool timed{};
    double gpuMs=-1,recordMs{};
    void prepare(const std::vector<VkImage>& images,VkFormat format){
        targets(images,format);
        using Point=Rubin::Geometry::Point;
        geometry=buffer((3+Rubin::Geometry::capacity)*sizeof(Point),VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,true);
        Point sky[]={{{-1,-1,0}},{{3,-1,0}},{{-1,3,0}}};
        std::memcpy(geometry.map,sky,sizeof sky);
        ui=buffer(sizeof(Console),VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,true);
        VkDescriptorSetLayoutBinding binding{0,VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,1,
            VK_SHADER_STAGE_VERTEX_BIT|VK_SHADER_STAGE_FRAGMENT_BIT,nullptr};
        VkDescriptorSetLayoutCreateInfo info{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
        info.bindingCount=1;info.pBindings=&binding;
        VkDescriptorSetLayout set{};
        ok(vkCreateDescriptorSetLayout(device,&info,nullptr,&set),"Rubin layout");
        cleanup.push_back([this,set]{vkDestroyDescriptorSetLayout(device,set,nullptr);});
        VkDescriptorPoolSize size{binding.descriptorType,1};
        VkDescriptorPoolCreateInfo pc{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
        pc.maxSets=1;pc.poolSizeCount=1;pc.pPoolSizes=&size;
        VkDescriptorPool pool{};
        ok(vkCreateDescriptorPool(device,&pc,nullptr,&pool),"Rubin pool");
        cleanup.push_back([this,pool]{vkDestroyDescriptorPool(device,pool,nullptr);});
        VkDescriptorSetAllocateInfo alloc{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
        alloc.descriptorPool=pool;alloc.descriptorSetCount=1;alloc.pSetLayouts=&set;
        ok(vkAllocateDescriptorSets(device,&alloc,&board),"Rubin set");
        VkDescriptorBufferInfo data{ui.handle,0,ui.size};
        VkWriteDescriptorSet write{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
        write.dstSet=board;write.descriptorCount=1;write.descriptorType=binding.descriptorType;
        write.pBufferInfo=&data;
        vkUpdateDescriptorSets(device,1,&write,0,nullptr);
        shaders(set,rubin_vert,sizeof rubin_vert,rubin_frag,sizeof rubin_frag,false,1);
        glass=pipeline;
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
        gpuMs=-1;
        if(timed){
            uint64_t stamp[2]{};
            if(vkGetQueryPoolResults(device,queries,0,2,sizeof stamp,stamp,8,VK_QUERY_RESULT_64_BIT)==VK_SUCCESS)
                gpuMs=double((stamp[1]-stamp[0])&(UINT64_MAX>>(64-bits)))*period*1.e-6;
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
        rows[8]={{g.ship.scrape,0,0},0};
        rows[7]=g.menu?Console::Row{{0,0,1.55f},606}:Console::Row{{0,-.92f,1.65f},630};
        rows[13].f=rows[14].f=-500;rows[17].f=1;rows[18]={{1080,252,0},0};
        std::memcpy(ui.map,&g.panel,g.bench.active?sizeof(rows):sizeof(Console));
        begin();
        if(timed){
            vkCmdResetQueryPool(cmd,queries,0,2);
            vkCmdWriteTimestamp(cmd,VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,queries,0);
        }
        VkClearValue clear[2]{};
        VkRenderPassBeginInfo rp{VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO};
        rp.renderPass=pass;rp.framebuffer=frames.at(index);rp.renderArea.extent=extentFor(g);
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
        if(!g.bench.active){
            vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,panel);
            vkCmdDraw(cmd,4,1,0,0);
        }
        vkCmdEndRenderPass(cmd);
        if(timed)vkCmdWriteTimestamp(cmd,VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT,queries,1);
        ok(vkEndCommandBuffer(cmd),"Rubin finish");
        ok(vkResetFences(device,1,&fence),"Rubin reset");
        VkSubmitInfo submit{VK_STRUCTURE_TYPE_SUBMIT_INFO};
        submit.commandBufferCount=1;submit.pCommandBuffers=&cmd;
        ok(vkQueueSubmit(queue,1,&submit,fence),"Rubin submit");
        recordMs=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
    }
};
}
