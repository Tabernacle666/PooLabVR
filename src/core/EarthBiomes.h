#pragma once
#include <array>
#include <cstdint>

namespace OASIS {
enum class EarthBed { Sable, Neige, Eau, Terre, BoueAmusante, BoueFatale, Herbe, Mousse, Strand, Scree, Outcrop };
struct EarthStyle {
    unsigned id;
    uint32_t rgb;
    EarthBed bed;
};
inline constexpr EarthStyle EarthBiomes[]{
#define BIOME(id,rgb,bed) {id,rgb,EarthBed::bed},
#include "EarthBiomes.inc"
#undef BIOME
    {17,0x724F35,EarthBed::BoueAmusante} // Montreal's local two-mud overlay
};
static_assert([]{
    if(std::size(EarthBiomes)!=18)return false;
    for(unsigned i=0;i<std::size(EarthBiomes);++i)if(EarthBiomes[i].id!=i)return false;
    return true;
}());
// Match the linear 8-bit cartography and shader palette.
constexpr uint8_t EarthLinearByte(uint32_t value){
    const double c=(value&255u)/255.;
    return uint8_t(.5+255.*c*(c*(.305306011*c+.682171111)+.012522878));
}
}
