// Run test_courbes324.py with a temporary folder, then give this program the same folder.
#define OASIS_WORLD50_TEST
#include "EarthWorld50.h"
#include <cassert>
#include <iostream>

namespace OASIS {
void DecodeWorldGPU(const uint8_t*,unsigned,unsigned,unsigned,unsigned,WorldPixels&,unsigned){
    throw std::runtime_error("uniform test labels should decode directly");
}
}
int main(int argc,char**argv){
    using namespace OASIS;
    assert(argc==2);
    const std::filesystem::path dir(argv[1]);
    EarthWorld50 ref,atlas;
    Lean::Entry entry("Courbes324",0,&atlas);
    double peak=0;uint64_t fingerprint=0;
    ref.Load(dir,fingerprint,peak);
    atlas.LoadLean(dir/"Courbes324.gpu",entry,peak,&ref);
    for(auto [lat,lon]:{std::pair{80,12},std::pair{-89,-54}}){
        auto tile=atlas.Get(lat,lon);
        assert(tile);
        for(unsigned y=0;y<tile->h;y++)for(unsigned x=0;x<tile->w;x++){
            assert(tile->Z(x,y)==12.25f);
            assert(tile->Label(size_t(y)*tile->w+x)==1+(x/128*128)%3);
        }
    }
    assert(!entry.failed);
    std::cout<<"Courbes324: native pages, fractional elevation and soil OK\n";
}
