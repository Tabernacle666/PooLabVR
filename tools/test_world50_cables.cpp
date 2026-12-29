#include "LeanWorld.h"
#include "world50_variants/cables/bake.cpp"
#include <cassert>
#include <iostream>
#include <map>

int main(int argc,char** argv){
    using namespace OASIS;
    const int16_t ridge[]{0,3,4,3,0},valley[]{4,1,0,1,4},step[]{0,0,0,4,4},
                  reverse[]{4,4,0,0,0},edge[]{missing,3,4,3,0};
    assert(!Fit(ridge)&&!Fit(valley)&&Fit(step)==1&&Fit(reverse)==-1&&Fit(edge)==127);
    ReliefCables::Arc hill{},cut{};
    std::copy_n(ridge,5,hill.z);std::copy_n(step,5,cut.z);
    hill.pitch=cut.pitch=100;hill.shape=Fit(hill.z);cut.shape=Fit(cut.z);
    assert(hill.TransverseHeight(50)==3.75&&hill.TransverseHeight(-200)==0.);
    assert(cut.TransverseHeight(49)==0.&&cut.TransverseHeight(51)==4.);
    assert(!cut.TransverseHeight(201));
    cut.shape=127;assert(!cut.TransverseHeight(0));
    Globe globe(1);
    assert(globe.At(0,-1)==globe.At(180,0)&&globe.At(-1,179)==globe.At(359,179));
    if(argc!=2)return 1;
    auto& state=Lean::state;
    {
        LeanWorld maps(argv[1]);
        const auto until=std::chrono::steady_clock::now()+std::chrono::seconds(10);
        while(state.catalog.load()->size()<3&&std::chrono::steady_clock::now()<until)std::this_thread::yield();
        assert(!state.errors&&state.catalog.load()->size()==3);
        EarthWorld50 empty;
        state.Cycle(1);
        assert(state.Activate(state.wanted.load())&&!state.cables);
        auto& reference=maps.Current(empty);
        state.Cycle(1);
        assert(state.Activate(state.wanted.load())&&state.cables&& &maps.Current(empty)==&reference);
        const auto& c=*state.cables.load();
        assert(!c.segments.empty()&&!c.packets.empty());
        uint32_t count=0;
        for(auto& bin:c.packets){assert(bin.first==count);count+=bin.count;}
        assert(count==c.segments.size());
        std::map<std::pair<int,uint32_t>,RelativePoint> shared;
        auto check=[&](int sign,uint32_t id,RelativePoint p){
            auto [it,inserted]=shared.emplace(std::pair{sign,id},p);
            if(!inserted)assert(std::memcmp(&it->second,&p,sizeof(p))==0);
        };
        for(size_t i=0;i<count;++i){
            auto a=c.Profile(c.profileForSegment[i]);
            assert((a.polarity==1||a.polarity==-1)&&a.z[2]>0);
            const auto& line=c.segments[i];
            check(a.polarity,a.source,line.start);check(a.polarity,a.target,line.end);
            assert(a.polarity*line.signedPower>0);
            const WorldPoint p{line.start.x,line.start.y,line.start.z};
            assert(p.Length()>Planet::Radius&&p.Length()<Planet::Radius+2100);
        }
        state.Cycle(1);
        assert(state.Activate(state.wanted.load())&&!state.cables&&maps.Current(empty).Empty());
    }
    assert(!state.cables&&!state.current);
    std::cout<<"Lean C1 selection, geometry, profile, exit OK\n";
}
