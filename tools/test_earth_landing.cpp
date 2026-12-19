#include "../src/app/EarthSoilMesh.h"
#include <cassert>
#include <iostream>

using namespace OASIS;

int main(int argc,char** argv){
    assert(argc>=2);
    ActiveEarthAtlas=std::make_unique<EarthAtlas>(argv[1]);
    PlanetSurface surface{};
    const auto& planet=surface.body;
    EarthSoilAdmission soil(*ActiveEarthAtlas,surface);
    constexpr double projection=1600./1.1;
    const auto site=[&](double lat,double lon){
        return surface.RadialContact(planet.center+EarthGeo::Direction(lat,lon)*Planet::Radius).value();
    };
    const auto montreal=site(45.505,-73.587);
    soil.Update(montreal);
    soil.Update(montreal+planet.Up(montreal)*60000000.);
    assert(!soil.ContactLeaf(montreal+planet.Up(montreal)*60000000.,projection));
    for(auto g:{site(-25.35,131.03),site(-33.866,151.1),site(-27.5,153.),site(-37.8,144.95),site(-32.,145.)}){
        const auto up=planet.Up(g);
        for(double h:{60000000.,5000.,1000.,300.}){
            const auto p=g+up*h;
            soil.Update(p);
            assert(soil.Floor(g)&&!soil.ContactLeaf(p,projection));
        }
        // The same distance can resolve a cell under a different projection.
        assert(soil.ContactLeaf(g+up*300.,projection*3.));
        const auto eye=g+up*1.65;
        soil.Update(eye);
        auto leaf=soil.ContactLeaf(eye,projection);
        assert(leaf&&soil.Active()&&leaf->region==soil.Active()->key);
        const auto cell=soil.Active()->patch.Key(soil.Active()->Local(eye));
        assert(cell.x/20==leaf->key.x&&cell.y/20==leaf->key.y);
        const auto index=unsigned((cell.y%20)*20+cell.x%20);
        assert(leaf->cover[index]==soil.Active()->patch.InitialKind(cell));
        bool covered=false;
        EarthSoilCut(leaf).SmoothDetail({},[&](auto a,auto b,auto c,unsigned k){
            if(k!=index)return;
            EarthSoilAdmission::GroundTriangle tri{leaf->Local(a.point),leaf->Local(b.point),leaf->Local(c.point),{}};
            covered|=tri.Contains(leaf->Local(eye));
        });
        assert(covered);
        for(int i=0;i<300*72;++i){
            soil.Update(eye);
            soil.Tick(1./72.);
            assert(soil.SnapshotChanges().empty()&&soil.ContactLeaf(eye,projection,leaf)==leaf);
        }
        assert(soil.Active()->Virgin()&&soil.Active()->Leaves().empty());
        std::cout<<"Landing biome "<<int(ActiveEarthAtlas->At(g-planet.center).biome)<<" stable for 21600 frames\n";
    }
    // An actual change must supersede the ephemeral contact, including on revisit.
    auto* r=soil.Active();
    const auto g=site(-32.,145.);
    auto before=soil.ContactLeaf(g,projection);
    Matter::SoilColumn snow{};snow.thicknessM=.3;snow.history.snowFraction=1.;
    r->patch.Deposit(r->patch.Key(r->Local(g)),snow);
    assert(!soil.SnapshotChanges().empty());
    auto after=soil.ContactLeaf(g,projection,before);
    assert(after&&after!=before&&after==r->Leaves().at(before->key));
    soil.Update(montreal);
    soil.Update(g);
    assert(soil.ContactLeaf(g,projection)==after);
    // Crossing a chart in less than the 2 m probe stride must switch ownership.
    auto p=g;
    for(int i=0;i<80&&soil.Active()==r;++i){
        p=p+r->east*.5;
        soil.Update(p);
        assert(soil.Active()&&soil.Active()->key==EarthSoilAdmission::Locate(p-planet.center));
    }
    assert(soil.Active()!=r&&soil.ContactLeaf(p,projection,after)!=after);
    // The workshop pool offset cannot lower a virgin marsh cut below
    // the terrain surrounding it.
    const auto marsh=site(-34.,-59.);
    soil.Update(marsh);
    auto wet=soil.ContactLeaf(marsh,projection);
    assert(wet&&wet->substrate==Matter::FieldMaterial::PlanetMud);
    assert((soil.Floor(marsh).value()-marsh).Length()<.001);
    for(int n=0;n<441;++n){
        const auto h=soil.Active()->Ground({wet->key.x*2.+(n%21)*.1,wet->key.y*2.+(n/21)*.1});
        assert(std::abs(wet->height[n]-h)<.001);
    }
    // 10 cm remains measurable even at a planet-scale coordinate. Adjacent
    // pages can differ only by whole texture repeats on the same face.
    for(auto anchor:{WorldPoint{6e6,2e6,1e6},WorldPoint{2e6,6e6,1e6},WorldPoint{2e6,1e6,6e6}}){
        const auto point=anchor+WorldPoint{999.,999.,999.};
        const auto a=EarthGroundUV(point,anchor,18.f);
        const auto b=EarthGroundUV(point+WorldPoint{.1,.1,.1},anchor,18.f);
        const auto c=EarthGroundUV(point,anchor+WorldPoint{2000.,2000.,2000.},18.f);
        for(int j=0;j<2;++j){
            assert(std::abs(2.1*(b[j]-a[j])-.1)<.0002);
            assert(std::abs(std::remainder(a[j]-c[j],1.))<.0001);
        }
    }
}
