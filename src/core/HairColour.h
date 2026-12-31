#pragma once
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
namespace OASIS::Hair02 {
struct HairColour {
    struct Ramp {const char* name;unsigned base,low,high;};
    // Artist swatches in sRGB. The first entry keeps Lara17's four original
    // browns when the variation control is at zero.
    static constexpr Ramp ramps[]={
        {"BRUN",0x44271c,0x3d1c0d,0xe2a44c},
        {"BLOND",0xdcb87b,0x925722,0xfff3d5},
        {"ROUX",0xb94e25,0x651b16,0xffb054},
        {"ROUGE",0xba1430,0x540027,0xff703c},
        {"ROSE",0xd95995,0x872459,0xffd1e0},
        {"VIOLET",0x7b39c7,0xff2400,0xafdfff},
        {"BLEU",0x315db6,0x201252,0x7be9ff},
        {"TURQUOISE",0x139f9b,0x103e7d,0x9effed},
        {"VERT",0x368351,0x0c3831,0xb4e754},
        {"ARGENT",0xb5bdc9,0x43465c,0xf4fcff},
        {"NOIR",0x17151c,0x080711,0x443a56}
    };
    static constexpr unsigned original[]={0x301911,0x372016,0x44271c,0x532e1d};
    static constexpr int steps=10,neutral=steps/2;
    // Exposure is in thirds of a photographic stop either side of zero.
    static constexpr int thirds=3,zeroEV=2*thirds;
    std::atomic_uint hue{0},shade{neutral},variation{0},coherence{0},gloss{0},exposure{zeroEV};
    using RGB=std::array<float,3>;
    static RGB swatch(unsigned hex,int value){
        RGB out{};
        for(unsigned i=0;i<3;i++){
            float s=float((hex>>(16-8*i))&255);
            out[i]=std::lerp(s,value<neutral?0.f:255.f,float(std::abs(value-neutral))/steps);
        }
        return out;
    }
    std::array<RGB,6> palette()const{
        unsigned h=hue.load(),v=shade.load();
        auto& ramp=ramps[h];
        std::array<RGB,6> out{};
        for(unsigned i=0;i<4;i++)out[i]=swatch(h?ramp.base:original[i],v);
        out[4]=swatch(ramp.low,v);out[5]=swatch(ramp.high,v);
        return out;
    }
};
inline HairColour colour;
}
