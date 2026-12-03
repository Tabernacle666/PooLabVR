#pragma once
#include <algorithm>
#include <array>
#include <cmath>
namespace OASIS {
// CANOPY-02: physical leaf width (m) and count are independent of residence.
// The old botanical recipe is authoritative through 40 m. A stable per-tree
// transition replaces it between 40 and 112 m; no camera-facing billboards.
struct CanopyFoliagePolicy {
    static constexpr float Near=40.f, Join=112.f, Horizon=10000.f;
    static constexpr std::array<float,10> Sizes{.5f,1.f,2.f,3.f,5.f,8.f,16.f,32.f,64.f,128.f};
    static constexpr std::array<unsigned,8> Counts{1u,2u,4u,8u,16u,32u,64u,128u};
    bool on{true};
    float size112{1.5f},size10k{5.f},count112{32.f},count10k{1.f};
    bool operator==(const CanopyFoliagePolicy&)const=default;
    static CanopyFoliagePolicy Make(float enabled,float a,float b,float c,float d)noexcept{
        a=std::clamp(a,.5f,5.f);b=std::clamp(b,.5f,10.f);
        c=std::clamp(c,1.f,128.f);d=std::clamp(d,1.f,128.f);
        return {enabled>=.5f,a,std::max(a,b),c,std::min(c,d)};
    }
    static float Fade(float d)noexcept{
        const float t=std::clamp((d-Near)/(Join-Near),0.f,1.f);
        return t*t*(3.f-2.f*t);
    }
    static float Tail(float d)noexcept{
        return std::log1p(std::max(0.f,d-Join)/Join)/std::log(Horizon/Join);
    }
    float Size(float d)const noexcept{
        if(d<=Join)return std::lerp(.5f,size112,Fade(d));
        return size112+(size10k-size112)*Tail(d);
    }
    float Count(float d)const noexcept{
        if(d<=Join)return std::lerp(128.f,count112,Fade(d));
        return std::max(1.f,count112*std::pow(count10k/count112,Tail(d)));
    }
    bool Sparse(float d,float stable)const noexcept{
        return on&&d>Near&&(d>=Join||stable<Fade(d));
    }
    // Same deterministic quantile per specimen, no per-frame random.
    template<class T,size_t N> static unsigned Bin(const std::array<T,N>& a,float value,float stable)noexcept{
        if(value<=float(a.front()))return 0u;
        for(unsigned i=1;i<N;++i)if(value<=float(a[i])){
            const float t=(std::log(value)-std::log(float(a[i-1])))/std::log(float(a[i])/float(a[i-1]));
            return stable<t?i:i-1u;
        }
        return unsigned(N-1);
    }
    static float GraphDistance(float u)noexcept{
        u=std::clamp(u,0.f,1.f);
        return u<=.4f?std::lerp(Near,Join,u/.4f):Join*std::pow(Horizon/Join,(u-.4f)/.6f);
    }
};
}
