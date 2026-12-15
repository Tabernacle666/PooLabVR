#pragma once
#include <cmath>
#include <locale>
#include <sstream>
#include <string>
#include <string_view>

namespace OASIS::Paper {
// Dimensions describe the printed leaf, not the cover or a mesh scale.
// All dimensions are in metres. Typography is composed separately.
struct Format {
    float width=.171f,height=.2356f,overhangX=.006f,overhangY=.0037f;
    constexpr float HalfHeight()const{return height*.5f;}
    constexpr float CoverWidth()const{return width+overhangX;}
    constexpr float CoverHeight()const{return height+2.f*overhangY;}
    constexpr float GripX()const{return -width*(.079f/.171f);}
    constexpr float Edge()const{return width*(.158f/.171f);}
    constexpr float PaperArea()const{return width*height;}
    constexpr bool operator==(const Format&)const=default;
};
inline bool ValidFormat(const Format& f){
    return std::isfinite(f.width)&&f.width>0&&std::isfinite(f.height)&&f.height>0&&
           std::isfinite(f.overhangX)&&f.overhangX>=0&&std::isfinite(f.overhangY)&&f.overhangY>=0&&
           std::isfinite(f.CoverWidth())&&std::isfinite(f.CoverHeight())&&std::isfinite(f.PaperArea());
}
inline bool ReadFormat(Format& format,std::string_view line){
    Format f;
    std::istringstream input{std::string(line)};
    input.imbue(std::locale::classic());std::string extra;
    if(!(input>>f.width>>f.height>>f.overhangX>>f.overhangY)||(input>>extra)||!ValidFormat(f))return false;
    format=f;return true;
}
}
