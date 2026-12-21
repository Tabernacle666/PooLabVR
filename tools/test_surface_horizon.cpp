#include "../src/core/PlanetSurface.h"
#include <cassert>
#include <cstdio>
#include <map>

using namespace OASIS;
int main(){
    using VertexKey=std::array<int64_t,3>;
    const auto key=[](WorldPoint v){
        return VertexKey{std::llround(v.x*1e4),std::llround(v.y*1e4),std::llround(v.z*1e4)};
    };
    const PlanetSurface surface{{},5000};
    const auto center=surface.body.center;
    assert(surface.HorizonChord({0,1.6,0})<surface.Stock);
    for(auto dir:{WorldPoint{0,1,0},WorldPoint{1,1,1},WorldPoint{1,0,0},WorldPoint{0,-1,0},WorldPoint{.0009,1,-.0012}}){
        const auto eye=surface.body.Surface(center+dir,10000),ground=surface.body.Surface(eye);
        const auto horizon=surface.HorizonChord(eye);
        std::map<std::pair<VertexKey,VertexKey>,unsigned> edges;
        const auto add=[&](WorldPoint a,WorldPoint b,WorldPoint c){
            for(auto [x,y]:{std::pair{a,b},std::pair{b,c},std::pair{c,a}}){
                auto u=key(x),v=key(y);
                if(u!=v)++edges[std::minmax(u,v)];
            }
        };
        auto keys=surface.Request(eye,surface.Stock);
        for(auto k:keys)surface.Generate(k,add);
        double extent=0,error=0;
        surface.Extend(eye,horizon,1600.,{keys.begin(),keys.end()},[&](WorldPoint a,WorldPoint b,WorldPoint c){
            for(auto p:{a,b,c}){
                assert(std::abs((p-center).Length()-Planet::Radius)<1e-6);
                extent=std::max(extent,(p-ground).Length());
            }
            const auto mid=(a+b+c)*(1./3.);
            error=std::max(error,1600.*(Planet::Radius-(mid-center).Length())/(mid-eye).Length());
            add(a,b,c);
        });
        assert(extent>=horizon&&error<1.);
        for(const auto& [edge,n]:edges)if(n!=2){
            const auto& a=edge.first;WorldPoint p{a[0]/1e4,a[1]/1e4,a[2]/1e4};
            if((p-ground).Length()>.95*horizon)continue;
            if(p.y>-5&&std::abs(p.x)<=5000&&std::abs(p.z)<=5000)continue;
            assert(false&&"open edge between fine and visible terrain");
        }
        std::printf("%zu edges, %.3f px max sampled sagitta\n",edges.size(),error);
    }
}
