#include "../src/core/PlanetSurface.h"
#include "../src/core/EarthRoadMask.h"
#include "../src/app/EarthMatter.h"
#include <cassert>
#include <iostream>
int main(int argc,char** argv){
    using namespace OASIS;
    assert(argc==3);
    ActiveEarthAtlas=std::make_unique<EarthAtlas>(argv[1]);
    ActiveEarthRoadMask=std::make_unique<EarthRoadMask>(argv[2]);
    const auto& atlas=*ActiveEarthAtlas;
    ActiveEarthMatter=std::make_unique<EarthMatter>(atlas);
    assert(atlas.MontrealIsland(EarthGeo::Direction(45.51,-73.65)*Planet::Radius));
    assert(!atlas.MontrealIsland(EarthGeo::Direction(45.62,-73.75)*Planet::Radius));
    PlanetSurface s{{{0.,-Planet::Radius,0.}}};
    for(const auto site:EarthAtlas::MontrealSites){
        for(double x:{-499.,0.,499.})for(double z:{-499.,0.,499.}){
            auto h=s.ContactHeight({site.x+x,site.datum,site.z+z});
            assert(h&&std::abs(*h-site.datum)<.03);
        }
    }
    auto sahara=EarthGeo::Direction(24,15)*Planet::Radius;
    assert(EarthMatter::Technical(sahara,atlas));
    assert(ActiveEarthMatter->SurfaceKind(sahara)==5);
    size_t roads=0;for(size_t i=0;i<size_t(ActiveEarthRoadMask->width)*ActiveEarthRoadMask->height;++i)roads+=ActiveEarthRoadMask->Pixel(i);
    assert(roads>1000000);
    Matter::SoilPatch mud(.1,100,.01,100);
    mud.ConfigureProceduralField([](int64_t,int64_t){return Matter::FieldMaterial::GrassMud;});
    auto c=mud.Read({50,50});
    assert(c.cover==Matter::SoilCover::Grass&&c.rooted&&c.history.forgivingMudFraction>0.);
    std::cout<<"Montreal island, two native planar patch seams, road mask, technical sand, grass-over-mud OK; street pixels "<<roads<<"\n";
}
