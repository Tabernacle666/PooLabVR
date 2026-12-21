// g++ -std=c++20 -O2 -Isrc/app tools/test_cb.cpp -o cb
// Optional argument: output a 48 kHz signed stereo PCM preview.
#include "CbRadioDsp.h"
#include <cassert>
#include <fstream>
#include <iostream>
using namespace OASIS::VehicleLab;
int main(int argc,char** argv){
    std::ofstream file;
    if(argc>1)file.open(argv[1],std::ios::binary);
    CbRadioDsp cb(893);
    std::array<float,480> quiet{};
    std::array<std::int16_t,960> stereo{};
    double left=0.,right=0.;
    for(int block=0;block<1330;++block){
        float t=block*.01f;
        const float reach=std::max(0.f,1.f-t*.62f);
        const float travel=std::max(0.f,t-.65f);
        CbTarget cmd{.158f+.43f*reach,-.021f-.46f*reach,.016f+.38f*reach,
            5.3f*std::abs(std::sin(9.f*travel))*std::exp(-1.13f*travel),
            block<310?CbTarget::Keyed:block<1300?CbTarget::Listen:CbTarget::Off};
        auto decoded=CbTarget::Unpack(cmd.Pack());
        assert(decoded.mode==cmd.mode&&std::abs(decoded.x-cmd.x)<.001f);
        cb.Mix(decoded,quiet,stereo);
        for(unsigned i=0;i<stereo.size();i+=2){
            if(block>170&&block<1300){
                left+=double(stereo[i])*stereo[i];
                right+=double(stereo[i+1])*stereo[i+1];
            }
            if(block>1300)assert(!stereo[i]&&!stereo[i+1]);
        }
        if(file)file.write(reinterpret_cast<const char*>(stereo.data()),sizeof(stereo));
    }
    assert(left>0.&&right>left*100.);
    std::cout<<"Right vs left "<<10.*log10(right/left)<<" dB\n";
    // Mirror the head-relative source. Both delay and filtering must swap.
    CbRadioDsp a(42),b(42);
    std::array<std::int16_t,960> other{};
    for(int i=0;i<50;++i){
        a.Mix({.17f,0.f,0.f,0.f,CbTarget::Keyed},quiet,stereo);
        b.Mix({-.17f,0.f,0.f,0.f,CbTarget::Keyed},quiet,other);
        for(unsigned j=0;j<stereo.size();++j)assert(stereo[j]==other[j^1]);
    }
}
