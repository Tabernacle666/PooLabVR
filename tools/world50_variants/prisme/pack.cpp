// One batched CUDA restore per Z3 degree. Keep World50's checked nvCOMP
// implementation and hand the native int16 samples to the R4 batcher.
#include "World50Gpu.h"
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <stdexcept>
#include <vector>
using namespace OASIS;
extern "C" __declspec(dllexport) int PrismeRestore(unsigned w,unsigned h,
    const uint8_t* src,size_t bytes,int16_t* dest,char* error,size_t capacity) noexcept{
    try{
        if(!w||w>h||h>65535||!src||!dest)throw std::runtime_error("Invalid Prisme grid");
        const unsigned nx=(w+WorldBlock-1)/WorldBlock,ny=(h+WorldBlock-1)/WorldBlock;
        size_t header=size_t(nx)*ny*12,at=header;
        if(header>bytes)throw std::runtime_error("Missing Z3 index");
        std::vector<WorldPixels> pixels(nx*ny);
        std::vector<WorldGpuBlock> pages;
        for(unsigned i=0;i<nx*ny;++i){
            const unsigned x=i%nx*WorldBlock,y=i/nx*WorldBlock;
            uint32_t off;uint16_t z,c;
            std::memcpy(&off,src+i*12,4);
            std::memcpy(&z,src+i*12+4,2);
            std::memcpy(&c,src+i*12+6,2);
            if(at!=header+off||z<2||!c||at+z+c>bytes||src[at]>=17*8)
                throw std::runtime_error("Invalid Z3 page");
            pages.push_back({src+at+1,unsigned(z-1),c,src[at],
                std::min(WorldBlock,w-x),std::min(WorldBlock,h-y),&pixels[i]});
            at+=z+c;
        }
        if(at!=bytes)throw std::runtime_error("Trailing Z3 bytes");
        DecodeWorldBackgroundGPU(pages.data(),pages.size());
        for(unsigned i=0;i<nx*ny;++i){
            const unsigned x=i%nx*WorldBlock,y=i/nx*WorldBlock;
            for(unsigned row=0;row<pages[i].h;++row)
                std::copy_n(pixels[i].height+row*pages[i].w,pages[i].w,dest+size_t(y+row)*w+x);
        }
        return 1;
    }catch(const std::exception& e){std::snprintf(error,capacity,"%s",e.what());return 0;}
}

// Validate the GPU output with the very same random-access decoder used by
// the game. No Python bit loop, and no reconstructed height approximations.
#include "world50_codecs/global/OASW50P4.h"
extern "C" __declspec(dllexport) int PrismeVerify(const uint8_t* src,size_t bytes,
    const uint8_t* reference,unsigned count) noexcept{
    if(!src||!reference||!count||count>256)return 0;
    try{
        std::array<uint8_t,324> scratch;
        for(unsigned i=0;i<count;++i){
            const auto p=OASW50P4::Packet({src,bytes},count,i,scratch);
            if(std::memcmp(p,reference+324*i,324))return 0;
        }
        return 1;
    }catch(...){return 0;}
}

// Expand once per pass with the same checked P4 decoder used in game.
extern "C" __declspec(dllexport) int PrismeExpand(const uint8_t* src,size_t bytes,
    uint8_t* dest,unsigned count) noexcept{
    if(!src||!dest||!count||count>256)return 0;
    try{
        std::array<uint8_t,324> scratch;
        for(unsigned i=0;i<count;++i){
            const auto packet=OASW50P4::Packet({src,bytes},count,i,scratch);
            std::memcpy(dest+i*324,packet,324);
        }
        return 1;
    }catch(...){return 0;}
}
