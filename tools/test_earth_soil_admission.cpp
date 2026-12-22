#include "../src/app/EarthSoilAdmission.h"
#include <cassert>
#include <iostream>
int main(int argc,char** argv){
    using namespace OASIS;
    using namespace OASIS::Matter;
    assert(argc>=2);
    ActiveEarthAtlas=std::make_unique<EarthAtlas>(argv[1]);
    const auto& atlas=*ActiveEarthAtlas;
    PlanetSurface planet{{{0.,-Planet::Radius,0.}}};
    EarthSoilAdmission admission(atlas,planet);
    auto point=[&](double lat,double lon){
        auto p=planet.body.center+EarthGeo::Direction(lat,lon)*Planet::Radius;
        auto g=planet.RadialContact(p);assert(g);return *g;
    };
    for(auto g:{point(24.,15.),point(-89.99,0.),point(89.99,0.),point(-85.,179.99)}){
        auto* r=admission.Admit(g);
        assert(r&&admission.ResidentRegions()==1);
        auto p=r->Local(g);
        assert(r->Owns(p));
        assert((r->Position(p,planet.body.Altitude(g))-g).Length()<.0001);
        const auto q=r->Position({p.x+.1,p.y},planet.body.Altitude(g));
        assert(std::abs((q-g).Length()-.1)<.001);
        assert(r->patch.Edits().empty());
        assert(r->patch.Read(r->patch.Key(p)).thicknessM>0.);
        assert(admission.Admit(g+planet.body.Up(g)*5000.)==r);
        assert(admission.Admit(g+planet.body.Up(g)*384400000.)==r);
        assert(admission.Admit(point(0.,-140.)));
        assert(admission.ResidentRegions()==1);
    }
    // Cross the globe via the viewer path alone, before any tyre or tool.
    std::array<bool,18> seen{};
    for(int lat=-89;lat<=89;++lat)for(int lon=-180;lon<180;++lon){
        const auto rel=EarthGeo::Direction(lat+.23,lon+.37)*Planet::Radius;
        const auto geo=atlas.At(rel);
        assert(EarthMatter::Technical(rel,atlas));
        if(seen.at(geo.biome))continue;
        const auto g=point(lat+.23,lon+.37);
        const auto up=planet.body.Up(g);
        admission.Update(g+up*5001.);
        assert(bool(admission.Active()));
        admission.Update(g+up*5000.);
        assert(bool(admission.Active()));
        admission.Update(g+up*1.6);
        if(geo.Water()){
            assert(admission.Active()&&admission.Floor(g));
            const auto& r=*admission.Active();
            const auto k=r.patch.Key(r.Local(g));
            assert(r.patch.FieldAt(k)==EarthMatter::Recipe(geo));
            if(geo.body==WaterBody::Ocean){
                assert(r.patch.FieldAt(k)==FieldMaterial::PlanetMud);
                assert(std::abs(r.patch.Read(k).thicknessM-.12)<1.e-6);
            }else if(geo.Substrate()==EarthBed::Eau)assert(r.patch.Read(k).thicknessM==0.);
            // A regional sounding varies over the two-metre recipe grid.
            const auto sample=atlas.At(r.Radial({2.*(k.x/20)+1.,2.*(k.y/20)+1.}));
            assert(std::abs(r.patch.WaterDepth(k)-sample.Depth())<1.e-6);
            if(geo.Marine()){
                assert(std::abs(planet.body.Altitude(*admission.Floor(g))-planet.body.Altitude(g))<.001);
                assert(std::abs(planet.body.Altitude(g)+geo.Depth()-geo.height)<1.);
            }
        }else{
            auto* region=admission.Active();
            assert(region&&admission.Floor(g));
            const auto cell=region->patch.Key(region->Local(g));
            if(geo.facies==EarthFacies::Outcrop){
                assert(region->patch.Read(cell).thicknessM==0.);
                assert(!region->patch.IsAsphalt(cell)&&region->patch.WaterDepth(cell)==0.);
            }else assert(region->patch.Read(cell).thicknessM>0.);
            assert(region->patch.FieldAt(cell)==EarthMatter::RecipeAt(rel,atlas));
        }
        seen.at(geo.biome)=true;
    }
    for(unsigned i=0;i<=16;++i)assert(seen[i]);
    auto desert=point(24.,15.);
    auto* r=admission.Admit(desert);assert(r);
    auto key=r->patch.Key(r->Local(desert));
    SoilColumn snow{};snow.thicknessM=.2;snow.history.snowFraction=1.;
    assert(r->patch.InMatterDomain(key));
    r->patch.Deposit(key,snow);
    const auto before=r->patch.Edits().size();
    // A chart's margin is not another editable copy of its neighbour.
    const SoilCellKey margin{0,0};
    assert(!r->patch.InMatterDomain(margin));
    r->patch.Deposit(margin,snow);
    assert(r->patch.Edits().size()==before);
    const auto mass=r->patch.EditedVolumeDelta();assert(mass>0.);
    assert(admission.Admit(point(0.,-140.)));
    assert(admission.ResidentRegions()==2);
    assert(admission.Admit(desert)==r&&r->patch.EditedVolumeDelta()==mass);
    assert(admission.Admit(point(0.,-140.)));
    std::cout<<"Sahara, both poles, metric chart, virgin eviction, retained material edit, shallow lake and ocean OK\n";
}
