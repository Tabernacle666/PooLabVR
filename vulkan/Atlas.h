#pragma once
#include "Stereo.h"
#include "atlas_vert.inc"
#include "atlas_frag.inc"
#include "folio_frag.inc"

namespace OASIS::Raster {
// The book and the mirrors reuse a single 16 MiB target. The book reads the
// full atlas, the mirrors share an 8x8 array of independent virtual views.
struct Atlas {
    VkRenderPass pass{};
    VkFramebuffer fb{};
    VkPipeline bake{},display{};
    bool pages{};
    void init(Stereo& g,VkDescriptorSet board,VkDescriptorSetLayout set,
              const uint32_t* vertex,size_t size){
        VkImageCreateInfo ci{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
        ci.imageType=VK_IMAGE_TYPE_2D; ci.extent={2048,2048,1};
        ci.arrayLayers=ci.mipLevels=1;ci.samples=VK_SAMPLE_COUNT_1_BIT;
        ci.format=VK_FORMAT_R8G8B8A8_UNORM;
        ci.usage=VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT|VK_IMAGE_USAGE_SAMPLED_BIT;
        VkImage image{};
        auto device=g.device;
        Stereo::ok(vkCreateImage(device,&ci,nullptr,&image),"atlas");
        VkMemoryRequirements req{};
        vkGetImageMemoryRequirements(device,image,&req);
        VkDeviceMemory memory{};
        try{memory=g.allocate(req,VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);}
        catch(...){vkDestroyImage(device,image,nullptr);throw;}
        g.cleanup.push_back([=]{vkDestroyImage(device,image,nullptr);vkFreeMemory(device,memory,nullptr);});
        Stereo::ok(vkBindImageMemory(device,image,memory,0),"atlas memory");
        VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
        vi.image=image;vi.format=ci.format;vi.viewType=VK_IMAGE_VIEW_TYPE_2D;
        vi.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};
        VkImageView view{};
        Stereo::ok(vkCreateImageView(device,&vi,nullptr,&view),"atlas view");
        g.cleanup.push_back([=]{vkDestroyImageView(device,view,nullptr);});
        VkSamplerCreateInfo si{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
        si.magFilter=si.minFilter=VK_FILTER_LINEAR;
        VkSampler sampler{};
        Stereo::ok(vkCreateSampler(device,&si,nullptr,&sampler),"atlas sampler");
        g.cleanup.push_back([=]{vkDestroySampler(device,sampler,nullptr);});
        VkDescriptorImageInfo info{sampler,view,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
        VkWriteDescriptorSet write{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
        write.dstSet=board;write.dstBinding=1;write.descriptorCount=1;
        write.descriptorType=VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        write.pImageInfo=&info;
        vkUpdateDescriptorSets(device,1,&write,0,nullptr);
        VkAttachmentDescription attachment{};
        attachment.format=ci.format;attachment.samples=VK_SAMPLE_COUNT_1_BIT;
        attachment.loadOp=VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        attachment.storeOp=VK_ATTACHMENT_STORE_OP_STORE;
        attachment.stencilLoadOp=VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        attachment.stencilStoreOp=VK_ATTACHMENT_STORE_OP_DONT_CARE;
        attachment.finalLayout=info.imageLayout;
        VkAttachmentReference ref{0,VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
        VkSubpassDescription sub{};
        sub.colorAttachmentCount=1;sub.pColorAttachments=&ref;
        VkSubpassDependency dep{0,VK_SUBPASS_EXTERNAL,VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
            VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,VK_ACCESS_SHADER_READ_BIT,0};
        VkRenderPassCreateInfo rp{VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO};
        rp.attachmentCount=1;rp.pAttachments=&attachment;rp.subpassCount=1;rp.pSubpasses=&sub;
        rp.dependencyCount=1;rp.pDependencies=&dep;
        Stereo::ok(vkCreateRenderPass(device,&rp,nullptr,&pass),"atlas pass");
        g.cleanup.push_back([device,p=pass]{vkDestroyRenderPass(device,p,nullptr);});
        VkFramebufferCreateInfo fc{VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO};
        fc.renderPass=pass;fc.attachmentCount=1;fc.pAttachments=&view;
        fc.width=fc.height=2048;fc.layers=1;
        Stereo::ok(vkCreateFramebuffer(device,&fc,nullptr,&fb),"atlas target");
        g.cleanup.push_back([device,f=fb]{vkDestroyFramebuffer(device,f,nullptr);});
        g.shaders(set,atlas_vert,sizeof atlas_vert,atlas_frag,sizeof atlas_frag,false,4,pass);
        bake=g.pipeline;
        g.shaders(set,vertex,size,folio_frag,sizeof folio_frag,false,1);
        display=g.pipeline;
    }
    void record(Stereo& g,const Museum& m){
        if(!display || !m.showing() || (m.room!=5 && m.room!=6))return;
        bool book=m.room==5;
        if(book && pages)return;
        pages=book;
        VkRenderPassBeginInfo begin{VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO};
        begin.renderPass=pass;begin.framebuffer=fb;
        begin.renderArea.extent={2048,2048};
        vkCmdBeginRenderPass(g.cmd,&begin,VK_SUBPASS_CONTENTS_INLINE);
        vkCmdBindPipeline(g.cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,bake);
        unsigned side=book?2048:256;
        int views=book?1:m.quantity();
        for(int i=0;i<std::min(64,views);i++){
            VkRect2D r{{(i%8)*256,(i/8)*256},{side,side}};
            VkViewport v{float(r.offset.x),float(r.offset.y),float(side),float(side),0,1};
            vkCmdSetViewport(g.cmd,0,1,&v);
            vkCmdSetScissor(g.cmd,0,1,&r);
            // Integrate several camera samples per tile past 64 without
            // exceeding the 8x8 atlas. Distribute the remainder exactly.
            int samples=1+(views-1-i)/64;
            float camera[]={float(m.time),float(i),book?1.f:-float(samples),0};
            vkCmdPushConstants(g.cmd,g.layout,VK_SHADER_STAGE_VERTEX_BIT,0,sizeof camera,camera);
            vkCmdDraw(g.cmd,3,1,0,0);
        }
        vkCmdEndRenderPass(g.cmd);
    }
};
}
