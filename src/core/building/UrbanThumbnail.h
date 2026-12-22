#pragma once
#include "UrbanRecipes.h"
#include <limits>

namespace OASIS::Buildings::Urban {
inline constexpr unsigned ThumbWidth=96,ThumbHeight=48;
using Thumbnail=std::array<uint32_t,ThumbWidth*ThumbHeight/4>;
// Small orthographic material-colored raster of the actual procedural parts.
// No per-model picture, offscreen GPU scene, texture allocation or readback.
inline Thumbnail MakeThumbnail(uint32_t recipe){
    Thumbnail result{};
    const auto d=Define(recipe,1);
    struct P {float x,y,z;};
    auto project=[](Point p){return P{.8f*p.x+.6f*p.z,.30f*p.x-.866f*p.y-.40f*p.z,.52f*p.x+.5f*p.y-.69f*p.z};};
    const auto center=project({d.width*.5f,d.height*.5f,d.depth*.5f});
    const float scale=std::min((ThumbWidth-6.f)/(.8f*d.width+.6f*d.depth),
        (ThumbHeight-6.f)/(.30f*d.width+.866f*d.height+.40f*d.depth));
    auto screen=[&](Point p){auto v=project(p);v.x=(v.x-center.x)*scale+ThumbWidth*.5f;v.y=(v.y-center.y)*scale+ThumbHeight*.5f;return v;};
    std::array<float,ThumbWidth*ThumbHeight> depth;depth.fill(-std::numeric_limits<float>::infinity());
    auto color=[](Material m,float shade){
        std::array<float,3> rgb;
        switch(m){
        case Material::Glass:rgb={.35f,.56f,.67f};break;
        case Material::Concrete:rgb={.69f,.67f,.60f};break;
        case Material::Metal:rgb={.42f,.47f,.50f};break;
        case Material::Wood:rgb={.67f,.40f,.21f};break;
        case Material::Wall:rgb={.92f,.89f,.82f};break;
        case Material::Sand:rgb={.85f,.70f,.46f};break;
        case Material::Cherry:rgb={.65f,.26f,.19f};break;
        case Material::Sage:rgb={.59f,.71f,.44f};break;
        case Material::Mist:rgb={.60f,.71f,.81f};break;
        case Material::Lilac:rgb={.69f,.54f,.75f};break;
        default:rgb={.72f,.68f,.61f};break;
        }
        auto q=[&](float f,int n){return unsigned(std::clamp(int(std::lround(f*shade*n)),0,n));};
        return std::max(1u,(q(rgb[0],7)<<5)|(q(rgb[1],7)<<2)|q(rgb[2],3));
    };
    auto tri=[&](P a,P b,P c,unsigned col){
        const float area=(b.x-a.x)*(c.y-a.y)-(b.y-a.y)*(c.x-a.x);
        if(std::abs(area)<1.e-5f)return;
        const int l=std::max(0,int(std::floor(std::min({a.x,b.x,c.x})))),r=std::min(int(ThumbWidth)-1,int(std::ceil(std::max({a.x,b.x,c.x}))));
        const int t=std::max(0,int(std::floor(std::min({a.y,b.y,c.y})))),bottom=std::min(int(ThumbHeight)-1,int(std::ceil(std::max({a.y,b.y,c.y}))));
        for(int y=t;y<=bottom;++y)for(int x=l;x<=r;++x){
            const float px=x+.5f-a.x,py=y+.5f-a.y;
            const float u=(px*(c.y-a.y)-py*(c.x-a.x))/area;
            const float v=((b.x-a.x)*py-(b.y-a.y)*px)/area;
            if(u<0||v<0||u+v>1.f)continue;
            const float z=a.z+u*(b.z-a.z)+v*(c.z-a.z);
            unsigned i=unsigned(y)*ThumbWidth+unsigned(x);
            if(z<depth[i])continue;depth[i]=z;
            unsigned shift=8u*(i%4u);result[i/4u]=(result[i/4u]&~(255u<<shift))|(col<<shift);
        }
    };
    for(int floor=0;floor<d.floors;++floor)for(const auto& part:BuildRecipeSector(d,floor).parts){
        const auto& b=part.bounds;std::array<P,8> p;
        for(unsigned i=0;i<8;++i)p[i]=screen({i&1?b.hi.x:b.lo.x,i&2?b.hi.y:b.lo.y,i&4?b.hi.z:b.lo.z});
        const auto quad=[&](unsigned a,unsigned b,unsigned c,unsigned e,float shade){
            const auto k=color(part.material,shade);tri(p[a],p[b],p[c],k);tri(p[a],p[c],p[e],k);
        };
        quad(1,3,7,5,.77f);quad(2,3,7,6,1.f);quad(0,1,3,2,.90f);
    }
    return result;
}
}
