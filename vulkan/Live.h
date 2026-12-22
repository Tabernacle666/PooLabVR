#pragma once
#include "Stereo.h"
#include "../rubin/rubin_vert.inc"
#include "../rubin/rubin_frag.inc"
#include "Atlas.h"
#include "../strates/Raster.h"
#include "Forest.h"
#include "forest_frag.inc"
#include "../museum/Trials.h"
#include "GroundShade.h"
#include "live_vert.inc"
#include "live_frag.inc"
#include "panel_vert.inc"
#include "panel_frag.inc"
#include "footprint_vert.inc"
#include "footprint_frag.inc"
#include "gallery_vert.inc"
#include "gallery_frag.inc"
#include "../museum/Lettering.h"

namespace OASIS::Raster {
struct Live : Stereo {
    VkPipeline world{},overlay{};
    VkDescriptorSet board{};
    VkFence complete{};
    Buffer console,ground,exhibit,type;
    VkPipeline sculpture{},translucent{};
    Sculpture works;
    Lettering lettering;
    Atlas atlas;
    Lagoon lagoon;
    Quarry quarry;
    VkPipeline arcade{};
    Buffer toys{};
    uint32_t toyCount{};
    void prepareArcade(Clockwork::Room& room){
        using Point=Rubin::Geometry::Point;
        if(!toys.handle)toys=buffer((Clockwork::Room::capacity+3)*sizeof(Point),VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,true);
        room.build();
        auto& data=room.mesh.mesh;
        Point sky[]={{{-1,-1,0}},{{3,-1,0}},{{-1,3,0}}};
        std::memcpy(toys.map,sky,sizeof sky);
        std::memcpy(static_cast<Point*>(toys.map)+3,data.data(),data.size()*sizeof(Point));
        toyCount=uint32_t(data.size()+3);
        Console::Row rows[20]{};
        auto col=room.color();
        rows[4]={col,room.t};
        rows[5]={room.race?Maree::V{.08f,.65f,1}:col*.46f,room.race?1.f:0.f};
        if(room.race){
            auto& s=room.race->ship;
            rows[6]={room.mesh.origin.f,s.boost};
            rows[8]={{s.scrape,s.x,float(s.s)},s.roll};
        }
        std::memcpy(console.map,rows,sizeof rows);
    }
    bool dirtyAtlas{};
    Forest forest;
    VkPipeline canopy{},calibration{};
    Colony colony;
    Choir choir;
    bool audioReady=true;
    GroundShade shade;
    bool timed{};
    double gpuMs=-1,recordMs{};
    uint64_t copied=UINT64_MAX;
    VkExtent2D extentFor(const Game& g) const {
        auto scaled=[&](uint32_t n){return std::max(1u,n*uint32_t(g.ride.active?g.ride.value[Nacre::Ride::Scale]:g.setting(Resolution))/100);};
        return {scaled(width),scaled(height)};
    }
    void prepare(const Pack& pack,const std::vector<VkImage>& images,VkFormat format){
        targets(images,format);
        upload(pack,true);
        console=buffer(sizeof(Console)+std::max(GroundShade::capacity,size_t(Nacre::Surface::storage)+Lagoon::poseBytes),VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,true);
        ground=buffer(indices.size-tail,VK_BUFFER_USAGE_TRANSFER_SRC_BIT,true);
        VkDescriptorSetLayoutBinding binding{};
        binding.descriptorType=VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        binding.descriptorCount=1;
        binding.stageFlags=VK_SHADER_STAGE_VERTEX_BIT|VK_SHADER_STAGE_FRAGMENT_BIT;
        VkDescriptorSetLayoutCreateInfo info{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
        VkDescriptorSetLayoutBinding bindings[]={binding,{1,VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,1,VK_SHADER_STAGE_FRAGMENT_BIT,nullptr}};
        info.bindingCount=2; info.pBindings=bindings;
        VkDescriptorSetLayout set{};
        ok(vkCreateDescriptorSetLayout(device,&info,nullptr,&set),"console layout");
        cleanup.push_back([this,set]{vkDestroyDescriptorSetLayout(device,set,nullptr);});
        VkDescriptorPoolSize sizes[]={{VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,1},{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,1}};
        VkDescriptorPoolCreateInfo pc{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
        pc.maxSets=1;pc.poolSizeCount=2; pc.pPoolSizes=sizes;
        VkDescriptorPool pool{};
        ok(vkCreateDescriptorPool(device,&pc,nullptr,&pool),"console pool");
        cleanup.push_back([this,pool]{vkDestroyDescriptorPool(device,pool,nullptr);});
        VkDescriptorSetAllocateInfo ai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
        ai.descriptorPool=pool; ai.descriptorSetCount=1; ai.pSetLayouts=&set;
        ok(vkAllocateDescriptorSets(device,&ai,&board),"console set");
        VkDescriptorBufferInfo data{console.handle,0,console.size};
        VkWriteDescriptorSet write{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
        write.dstSet=board; write.descriptorCount=1; write.descriptorType=binding.descriptorType;
        write.pBufferInfo=&data;
        vkUpdateDescriptorSets(device,1,&write,0,nullptr);
        shaders(set,rubin_vert,sizeof rubin_vert,rubin_frag,sizeof rubin_frag,false,1);arcade=pipeline;
        shaders(set,live_vert,sizeof(live_vert),live_frag,sizeof(live_frag));
        world=pipeline;
        shaders(set,panel_vert,sizeof(panel_vert),panel_frag,sizeof(panel_frag),true);
        overlay=pipeline;
        works.build();
        exhibit=buffer(works.size()*sizeof(Sculpture::Point),VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,true);
        std::memcpy(exhibit.map,works.mesh.data(),exhibit.size);
        type=buffer(Lettering::maxVertices*sizeof(Sculpture::Point),VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,true);
        lettering.mesh.reserve(Lettering::maxVertices);
        shaders(set,gallery_vert,sizeof(gallery_vert),gallery_frag,sizeof(gallery_frag),false,1);
        sculpture=pipeline;
        shaders(set,gallery_vert,sizeof(gallery_vert),gallery_frag,sizeof(gallery_frag),false,2);
        translucent=pipeline;
        // Optional exhibits must not stop the colony or the other rooms at startup.
        try{atlas.init(*this,board,set,gallery_vert,sizeof gallery_vert);}
        catch(const std::exception& e){std::cerr<<"Atlas unavailable: "<<e.what()<<'\n';}
        try{
            shaders(set,live_vert,sizeof live_vert,forest_frag,sizeof forest_frag,false,3);
            canopy=pipeline;
        }catch(const std::exception& e){std::cerr<<"Forest unavailable: "<<e.what()<<'\n';}
        try{
            shaders(set,footprint_vert,sizeof footprint_vert,footprint_frag,sizeof footprint_frag,false,5);
            calibration=pipeline;
        }catch(const std::exception& e){std::cerr<<"MG2 calibration unavailable: "<<e.what()<<'\n';}
        if(atlas.display){lagoon.init(*this,set,atlas);quarry.init(*this,set);}
        VkFenceCreateInfo fc{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
        fc.flags=VK_FENCE_CREATE_SIGNALED_BIT;
        ok(vkCreateFence(device,&fc,nullptr,&complete),"frame fence");
        cleanup.push_back([this]{vkDestroyFence(device,complete,nullptr);});
    }
    void prepareTrial(Game& g,const Eyes& eyes,const MG2::Cuts& cuts,const Pack& pack){
        auto& m=g.museum;
        if(!m.showing() || m.room!=8)colony.reset();
        if(!m.showing() || m.room!=9)choir.reset();
        if(!m.showing())return;
        auto n=m.quantity();
        m.workers=n;
        m.triangles=works.objects[m.room].count/3*n;
        try{
            switch(m.room){
                case 4:m.triangles=2;break;
                case 5:
                case 6:
                    if(!atlas.display){m.recover();break;}
                    m.workers=std::min(n,m.room==5?48:64);
                    m.triangles=works.objects[m.room].count/3*m.workers;
                    break;
                case 7:
                    if(!canopy || !forest.build(g,cuts,pack,eyes)){m.recover();break;}
                    m.triangles=uint32_t(forest.frame.triangles)+4;
                    m.workers=unsigned(forest.frame.instances.size());
                    break;
                case facets:case coverage:case material:case overlap:{
                    if(!calibration){m.recover();break;}
                    m.surface=m.calibration();
                    m.triangles=m.surface.triangles();
                    m.workers=m.surface.layers;
                    auto extent=extentFor(g);
                    m.projectedPixels=0;
                    for(const auto& e:eyes.eye){
                        auto p=V{0,0,-3}-e.origin;
                        float z=dot(e.forward,p);
                        if(z<=e.nearZ){m.recover();break;}
                        m.projectedPixels+=.5*m.surface.pixels(extent.width,extent.height,
                            dot(e.x,p)/z+e.cx,dot(e.y,p)/z+e.cy);
                    }
                    break;
                }
                case 8:
                    if(!colony.update(m)){m.recover("guard");break;}
                    m.triangles=works.queen.count/3+2*colony.visible;
                    break;
                case 9:
                    if(!audioReady){m.recover();break;}
                    if(!choir.mix(m)){m.recover("guard");break;}
                    m.triangles=2*m.workers;
                    break;
            }
        }catch(const std::exception&){m.recover();}
    }
    void prepareGallery(const Museum& m){
        Console::Row rows[6]{};
        rows[0]={{float(m.room),float(m.time),float(m.quantity())},float(m.arcade)};
        rows[1]={{m.targetX,m.targetY,m.radius},float(m.aimed)};
        rows[2]={{m.aimX,m.aimY,sat(1-float(m.time-m.hitAt)*3)},float(m.lock)};
        float fade=m.arcade?1.f:smooth(float(m.time)*2.5f);
        if(m.rested)fade*=smooth(float(std::max(13.,m.restAt+2.2)-m.time)*2.5f);
        rows[3]={{fade,float(m.score),float(m.won)},float(m.rested)};
        rows[4]={{m.hitX,m.hitY,float(m.time-m.hitAt)},0};
        rows[5]={{float(m.surface.grid),m.surface.halfNdc,float(m.surface.materialPasses)},float(m.surface.layers)};
        std::memcpy(console.map,rows,sizeof(rows));
        if(m.showing() && m.room==8){
            static_assert(Colony::displayed*16<=sizeof(Console::pixels));
            colony.write(static_cast<unsigned char*>(console.map)+offsetof(Console,pixels));
        }
        if(m.showing() && m.room==7)
            std::memcpy(poses.map,forest.frame.instances.data(),forest.frame.instances.size()*sizeof(MG2::Instance));
        copied=UINT64_MAX;
        if(lettering.update(m)){
            if(lettering.size()>Lettering::maxVertices)lettering.mesh.clear();
            else std::memcpy(type.map,lettering.mesh.data(),lettering.size()*sizeof(Sculpture::Point));
        }
    }
    void drawGallery(const Museum& m){
        VkDeviceSize zero{};
        vkCmdBindVertexBuffers(cmd,0,1,&exhibit.handle,&zero);
        vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,sculpture);
        auto draw=[&](Sculpture::Range r,unsigned n=1,unsigned start=0){vkCmdDraw(cmd,r.count,n,r.first,start);};
        draw(works.sky);
        if(m.exhibit() && (m.room<5 || m.showing())){
            auto r=works.objects[m.room];
            if(m.room==2)vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,translucent);
            if(m.room==3){
                for(int i=0;i<m.quantity();++i)draw(r,1,i);
            }else if(m.room==4)draw(r);
            else if(m.room==5 || m.room==6){
                vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,atlas.display);
                draw(r,m.workers);
            }else if(m.room==7){
                draw(r);
                vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,canopy);
                vkCmdBindVertexBuffers(cmd,0,1,&geometry.handle,&zero);
                forest.frame.record(cmd,vkCmdDrawIndexed);
            }else if(m.room==8){
                draw(works.queen);draw(r,colony.visible);
            }else if(m.room==9)draw(r,m.workers);
            else if(m.room>=facets){
                vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,calibration);
                vkCmdDraw(cmd,3*m.surface.baseTriangles(),m.surface.layers,0,0);
            }else if(m.room==2 && m.quantity()>1){
                draw(r,m.quantity()-1,1);draw(r);
            }else draw(r,m.quantity());
        }
        if(!m.arcade)return;
        vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,translucent);
        if(!m.won){draw(works.halo);draw(works.reticle);}
        if(m.time-m.hitAt<.55)draw(works.spark,m.won?96:32);
        vkCmdBindVertexBuffers(cmd,0,1,&type.handle,&zero);
        vkCmdDraw(cmd,lettering.size(),1,0,0);
    }
    void render(uint32_t image,const Eyes& eyes,const Game& game,const Frame& frame,bool shadowChanged){
        ok(vkWaitForFences(device,1,&complete,VK_TRUE,UINT64_MAX),"previous draw");
        gpuMs=-1;
        if(timed){
            uint64_t stamp[2]{};
            // The previous fence has completed. Never wait on a query to profile the game.
            if(vkGetQueryPoolResults(device,queries,0,2,sizeof(stamp),stamp,8,VK_QUERY_RESULT_64_BIT)==VK_SUCCESS)
                gpuMs=double((stamp[1]-stamp[0]) & (UINT64_MAX>>(64-bits)))*period*1.e-6;
        }
        double start=(game.portal.trial()||game.museum.active)?Museum::clock():0.;
        timed=bits && (game.portal.trial()||(game.ride.active&&game.ride.menu) || game.museum.active || game.setting(Counter)==2);
        const auto bytes=frame.instances.size()*sizeof(MG2::Instance);
        const auto count=frame.ground.size()*sizeof(uint32_t);
        if(bytes>poses.size||count>ground.size) throw std::runtime_error("MG2 frame buffer overflow");
        if(bytes) std::memcpy(poses.map,frame.instances.data(),bytes);
        if(game.portal.active()){
            if(game.portal.room)prepareArcade(*game.portal.room);
            else quarry.prepare(*this,console,board,game,eyes,lagoon);
            copied=UINT64_MAX;lagoon.revision=0;shade.level=0;
        }else if(game.ride.active) lagoon.update(game,console.map,eyes);
        else if(game.museum.active) prepareGallery(game.museum);
        else {
        auto* dst=static_cast<uint8_t*>(console.map);
        bool refresh=copied!=game.hudRevision;
        std::memcpy(dst,&game.console,refresh?sizeof(Console):sizeof(game.console.data));
        copied=game.hudRevision;
        std::memcpy(dst+19*sizeof(Console::Row),&shade.mapping,sizeof(shade.mapping));
        if(shadowChanged) std::memcpy(dst+sizeof(Console),shade.texels.data(),shade.texels.size());
        }
        begin();
        if(timed){
            vkCmdResetQueryPool(cmd,queries,0,2);
            vkCmdWriteTimestamp(cmd,VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,queries,0);
        }
        if(count){
            std::memcpy(ground.map,frame.ground.data(),count);
            VkBufferCopy region{0,tail,count};
            vkCmdCopyBuffer(cmd,ground.handle,indices.handle,1,&region);
            VkMemoryBarrier b{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
            b.srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT; b.dstAccessMask=VK_ACCESS_INDEX_READ_BIT;
            vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_VERTEX_INPUT_BIT,0,1,&b,0,nullptr,0,nullptr);
        }
        if(game.museum.showing()&&(game.museum.room==5||game.museum.room==6))dirtyAtlas=true;
        if(game.ride.active&&dirtyAtlas){
            lagoon.bake(*this,atlas);atlas.pages=false;dirtyAtlas=false;
        }else atlas.record(*this,game.museum);
        VkClearValue clear[2]{};
        clear[0].color={{.105f,.19f,.29f,1.f}};
        if(!game.outside()) clear[0].color={{.012f,.032f,.058f,1.f}};
        VkRenderPassBeginInfo rp{VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO};
        rp.renderPass=pass; rp.framebuffer=frames.at(image); rp.renderArea.extent=extentFor(game);
        rp.clearValueCount=2; rp.pClearValues=clear;
        vkCmdBeginRenderPass(cmd,&rp,VK_SUBPASS_CONTENTS_INLINE);
        VkViewport viewport{0,0,float(rp.renderArea.extent.width),float(rp.renderArea.extent.height),0,1};
        vkCmdSetViewport(cmd,0,1,&viewport);
        vkCmdSetScissor(cmd,0,1,&rp.renderArea);
        vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,world);
        VkBuffer streams[]={geometry.handle,poses.handle};
        VkDeviceSize offsets[]={0,0};
        vkCmdBindVertexBuffers(cmd,0,2,streams,offsets);
        vkCmdBindIndexBuffer(cmd,indices.handle,0,VK_INDEX_TYPE_UINT32);
        vkCmdBindDescriptorSets(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,layout,0,1,&board,0,nullptr);
        for(unsigned i=0;i<2;++i)
            vkCmdPushConstants(cmd,layout,VK_SHADER_STAGE_VERTEX_BIT,64*i,64,&eyes.eye[i]);
        if(game.portal.room){
            VkDeviceSize zero=0;
            vkCmdBindVertexBuffers(cmd,0,1,&toys.handle,&zero);
            vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,arcade);
            vkCmdDraw(cmd,toyCount,1,0,0);
        }else if(game.portal.active())quarry.draw(cmd,game.portal,lagoon,overlay);
        else if(game.ride.active)lagoon.draw(cmd,game,eyes,overlay);
        else if(game.museum.active)drawGallery(game.museum);
        else {
        frame.record(cmd,vkCmdDrawIndexed);
        vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,overlay);
        if(game.console.data[17].v.z>0 && !game.seat.cue) vkCmdDraw(cmd,4,1,0,1);
        vkCmdDraw(cmd,4,1,0,0);
        }
        vkCmdEndRenderPass(cmd);
        if(timed) vkCmdWriteTimestamp(cmd,VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT,queries,1);
        ok(vkEndCommandBuffer(cmd),"finish frame");
        ok(vkResetFences(device,1,&complete),"reset frame");
        VkSubmitInfo submitInfo{VK_STRUCTURE_TYPE_SUBMIT_INFO};
        submitInfo.commandBufferCount=1; submitInfo.pCommandBuffers=&cmd;
        ok(vkQueueSubmit(queue,1,&submitInfo,complete),"submit frame");
        recordMs=(game.portal.trial()||game.museum.active)?1000.*(Museum::clock()-start):0.;
    }
};
}
