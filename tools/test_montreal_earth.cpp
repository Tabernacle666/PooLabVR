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
    using M=Matter::FieldMaterial;
    bool found[4]{},road=false; double summit=0.;
    for(double x=-29997.5;x<20000.;x+=45.)for(double z=-15997.5;z<26000.;z+=45.){
        WorldPoint d{x,std::sqrt(Planet::Radius*Planet::Radius-x*x-z*z),z};
        auto zone=atlas.MontrealZone(d);
        if(zone&8u)summit=std::max(summit,double(atlas.At(d).height));
        auto band=zone&7u;
        if(band<1||band>3)continue;
        auto r=EarthMatter::RecipeAt(d,atlas);
        if(ActiveEarthRoadMask->At(x,z)){assert(r==M::Asphalt&&!EarthMatter::Technical(d,atlas));road=true;continue;}
        assert(r==(band==1?M::GrassFatal:band==2?M::GrassMud:M::GrassSand));
        if(!found[band]){
            auto c=ActiveEarthMatter->Column(d);
            assert(c.cover==Matter::SoilCover::Grass);
            found[band]=true;
        }
    }
    assert(found[1]&&found[2]&&found[3]&&road&&summit>210.&&summit<240.);
    std::cout<<"Mont Royal measured summit (sampled): "<<summit<<" m\n";
    auto sahara=EarthGeo::Direction(24,15)*Planet::Radius;
    assert(EarthMatter::Technical(sahara,atlas));
    assert(ActiveEarthMatter->SurfaceKind(sahara)==5);
    size_t roads=0;for(size_t i=0;i<size_t(ActiveEarthRoadMask->width)*ActiveEarthRoadMask->height;++i)roads+=ActiveEarthRoadMask->Pixel(i);
    assert(roads>1000000);
    Matter::SoilPatch mud(.1,100,.01,100);
    mud.ConfigureProceduralField([](int64_t,int64_t){return Matter::FieldMaterial::GrassMud;});
    auto c=mud.Read({50,50});
    assert(c.cover==Matter::SoilCover::Grass&&c.rooted&&c.history.forgivingMudFraction>0.);
    std::cout<<"Montreal island, measured shoreline bands and elevation, road mask, technical sand, grass-over-mud OK; street pixels "<<roads<<"\n";
}
