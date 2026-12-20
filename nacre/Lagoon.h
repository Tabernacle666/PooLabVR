#pragma once
#include "../vulkan/Atlas.h"
#include "lagoon_vert.inc"
#include "lagoon_frag.inc"
#include "red_vert.inc"
#include "dusk_frag.inc"

namespace OASIS::Raster {
struct Lagoon {
    using Ride=Nacre::Ride;
    using Surface=Nacre::Surface;
    VkPipeline sky{},sheet{},bike{};
    Stereo::Buffer vertices,indices,grid;
    MG2::Cuts cuts;
    std::vector<VkDrawIndexedIndirectCommand> ranges;
    int left{},top{};
    uint64_t revision{};
    static constexpr unsigned cells=384;
    void init(Stereo& g,VkDescriptorSetLayout set,const Atlas& atlas){
        g.shaders(set,atlas_vert,sizeof atlas_vert,dusk_frag,sizeof dusk_frag,false,4,atlas.pass);
        sky=g.pipeline;
        g.shaders(set,lagoon_vert,sizeof lagoon_vert,lagoon_frag,sizeof lagoon_frag,false,6);
        sheet=g.pipeline;
        g.shaders(set,red_vert,sizeof red_vert,lagoon_frag,sizeof lagoon_frag,false,1);
        bike=g.pipeline;
        grid=g.buffer(cells*cells*6*4,VK_BUFFER_USAGE_INDEX_BUFFER_BIT,true);
        auto out=static_cast<uint32_t*>(grid.map);
        for(unsigned j=0;j<cells;j++)for(unsigned i=0;i<cells;i++){
            unsigned k=j*(cells+1)+i;
            for(auto index:{k,k+1,k+cells+1,k+cells+1,k+1,k+cells+2})*out++=index;
        }
    }
    // Same MG2 catalogue, error selection and indexed cuts as the colony.
    // The four rigid groups need distinct transforms, not 431 draw calls.
    static MG2::Catalog catalog(const void* bytes,size_t size){
        auto src=static_cast<const unsigned char*>(bytes);
        auto get=[&](void* target,size_t count){
            if(count>size)throw std::runtime_error("ATC truncated");
            std::memcpy(target,src,count);src+=count;size-=count;
        };
        uint32_t n;get(&n,4);
        MG2::SceneData models(4);
        for(unsigned i=0;i<n;i++){
            uint32_t h[3];get(h,12);
            auto& m=models.at(h[0]).emplace_back();
            get(m.color.data(),16);
            if(h[1]>size/24||h[2]>size/4||h[2]%3)throw std::runtime_error("ATC header");
            auto decode=[&](size_t count, unsigned columns,auto store){
                const size_t length=count*columns*4;
                if(length>size)throw std::runtime_error("ATC stream");
                for(unsigned j=0;j<columns;j++){
                    uint32_t word=0;
                    const auto plane=src+j*4*count;
                    for(size_t k=0;k<count;k++){
                        word+=uint32_t(plane[k])|(uint32_t(plane[k+count])<<8)|
                              (uint32_t(plane[k+count*2])<<16)|(uint32_t(plane[k+count*3])<<24);
                        store(k,j,word);
                    }
                }
                src+=length;size-=length;
            };
            m.vertices.resize(h[1]);m.indices.resize(h[2]);
            decode(h[1],6,[&](size_t k,unsigned j,uint32_t word){
                auto& v=m.vertices[k];
                std::memcpy(j<3?v.position+j:v.normal+(j-3),&word,4);
            });
            decode(h[2],1,[&](size_t k,unsigned,uint32_t word){m.indices[k]=word;});
            for(auto k:m.indices)if(k>=m.vertices.size())throw std::runtime_error("ATC index");
        }
        if(size)throw std::runtime_error("ATC trailing data");
        return MG2::BuildCatalog(models);
    }
    void load(Stereo& g,const MG2::Catalog& c,const Atlas& atlas){
        if(!sky)throw std::runtime_error("Nacre atlas");
        MG2::Residency r;
        r.Init(c.groups,c.clusters,c.vertices.size(),c.indices.size());
        cuts=MG2::BuildCuts(c,r);
        Pack p(c,cuts);
        ranges=std::move(p.ranges);
        struct Point{float pos[3],normal[3],paint[4];};
        vertices=g.buffer(c.vertices.size()*sizeof(Point),VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,true);
        indices=g.buffer(p.indices.size()*4,VK_BUFFER_USAGE_INDEX_BUFFER_BIT,true);
        std::memcpy(indices.map,p.indices.data(),p.indices.size()*4);
        auto v=static_cast<Point*>(vertices.map);
        for(size_t i=0;i<c.vertices.size();i++){
            if(p.material[i]==MG2::Invalid)continue;
            std::memcpy(v[i].pos,c.vertices[i].position,12);
            std::memcpy(v[i].normal,c.vertices[i].normal,12);
            std::memcpy(v[i].paint,c.geometry.at(p.material[i]).baseColor,16);
        }
        // The gallery atlas is idle during a ride. Bake before XR starts.
        g.begin();
        VkRenderPassBeginInfo b{VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO};
        b.renderPass=atlas.pass;b.framebuffer=atlas.fb;b.renderArea.extent={2048,2048};
        vkCmdBeginRenderPass(g.cmd,&b,VK_SUBPASS_CONTENTS_INLINE);
        vkCmdBindPipeline(g.cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,sky);
        VkViewport viewport{0,0,2048,2048,0,1};
        vkCmdSetViewport(g.cmd,0,1,&viewport);
        vkCmdSetScissor(g.cmd,0,1,&b.renderArea);
        float zero[4]{};
        vkCmdPushConstants(g.cmd,g.layout,VK_SHADER_STAGE_VERTEX_BIT,0,16,zero);
        vkCmdDraw(g.cmd,3,1,0,0);
        vkCmdEndRenderPass(g.cmd);
        Stereo::ok(vkEndCommandBuffer(g.cmd),"bake dusk");g.submit();
    }
    void update(const Game& g,void* dst){
        auto& r=g.ride;
        int i=Surface::cell(r.red.x),j=Surface::cell(-r.red.z);
        int x=Surface::tile(i)*64-256,z=Surface::tile(j)*64-256;
        if(revision!=r.ground.revision||x!=left||z!=top){
            static_assert(sizeof(Console)==320+1080*252*4);
            r.ground.window(static_cast<uint8_t*>(dst)+sizeof(Console),x,z);
            left=x;top=z;revision=r.ground.revision;
        }
        Console::Row row[20]{};
        row[0]={g.rig.turn({1,0,0}),1};
        row[1]={g.rig.turn(up),0};
        row[2]={g.rig.turn({0,0,-1}),0};
        row[3]={g.camera,0};
        row[4]={{float(i*.04-r.red.x),float(j*.04+r.red.z),float(i-x)},float(j-z)};
        row[5]={{float(r.time),r.gain(Ride::Wave),r.gain(Ride::Mirror)},r.gain(Ride::Depth)};
        row[6]={{r.gain(Ride::Veins),r.gain(Ride::Glow),r.gain(Ride::Relief)},float(r.value[Ride::Palette])};
        row[7]={{0,-.115f,.76f},1230};
        auto quat=[](Q q){return Console::Row{{q.x,q.y,q.z},q.w};};
        row[8]=quat(view(float(-r.red.yaw),r.pitch,r.roll));
        row[9]={{r.elevation,float(std::cos(r.red.yaw)),float(std::sin(r.red.yaw))},0};
        row[10]={{float(std::remainder(r.red.x,64.)),float(std::remainder(-r.red.z,64.)),float(r.value[Ride::Style])},0};
        row[11]=quat(axis({1,0,0},float(std::remainder(-r.phase/r.red.radius,2*r.red.Pi))));
        row[12]=quat(axis({0,.942641f,.333807f},float(-r.steer)));
        row[13].f=row[14].f=-500;
        row[17].f=1;row[18]={{1080,252,0},0};
        std::memcpy(dst,row,sizeof(row));
        if(r.menu)std::memcpy(static_cast<uint8_t*>(dst)+sizeof(row),g.console.pixels.data(),sizeof(g.console.pixels));
    }
    void draw(VkCommandBuffer cmd,const Game& g,const Eyes& eyes,VkPipeline overlay){
        VkDeviceSize offset{};
        vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,bike);
        vkCmdBindVertexBuffers(cmd,0,1,&vertices.handle,&offset);
        vkCmdBindIndexBuffer(cmd,indices.handle,0,VK_INDEX_TYPE_UINT32);
        float focal=std::max(eyes.eye[0].focal,eyes.eye[1].focal);
        float distance=std::min(eyes.eye[0].origin.len(),eyes.eye[1].origin.len());
        for(unsigned i=0;i<cuts.models.size();++i){
            auto& m=cuts.models[i];
            float nearest=std::max(.015f,distance-1.6f);
            auto& d=ranges[selectCut(cuts,m,1,focal,g.ride.value[Ride::Error]*.1f,nearest)];
            vkCmdDrawIndexed(cmd,d.indexCount,1,d.firstIndex,0,i);
        }
        vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,sheet);
        vkCmdBindIndexBuffer(cmd,grid.handle,0,VK_INDEX_TYPE_UINT32);
        vkCmdDrawIndexed(cmd,cells*cells*6,1,0,0,1);
        vkCmdDraw(cmd,3,1,0,0);
        if(g.ride.menu){
            vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,overlay);
            vkCmdDraw(cmd,4,1,0,0);
        }
    }
};
}
