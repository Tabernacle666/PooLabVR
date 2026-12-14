// Standalone numerical test: c++ -std=c++20 tests/PaperFractureTest.cpp && ./a.out
#include "../src/app/PaperFracture.h"
#include <cassert>
#include <cmath>

int main(){
    constexpr unsigned n=128;
    constexpr float w=.171f,h=.1178f;
    using namespace OASIS::Paper;
    for(int i=0;i<1000;++i){
        const Pull pull{std::lerp(-h,h,float(i%73)/72.f),
            .001f*float(i%127),.001f*float(i%151-75),
            .001f*float(i%97-48),uint32_t(i)};
        const auto cut=Corner<n>(w,h,pull);
        for(unsigned c=0;c<=n;++c){
            const auto a=cut.remaining.low[c],b=cut.remaining.high[c];
            const auto d=cut.fragment.low[c],e=cut.fragment.high[c];
            assert(a>=-h&&b<=h&&d>=-h&&e<=h&&b>=a&&e>=d);
            assert(std::abs((b-a)+(e-d)-2*h)<1.e-6f);
            assert(std::min(a,d)==-h&&std::max(b,e)==h);
            assert(std::min(std::abs(a-e),std::abs(b-d))<1.e-6f);
        }
        assert(cut.fragment.low[0]==cut.fragment.high[0]);
        assert(cut.fragment.high[n]-cut.fragment.low[n]>.001f);
    }
    const auto a=Corner<n>(w,h,{-.07f,.03f,-.04f,0.f,1u});
    const auto b=Corner<n>(w,h,{.08f,.10f,.04f,.02f,2u});
    assert(a.remaining.low[n]>-h&&b.remaining.high[n]<h);
    assert(a.fragment.low!=b.fragment.low);
}
