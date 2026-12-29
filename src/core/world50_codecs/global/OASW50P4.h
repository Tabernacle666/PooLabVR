#pragma once
#include "OASW50R4.h"

// The storage layer alone changes. Use the exact Courbes324 basis, order
// and precision, including for pages crossing up to four R4 packets.
namespace OASIS::OASW50P4 {
using OASW50R4::Region;
using OASW50R4::At;
using OASW50R4::N;
using OASW50R4::E;
inline void Require(bool ok){if(!ok)throw std::runtime_error("Invalid Prisme archive");}
inline const uint8_t* Packet(std::span<const uint8_t> bytes,unsigned cells,unsigned id,
                             std::array<uint8_t,324>& dst){
    Require(id<cells&&bytes.size()<=size_t(324)*cells);
    const auto data=bytes.data();
    if(bytes.size()==size_t(324)*cells)return data+size_t(324)*id;
    unsigned n=0;
    if(bytes.size()==4)std::memcpy(dst.data(),data,4);
    else{
        const size_t tree=size_t(cells)*4+2;
        Require(tree<=bytes.size());
        unsigned root=At<uint16_t>(data+tree-2);
        unsigned ref=At<uint32_t>(data+size_t(id)*4);
        size_t at=ref&0xffffff;
        n=ref>>24;
        Require(root<=510&&n<=80&&at>=tree+(root<256?0:4*(root-255))&&at+4+3*n<=bytes.size());
        std::memcpy(dst.data(),data+at,4);
        at+=4;
        size_t bit=(at+3*n)*8;
        for(unsigned i=1;i<=n;++i){
            std::memcpy(dst.data()+4*i,data+at,3);
            at+=3;
            unsigned v=root;
            while(v>=256){
                Require(bit/8<bytes.size());
                const unsigned side=(data[bit/8]>>(bit%8))&1;
                ++bit;
                const unsigned child=At<uint16_t>(data+tree+4*(v-256)+2*side);
                Require(child<v);
                v=child;
            }
            dst[4*i+3]=uint8_t(v);
        }
    }
    for(unsigned j=n+1;j<=80;++j)std::memcpy(dst.data()+4*j,&E,4);
    return dst.data();
}
inline void Decode(const WorldBlockContext& c,const uint8_t*,unsigned,unsigned,
                   unsigned w,unsigned h,WorldPixels& pixels){
    Require(c.globalPlacements&&w&&h&&w<=WorldBlock&&h<=WorldBlock&&
            c.latitude>=-90&&c.latitude<90&&c.longitude>=-180&&c.longitude<180);
    const auto key=unsigned((c.latitude+90)*360+c.longitude+180);
    auto& dict=c.dictionary;
    auto pos=c.singleDegree?uint64_t(0):At<uint64_t>(dict.Slice(key*8,8).data());
    Require(c.singleDegree||pos>=180*360*8);
    auto record=dict.Slice(pos,24).data();
    const unsigned bytes=At<uint32_t>(record+12),labels=At<uint32_t>(record+16);
    const unsigned cols=(c.tileWidth+N-1)/N;
    Require(At<int16_t>(record)==c.latitude&&At<int16_t>(record+2)==c.longitude&&
            cols&&c.tileHeight);
    const auto words=dict.Slice(pos+24,bytes);
    const unsigned cells=cols*((c.tileHeight+N-1)/N);
    const auto cover=dict.Slice(pos+24+bytes,labels);
    const unsigned nx=(c.tileWidth+127)/128,ny=(c.tileHeight+127)/128;
    Require(c.blockX<nx&&c.blockY<ny&&cover.size()>=12*nx*ny);
    auto entry=cover.data()+12*(nx*c.blockY+c.blockX);
    const size_t off=size_t(12)*nx*ny+At<uint32_t>(entry);
    const unsigned flag=At<uint16_t>(entry+4),n=At<uint16_t>(entry+6);
    Require(n&&off+n+1<=cover.size()&&(flag==1||flag==5));
    const auto page=cover.data()+off;
    Require(!page[0]&&World50CRC(page,n+1)==At<uint32_t>(entry+8));
    if(flag==5){Require(n==1);std::fill_n(pixels.cover,w*h,page[1]);}
    else DecodeWorldGPU(page,1,n,w,h,pixels,1);
    std::array<double,WorldBlock*WorldBlock> z;
    const unsigned x=c.blockX*WorldBlock,y=c.blockY*WorldBlock;
    for(unsigned by=y/N;by<=(y+h-1)/N;by++)for(unsigned bx=x/N;bx<=(x+w-1)/N;bx++){
        const unsigned left=std::max(x,bx*N),top=std::max(y,by*N);
        const unsigned right=std::min(x+w,bx*N+N),bottom=std::min(y+h,by*N+N);
        std::array<uint8_t,324> scratch;
        const auto stream=Packet(words,cells,by*cols+bx,scratch);
        for(unsigned j=top;j<bottom;j++)
            std::fill_n(z.data()+(j-y)*w+(left-x),right-left,double(At<float>(stream)));
        const Region region{left-bx*N,top-by*N,right-bx*N,bottom-by*N,w,z.data()+(top-y)*w+(left-x)};
        for(unsigned j=1;j<=80;j++)region.Add(At<uint32_t>(stream+j*4));
    }
    if(c.precise)*c.precise=std::make_unique<float[]>(w*h);
    for(unsigned i=0;i<w*h;i++){
        Require(std::isfinite(z[i]));
        if(c.precise)(*c.precise)[i]=float(z[i]);
        pixels.height[i]=int16_t(std::clamp(std::round(z[i]),-32768.,32767.));
    }
}
}
