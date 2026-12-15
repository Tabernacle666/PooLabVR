#include "../src/app/BookFormat.h"
#include "../src/app/BookGesture.h"
#include "../src/app/PaperFracture.h"
#include <cassert>

using namespace OASIS;
int main(){
    using Paper::Format;
    const Format source{};
    assert(std::abs(source.CoverWidth()-.177f)<1.e-6f);
    assert(std::abs(source.CoverHeight()-.243f)<1.e-6f);
    for(const auto format:{Format{.105f,.170f,.003f,.002f},source,Format{.245f,.320f,.006f,.004f},
                           Format{.020f,.030f,.001f,.001f}}){
        assert(Paper::ValidFormat(format));
        BookGesture g;g.format=format;g.held=g.reading=true;g.opening=1.f;
        auto step=[&](float x,bool pinch,bool firm=false){
            return g.Turn(x,0,0,true,pinch,true,1,-1,true,firm,.02f);
        };
        step(0,false);
        assert(step(format.Edge(),true)==BookGesture::Sound::LiftCorner);
        for(int i=0;i<30;++i)assert(step(-format.Edge(),true)!=BookGesture::Sound::Tear);
        for(int i=0;i<80;++i)step(-format.Edge(),false);
        assert(g.spread==1);
        const auto cut=Paper::Corner<128>(format.width,format.HalfHeight(),
            {format.HalfHeight()*.7f,.04f,.025f,.015f,42u});
        for(unsigned c=0;c<=128;++c){
            assert(cut.remaining.high[c]>=cut.remaining.low[c]);
            assert(cut.fragment.high[c]>=cut.fragment.low[c]);
            assert(std::abs(cut.remaining.high[c]-cut.remaining.low[c]+
                cut.fragment.high[c]-cut.fragment.low[c]-format.height)<1.e-6f);
        }
    }
    Format custom;
    assert(Paper::ReadFormat(custom,"0.105 0.17 0.003 0.002"));
    assert(custom.width==.105f&&custom.height==.17f);
    assert(!Paper::ReadFormat(custom,"0 0.17 0 0"));
    assert(!Paper::ReadFormat(custom,"0.2 0.3 0 0 extra"));
}
