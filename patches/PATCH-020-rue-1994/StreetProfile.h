#pragma once

#include <algorithm>
#include <array>
#include <cmath>

namespace OASIS::VehicleLab {

struct StreetProfile {
    static constexpr float HalfLength=100.f;
    static constexpr float TileLength=10.f;
    static constexpr int TileCount=20;
    static constexpr float CenterOffset=24.f;
    static constexpr float EntryX=12.f;
    static constexpr float EntryHalfWidth=2.4f;
    static constexpr float EntryTransition=1.2f;
    static constexpr float CurbLine=4.f;
    static constexpr float SidewalkHeight=.183f;

    // Left to right looking east. The two short, steep strips form the curbs.
    // The last 20 cm on either side blend the verge back to the base terrain.
    static constexpr std::array Across{-9.66f,-9.46f,-5.96f,-4.16f,-4.f,0.f,4.f,4.16f,5.65f,5.85f};
    static constexpr std::array NormalHeights{.003f,.183f,.183f,.183f,.028f,.108f,.028f,.183f,.183f,.003f};
    static constexpr std::array EntryHeights{.003f,.015f,.064f,.041f,.028f,.108f,.028f,.183f,.183f,.003f};

    float x{},z{};
    static constexpr float Start(int tile) {return -HalfLength+tile*TileLength;}
    static float Entry(float s) {
        return std::clamp((EntryHalfWidth+EntryTransition-std::abs(s-EntryX))/EntryTransition,0.f,1.f);
    }
    static float NodeHeight(float s,std::size_t edge) {
        const float end=std::clamp((HalfLength-std::abs(s))/2.f,0.f,1.f);
        return std::lerp(.003f,std::lerp(NormalHeights[edge],EntryHeights[edge],Entry(s)),end);
    }
    static std::array<float,6> Breaks() {
        return {-HalfLength+2.f,EntryX-EntryHalfWidth-EntryTransition,EntryX-EntryHalfWidth,
                EntryX+EntryHalfWidth,EntryX+EntryHalfWidth+EntryTransition,HalfLength-2.f};
    }

    static float LocalHeight(float s,float across) {
        if(s<-HalfLength||s>HalfLength||across<Across.front()||across>Across.back())return 0.f;
        const auto pos=std::upper_bound(Across.begin(),Across.end(),across);
        const auto strip=std::min(std::size_t(pos-Across.begin()-1),Across.size()-2);
        const int tile=std::min(int((s+HalfLength)/TileLength),TileCount-1);
        float a=Start(tile),b=Start(tile+1);
        for(float split:Breaks()){
            if(split>a&&split<=s)a=split;
            if(split<b&&split>s)b=split;
        }
        const float u=(s-a)/(b-a);
        const float v=(across-Across[strip])/(Across[strip+1]-Across[strip]);
        const float h00=NodeHeight(a,strip),h01=NodeHeight(a,strip+1);
        const float h10=NodeHeight(b,strip),h11=NodeHeight(b,strip+1);
        // Same diagonal as the rendered quads.
        return v>=u?h00+v*(h01-h00)+u*(h11-h01):h00+u*(h10-h00)+v*(h11-h10);
    }
    float Height(double px,double pz) const {return LocalHeight(float(px-x),float(pz-z));}
    bool AllowsTree(float px,float pz,float radius) const {
        const float s=px-x,t=pz-z;
        return std::hypot(s-std::clamp(s,-HalfLength,HalfLength),
                          t-std::clamp(t,Across.front(),Across.back()))>=radius;
    }
};

}
