#define OASIS_WORLD50_TEST
#include "LeanWorld.h"
#include <cassert>
#include <iostream>
#include <limits>
#include <string_view>

namespace OASIS {
// Only valid for the flat Z3 test fixture from test_world50_spatial.py.
void DecodeWorldGPU(const uint8_t* data,unsigned a,unsigned b,unsigned w,unsigned h,WorldPixels& dst,unsigned tag){
    assert(b==1&&(tag&4));
    std::fill_n(dst.height,w*h,0);std::fill_n(dst.cover,w*h,data[a]);
}
}
int main(int argc,char** argv){
    using namespace OASIS;
    assert(argc==2);
    const std::filesystem::path root(argv[1]);
    const auto start=std::chrono::steady_clock::now();
    EarthWorld50 empty;
    LeanWorld maps(root);
    auto& s=Lean::state;
    while(s.catalog.load()->size()<4&&std::chrono::steady_clock::now()-start<std::chrono::seconds(10))
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    auto list=s.catalog.load();
    assert(list->size()==4&&s.Activate(1));
    const auto& original=maps.Current(empty);
    uint64_t checked=0;
    for(int idx:{2,3,2}){
        assert(s.Activate(idx));
        const auto& candidate=maps.Current(empty);
        for(auto [lat,lon]:{std::pair{80,12},std::pair{-81,-161}}){
            auto ref=original.Get(lat,lon),t=candidate.Get(lat,lon);
            assert(ref&&t);
            for(unsigned y=0;y<t->h;y++)for(unsigned x=0;x<t->w;x++){
                size_t cell=y*t->w+x;
                assert(t->Z(x,y)==ref->Z(x,y)&&t->Label(cell)==ref->Label(cell));
                ++checked;
            }
        }
    }
    assert(!s.errors);
    for(const auto& bad:std::filesystem::directory_iterator(root/"reject")){
        EarthWorld50 map;
        Lean::Entry entry("test",0,&map);
        double peak=0;
        bool rejected=false;
        try{map.LoadLean(bad.path(),entry,peak,&original);}
        catch(const std::runtime_error&){rejected=true;}
        assert(rejected);
    }
    const uint8_t sample[]={3,2,1};
    WorldDictionary d{std::span<const uint8_t>(sample)};
    assert(d.Slice(2,1)[0]==1);
    for(uint64_t n:{uint64_t(4),uint64_t(1)<<32,~uint64_t(0)}){
        bool failed=false;
        try{d.Slice(n,1);}catch(const std::runtime_error&){failed=true;}
        assert(failed);
    }
    std::cout<<"Global and indexed placements, "<<checked<<" sample comparisons, invalid archives rejected\n";
}
