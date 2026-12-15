#include "../src/app/PaperFlight.h"
#include <cassert>
using namespace OASIS::Paper;
int main(){
    constexpr float w=.171f,h=.2356f;
    Surface s;
    Add(s,{{{0,0},{w,0},{w,h}}});Add(s,{{{0,0},{w,h},{0,h}}});
    const auto m=Measure(s);
    assert(std::abs(m.area-w*h)<1.e-7f);
    assert(std::abs(m.mass-.085f*w*h)<1.e-8f);
    assert(std::abs(m.centre.x-w/2)<1.e-7f&&std::abs(m.centre.y-h/2)<1.e-7f);
    assert(std::abs(m.ix-m.mass*h*h/12)<1.e-8f);
    assert(std::abs(m.iy-m.mass*w*w/12)<1.e-8f);
    Surface left,right;
    Add(left,{{{0,0},{w/2,0},{w/2,h}}});Add(left,{{{0,0},{w/2,h},{0,h}}});
    Add(right,{{{w/2,0},{w,0},{w,h}}});Add(right,{{{w/2,0},{w,h},{w/2,h}}});
    const auto a=Measure(left),b=Measure(right);
    assert(std::abs(a.mass+b.mass-m.mass)<1.e-7f);
    assert(std::abs((a.centre.x*a.mass+b.centre.x*b.mass)/m.mass-m.centre.x)<1.e-6f);
    const Stock stock;
    const float k=DragCoefficient(m.area,m.mass,stock.normalDrag,stock);
    const float terminal=std::sqrt(9.81f/k);
    float v=0.f;
    for(unsigned i=0;i<1200;++i)v=DragSpeed(v+9.81f/240.f,k,1.f/240.f);
    assert(std::abs(v-terminal)<.05f);
    assert(DragSpeed(5.f,k,.05f)<5.f&&DragSpeed(-5.f,k,.05f)>-5.f);
    assert(DragSpeed(0.f,k,.05f)==0.f);
}
