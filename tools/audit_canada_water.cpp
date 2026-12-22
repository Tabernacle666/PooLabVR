// g++ -std=c++20 -O2 -Isrc/core tools/audit_canada_water.cpp -o bridges && ./bridges <earth>
#include "../src/core/CanadaRoute.h"
#include <cstdio>
using namespace OASIS;
int main(int argc,char** argv){
    if(argc!=2)return 2;
    ActiveEarthAtlas=std::make_unique<EarthAtlas>(argv[1]);
    unsigned crossings=0,wetted=0,raised=0,gaps=0,submerged=0,triangles=0;
    double lowest=1.e9,highest=-1.e9,km=0.,grade=0.;
    const auto& route=Canada::Spine();
    for(size_t i=0;i+1<route.size();++i){
        const auto& a=route[i];const auto& b=route[i+1];
        const auto length=b.station-a.station;
        grade=std::max(grade,std::abs(b.height-a.height)/length);
        if(!Canada::At((a.p+b.p)*.5).Paved())++gaps;
        if(a.span){
            if(!i||!route[i-1].span)++crossings;
            km+=length;
            Canada::Mesh(i,[&](auto,auto,auto,unsigned){++triangles;});
        }
        const auto side=Canada::Across(b.p-a.p,a.p);
        for(double offset:{-40.,40.}){
            const auto p=Canada::UnitVector(a.p+side*offset)*Planet::Radius;
            const auto g=ActiveEarthAtlas->At(p);
            if(!g.Water())continue;
            const double floor=ActiveEarthAtlas->TerrainHeight(p,g.height)-(g.NativeWater()?g.Depth():0.);
            ++wetted;
            if(Canada::LandGrade(Canada::At(p),floor,g.Water())!=floor)++raised;
        }
        for(double d=2.5;d<length;d+=5.){
            const auto p=a.p+(b.p-a.p)*(d/length);
            const auto g=ActiveEarthAtlas->At(p);
            if(!g.Water())continue;
            const auto s=Canada::At(p);
            if(!Canada::Deck(s)){++gaps;continue;}
            const double clearance=s.height-g.height-Canada::girder;
            if(clearance<=0.)++submerged;
            lowest=std::min(lowest,clearance);highest=std::max(highest,clearance);
        }
    }
    printf("route %.3f km, spans %u, decks %.2f km, wet flanks %u, raised %u, gaps %u, submerged %u, clearance %.3f..%.3f m, grade %.5f%%, triangles %u\n",
           route.back().station*.001,crossings,km*.001,wetted,raised,gaps,submerged,lowest,highest,grade*100.,triangles);
    return !crossings||!wetted||raised||gaps||submerged||grade>.06000001;
}
