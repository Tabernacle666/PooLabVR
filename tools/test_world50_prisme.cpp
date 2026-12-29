// Compare the archive codecs independently, with no planet selection in game.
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
    std::filesystem::path root=argv[1];
    double maximum{};
    EarthWorld50 ref,a4,b4;
    Lean::Entry source("Z3",0,&ref),courbes("R4",0,&a4),prisme("P4",0,&b4);
    ref.LoadLean(root/"world50.gpu",source,maximum,nullptr);
    a4.LoadLean(root/"variants/courbes324/d84c012519c44635ed4bfa9e04a128ce2fe1746d/Courbes324.gpu",courbes,maximum,&ref);
    b4.LoadLean(root/"variants/prisme/0123456789/Prisme.gpu",prisme,maximum,&ref);
    const EarthWorld50 *r4=&a4,*p4=&b4;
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
    assert(!Lean::state.errors);
    std::cout<<samples<<" samples, R4/P4 bit-identical heights, World50 labels OK\n";
}
