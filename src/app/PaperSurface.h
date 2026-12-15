#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

namespace OASIS::Paper {
struct Point {float x{},y{};};
using Triangle=std::array<Point,3>;
using Surface=std::vector<Triangle>;
inline Point operator+(Point a,Point b){return {a.x+b.x,a.y+b.y};}
inline Point operator-(Point a,Point b){return {a.x-b.x,a.y-b.y};}
inline Point operator*(Point a,float s){return {a.x*s,a.y*s};}
inline float Dot(Point a,Point b){return a.x*b.x+a.y*b.y;}
inline float Cross(Point a,Point b){return a.x*b.y-a.y*b.x;}
inline float Area(const Triangle& t){return .5f*std::abs(Cross(t[1]-t[0],t[2]-t[0]));}
inline float Area(const Surface& s){float a=0;for(const auto& t:s)a+=Area(t);return a;}
inline bool Contains(const Surface& s,Point p){
    for(const auto& t:s){
        const float a=Cross(t[1]-t[0],p-t[0]),b=Cross(t[2]-t[1],p-t[1]),c=Cross(t[0]-t[2],p-t[2]);
        if((a>=-1.e-9f&&b>=-1.e-9f&&c>=-1.e-9f)||(a<=1.e-9f&&b<=1.e-9f&&c<=1.e-9f))return true;
    }
    return false;
}
inline void Add(Surface& s,Triangle t){
    if(Area(t)>1.e-11f){
        if(Cross(t[1]-t[0],t[2]-t[0])<0)std::swap(t[1],t[2]);
        s.push_back(t);
    }
}
}
