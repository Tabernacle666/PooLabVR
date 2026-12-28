#pragma once
#include "../core/Lamar.h"
#include "../core/MeadowWind.h"
#include <cstdint>

namespace OASIS::Forest::Grass {
inline constexpr unsigned TuftCount=9600u,BladesPerTuft=5u;
inline constexpr float CellSize=10.f;
// Sample the short wind scale (the existing 0.29 rad/m component) at
// intervals no longer than its inverse wavenumber. Use the first dyadic
// subdivision that resolves it and preserves the exact root count.
inline constexpr unsigned Across=[]{
    unsigned n=1;
    while(CellSize*MeadowShort>float(n))n*=2;
    return n;
}();
inline constexpr unsigned Patches=Across*Across;
static_assert(TuftCount%Patches==0);
struct Layout {
    bool meadow{};
    constexpr unsigned Side()const{return meadow?Across:1u;}
    constexpr unsigned Count()const{return Side()*Side();}
    constexpr unsigned Tufts()const{return TuftCount/Count();}
    constexpr float Step()const{return CellSize/float(Side());}
    constexpr float HalfExtent()const{return meadow?Step():CellSize*.5f;}
    constexpr double Offset(unsigned index)const{return (index+.5)*Step()-CellSize*.5;}
    constexpr unsigned Ordinal(unsigned cell,unsigned patch)const{return cell*Count()+patch;}
};
// Both fauna stations run the same world recipe, including travel between
// them. Legacy saves/benchmarks keep their original one-source addresses.
inline Layout ActiveLayout(){return {Lamar::population!=0};}
}
