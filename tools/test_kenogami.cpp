// c++ -O2 -std=c++20 -Isrc/core -Isrc/app tools/test_kenogami.cpp src/app/VehicleEngineDsp.cpp -o test_kenogami
#include "SpxWater.h"
#include "VehicleEngineDsp.h"
#include "EarthSoilAdmission.h"
#include "OceanGeography.h"
#include <cassert>
#include <iostream>
using namespace OASIS;
using namespace OASIS::VehicleLab;
int main(int argc,char** argv){
    if(argc!=2)return 2;
    ActiveEarthAtlas=std::make_unique<const EarthAtlas>(argv[1]);
    const auto& atlas=*ActiveEarthAtlas;
    const PlanetSurface surface{Planet{},5000.};
    using K=KenogamiLaunch;
    EarthSoilAdmission soil(atlas,surface);
    auto field=[&](WorldPoint radial,Matter::FieldMaterial expected){
        float bank=0.f;
        const auto contact=surface.RadialContact(surface.body.center+radial,OceanGeography::Coast,&bank);
        assert(contact&&((bank>0.)==atlas.At(radial).Water()));
        auto* region=soil.Admit(*contact);
        assert(region);
        const auto k=region->patch.Key(region->Local(*contact));
        assert(!region->patch.IsAsphalt(k)&&region->patch.FieldAt(k)==expected);
        return region->patch.Read(k);
    };
    const auto beach=atlas.At(K::Beach());
    assert(beach.Bed()==EarthBed::Strand);
    std::cout<<"bank (m) player "<<beach.bank<<" quad "<<atlas.At(K::Quad()).bank
             <<" SPX "<<atlas.At(K::Berth()).bank<<std::endl;
    field(K::Beach(),Matter::FieldMaterial::Strand);
    for(double x:{-.42,.42})for(double z:{-.619,.619}){
        const auto q=K::Radial(-1.+x*std::cos(K::QuadYaw)+z*std::sin(K::QuadYaw),
            2.6+z*std::cos(K::QuadYaw)-x*std::sin(K::QuadYaw));
        assert(atlas.At(q).Bed()==EarthBed::Strand);
        const auto sand=field(q,Matter::FieldMaterial::Strand);
        assert(sand.history.sandFraction==.78&&std::abs(sand.thicknessM-.12)<.00001);
    }
    const auto launch=surface.body.center+K::Berth();
    const auto lakeSample=atlas.At(K::Berth());
    assert(lakeSample.Water()&&lakeSample.body==WaterBody::Lake&&lakeSample.Substrate()!=EarthBed::Eau);
    field(K::Berth(),EarthMatter::Recipe(lakeSample));
    auto* shore=soil.Admit(launch+surface.body.Up(launch)*161.);
    assert(shore);
    unsigned land=0,lake=0;
    for(int i=-50;i<=50;++i){
        const auto p=K::Radial(0.,i*.1);
        const auto cell=shore->patch.Key(shore->Local(surface.body.center+p));
        const auto centre=shore->Radial({(cell.x+.5)*.1,(cell.y+.5)*.1});
        const auto expected=atlas.At(centre);
        assert(shore->patch.FieldAt(cell)==EarthMatter::Recipe(expected));
        if(expected.Water()){
            assert(std::abs(shore->patch.WaterDepth(cell)-expected.Depth())<.15);
            ++lake;
        }else ++land;
    }
    assert(land>40&&lake>40);
    const auto water=SpxColumn(surface,launch);
    assert(water.depth>.7&&std::abs(water.bed+water.depth-161.)<.01);
    const auto along=K::Course()*(1./K::Course().Length());
    const auto up=surface.body.Up(launch);
    const WorldPoint across{up.y*along.z-up.z*along.y,up.z*along.x-up.x*along.z,up.x*along.y-up.y*along.x};
    for(double x:{-.5,.5})for(double z:{-1.3,1.3})
        assert(atlas.At(K::Berth()+along*z+across*x).waterDepth>.38);
    SpxDynamics jet;
    jet.y=water.bed+water.depth-.21;
    const auto read=[&](double x,double z){return SpxColumn(surface,launch+along*z+across*x);};
    for(int i=0;i<120*45;++i){
        jet.Step(read,true,{0,0,1});
        assert(jet.normal==0&&std::abs(jet.y-161.)<.5);
    }
    std::cout<<"SPX after 45 s "<<jet.z<<" m, "<<jet.Speed()*3.6<<" km/h pump "<<jet.pump<<std::endl;
    assert(jet.z>300&&jet.pump>.1);
    for(int i=0;i<120;++i)jet.Step(read,true,{.6,0,1});
    assert(jet.yaw>.1&&jet.pump>.1);
    soil.JetWake(launch+up*161.,across,jet.Speed(),jet.throttle);
    assert(soil.Wakes().size()==3);
    for(int i=0;i<72;++i)soil.Tick(1./72.);
    assert(soil.Wakes().empty());
    VehicleEngineDsp sound(EngineProfile(EngineModel::Rotax657));
    float peak=0.f;
    std::array<float,1024> samples;
    for(int i=0;i<64;++i){
        sound.Render(samples,{float(jet.rpm),1.f,1.f,1.f,false,float(jet.pump)});
        for(auto s:samples){assert(std::isfinite(s));peak=std::max(peak,std::abs(s));}
    }
    assert(peak>.01f);
    const auto ahead=K::Radial(-1.+40.*std::sin(K::QuadYaw),2.6+40.*std::cos(K::QuadYaw));
    field(ahead,Matter::FieldMaterial::Dry);
    constexpr EarthGeo::Coord path[]={{48.36047,-71.5562},{48.36114,-71.55687},{48.36157,-71.55746},
                                    {48.36154,-71.55835},{48.36089,-71.55920}};
    for(unsigned i=1;i<std::size(path);++i){
        for(int k=0;k<=100;++k){
            const auto a=path[i-1],b=path[i];
            const EarthGeo::Coord c{std::lerp(a.lat,b.lat,k*.01),std::lerp(a.lon,b.lon,k*.01)};
            const auto s=atlas.At(c);
            const auto h=atlas.Hydrography().Query(c.lat,c.lon);
            assert(h.trail>0.);
            if(i!=1||k>0)assert(s.Bed()==EarthBed::Strand||s.Bed()==EarthBed::Terre);
        }
    }
    const auto end=path[std::size(path)-1];
    assert(atlas.Hydrography().Query(end.lat,end.lon).clearing>30.);
    std::cout<<"Four tyre contacts, launch, SPX, wake, audio and corridor OK\n";
}
