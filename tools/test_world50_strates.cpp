// No CUDA dependency. Only flat fixtures and a known zero residual packet.
// Test the actual catalogue, decoder dispatch, sample cache and cycling.
#define OASIS_WORLD50_TEST
#include "LeanWorld.h"
#include <cassert>
#include <iostream>

namespace OASIS {
void DecodeWorldGPU(const uint8_t* data,unsigned a,unsigned b,unsigned w,unsigned h,WorldPixels& dst,unsigned tag){
    assert(b==1&&(tag&4));
    std::fill_n(dst.height,w*h,0);
    std::fill_n(dst.cover,w*h,data[a]);
}
namespace Strates {
void Restore(Grid g,unsigned id,const uint8_t* mesh,unsigned shared,const uint8_t* words,unsigned count,
             const uint8_t* cover,unsigned n,unsigned tag,WorldPixels& dst,float* precise){
    auto nx=g.Ceil(g.w,WorldBlock);
    auto w=std::min(WorldBlock,g.w-id%nx*WorldBlock),h=std::min(WorldBlock,g.h-id/nx*WorldBlock);
    assert(n==1&&tag==5&&cover[0]==0);
    assert(shared==4||shared==4*g.Shared());
    float value;std::memcpy(&value,mesh,4);
    if(shared==4)assert(count==0);
    else{assert(count==1&&words[0]==id%16);}
    std::fill_n(dst.height,w*h,int16_t(value));
    std::fill_n(precise,w*h,value);
    std::fill_n(dst.cover,w*h,cover[1]);
}
}
}
int main(int argc,char** argv){
    using namespace OASIS;
    assert(argc==2);
    EarthWorld50 empty;
    LeanWorld maps(argv[1]);
    auto& state=Lean::state;
    const auto start=std::chrono::steady_clock::now();
    while(state.catalog.load()->size()<3&&std::chrono::steady_clock::now()-start<std::chrono::seconds(10))
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    auto list=state.catalog.load();
    assert(list->size()==3&&(*list)[2]->name.starts_with("STRATES "));
    state.Cycle(1);assert(state.wanted==1&&state.Activate(1));
    auto& ref=maps.Current(empty);
    state.Cycle(1);assert(state.wanted==2&&state.Activate(2));
    auto& strates=maps.Current(empty);
    assert(&strates!=&ref);
    size_t samples=0;
    for(auto [lat,lon]:{std::pair{89,179},std::pair{-89,-180},std::pair{0,0}}){
        auto a=ref.Get(lat,lon),b=strates.Get(lat,lon);
        assert(a&&b&&a->w==b->w&&a->h==b->h);
        for(unsigned y=0;y<b->h;++y)for(unsigned x=0;x<b->w;++x){
            auto cell=size_t(y)*b->w+x;
            assert(b->Z(x,y)==(lat==0?12.5f:-7.f));
            assert(b->Label(cell)==a->Label(cell));
            ++samples;
        }
    }
    state.Cycle(-1);assert(state.wanted==1&&state.Activate(1)&& &maps.Current(empty)==&ref);
    assert(!state.errors);
    std::cout<<"World50 -> Strates -> World50, "<<samples<<" samples, heights, cover OK\n";
}
