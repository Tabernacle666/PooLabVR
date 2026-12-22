#include "../src/core/PlanetSurface.h"
#include <cstdio>
using namespace OASIS;
int main(int argc,char** argv){
    if(argc!=2)return 2;
    FirstPlanetReception=true;PlanetComposition=ReceptionComposition::Woods;
    ActiveEarthAtlas=std::make_unique<EarthAtlas>(argv[1]);
    const auto& r=Canada::Spine();PlanetSurface surface{{{-.156918,.582524271-Planet::Radius,160.481}},5000.};
    unsigned ends=0;double worst=0.,largest=0.;size_t where=0;
    for(size_t i=1;i+1<r.size();++i){
        if(r[i].span==r[i-1].span)continue;
        ++ends;
        const auto at=[&](double d){
            const auto rel=r[i].p+Canada::UnitVector(r[i].p-r[i-1].p)*d;
            const auto q=surface.RadialContact(surface.body.center+rel).value();
            return surface.body.Altitude(q);
        };
        const auto gap=at(0.)-r[i].height;
        if(std::abs(gap)>largest){largest=std::abs(gap);where=i;printf("i %zu delta %.3f, programmed %.3f\n",i,gap,r[i].height);}
        const auto stride=r[i].span?-1.:1.;
        for(int d=0;d<100;d+=5)worst=std::max(worst,std::abs(at(stride*d)-at(stride*(d+5)))/5.);
    }
    printf("%u ends max gap %.3fm, max approach %.2f%% worst index %zu\n",ends,largest,worst*100.,where);
    return !ends||largest>.01||worst>.0601;
}
