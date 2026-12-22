#include "TreeRecipes.h"
#include "KenogamiSurvey.h"
#include <cassert>
#include <cstdio>
using namespace OASIS;
int main(int argc,char** argv){
    static_assert(OASIS_GRASS_MODEL==12u&&ContinentalTreeModels==6u);
    for(bool continental:{false,true}){
        for(unsigned n:{1u,4u,12u}){
            unsigned count[3]{};
            for(unsigned i=0;i<TreeRecipeCount(n,continental);++i){
                auto [species,variation]=TreeRecipe(i,continental);
                ++count[species];
                if(species<2u)assert(variation==YoungTreeVariant&&YoungModel(i));
                if(continental)assert(YoungModel(i)==(variation==YoungTreeVariant));
            }
            assert(count[0]==1&&count[1]==1&&count[2]==(continental?4u:n));
        }
    }
    assert(argc==2);
    const EarthAtlas atlas(argv[1]);
    auto share=[](WorldPoint p,const EarthSample& geo){
        const bool local=KenogamiSurvey::Wooded(geo)&&KenogamiSurvey::InArea(p);
        return KenogamiSurvey::ForestShare(geo,local,1.f);
    };
    unsigned local=0,eligible=0,excluded=0;
    for(int lat=-89;lat<90;++lat)for(int lon=-180;lon<180;++lon){
        const auto p=EarthGeo::Direction(lat+.23,lon+.37)*Planet::Radius;
        const auto geo=atlas.At(p);
        if(share(p,geo)>0.f){
            assert((geo.biome==5||geo.biome==6)&&geo.TreeWeight()>0.f);
            ++eligible;
        }else ++excluded;
    }
    for(double lat=48.34;lat<48.42;lat+=.001)for(double lon=-72.06;lon< -71.52;lon+=.001){
        const auto p=EarthGeo::Direction(lat,lon)*Planet::Radius;
        const auto geo=atlas.At(p);
        if(!KenogamiSurvey::Wooded(geo)||!KenogamiSurvey::InArea(p))continue;
        assert(share(p,geo)>=.28f&&share(p,geo)<=.91f);
        ++local;
    }
    for(const auto& c:std::array<EarthGeo::Coord,3>{{{-24.473611,31.973056},{-25.00052,30.81610},{-17.3499010746,178.07471}}}){
        const auto p=EarthGeo::Direction(c.lat,c.lon)*Planet::Radius;
        const auto geo=atlas.At(p);
        printf("%.6f %.6f biome %u share %.3f\n",c.lat,c.lon,geo.biome,share(p,geo));
        assert(share(p,geo)==0.f);
    }
    assert(local&&eligible&&excluded);
    printf("%u Keno woodland, %u globally eligible, %u excluded\n",local,eligible,excluded);
}
