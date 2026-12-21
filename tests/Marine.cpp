// g++ -std=c++20 -O2 tests/Marine.cpp -o marine-tests
#include "../src/app/MarineContact.h"
#include "../src/app/EarthMatter.h"
#include "../src/core/PlanetSurface.h"
#include "../src/core/PlanetReception.h"
#include <cassert>
#include <cstdio>
using namespace OASIS;
using namespace OASIS::MarineSurvey;
int main(int argc,char** argv){
    const auto& bay=Site();const auto& trench=Site(true);
    EarthSample virgin{0,0.f};
    assert(!Survey(bay.centre,virgin)&&virgin.Water());
    enabled=true;PlanetComposition=ReceptionComposition::Marine;
    assert(ReceptionHasSurface()&&ReceptionHasTrees()&&ReceptionHasGrass()&&!ReceptionHasOffices());
    assert(!Survey({48.34,-71.59},virgin)&&virgin.Water());
    PlanetSurface globe{Planet{},500.,1000.};
    auto column=[&](const Chart& chart,double z){
        const auto point=chart.Radial(0,z);
        EarthSample s{};
        assert(Survey(EarthGeo::Geographic(point),s));
        assert(Find(point)==&chart);
        assert(std::abs(chart.Local(point).z-z)<.001);
        assert(!s.Water());
        const auto eye=globe.body.center+point*(1.+(s.height+1.55)/Planet::Radius);
        assert(!globe.Request(eye,1000.).empty());
        return s;
    };
    EarthSample land{1,2.f};
    assert(!Survey(bay.centre,land)&&land.biome==1&&land.height==2.f);
    assert(column(bay,-3).Bed()==EarthBed::Sable);
    assert(column(bay,10).Bed()==EarthBed::Sable);
    assert(std::abs(column(bay,1100).height+301.55)<.001);
    assert(std::abs(column(trench,0).height+10901.55)<.001);
    if(argc>1){
        ActiveEarthAtlas=std::make_unique<EarthAtlas>(argv[1]);
        auto testContact=[&](const Chart& chart,double z){
            const auto p=chart.Radial(0,z);
            auto h=ActiveEarthAtlas->At(p);
            assert(!h.Water());
            if(z> -11)assert(std::abs(h.height-chart.Elevation(0,z))<.002);
            const auto hit=globe.RadialContact(globe.body.center+p);
            assert(hit);
            const double height=globe.body.Altitude(*hit);
            std::printf("Native contact z=%.2f, ground=%.3f m, tree weight %.2f\n",z,height,h.TreeWeight());
            assert(std::abs(height-h.height)<.55);
            return height;
        };
        assert(testContact(bay,-24)>1.);
        assert(testContact(bay,-3)>0);
        assert(testContact(bay,10)<-1.49);
        testContact(bay,1100);
        testContact(trench,0);
        assert(ActiveEarthAtlas->MayContainVegetation(bay.Radial(6,-24),20));
        assert(ActiveEarthAtlas->At(bay.Radial(6,-24)).TreeWeight()>0.f);
        assert(ActiveEarthAtlas->At(bay.Radial(0,-24)).TreeWeight()>0.f);
        assert(ActiveEarthAtlas->At(bay.Radial(0,10)).TreeWeight()==0.f);
        for(double z:{-6.,-3.,0.,1.,3.,10.,14.,1100.}){
            auto q=bay.Radial(0,z);
            const auto recipe=EarthMatter::RecipeAt(q,*ActiveEarthAtlas);
            assert(recipe==Matter::FieldMaterial::PlanetSand);
            assert(recipe==EarthMatter::Recipe(EarthSample{13,0.f}));
        }
        for(int x=-30;x<=30;x+=2)for(int z=-50;z<=-12;z++){
            const auto p=bay.Radial(x,z);
            enabled=false;const auto before=ActiveEarthAtlas->At(p);
            enabled=true;const auto after=ActiveEarthAtlas->At(p);
            assert(before.biome==after.biome&&before.height==after.height&&before.land==after.land&&
                   before.TreeWeight()==after.TreeWeight()&&before.Bed()==after.Bed());
        }
        std::puts("1,209 land samples unchanged and 8 native sand recipes OK");
        double last=1000.;
        for(int i=-96;i<=48;i++){
            auto hit=globe.RadialContact(globe.body.center+bay.Radial(0,i*.25));
            assert(hit);
            double h=globe.body.Altitude(*hit);
            assert(i==-96||std::abs(last-h)<.06);
            last=h;
        }
        std::puts("Atlas and 145 continuous shore contacts OK");
    }
    // Intersect the native 50 m supporting triangles used by the shore.
    // No production atlas binaries are needed for this local recipe.
    int count=0;
    globe.LocalTriangles(globe.body.center+bay.Radial(0,0),90,[&](auto a,auto b,auto c){
        auto q=(a+b+c)*(1./3.);
        auto p=bay.Local(q-globe.body.center);
        if(std::abs(p.z)>50||std::abs(p.x)>50)return;
        auto h=[&](auto v){return bay.Local(v-globe.body.center).y;};
        assert(std::abs((h(a)+h(b)+h(c))/3.-h(q))<.002);
        ++count;
    });
    assert(count);
    std::puts("Earth survey, native triangles, streaming requests and dry preset isolation OK");
    Matter::SoilPatch patch(.1,640,.01,640);
    patch.ConfigureProceduralField([](auto,auto){return Matter::FieldMaterial::PlanetSand;},true);
    auto mass=[&]{
        double total=0.;
        for(int i=0;i<25;i++)for(int j=0;j<25;j++)total+=patch.Read({i,j}).thicknessM;
        return total;
    };
    assert(std::abs(patch.Read({12,12}).thicknessM-.30)<1.e-8);
    double before=mass();
    for(int i=0;i<45;i++)MarineContact::Rake(patch,{12,12},1./72.);
    assert(patch.SurfaceDelta({12,12})<-.074);
    assert(std::abs(mass()-before)<1.e-8);
    MarineContact::Rake(patch,{0,0},.045);
    assert(std::abs(mass()-before)<1.e-8);
    std::puts("SoilPatch PlanetSand excavation, parcel conservation and edge OK");
    using namespace MarineContact;
    assert(Stroke({.1,0,0},2).Length()==0);
    assert(Stroke({0,-1,0},2).y>10*Stroke({0,-1,0},.33).y);
    assert(Stroke({0,1,0},2).y<0);
    assert((Nearest({3,1,0},{0,0,0},{0,2,0})-WorldPoint{0,1,0}).Length()<1.e-8);
    double t=1.2,z=8.,level=Wave(0,z,t);
    auto left=bay.Radial(-.03,z)*(1.+(level-.02)/Planet::Radius);
    auto right=bay.Radial(.03,z)*(1.+(level+.02)/Planet::Radius);
    auto submerged=[&](WorldPoint p){auto q=bay.Local(p);return q.y<Wave(q.x,q.z,t);};
    assert(submerged(left)&&!submerged(right));
    std::puts("One hand stroke, bottom gain, grip projection and split-eye immersion OK");
}
