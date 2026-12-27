// Real packaged source -> MG2, technical columns and future habitat.
#include "EarthMaterialCut.h"
#include "EarthSoilAdmission.h"
#include "OceanGeography.h"
#include <cassert>
#include <iostream>
using namespace OASIS;
using C=EarthGeo::Coord;
int main(int argc,char** argv){
    assert(argc==2);
    ActiveEarthAtlas=std::make_unique<EarthAtlas>(argv[1]);
    const auto& atlas=*ActiveEarthAtlas;
    const auto rel=[](C c){return EarthGeo::Direction(c.lat,c.lon)*Planet::Radius;};
    PlanetSurface surface{};
    EarthSoilAdmission soil(atlas,surface);
    const auto check=[&](C c,EarthFacies expected,double thickness){
        const auto s=atlas.At(c);
        assert(s.facies==expected&&!s.Water()&&!s.Desert()&&!s.Grass());
        const auto p=surface.RadialContact(surface.body.center+rel(c)).value();
        auto* r=soil.Admit(p);
        assert(r);
        const auto k=r->patch.Key(r->Local(p));
        assert(!r->patch.IsAsphalt(k)&&r->patch.FieldAt(k)==EarthMatter::Recipe(s));
        const auto column=r->patch.Read(k);
        assert(std::abs(column.thicknessM-thickness)<1.e-6);
        assert(EarthDetailClass(s,r->patch.SurfaceKind(k))==EarthClass(s));
        assert(EarthClass(s)==22.f+float(expected));
        if(expected==EarthFacies::Strand){
            assert(column.history.sandFraction==.78&&column.looseHistory.sandFraction==1.);
            assert(std::abs(column.thicknessM-column.looseM-.12)<1.e-9);
        }
        if(expected==EarthFacies::Scree)assert(column.history.gravelFraction==.85);
        if(expected==EarthFacies::Outcrop)assert(r->patch.SurfaceKind(k)==3u);
        std::cout<<c.lat<<","<<c.lon<<" bed="<<unsigned(s.facies)<<" mobile="<<column.thicknessM<<" m\n";
    };
    check({15.99166667,-16.525},EarthFacies::Strand,.30);
    check({-7.94166667,-14.30833333},EarthFacies::Scree,.09);
    check({61.10833333,6.00833333},EarthFacies::Outcrop,0.);
    unsigned island=0;
    for(int j=-5;j<=5;++j)for(int i=-5;i<=5;++i)
        island+=!atlas.At(C{-7.95-(j+.5)/60.,-14.35+(i+.5)/60.}).Water();
    assert(island==28);
    // Two positions in the same one-minute cell. Only one intersects a
    // mapped axis. Both triangle colours and tyre contacts must agree.
    const C channel{-3.098958333333,-59.88854166667},bank{-3.085,-59.88854166667};
    const auto water=atlas.EnvironmentAt(channel);
    assert(water.riverAxis&&water.fauna==FaunaGuild::Freshwater&&!water.oceanDepthM);
    assert(!atlas.At(bank).Water());
    EarthMaterialCut cut{atlas,{},rel(channel)*1.001,1472.};
    assert(cut.Material(rel(channel)).Water()&&!cut.Material(rel(bank)).Water());
    unsigned dry=0,wet=0;
    cut.Visit(rel({-3.0999,-59.8999}),rel({-3.0999,-59.8834}),rel({-3.0834,-59.8834}),
        [&](auto a,auto b,auto c){
            const auto mid=(a+b+c)*(1./3.);
            const auto s=cut.Material(mid);
            assert(s.Water()==atlas.At(mid).Water());
            if(s.Water())++wet;else ++dry;
        });
    assert(wet&&dry);
    const auto lake=atlas.At(C{51.05,100.5});
    assert(lake.biome==16&&lake.height>1500.);
    const auto pacific=atlas.EnvironmentAt({0.,-140.});
    assert(pacific.oceanDepthM&&*pacific.oceanDepthM>2000.&&!pacific.rockDepthM);
    assert(pacific.fauna==FaunaGuild::Marine);
    const auto desert=atlas.EnvironmentAt({24.,15.});
    assert(desert.rockDepthM&&desert.lithology&&desert.koppen==4&&desert.fauna==FaunaGuild::Arid);
    assert(atlas.EnvironmentAt({0.,180.}).oceanDepthM==atlas.EnvironmentAt({0.,-180.}).oceanDepthM);
    assert(!atlas.EnvironmentAt({-89.,0.}).rockDepthM);
    std::cout<<"Ascension="<<island<<" river wet/dry="<<wet<<"/"<<dry<<" lake="<<lake.height
             <<" Pacific="<<*pacific.oceanDepthM<<" Sahara depth="<<*desert.rockDepthM
             <<" GLiM="<<unsigned(desert.lithology)<<" KG="<<unsigned(desert.koppen)<<std::endl;
}
