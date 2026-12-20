// g++ -std=c++20 -O2 -Isrc/app -Isrc/core tools/test_kenogami_cover.cpp -o cover
#include "EarthSoilAdmission.h"
#include <cassert>
#include <iostream>
using namespace OASIS;
int main(int argc,char** argv){
    if(argc<2||argc>3)return 2;
    ActiveEarthAtlas=std::make_unique<EarthAtlas>(argv[1]);
    const auto& atlas=*ActiveEarthAtlas;
    PlanetSurface surface{};
    EarthSoilAdmission soil(atlas,surface);
    using C=EarthCover;
    const auto field=[&](double lat,double lon,C expected){
        const auto p=EarthGeo::Direction(lat,lon)*Planet::Radius;
        const auto s=atlas.At(p);
        assert(s.land==expected&&s.TreeWeight()==0.f&&s.Bed()==EarthBed::Herbe);
        const auto point=surface.RadialContact(surface.body.center+p).value();
        auto* r=soil.Admit(point);
        assert(r);
        const auto key=r->patch.Key(r->Local(point));
        assert(r->patch.FieldAt(key)==Matter::FieldMaterial::Grass);
        const auto leaf=soil.ContactLeaf(point+surface.body.Up(point)*1.5,1500.);
        assert(leaf&&leaf->land==expected);
        assert(EarthClass(s)==26.f+float(expected));
        assert(EarthDetailClass(s,r->patch.SurfaceKind(key))==EarthClass(s));
        assert(EarthDetailClass(s,5)==20.f); // sand deposited over the field
    };
    field(48.383534,-71.803716,C::Pasture);
    field(48.375980,-71.848581,C::Wheat);
    field(48.384164,-71.796959,C::Canola);
    assert(atlas.At(EarthGeo::Coord{45.51,-73.65}).land==C::None);
    assert(atlas.At(KenogamiLaunch::Beach()).TreeWeight()==0.f);
    assert(atlas.At(KenogamiLaunch::Berth()).Water());
    const auto site=[&](double lat,double lon,C expected,Matter::FieldMaterial material){
        const auto p=EarthGeo::Direction(lat,lon)*Planet::Radius;
        const auto s=atlas.At(p);
        assert(s.land==expected&&s.TreeWeight()==0.f&&!s.Desert());
        assert(EarthMatter::Recipe(s)==material);
        const auto point=surface.RadialContact(surface.body.center+p).value();
        auto* r=soil.Admit(point);
        assert(r);
        const auto key=r->patch.Key(r->Local(point));
        assert(r->patch.FieldAt(key)==material);
        assert(EarthDetailClass(s,r->patch.SurfaceKind(key))==26.f+float(expected));
    };
    using M=Matter::FieldMaterial;
    site(48.369685,-71.701959,C::QuarryRock,M::Outcrop);
    site(48.371394,-71.705878,C::QuarrySand,M::PlanetSand);
    site(48.367347,-71.701689,C::PeatCap,M::Moss);
    site(48.378768,-71.884932,C::TimberYard,M::Dry);
    const auto crop=atlas.At(EarthGeo::Coord{48.375171,-71.788176}).land;
    assert(crop==C::FieldDry||crop==C::Soy||crop==C::Canola);
    field(48.375171,-71.788176,crop);

    // Walk the compiled trail centrelines at <= 1 m spacing. A trail inside
    // a wetland could otherwise pass a distance-only test but drive like mud.
    std::ifstream pack(std::filesystem::path(argv[1])/"kenogami.bin",std::ios::binary);
    uint32_t edges{};
    pack.seekg(8);
    pack.read(reinterpret_cast<char*>(&edges),4);
    std::array<float,6> segment{};
    pack.seekg(-std::streamoff(edges*sizeof(segment)),std::ios::end);
    double length=0.;
    for(unsigned i=0;i<edges;++i){
        pack.read(reinterpret_cast<char*>(segment.data()),sizeof(segment));
        const auto [x,y,u,v,width,kind]=segment;
        if(kind!=7)continue;
        const auto metres=std::hypot(u-x,v-y);
        length+=metres;
        const int steps=std::max(1,int(std::ceil(metres)));
        for(int j=0;j<=steps;++j){
            const auto t=double(j)/steps;
            const EarthGeo::Coord c{Kenogami::South+std::lerp(y,v,t)/111200.,
                                    Kenogami::West+std::lerp(x,u,t)/74000.};
            const auto h=atlas.Hydrography().Query(c.lat,c.lon);
            assert(h.trail>=width-.01);
            const auto bed=atlas.At(c).Bed();
            // The launch axis starts in the lake, 17 cm across the shoreline.
            if(h.launch<.01)assert(bed==EarthBed::Eau);
            else assert(bed==EarthBed::Terre||bed==EarthBed::Strand);
        }
    }
    assert(pack&&std::abs(length-1298.78)<.1); // shared sections counted once
    assert(atlas.Hydrography().Query(48.362038,-71.556584).trail>2.);
    std::cout<<"Sites A-D, "<<length<<" m of trails OK\n";
    std::ofstream out;
    if(argc==3)out.open(argv[2],std::ios::binary);
    std::array<size_t,32> totals{};
    // Also export the exact engine decisions for visual survey, south row first.
    for(int j=0;j<1334;++j)for(int i=0;i<4440;++i){
        const EarthGeo::Coord q{48.32+(j+.5)/11120.,-72.08+(i+.5)/7400.};
        const auto s=atlas.At(q);
        int id=int(s.land);
        if(!id){
            const auto h=atlas.Hydrography().Query(q.lat,q.lon);
            id=s.Water()?23:s.facies==EarthFacies::Strand?24:h.wetland>0?25:h.trail>0?26:h.clearing>0?27:0;
        }
        assert(id&&((s.TreeWeight()>0)==(id==14||id==15)));
        ++totals.at(id);
        if(argc==3)out.put(char(id));
    }
    for(int id=1;id<=31;++id)assert(totals[id]>0);
    if(argc==3&&!out.flush())return 1;
    std::cout<<"Kenogami cover: 5,922,960 decisions, 31 classes, 8 technical contacts OK\n";
}
