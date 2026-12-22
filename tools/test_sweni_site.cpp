#include "../src/app/EarthSoilAdmission.h"
#include "../src/app/SweniPool.h"
#include "../src/app/SweniSupport.h"
#include "SpxWater.h"
#include <map>
#include <cassert>
#include <iostream>
using namespace OASIS;
int main(int argc,char**argv){
    assert(argc==2);ActiveEarthAtlas=std::make_unique<EarthAtlas>(argv[1]);
    const auto& f=SweniFrame();auto& atlas=*ActiveEarthAtlas;
    PlanetSurface s{Planet{},5000.};
    using namespace Sweni;
    const auto center=s.body.center+f.at({});
    assert(atlas.MayContainVegetation(f.at({}),100.));
    assert(atlas.At(f.at(clearing)).Grass());
    auto abroad=atlas.At(f.at({0.,-380.}));
    assert(abroad.biome==7&&abroad.land==EarthCover::None);
    using V=std::array<int64_t,3>;using E=std::pair<V,V>;
    std::map<E,int> edges;
    auto key=[&](WorldPoint p){auto d=p-center;return V{llround(d.x*1.e5),llround(d.y*1.e5),llround(d.z*1.e5)};};
    int count=0;
    s.LocalTriangles(center,190.,[&](WorldPoint a,WorldPoint b,WorldPoint c){
        V prev=key(c);
        for(auto next:{key(a),key(b),key(c)}){if(prev!=next)++edges[std::minmax(prev,next)];prev=next;}
        ++count;
    });
    int unmatched=0;
    for(auto& [e,n]:edges){
        auto p=e.first;
        if(std::hypot(p[0],p[1],p[2])<145.e5&&n!=2)++unmatched;
    }
    std::cout<<"Terrain "<<count<<" triangles, "<<unmatched<<" unpaired edges"<<std::endl;
    assert(!unmatched);
    Support index(s);double maxError=0.;
    for(int i=0;i<257;++i){
        P spot{-128.+256.*unit(i+30),-117.+198.*unit(i+995)};
        auto direct=s.RadialContact(s.body.center+f.at(spot));
        assert(direct);maxError=std::max(maxError,(*direct-index.ground(s,spot)).Length());
    }
    std::cout<<"Maximum support error "<<maxError<<" m"<<std::endl;assert(maxError<.0001);
    int vertices=0;double depthMax=0.;
    Pool(s,[&](WorldPoint p,WorldPoint u,double d){
        assert(std::abs(s.body.Altitude(p)-stage)<.00001&&std::abs(u.Length()-1.)<1.e-7);
        ++vertices;depthMax=std::max(depthMax,d);
    });
    std::cout<<"Water "<<vertices/3<<" triangles, depth "<<depthMax<<std::endl;
    assert(vertices&&vertices%3==0&&depthMax>1.4);
    EarthSoilAdmission soil(atlas,s);EarthMatter matter(atlas);
    for(double x:{-26.,0.,30.}){
        const auto r=f.at({x,centre(x)});const auto p=s.body.center+r;
        const auto contact=s.RadialContact(p);assert(contact);
        const auto geo=atlas.At(r);
        assert(geo.Water()&&geo.NativeWater()&&!geo.Marine()&&geo.body==WaterBody::Wetland);
        assert(geo.land!=EarthCover::QuarrySand&&geo.TreeWeight()==0.f);
        const auto water=VehicleLab::SpxColumn(s,p);
        assert(std::abs(water.depth-(stage-s.body.Altitude(*contact)))<.001);
        auto* region=soil.Admit(*contact);assert(region);
        const auto k=region->patch.Key(region->Local(*contact));const auto c=region->patch.Read(k);
        const auto material=region->patch.FieldAt(k);
        using M=Matter::FieldMaterial;
        std::cout<<x<<" m bed "<<int(material)<<" mobile "<<c.thicknessM<<" m"<<std::endl;
        assert(material==(x<0.?M::PlanetSand:x==0.?M::Moss:M::PlanetMarsh));
        if(x>0.)assert(c.thicknessM>1.70&&matter.Column(r).thicknessM>1.70);
        const double old=region->patch.SurfaceDelta(k);
        soil.Paw(*contact,f.east,f.north,8900.,.089);
        const double depression=old-region->patch.SurfaceDelta(k);
        std::cout<<"Pad depression "<<depression<<" m"<<std::endl;
        assert(depression>=0.);
        if(x>0.)assert(depression>0.);
    }
}
