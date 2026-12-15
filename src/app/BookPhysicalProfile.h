#pragma once
#include <algorithm>
#include "BookFormat.h"
#include "BookMaterials.h"

namespace OASIS::Paper {
struct Profile {
    Format format{};
    Stock stock{};
    Binding binding{};
    float depth=.019f;
    bool complete{};
    float ClosedThickness()const{return depth+2.f*binding.boardThickness;}
    float Thickness(int left,int leaves)const{
        if(complete)return stock.caliper*(1.f+float(left));
        const float fraction=float(left)/float(std::max(1,leaves));
        return depth*(.035f+.93f*std::clamp(fraction,0.f,1.f));
    }
    float RestHeight()const{return depth+binding.boardThickness+.0015f;}
};
struct LeafScale {
    float x{},y{},z{};
};
inline LeafScale ScaleLeaf(const Format& source,float sourceCaliper,const Profile& target){
    return {target.format.width/source.width,target.format.height/source.height,
            target.stock.caliper/sourceCaliper};
}
inline bool ShelfOverlap(float ax,float ay,float ah,float ad,
                         float bx,float by,float bh,float bd){
    // Compare the support plane rather than the centre height; tall and
    // short books on the same shelf occupy the same lateral interval.
    return std::abs((ay-ah*.5f)-(by-bh*.5f))<.008f&&
           std::abs(ax-bx)<.5f*(ad+bd)+.006f;
}
}
