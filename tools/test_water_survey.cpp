#include "SpxWater.h"
#include "EarthMaterialCut.h"
#include <cassert>
#include <iostream>
using namespace OASIS;
int main(int argc,char** argv){
    assert(argc==2);
    ActiveEarthAtlas=std::make_unique<const EarthAtlas>(argv[1]);
    const auto& atlas=*ActiveEarthAtlas;
    const auto read=[&](double lon){return atlas.At(EarthGeo::Coord{24.0015,lon});};
    PlanetSurface surface{Planet{},5000.};
    EarthSoilAdmission earth(atlas,surface);
    int i=0;
    for(auto body:{WaterBody::River,WaterBody::DeepLake,WaterBody::Sea,WaterBody::Lake,WaterBody::Ocean}){
        const double x=15.+.01*i++;
        auto sand=read(x+.0005),deep=read(x+.0015),marsh=read(x+.0025),wet=read(x+.0035);
        assert(sand.body==body&&sand.Water()&&sand.bottom==WaterBed::Sand&&std::abs(sand.Depth()-.093)<1.e-6);
        assert(deep.body==body&&std::abs(deep.Depth()-61.123)<.0001);
        auto bed=body==WaterBody::River||body==WaterBody::Lake?EarthBed::Sable:EarthBed::BoueAmusante;
        assert(deep.Substrate()==bed);
        assert(marsh.body==WaterBody::Wetland&&!marsh.Water()&&marsh.Depth()==0.);
        assert(wet.Water()&&wet.Substrate()==EarthBed::Sable&&std::abs(wet.Depth()-.15)<.00001);
        assert(!read(x+.0045).Water()&&!atlas.At(EarthGeo::Coord{24.0005,x+.0015}).Water());
        const auto p=surface.body.center+EarthGeo::Direction(24.0015,x+.0015)*Planet::Radius;
        auto r=earth.Acquire(*surface.RadialContact(p));
        const auto k=r->patch.Key(r->Local(p));
        const auto hull=VehicleLab::SpxColumn(surface,p);
        assert(std::abs(r->patch.WaterDepth(k)-hull.depth)<.00001);
        if(deep.Marine()){
            // Already submerged by the planetary mesh, never lower this patch twice.
            assert(std::abs(r->patch.SurfaceDelta(k))<.00001);
            assert(std::abs(surface.body.Altitude(*surface.RadialContact(p))-hull.bed)<.01);
        }else assert(std::abs(r->patch.SurfaceDelta(k)+hull.depth)<.00001);
        assert(r->patch.FieldAt(k)==EarthMatter::Recipe(deep));
        assert(r->patch.Read(k).thicknessM>0.);
    }
    const auto point=[&](double x,double y){return surface.body.center+EarthGeo::Direction(24.+y,15.+x)*Planet::Radius;};
    EarthMaterialCut cut{atlas,surface.body.center,point(.0015,.0015),1100.};
    int land=0,water=0;
    cut.Visit(point(.0001,.0001),point(.0049,.0001),point(.0001,.0019),[&](WorldPoint a,WorldPoint b,WorldPoint c){
        if(cut.Material((a+b+c)*(1./3.)).Water())++water;else ++land;
    });
    assert(land&&water);
    std::cout<<"5 survey types, masked wetland, depth, substrate, SPX and MG2 passed\n";
}
