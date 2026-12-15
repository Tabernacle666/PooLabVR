#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace OASIS::Paper {

// A physical leaf interval at each longitudinal sample, expressed in its
// original printed coordinates. The split conserves both pieces exactly.
template<std::size_t Columns> struct Contour {
    std::array<float,Columns+1> low{},high{};
};
struct Pull {
    float gripY{},outward{},vertical{},normal{};
    uint32_t seed{};
};
template<std::size_t Columns>
struct Split {
    Contour<Columns> remaining,fragment;
    float gripU{},gripY{};
};
template<std::size_t Columns>
Split<Columns> Corner(float width,float halfHeight,const Pull& pull,float fibreScale=1.f) {
    Split<Columns> result{};
    const float gripMargin=std::min(.002f,halfHeight*.1f);
    const float gy=std::clamp(pull.gripY,-halfHeight+gripMargin,halfHeight-gripMargin);
    // A corner originates on the side actually pulled. A central grasp can
    // tear towards either end according to the in-plane traction.
    const float side=std::abs(gy)>.014f?(gy<0.f?-1.f:1.f):
        (pull.vertical<0.f?-1.f:1.f);
    const float edge=side*halfHeight;
    const float outward=std::max(0.f,pull.outward);
    const float vertical=std::abs(pull.vertical);
    const float reach=std::hypot(outward,std::hypot(vertical,.6f*pull.normal));
    const float bite=std::clamp(.022f+.62f*reach+.22f*vertical,std::min(.024f,width*.30f),width*.86f);
    const float start=1.f-bite/width;
    const float endMargin=std::min(.003f,halfHeight*.15f);
    const float end=std::clamp(gy-side*(.009f+.17f*outward),
                               -halfHeight+endMargin,halfHeight-endMargin);
    const float skew=std::clamp(pull.vertical/(.025f+reach),-.85f,.85f);
    const float phase=float(pull.seed%8191u)*.731f;
    for(std::size_t c=0;c<=Columns;++c){
        const float u=float(c)/float(Columns);
        const float q=std::clamp((u-start)/(1.f-start),0.f,1.f);
        const float curve=q+skew*.22f*q*(1.f-q);
        const float fibre=std::sin(97.f*u+phase)*.00145f+
                          std::sin(231.f*u-phase)*.00075f;
        const float seam=std::clamp(std::lerp(edge,end,curve)+
            fibre*fibreScale*std::sin(3.14159265358979323846f*q),-halfHeight,halfHeight);
        if(side<0.f){
            result.remaining.low[c]=seam;result.remaining.high[c]=halfHeight;
            result.fragment.low[c]=-halfHeight;result.fragment.high[c]=seam;
        }else{
            result.remaining.low[c]=-halfHeight;result.remaining.high[c]=seam;
            result.fragment.low[c]=seam;result.fragment.high[c]=halfHeight;
        }
    }
    result.gripU=.985f;
    const auto c=std::min(Columns,std::size_t(std::lround(result.gripU*Columns)));
    result.gripY=std::clamp(gy,result.fragment.low[c],result.fragment.high[c]);
    return result;
}
}
