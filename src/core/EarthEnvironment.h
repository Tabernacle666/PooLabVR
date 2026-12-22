#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>
#include <optional>

namespace OASIS {
enum class EarthFacies : uint8_t { Native, Strand, Scree, Outcrop };
enum class FloraGuild : uint8_t { None, Marine, Aquatic, Reed, Mangrove, Dune, Steppe, Tundra, Boreal, Tropical, Temperate, Alpine, Scrub, Lichen };
enum class FaunaGuild : uint8_t { Marine, Freshwater, Estuary, Shore, Wetland, Arid, Grazers, Polar, Boreal, Tropical, Temperate, Mountain, Scrub };

// Prospective habitat only. These classifications never instantiate a population.
struct EarthEnvironment {
    uint8_t koppen{};    // Beck 1980-2016, 1..30. Zero means no coverage.
    uint8_t lithology{}; // GLiM source codes, including water/ice/no data
    std::optional<float> rockDepthM, oceanDepthM;
    FloraGuild flora{};
    FaunaGuild fauna{};
    bool riverAxis{};
    void Habitat(uint8_t biome, EarthFacies soil){
        using F=FloraGuild;
        using A=FaunaGuild;
        const auto set=[&](F f,A a){flora=f;fauna=a;};
        if(biome==0)return set(F::Marine,A::Marine);
        if(biome==16)return set(F::Aquatic,A::Freshwater);

        if(soil==EarthFacies::Strand)return set(F::Dune,A::Shore);
        if(soil!=EarthFacies::Native)return set(F::Lichen,A::Mountain);
        if(biome==15)return set(F::None,A::Polar);
        if(biome==14)return set(F::Mangrove,A::Estuary);
        if(biome==9)return set(F::Reed,A::Wetland);
        if(biome==11||koppen>=29)return set(F::Tundra,A::Polar);
        if(biome==13||koppen==4||koppen==5)return set(F::Dune,A::Arid);
        if(biome==10)return set(F::Alpine,A::Mountain);
        if(biome==7||biome==8||koppen==6||koppen==7)return set(F::Steppe,A::Grazers);
        if(biome==6)return set(F::Boreal,A::Boreal);
        if(biome==12)return set(F::Scrub,A::Scrub);
        if(biome<=3)return set(F::Tropical,A::Tropical);
        set(F::Temperate,A::Temperate);
    }
};
struct EarthEnvironmentGrid {
    std::vector<uint16_t> ocean;
    std::vector<uint8_t> rock,climate,lithology;
    // Interpolate continuous values in metric units. Missing neighbours
    // have zero weight. Never smear lithology or climate class numbers.
    template<class V,class Decode>
    static std::optional<float> Metric(const V& values,int scale,double x,double y,Decode decode){
        x=x*scale-.5;y=y*scale-.5;
        const int i=int(std::floor(x)),j=int(std::floor(y)),w=360*scale;
        const double u=x-i,v=y-j;
        double total=0.,mass=0.;
        for(int r=0;r<2;++r)for(int c=0;c<2;++c){
            const auto code=values[std::clamp(j+r,0,w/2-1)*w+(i+c+w)%w];
            if(!code)continue;
            const double weight=(c?u:1.-u)*(r?v:1.-v);
            total+=weight*decode(code);mass+=weight;
        }
        if(mass==0.)return {};
        return float(total/mass);
    }
    static size_t Cell(int scale,double x,double y){
        const int w=scale*360;
        return size_t(std::clamp(int(y*scale),0,w/2-1)*w+(int(x*scale)%w+w)%w);
    }
    std::optional<float> Depth(double x,double y)const{
        return Metric(ocean,5,x,y,[](auto code){return 10.*code;});
    }
    EarthEnvironment Query(double x,double y,uint8_t biome,EarthFacies soil,bool river)const{
        EarthEnvironment e;
        e.riverAxis=river;
        e.koppen=climate[Cell(12,x,y)];
        e.lithology=lithology[Cell(2,x,y)];
        if(biome==0)e.oceanDepthM=Depth(x,y);
        else if(biome!=16)e.rockDepthM=Metric(rock,20,x,y,[](int code){return .01*std::expm1((code-1)/20.);});
        e.Habitat(biome,soil);
        return e;
    }
};
}
