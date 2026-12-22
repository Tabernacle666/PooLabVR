#pragma once
#include <algorithm>
#include <cmath>

namespace OASIS {
// Shared by the triangle selector and analytic support selection. Work in
// output pixels, including asymmetric XR frusta. Never cull a weak particle
// on its own: many subpixel contributions can darken the same ray.
inline float Mg2FocalPixels(float width,float height,float horizontal,float vertical){
    return std::max(horizontal>.01f?width/horizontal:width*.5f,
                    vertical>.01f?height/vertical:height*.5f);
}
struct Mg2ViewMetric {
    float width{},height{},focal{},errorPixels{};
    float pixelSpan()const{return std::max({width,height,focal,1.f});}
};
}
