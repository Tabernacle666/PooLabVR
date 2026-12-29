// g++ -std=c++20 -O3 -Isrc/core tools/test_world50_spatial.cpp -o test
// Reproduce the Win32 header macro even on a non-Windows test host.
#ifndef near
#define near
#define OASIS_TEST_WIN_NEAR
#endif
#include "World50SpatialPack.cpp"
#ifdef OASIS_TEST_WIN_NEAR
#undef OASIS_TEST_WIN_NEAR
#undef near
#endif
#include "EarthMaterialCut.h"
#include <iostream>
#include <fstream>
#include <random>
using namespace OASIS;
static void roundtrip(WorldPixels& raw,int w,int h){
    using Spatial::Check;
    int n=w*h;std::vector<int16_t> coeff(n);unsigned all=0;
    for(int i=0;i<n;++i){
        int x=i%w,y=i/w,k=z3::level(x,y,w,h),p=z3::rankAt(x,y,w,h,k);
        coeff[p]=z3::residual(raw.height,i,w,h,k);all|=z3::zig(coeff[p]);
    }
    unsigned bits=0;while(all){bits++;all>>=1;}
    for(unsigned mode=0;mode<4;mode++){
        std::vector<uint8_t> src(mode<2?1+(bits*n+7)/8:2*n),out(65535);
        if(mode<2){
            src[0]=uint8_t(bits);
            for(unsigned i=1;i<src.size();++i)src[i]=z3::bitByte(coeff.data(),(i-1)*8,n,bits);
        }else if(mode==2)std::memcpy(src.data(),coeff.data(),2*n);
        else for(int i=0;i<n;++i){
            auto v=z3::zig(coeff[i]);src[i]=uint8_t(v);src[n+i]=uint8_t(v>>8);
        }
        int bytes=SpatialPack(src.data(),unsigned(src.size()),raw.cover,n,(bits<<3)|mode,w,h,out.data(),unsigned(out.size()));
        Check(bytes>0);WorldPixels back{};
        Spatial::Decode(out.data(),bytes,w,h,back);
        Check(!std::memcmp(raw.height,back.height,2*n)&&!std::memcmp(raw.cover,back.cover,n));
        bool rejected=false;
        try{Spatial::Decode(out.data(),bytes-1,w,h,back);}catch(...){rejected=true;}
        Check(rejected);
    }
}
int main(int argc,char**argv){
    WorldPixels raw{};
    std::mt19937 rng(123456);
    for(int w:{1,2,7,8,9,127,128})for(int h:{1,5,8,17,125,128}){
        for(int i=0;i<w*h;i++){raw.height[i]=int16_t(rng());raw.cover[i]=rng()%12;}
        roundtrip(raw,w,h);
        for(int i=0;i<w*h;i++)raw.height[i]=(i%w+i/w)%2?-32768:32767;
        roundtrip(raw,w,h);
    }
    std::cout<<"42 edge sizes x 2 fields x 4 modes OK\n";
    if(argc==2){
        std::ifstream f(argv[1],std::ios::binary);unsigned blocks=0;uint64_t bytes=0,points=0;
        uint32_t wh[2];
        while(f.read((char*)wh,8)){
            auto n=wh[0]*wh[1];std::vector<short> z(n);std::vector<uint8_t> c(n),m(n);
            f.read((char*)z.data(),2*n);f.read((char*)c.data(),n);f.read((char*)m.data(),n);Spatial::Check(bool(f));
            for(unsigned y=0;y<wh[1];y+=128)for(unsigned x=0;x<wh[0];x+=128){
                auto w=std::min(128u,wh[0]-x),h=std::min(128u,wh[1]-y);
                for(unsigned j=0;j<h;j++){
                    std::copy_n(z.data()+wh[0]*(j+y)+x,w,raw.height+j*w);
                    std::copy_n(c.data()+wh[0]*(j+y)+x,w,raw.cover+j*w);
                }
                auto result=Spatial::Encode(w,h,raw);
                points+=w*h;bytes+=result.size();++blocks;
            }
        }
        std::cout<<blocks<<" blocks "<<points<<" samples "<<bytes<<" spatial bytes\n";
    }
}
