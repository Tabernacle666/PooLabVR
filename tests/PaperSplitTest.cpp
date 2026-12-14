#include "../src/app/PaperSplit.h"
#include <cassert>
using namespace OASIS::Paper;
int main(){
    Surface s;
    constexpr float w=.171f,h=.1178f;
    for(unsigned i=0;i<128;++i){
        float a=w*i/128,b=w*(i+1)/128;
        Add(s,{{{a,-h},{b,-h},{b,h}}});
        Add(s,{{{a,-h},{b,h},{a,h}}});
    }
    const float original=Area(s);
    for(unsigned i=0;i<100;++i){
        Point a{.014f,-.09f+.001f*i},b{.153f,.08f-.001f*i};
        auto split=Divide(s,a,b,i);
        assert(Contains(split.side[0],a)&&Contains(split.side[1],b));
        assert(std::abs(Area(split.side[0])+Area(split.side[1])-original)<1.e-6f);
        auto sub=Divide(split.side[0],{.012f,-.09f},{.032f,.09f},i+100);
        assert(!sub.side[0].empty()&&!sub.side[1].empty());
        assert(std::abs(Area(sub.side[0])+Area(sub.side[1])-Area(split.side[0]))<1.e-6f);
    }
}
