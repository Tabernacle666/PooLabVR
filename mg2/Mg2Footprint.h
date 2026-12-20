#pragma once
#include <algorithm>


namespace OASIS::MG2 {
// One square grid on a plane perpendicular to the view. Keep the four inputs
// independent: extra transparent sheets are instances of the same base mesh.
// Coverage is an analytic area, not a GPU counter of fragment invocations.
struct Footprint {
    unsigned grid{}, materialPasses{}, layers{};
    float halfNdc{};
    unsigned baseTriangles()const{return 2*grid*grid;}
    unsigned triangles()const{return baseTriangles()*layers;}
    double area(float x,float y)const{
        auto span=[&](float c){return std::max(0.f,std::min(1.f,c+halfNdc)-std::max(-1.f,c-halfNdc));};
        return .25*span(x)*span(y);
    }
    double pixels(unsigned w,unsigned h,float x,float y)const{return area(x,y)*w*h;}
};
}
