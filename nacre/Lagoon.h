#pragma once
#include "../strates/Crystal.h"
#include "Garden.h"
#include "../vulkan/Atlas.h"
#include "lagoon_vert.inc"
#include "lagoon_frag.inc"
#include "red_vert.inc"
#include "planet_vert.inc"
#include "sprout_vert.inc"
#include "dusk_frag.inc"

namespace OASIS::Raster {
struct Lagoon {
    using Ride=Nacre::Ride;
    using Surface=Nacre::Surface;
    using Garden=Nacre::Garden;
    using Terra=Nacre::Terra;
    VkPipeline sky{},sheet{},bike{},land{},plant{};
    Stereo::Buffer vertices,indices;
    MG2::Cuts cuts;
    std::vector<VkDrawIndexedIndirectCommand> ranges;
    int left{},top{};
    uint64_t revision{};
    struct Pose{V base;float scale;float cosA,sinA,windPhase,variant;};
    static constexpr size_t poseBytes=1<<20;
    static_assert(sizeof(Pose)==32 && (sizeof(Console)-320+Surface::storage)/4==354080);
    std::vector<std::vector<Pose>> bins;
    void populate(const Ride& r,const Eyes& eyes,float focal){
        for(auto& b:bins)b.clear();
        auto frame=r.chart();
        auto place=[&](int model,Terra::D radial,float scale){
            bool tree=model==Garden::Parasol;
            auto delta=(radial-frame.up)*Terra::R;
            float x=float(Terra::dot(delta,frame.east)),z=float(Terra::dot(delta,frame.south));
            float distance=float(delta.Length());
            float fade=tree?std::clamp((108.f-distance)/30.f,0.f,1.f):std::clamp((18.f-distance)/7.f,0.f,1.f);
            if(fade<=0||scale<=0)return;
            double h=Terra::height(radial);
            if(h<(tree?.19:-.18))return;
            scale*=fade;
            V base{x,float(Terra::dot(delta,frame.up)+h),z};
            V center=base+up*(tree?3.45f*scale:.23f);
            float radius=(tree?6.8f:1.1f)*scale;
            if(!eyes.sees(center,radius))return;
            float nearest=std::min((center-eyes.eye[0].origin).len(),(center-eyes.eye[1].origin).len())-radius;
            unsigned k=selectCut(cuts,cuts.models[model],scale,focal,r.value[Ride::Error]*.1f,std::max(.015f,nearest));
            float a=float(8.*radial.x+3.*radial.z+1.2*radial.y)*211.f;
            bins[k].push_back({base,scale,std::cos(a),std::sin(a),float(radial.x*400+radial.z*200),std::sin(a*.18f)});
        };
        // Two specimen trees on the accessible shore. Other trees and blades
        // are keyed by chart and cell, including across adjoining faces.
        if(r.altitude<145){
            auto canopy=r.gain(Ride::Canopy);
            place(Garden::Parasol,Terra::sphere(0,-6.3,-7.7),canopy);
            place(Garden::Parasol,Terra::sphere(0,10.8,-8.3),canopy*.79f);
            for(bool tree:{true,false}){
                if(!tree&&r.altitude>27)continue;
                const double reach=tree?108.:18.,step=tree?18.:1.32;
                const float amount=tree?canopy:r.gain(Ride::Grass);
                if(!amount)continue;
                for(int f=0;f<6;f++){
                    double c=Terra::dot(frame.up,Terra::pole[f]);
                    if(c<.577-reach/Terra::R)continue;
                    double x=Terra::R*Terra::dot(frame.up,Terra::right[f])/c;
                    double z=Terra::R*Terra::dot(frame.up,Terra::back[f])/c;
                    double width=reach*1.65/c;
                    int x0=int(std::floor(std::max(-Terra::R,x-width)/step)),x1=int(std::ceil(std::min(Terra::R,x+width)/step));
                    int z0=int(std::floor(std::max(-Terra::R,z-width)/step)),z1=int(std::ceil(std::min(Terra::R,z+width)/step));
                    for(int j=z0;j<z1;j++)for(int i=x0;i<x1;i++){
                        uint32_t key=hash(uint32_t(f)*859u+uint32_t(j)*47111u+uint32_t(i));
                        if(tree&&rnd(key+93)<.23f)continue;
                        double u=(i+.12+.76*rnd(key))*step,v=(j+.12+.76*rnd(key+1))*step;
                        if(std::max(std::abs(u),std::abs(v))>=Terra::R)continue;
                        if(tree&&f==0&&std::hypot(u,v)<17.)continue;
                        auto n=Terra::sphere(f,u,v);
                        if(Distance2(n-frame.up)*Terra::R*Terra::R>reach*reach)continue;
                        place(tree?Garden::Parasol:Garden::Meadow,n,amount*(tree?.7f+rnd(key+2)*.65f:.78f+rnd(key+2)*.59f));
                    }
                }
            }
        }
    }
    void init(Stereo& g,VkDescriptorSetLayout set,const Atlas& atlas){
        g.shaders(set,atlas_vert,sizeof atlas_vert,dusk_frag,sizeof dusk_frag,false,4,atlas.pass);
        sky=g.pipeline;
        g.shaders(set,lagoon_vert,sizeof lagoon_vert,lagoon_frag,sizeof lagoon_frag,false,6);
        sheet=g.pipeline;
        g.shaders(set,red_vert,sizeof red_vert,lagoon_frag,sizeof lagoon_frag,false,1);
        bike=g.pipeline;
        g.shaders(set,planet_vert,sizeof planet_vert,lagoon_frag,sizeof lagoon_frag,false,1);
        land=g.pipeline;
        g.shaders(set,sprout_vert,sizeof sprout_vert,lagoon_frag,sizeof lagoon_frag,false,1);
        plant=g.pipeline;
    }
    // Same MG2 catalogue, error selection and indexed cuts as the colony.
    // Four rigid groups for the ATC, two plants, six nested bands on the sphere.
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
        Nacre::Garden::build(models);
        Strates::Crystal::add(models);
        return MG2::BuildCatalog(models);
    }
    void load(Stereo& g,const MG2::Catalog& c,const Atlas& atlas){
        if(!sky)throw std::runtime_error("Nacre atlas");
        MG2::Residency r;
        r.Init(c.groups,c.clusters,c.vertices.size(),c.indices.size());
        cuts=MG2::BuildCuts(c,r);
        Pack p(c,cuts);
        ranges=std::move(p.ranges);bins.resize(ranges.size());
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
        g.begin();bake(g,atlas);
        Stereo::ok(vkEndCommandBuffer(g.cmd),"bake dusk");g.submit();
    }
    void bake(Stereo& g,const Atlas& atlas){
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
    }
    void update(const Game& g,void* dst,const Eyes& eyes){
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
        auto a=r.chart();
        auto vec=[](Terra::D d){return V{float(d.x),float(d.y),float(d.z)};};
        row[13]={vec(a.east),-500};row[14]={vec(a.south),-500};
        row[15]={{float(a.xx),float(a.xz),float(a.zx)},float(a.zz)};
        row[16]={{r.gain(Ride::Shell),r.gain(Ride::Grass),r.gain(Ride::Canopy)},r.gain(Ride::Breeze)};
        auto pole=Terra::pole[a.f];
        double denom=Terra::R*Terra::dot(a.up,pole);
        row[19]={{float(Terra::dot(a.east,pole)/denom),float(Terra::dot(a.south,pole)/denom),float(r.altitude)},0};
        populate(r,eyes,std::max(eyes.eye[0].focal,eyes.eye[1].focal));
        auto out=static_cast<uint8_t*>(dst)+sizeof(Console)+Surface::storage;
        size_t used=0;
        for(auto& b:bins)if(!b.empty()){
            size_t bytes=b.size()*sizeof(Pose);
            if(used+bytes>poseBytes)throw std::runtime_error("Terra instance storage");
            std::memcpy(out+used,b.data(),bytes);used+=bytes;
        }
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
        for(unsigned i=0;i<4&&g.ride.altitude<245;++i){
            auto& m=cuts.models[i];
            float nearest=std::max(.015f,(g.camera-up*g.ride.elevation).len()-1.65f);
            auto& d=ranges[selectCut(cuts,m,1,focal,g.ride.value[Ride::Error]*.1f,nearest)];
            vkCmdDrawIndexed(cmd,d.indexCount,1,d.firstIndex,0,i);
        }
        vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,land);
        float height=std::max(0.f,g.camera.y);
        float horizon=1024.f*(std::acos(1024.f/(1024.f+height))+std::acos(1024.f/1124.f));
        for(int i=Garden::Globe;i<Garden::Total;i++){
            int k=Garden::rings[i-Garden::Globe];
            float reach=Garden::arcAt(k,float(k));
            if(reach>horizon)break;
            float nearest=std::max(.01f,std::max(float(g.ride.altitude)-86.f,reach-distance));
            auto& d=ranges[selectCut(cuts,cuts.models[i],1,focal,g.ride.value[Ride::Error]*.1f,nearest)];
            vkCmdDrawIndexed(cmd,d.indexCount,1,d.firstIndex,0,0);
        }
        vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,plant);
        unsigned first=0;
        for(size_t i=0;i<bins.size();i++)if(!bins[i].empty()){
            auto& d=ranges[i];
            vkCmdDrawIndexed(cmd,d.indexCount,uint32_t(bins[i].size()),d.firstIndex,0,first);
            first+=unsigned(bins[i].size());
        }
        vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,sheet);
        vkCmdDraw(cmd,3,1,0,0);
        if(g.ride.menu){
            vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,overlay);
            vkCmdDraw(cmd,4,1,0,0);
        }
    }
};
}
