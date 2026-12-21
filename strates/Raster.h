#pragma once
#include "../nacre/Lagoon.h"
#include "crystal_vert.inc"
#include "crystal_frag.inc"

namespace OASIS::Raster {
struct Quarry {
    using Portal=Strates::Portal;
    using Crystal=Strates::Crystal;
    struct alignas(16) Slab{V origin;uint32_t code;};
    VkPipeline pipeline{};
    std::vector<std::vector<Slab>> bins;
    Strates::Load load{};
    int divide=1;
    void init(Stereo& g,VkDescriptorSetLayout set){
        g.shaders(set,crystal_vert,sizeof crystal_vert,crystal_frag,sizeof crystal_frag,false,1);
        pipeline=g.pipeline;
    }
    void select(const Game& game,const Eyes& eyes,const Lagoon& catalogue,bool fallback=false){
        auto& p=game.portal;
        load={};divide=p.trial()&&!fallback?p.bench.divide():1;
        bins.resize(catalogue.ranges.size());
        for(auto& b:bins)b.clear();
        float focal=std::max(eyes.eye[0].focal,eyes.eye[1].focal);
        float px=game.setting(Geometry)*.1f;
        for(auto& [index,chunk]:p.world().surface){
            V center=Strates::meters(Strates::Matter::corner(index))+V{.512f,.512f,.512f};
            if(!eyes.sees(center,.89f))continue;
            for(auto& face:chunk){
                int dir=face.dir;
                V pos=Strates::meters(face.at);
                float size=face.size*.001f;
                V axis=dir/2==0?V{1,0,0}:dir/2==1?up:V{0,0,1};
                if(!(dir&1))axis=axis*(-1);
                V mid=pos+(V{1,1,1}+axis)*(.5f*size);
                if(dot(eyes.eye[0].origin-mid,axis)<0&&dot(eyes.eye[1].origin-mid,axis)<0)continue;
                if(!eyes.sees(mid,.708f*size))continue;
                float nearest=std::max(.015f,std::min((mid-eyes.eye[0].origin).len(),(mid-eyes.eye[1].origin).len())-.708f*size);
                float scale=size/divide;
                bool flat=Crystal::depth*scale*focal<nearest*px;
                const auto& model=catalogue.cuts.models.at(Crystal::model+unsigned(flat));
                auto k=selectCut(catalogue.cuts,model,scale,focal,px,nearest);
                uint64_t instances=divide*divide;
                load.triangles+=instances*(catalogue.ranges[k].indexCount/3);
                load.faces+=instances;
                if(p.trial()&&!fallback&&load.triangles>3600000){
                    // No runaway dispatch above the measured saturation of the grid.
                    select(game,eyes,catalogue,true);load.guard=true;return;
                }
                bins[k].push_back({pos,uint32_t((face.size<<6)|(dir<<3)|face.material)});
            }
        }
        for(auto& b:bins)load.draws+=!b.empty();
    }
    void prepare(Stereo& g,Stereo::Buffer& buffer,VkDescriptorSet set,const Game& game,
                 const Eyes& eyes,const Lagoon& catalogue){
        auto& p=game.portal;
        select(game,eyes,catalogue);
        size_t bytes=sizeof(Console);
        for(auto& b:bins)bytes+=b.size()*sizeof(Slab);
        if(bytes>buffer.size){
            // Only on growth, after the single in-flight frame's fence.
            buffer=g.buffer(std::bit_ceil(bytes),VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,true);
            VkDescriptorBufferInfo data{buffer.handle,0,buffer.size};
            VkWriteDescriptorSet write{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
            write.dstSet=set;write.descriptorCount=1;write.descriptorType=VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
            write.pBufferInfo=&data;vkUpdateDescriptorSets(g.device,1,&write,0,nullptr);
        }
        Console::Row r[20]{};
        r[0]={game.rig.turn({1,0,0}),1};
        r[1]={up,0};r[2]={game.rig.turn({0,0,-1}),0};r[3]={game.camera,0};
        r[4]={{float(divide),p.trial()?float(p.bench.lighting()):1.f,p.trial()?0.f:float(p.clock)},0};
        if(p.mode==Portal::Free&&p.hit.valid){
            float size=p.target.size*.001f;
            r[5]={Strates::meters(p.target.at)+V{.5f,.5f,.5f}*size,size};
            r[6]={p.hit.point,p.target.material?1.f:0.f};
        }
        r[7]={{0,0,Portal::distance},Portal::density};
        r[13].f=r[14].f=-500;r[17].f=1;r[18]={{1080,252,0},0};
        auto dst=static_cast<unsigned char*>(buffer.map);
        std::memcpy(dst,r,sizeof r);
        if(panel(p))std::memcpy(dst+sizeof r,game.console.pixels.data(),sizeof(game.console.pixels));
        dst+=sizeof(Console);
        for(auto& b:bins)if(!b.empty()){
            size_t n=b.size()*sizeof(Slab);std::memcpy(dst,b.data(),n);dst+=n;
        }
    }
    static bool panel(const Portal& p){return p.mode==Portal::Home||(p.mode==Portal::Free&&p.toast>0);}
    void draw(VkCommandBuffer cmd,const Portal& p,const Lagoon& l,VkPipeline overlay)const{
        VkDeviceSize off=0;
        vkCmdBindVertexBuffers(cmd,0,1,&l.vertices.handle,&off);
        vkCmdBindIndexBuffer(cmd,l.indices.handle,0,VK_INDEX_TYPE_UINT32);
        vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,pipeline);
        unsigned start=0;
        for(size_t k=0;k<bins.size();k++)if(!bins[k].empty()){
            auto& d=l.ranges[k];unsigned count=unsigned(bins[k].size())*divide*divide;
            vkCmdDrawIndexed(cmd,d.indexCount,count,d.firstIndex,0,start);
            start+=count;
        }
        if(panel(p)){
            vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,overlay);
            vkCmdDraw(cmd,4,1,0,0);
        }
    }
};
}
