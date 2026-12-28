// Standalone C++20 regression check. No D3D device or headset required.
#include "../src/forest/ForestPartitions.h"
#include "../src/core/Sweni.h"
#include <cassert>
#include <iostream>
#include <set>
using namespace OASIS;
using namespace OASIS::Forest;
using namespace OASIS::Forest::Grass;
int main(){
    const Layout layout{true};
    assert(layout.Tufts()*layout.Count()==TuftCount);
    std::set<uint32_t> addresses;
    for(int i=0;i<PageWidth;++i)for(int j=0;j<PageWidth;++j)
        for(unsigned k=0;k<layout.Count();++k){
            const auto id=GrassStart+layout.Ordinal(LocalCell(i,j),k);
            assert(id<PageSlots&&addresses.insert(id).second);
        }
    assert(Layout{false}.Ordinal(9,0)==9);
    unsigned fringe=0;
    for(unsigned i=0;i<layout.Tufts();++i){
        const auto a=Root(i,layout);
        const float d=std::max(std::abs(a.x),std::abs(a.z));
        assert(d<=layout.HalfExtent());
        fringe+=d>layout.Step()*.5f;
    }
    assert(fringe>0&&fringe<layout.Tufts());
    for(unsigned i=0;i<=1024;++i){
        const float t=i/1024.f;
        assert(std::abs(Blend(t)+Blend(1-t)-1)<1e-6f);
        const float h=BladeHeight(t);
        assert(std::abs(h/.925f-1.f)<=.150001f);
        const auto attr=MeadowAttribute(h,21,t);
        assert((attr&31u)==21u&&((attr>>5)&255u)==uint32_t(t*255.f+.5f));
        assert(std::abs(GrassHeight(attr)/h-1.f)<.0005f);
    }
    // A wheel crossing a fringe must hit exactly the projected root set.
    for(const auto shape:{layout,Layout{false}}){
        Roots index(shape);
        for(int j=-10;j<=10;++j){
            const float z=shape.HalfExtent()*j/10;
            Roots::Segment path({-5,z},{5,z},.15f,0);
            Crushed hits,expected;
            index.Sweep(std::span(&path,1),hits,[](auto,auto){});
            for(unsigned i=0;i<shape.Tufts();++i)expected.set(i,path.Contains(Root(i,shape)));
            assert(hits==expected);
        }
    }
    // Suppress all mixed-owner fragments touching the bank. Preserve
    // neighbouring tyre poses and permit a fully empty distant cut.
    CutCluster recipe{7,{{{0},1,{10,11}},{{1,2},2,{20}},{{3},1,{30,31}}}};
    const std::array<uint32_t,1> cut{7};
    Crushed mask;mask.set(2);
    const auto refs=[&](Directions d){return CutReferences(cut,std::span(&recipe,1),7,d,&mask);};
    assert((refs({{3,1}})==std::vector<uint32_t>{10,31}));
    mask.set(0);mask.set(3);assert(refs({}).empty());
    mask.reset();assert(refs({})==std::vector<uint32_t>{7});
    assert(Sweni::clearingAt(Sweni::clearing));
    assert(!Sweni::clearingAt(Sweni::clearing+Sweni::P{50,50}));
    double oldJump=0,newJump=0;
    for(int j=0;j<72*30;++j){
        const float t=j/72.f;
        const auto a=MeadowAt(-.001f,10,t,1),b=MeadowAt(.001f,10,t,1);
        const auto old=[&](float x){return .19f+.14f*std::sin(.094f*x+.056f*10-1.86f*t)+.084f*std::sin(.29f*10-3.7f*t);};
        oldJump+=std::abs(old(5)-old(-5));
        newJump+=std::hypot(a.along-b.along,a.across-b.across);
        assert(a.along>=0&&std::isfinite(a.along)&&std::isfinite(b.across));
    }
    assert(newJump<oldJump);
    std::cout<<"patches="<<layout.Count()<<" tufts="<<layout.Tufts()<<" fringe="<<fringe
             <<" mean_field_difference_2mm="<<newJump/(72*30)<<" old="<<oldJump/(72*30)<<'\n';
}
