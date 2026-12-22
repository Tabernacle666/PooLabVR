#include "EarthFlora.h"
#include "../src/forest/ForestData.h"
#include <cassert>
#include <cstdio>
using namespace OASIS;
int main(int argc,char** argv){
    assert(argc==2);
    EarthAtlas atlas(argv[1]);
    unsigned tall=0,desert=0,ice=0,rock=0,scree=0,steppe=0,trees=0,grass=0,savanna=0,mire=0;
    for(int j=-89;j<90;++j)for(int i=-180;i<180;++i){
        const EarthGeo::Coord c{j+.23,i+.37};
        const auto geo=atlas.At(c);
        auto f=NativeFlora(geo,atlas.Climate(c),.5f);
        if(geo.Water()||geo.Desert()||geo.Ice()||geo.facies!=EarthFacies::Native){
            assert(!f.density&&!geo.TreeWeight());
            continue;
        }
        if(f.density>0){
            ++grass;
            assert(f.density<=1.f&&f.height>0.f&&f.tint>=32&&f.tint<48);
            auto attr=Forest::GrassAttribute(f.height,true,f.tint);
            assert((attr&63u)==f.tint&&std::abs(Forest::GrassHeight(attr)-f.height)<.000008f);
            assert(atlas.MayContainVegetation(EarthGeo::Direction(c.lat,c.lon)*Planet::Radius,5.));
            savanna+=geo.biome==7;mire+=geo.biome==9;
        }
        trees+=geo.TreeWeight()>0;
    }
    for(int y=45*60;y<48*60;++y)for(int x=108*60;x<116*60;++x){
        const EarthGeo::Coord c{(y+.5)/60.,(x+.5)/60.};
        auto geo=atlas.At(c);
        const auto f=NativeFlora(geo,atlas.Climate(c),.5f);
        if(geo.biome==8){
            ++steppe;
            assert(geo.TreeWeight()<=.002f);
            tall+=f.density>.65f;
        }
        if(geo.Desert()){++desert;assert(!f.density);}
    }
    for(int y=-23*60;y< -7*60;++y)for(int x=-78*60;x< -65*60;++x){
        const EarthGeo::Coord c{(y+.5)/60.,(x+.5)/60.};
        auto geo=atlas.At(c);
        if(geo.biome!=15)continue;
        ice+=geo.Ice();rock+=geo.facies==EarthFacies::Outcrop;scree+=geo.facies==EarthFacies::Scree;
        assert(!geo.Grass()&&!geo.TreeWeight());
        if(geo.facies!=EarthFacies::Native)assert(atlas.EnvironmentAt(c).fauna==FaunaGuild::Mountain);
    }
    printf("World grass candidates %u, woodland candidates %u, savanna %u, floodplain %u\n",grass,trees,savanna,mire);
    printf("Eastern Mongolia high-cover potential %u / %u steppe, %u desert\nAndean snow class %u ice, %u outcrop, %u scree\n",tall,steppe,desert,ice,rock,scree);
    fflush(stdout);
    assert(tall>steppe/2&&desert&&savanna&&mire&&ice&&rock&&scree);
}
