#pragma once
#include "HairClips.h"
#include <bit>
#include <string>

namespace OASIS::Hair02 {
// Two factors of sqrt(2) on either side of the reference simulation.
struct GuideBank {
    static constexpr unsigned reference=878, middle=2;
    static constexpr unsigned sizes[]={439,621,reference,1242,1756};
    static constexpr unsigned levels=std::size(sizes),capacity=sizes[levels-1];
    using Entry=std::array<uint32_t,4>;
    struct Set {
        std::vector<Root> guides;
        std::vector<Entry> headers;
        std::vector<uint16_t> owner;
        // Keep one shared copy of each follicle. Only the permutation
        // of its index changes with the physical sampling.
        void order(){
            unsigned n=unsigned(guides.size());
            unsigned first=unsigned(headers.size());
            headers.resize(first+(owner.size()+3)/4);
            std::vector<unsigned> cursor(n);
            for(unsigned k=0;k<Scalp::levels;k++){
                unsigned base=Scalp::rootStart(k),count=Scalp::drawCount(k);
                auto* ranges=headers.data()+(2+k)*n;
                for(unsigned i=base;i<base+count;i++)++ranges[owner[i]][0];
                unsigned offset=0;
                for(unsigned g=0;g<n;g++){
                    cursor[g]=ranges[g][1]=base+offset;
                    ranges[g][2]=offset;
                    ranges[g][3]=first;
                    offset+=ranges[g][0];
                }
                for(unsigned i=base;i<base+count;i++){
                    unsigned slot=cursor[owner[i]]++;
                    headers[first+slot/4][slot%4]=i;
                }
            }
        }
    };
    std::array<Set,levels> sets;
    static constexpr uint32_t version=0x32474748; // HGG2
    static std::filesystem::path file(std::filesystem::path path,unsigned k){
        path.replace_extension(".guides"+std::to_string(k+1));
        return path;
    }
    void load(std::filesystem::path path,uint32_t first,HairClips& clips){
        auto read=[](std::ifstream& f,auto* p,size_t count){
            if(!f.read(reinterpret_cast<char*>(p),std::streamsize(count*sizeof(*p))))
                throw std::runtime_error("Missing or truncated Lara17 guide data");
        };
        for(unsigned k=0;k<levels;++k){
            auto& s=sets[k];
            std::ifstream f(file(path,k),std::ios::binary);
            Entry h;
            read(f,&h,1);
            if(h[0]!=version||h[1]!=sizes[k]||h[2]!=Scalp::rootStart(Scalp::levels)||
               h[3]<(2+Scalp::levels+levels)*h[1]||h[3]>(2+Scalp::levels+levels+h[1])*h[1])
                throw std::runtime_error("Incompatible Hair02 guides");
            s.guides.resize(h[1]);s.owner.resize(h[2]);s.headers.resize(h[3]);
            read(f,s.guides.data(),h[1]);read(f,s.headers.data(),h[3]);read(f,s.owner.data(),h[2]);
            for(auto& r:s.guides)for(auto& v:r.v)v+=first;
            if(*std::max_element(s.owner.begin(),s.owner.end())>=h[1])
                throw std::runtime_error("Invalid Hair02 guide assignment");
        }
        path.replace_extension(".clips");
        std::ifstream f(path,std::ios::binary);
        Entry h;
        read(f,&h,1);
        using C=HairClips;
        if(h[0]!=version||h[1]!=capacity||h[2]!=HairStyle::FitCount||
           std::filesystem::file_size(path)/sizeof(uint32_t)<h[3])
            throw std::runtime_error("Incompatible Hair02 clips");
        for(auto& r:clips.ranges){
            Entry range;read(f,&range,1);
            r.first=range[0];r.count=range[1];r.held=range[2];
            if(r.first>h[3]||r.count>h[3]-r.first)throw std::runtime_error("Invalid clip range");
        }
        uint32_t unique;read(f,&unique,1);
        if(unique>h[3])throw std::runtime_error("Invalid clip vertices");
        std::vector<C::Vertex> vertices(unique);
        std::vector<uint32_t> index(h[3]);
        read(f,vertices.data(),unique);read(f,index.data(),h[3]);
        clips.mesh.reserve(h[3]);
        for(auto i:index)clips.mesh.push_back(vertices.at(i));
        clips.paths.resize(C::pathStart(HairStyle::FitCount,capacity));
        for(size_t j=0;j<clips.paths.size();j+=C::samples){
            uint8_t count;
            read(f,&count,1);
            if(!count)continue;
            if(count>C::samples)throw std::runtime_error("Invalid clip path");
            read(f,&clips.paths[j],count);
            clips.paths[j+C::samples-1]=clips.paths[j+count-1];
        }
    }
};
}
