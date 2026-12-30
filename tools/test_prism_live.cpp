#define OASIS_WORLD50_TEST
#include "PlanetSurface.h"
#include <cassert>
#include <iostream>
namespace OASIS {
void DecodeWorldGPU(const uint8_t*,unsigned,unsigned,unsigned,unsigned,WorldPixels&,unsigned){std::abort();}
namespace Strates {
void Restore(Grid,unsigned,const uint8_t*,unsigned,const uint8_t*,unsigned,
             const uint8_t*,unsigned,unsigned,WorldPixels&,float*){std::abort();}
}
}
int main(int argc,char** argv){
    using namespace OASIS;
    assert(argc==2);
    std::filesystem::path root=argv[1];
    EarthWorld50 empty;
    LeanWorld live(root);
    auto pos=EarthGeo::Direction(.5,.5)*Planet::Radius;
    live.Focus(pos);
    auto poll=[&]{
        for(int i=0;i<500&&!Lean::state.SwitchPending();++i)
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        assert(Lean::state.SwitchPending());
    };
    poll();
    assert(live.Commit(pos,1000.,{},100.,50.));
    const auto& map=live.Current(empty);
    const auto sample=[&](double lon){
        return live.At(EarthGeo::Coord{.5,lon},[&](uint64_t epoch){
            const auto s=map.At(.5,lon,.01,epoch);
            return EarthSample{s.label,s.height};
        });
    };
    assert(sample(.5).height==10.f&&sample(.7).height==10.f);
    auto old=map.Get(0,0);
    assert(old&&old->Label(0)==1);
    std::ifstream extra(root/"second",std::ios::binary);
    for(float z:{14.f,17.f,22.f,24.f,28.f,32.f}){
        char notice[8];
        extra.read(notice,sizeof notice);assert(extra);
        std::ofstream index(root/"index",std::ios::binary|std::ios::app);
        index.write(notice,sizeof notice);index.close();
        poll();
        assert(live.Commit(pos,1000.,{pos},100.,50.));
        assert(map.Get(0,0)->Z(0,0)==z&&old->Z(0,0)==10.f);
        assert(sample(.5).height==10.f&&sample(.7).height==z);
        auto ring=sample(.5+125./Planet::Radius/EarthGeo::Rad);
        assert(ring.height>10.f&&ring.height<z);
        if(z==14.f)assert(ring.height>11.9f&&ring.height<12.1f);
    }
    assert(!Lean::state.errors);
    assert(std::filesystem::exists(root/"focus"));
    std::ofstream bad(root/"index",std::ios::binary|std::ios::app);
    uint16_t id=1,level=3;uint32_t crc=0;
    bad.write((char*)&id,2).write((char*)&level,2).write((char*)&crc,4);bad.close();
    for(int i=0;i<500&&!Lean::state.errors;++i)std::this_thread::sleep_for(std::chrono::milliseconds(10));
    assert(Lean::state.errors&&!Lean::state.SwitchPending()&&sample(.7).height==32.f);
    std::cout<<"P4 preview, cache generations, protected contact, transition and damaged record OK\n";
}
