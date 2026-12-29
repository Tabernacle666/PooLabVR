#pragma once
#include "World50Dictionary.h"
#include "World50Strates.h"

namespace OASIS::OASW50T1 {
inline void Require(bool ok){if(!ok)throw std::runtime_error("Invalid Strates T1 archive");}
template<class T> inline T Read(const uint8_t* p){T v;std::memcpy(&v,p,sizeof v);return v;}
inline void Decode(const WorldBlockContext& c,const uint8_t*,unsigned,unsigned,
                   unsigned w,unsigned h,WorldPixels& pixels){
    Require(c.globalPlacements&&c.precise&&c.latitude>=-90&&c.latitude<90&&
            c.longitude>=-180&&c.longitude<180&&c.tileWidth&&c.tileHeight&&
            c.tileWidth<=c.tileHeight&&c.tileHeight<=65535);
    const Strates::Grid g{c.tileWidth,c.tileHeight};
    const unsigned cols=g.Ceil(g.w,WorldBlock),page=c.blockY*cols+c.blockX;
    Require(c.blockX<cols&&c.blockY<g.Ceil(g.h,WorldBlock)&&
            w==std::min(WorldBlock,g.w-c.blockX*WorldBlock)&&h==std::min(WorldBlock,g.h-c.blockY*WorldBlock));
    auto& dict=c.dictionary;
    auto slot=unsigned((c.latitude+90)*360+c.longitude+180);
    auto pos=Read<uint64_t>(dict.Slice(8*slot,8).data());
    Require(pos>=180*360*8);
    auto head=dict.Slice(pos,24).data();
    Require(Read<int16_t>(head)==c.latitude&&Read<int16_t>(head+2)==c.longitude);
    const unsigned n=Read<uint32_t>(head+12),length=Read<uint32_t>(head+16);
    Require(n==4||(n>=4*g.Header()&&n<=4*g.Capacity()));
    auto z=dict.Slice(pos+24,n).data();
    unsigned start=4,end=4,common=4;
    if(n>4){
        common=4*g.Shared();
        const auto index=z+common;
        start=Read<unsigned>(index+4*page);
        end=Read<unsigned>(index+4*(page+1));
        Require(Read<unsigned>(index)==4*g.Header()&&Read<unsigned>(index+4*g.Pages())==n&&
                start>=4*g.Header()&&start<=end&&end<=n&&end-start<=4*WorldBlock*WorldBlock);
    }
    auto labels=dict.Slice(pos+24+n,length);
    Require(length>=12*g.Pages());
    auto entry=labels.data()+12*page;
    const size_t off=12*g.Pages()+size_t(Read<uint32_t>(entry));
    const unsigned tag=Read<uint16_t>(entry+4),bytes=Read<uint16_t>(entry+6);
    Require((tag==1||(tag==5&&bytes==1))&&bytes&&off+bytes+1<=length);
    auto stream=labels.data()+off;
    Require(!stream[0]&&World50CRC(stream,bytes+1)==Read<uint32_t>(entry+8));
    auto precise=std::make_unique<float[]>(w*h);
    Strates::Restore(g,page,z,common,z+start,end-start,stream,bytes,tag,pixels,precise.get());
    *c.precise=std::move(precise);
}
}
