#pragma once
#include "Core.h"

namespace OASIS::Campus {
inline constexpr float TerritoryHalf=5000.f;
inline constexpr float EarthCurvature=-.5f/6371000.f;
inline constexpr float GroundY(float x,float z,bool curved){
    return curved?EarthCurvature*(x*x+z*z):0.f;
}
inline constexpr float OuterCenter=4550.f;
inline constexpr int Floors=30;
inline constexpr float Height=100.f, ProfileWidth=33.75f;

struct Site {
    char glyph;
    float x,z,widthScale,depth;
    // Cosine and sine of the yaw. Each front facade faces the continent.
    float c,s;
    constexpr float HalfX()const{return c*c*Width()*.5f+s*s*depth*.5f;}
    constexpr float HalfZ()const{return s*s*Width()*.5f+c*c*depth*.5f;}
    constexpr float Width()const{return ProfileWidth*widthScale;}
    XMFLOAT3 Point(float u,float y,float v)const{
        u=u*widthScale-Width()*.5f;v-=depth*.5f;
        return {x+c*u+s*v,y,z-s*u+c*v};
    }
    XMFLOAT3 Direction(XMFLOAT3 n)const{return {c*n.x+s*n.z,n.y,-s*n.x+c*n.z};}
};

// Dimensions from main's pilot, a, s-west, i and s-east building profiles.
inline constexpr std::array<Site,5> Sites{{
    {'O',0,0,1.f,15.12f,1,0},
    {'A',-OuterCenter,0,.98f,15.03f,0,-1},
    {'S',0,OuterCenter,.93f,15.42f,1,0},
    {'I',OuterCenter,0,.51f,15.12f,0,1},
    {'S',0,-OuterCenter,.94f,15.72f,-1,0},
}};
static_assert([]{
    for(const auto& site:Sites){
        const float x=site.x<0?-site.x:site.x,z=site.z<0?-site.z:site.z;
        if(x+site.HalfX()>=TerritoryHalf-300.f||z+site.HalfZ()>=TerritoryHalf-300.f)return false;
    }
    return true;
}());
// Independent approach-side pads around O. The conservative radius includes
// the lamp arm or fixture body as well as walking clearance.
struct PropPad { float x,z,radius; };
enum Pad : size_t {LampPad,HydrantPad,BikePad,BigRedPad,ShuttlePad};
inline constexpr std::array<PropPad,5> PropPads{{{-9.f,-19.f,2.f},{9.f,-20.f,1.5f},{2.8f,-20.f,2.5f},{-2.8f,-21.f,2.5f},{0.f,-12.8f,4.f}}};
static_assert([]{
    for(const auto& pad:PropPads)
        if(-pad.z<pad.radius+Sites.front().HalfZ())return false;
    for(size_t i=0;i<PropPads.size();++i)for(size_t j=0;j<i;++j){
        const float dx=PropPads[i].x-PropPads[j].x,dz=PropPads[i].z-PropPads[j].z;
        const float reach=PropPads[i].radius+PropPads[j].radius;
        if(dx*dx+dz*dz<=reach*reach)return false;
    }
    return true;
}());

inline constexpr XMFLOAT3 SpawnHead{0.f,1.72f,-Sites.front().depth*.5f-25.f};

struct Band {float left,right;};
inline std::array<Band,2> GlyphBands(char glyph,int floor){
    constexpr float w=ProfileWidth;
    if(floor<0||floor>=Floors)return {};
    if(glyph=='O'&&floor>=4&&floor<=26)return {{{0.f,11.3467f},{22.4033f,w}}};
    if(glyph=='S'){
        if(floor>=4&&floor<=12)return {{{w*.60f,w},{}}};
        if(floor>=18&&floor<=25)return {{{0.f,w*.40f},{}}};
    }
    if(glyph=='A'){
        const float inset=floor>=19?std::min(4.1f,float(floor-18)*.38f):0.f;
        if(floor<=8)return {{{0.f,w*.35f},{w*.65f,w}}};
        if(floor>=14&&floor<=24)return {{{inset,w*.425f},{w*.575f,w-inset}}};
        return {{{inset,w-inset},{}}};
    }
    return {{{0.f,w},{}}};
}
inline float Elevation(int floor){return std::round(1000.f*Height*float(floor)/float(Floors))/1000.f;}

inline bool AllowsTree(float x,float z,float canopyReach){
    for(const auto& site:Sites){
        const float dx=std::max(0.f,std::abs(x-site.x)-site.HalfX());
        const float dz=std::max(0.f,std::abs(z-site.z)-site.HalfZ());
        if(dx*dx+dz*dz<canopyReach*canopyReach)return false;
    }
    for(const auto& pad:PropPads){
        const float dx=x-pad.x,dz=z-pad.z,reach=canopyReach+pad.radius;
        if(dx*dx+dz*dz<reach*reach)return false;
    }
    const float dx=x-SpawnHead.x,dz=z-SpawnHead.z;
    return dx*dx+dz*dz>36.f;
}
}
