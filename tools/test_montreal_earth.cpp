#include "../src/core/PlanetSurface.h"
#include "../src/app/EarthMatter.h"
#include <cassert>
int main(int argc,char** argv){
    using namespace OASIS;
    assert(argc==2);
    ActiveEarthAtlas=std::make_unique<EarthAtlas>(argv[1]);
    const auto& atlas=*ActiveEarthAtlas;
    const PlanetSurface surface{{{0.,-Planet::Radius,0.}}};
    for(auto c:{EarthGeo::Coord{EarthGeo::SpawnLatitude,EarthGeo::SpawnLongitude},
                EarthGeo::Coord{45.504,-73.587}}){
        const auto d=EarthGeo::Direction(c.lat,c.lon)*Planet::Radius;
        const auto geo=atlas.At(d);
        assert(!geo.Water()&&geo.biome<std::size(EarthBiomes));
        assert(EarthMatter::Technical(d,atlas));
        assert(EarthMatter::RecipeAt(d,atlas)==EarthMatter::Recipe(geo));
        assert(EarthTerrainClass(d)!=26.f);
        assert(surface.RadialContact(surface.body.center+d));
    }
}
