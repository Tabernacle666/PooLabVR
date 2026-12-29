// Exercise the actual Lean cycle, code registry, cache and both height readers.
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
void Restore(Grid,unsigned,const uint8_t*,unsigned,const uint8_t*,unsigned,
             const uint8_t*,unsigned,unsigned,WorldPixels&,float*){std::abort();}
}
}
int main(int argc,char** argv){
    using namespace OASIS;
    assert(argc==2);
    EarthWorld50 empty;
    LeanWorld maps(argv[1]);
    auto& state=Lean::state;
    const auto start=std::chrono::steady_clock::now();
    while(state.catalog.load()->size()<4&&std::chrono::steady_clock::now()-start<std::chrono::seconds(10))
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    auto list=state.catalog.load();
    assert(list->size()==4);
    state.Cycle(1);assert(state.wanted==1&&state.Activate(1));
    auto& ref=maps.Current(empty);
    const EarthWorld50 *r4=nullptr,*p4=nullptr;
    for(int i:{2,3}){
        state.Cycle(1);assert(state.wanted==i&&state.Activate(i));
        if((*list)[i]->name=="COURBES324")r4=&maps.Current(empty);
        if((*list)[i]->name.starts_with("PRISME "))p4=&maps.Current(empty);
    }
    assert(r4&&p4&&r4!=p4);
    size_t samples=0;
    for(auto [lat,lon]:{std::pair{89,179},std::pair{-89,-180},std::pair{0,0}}){
        auto a=ref.Get(lat,lon),b=r4->Get(lat,lon),c=p4->Get(lat,lon);
        assert(a&&b&&c&&a->w==c->w&&a->h==c->h);
        for(unsigned y=0;y<c->h;++y)for(unsigned x=0;x<c->w;++x){
            auto cell=size_t(y)*c->w+x;
            auto z=b->Z(x,y),p=c->Z(x,y);
            assert(!std::memcmp(&z,&p,sizeof(z)));
            assert(c->Label(cell)==a->Label(cell)&&c->Label(cell)==b->Label(cell));
            ++samples;
        }
    }
    state.Cycle(-1);state.Cycle(-1);assert(state.wanted==1&&state.Activate(1)&& &maps.Current(empty)==&ref);
    assert(!state.errors);
    std::cout<<samples<<" samples, R4/P4 bit-identical heights, World50 labels and cycle OK\n";
}
