#pragma once
// Post-cut topology metadata only: no vertex generation, clipping or BSP.
// A conservative planar separation certificate: every input triangle lies
// wholly on one side of a positive gap, with opposing generated caps at
// both boundaries. Unproven/nonplanar splits remain one assembly.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <numeric>
#include <set>
#include <utility>
#include <vector>
namespace oasis::lamp {
struct Point {double x{},y{},z{};};
inline double dot(Point a,Point b){return a.x*b.x+a.y*b.y+a.z*b.z;}
inline Point scale(Point p,double s){return {p.x*s,p.y*s,p.z*s};}
struct Face {std::array<Point,3> p;Point normal;bool cap{};uint32_t sourceId{UINT32_MAX};};
using Group=std::vector<uint32_t>;
inline std::vector<Group> partition(const std::vector<Face>& faces){
    if(faces.empty()||faces.size()>std::numeric_limits<uint32_t>::max())return {};
    double magnitude=1.;
    for(const auto& f:faces)for(const auto& p:f.p){
        if(!std::isfinite(p.x)||!std::isfinite(p.y)||!std::isfinite(p.z))return {};
        magnitude=std::max({magnitude,std::abs(p.x),std::abs(p.y),std::abs(p.z)});
    }
    // The source is float32 world-space GPU geometry. Do not certify a
    // separation smaller than its representable positional uncertainty.
    const double eps=std::max(.00005,4.*std::numeric_limits<float>::epsilon()*magnitude);
    const double boundary=4.*eps;
    std::vector<Point> directions{{1,0,0},{0,1,0},{0,0,1}};
    std::set<std::array<int32_t,3>> keys{{10000,0,0},{0,10000,0},{0,0,10000}};
    std::vector<Point> normals(faces.size());
    for(uint32_t i=0;i<faces.size();++i){
        if(!faces[i].cap)continue;
        const auto n=faces[i].normal;const double len=std::sqrt(dot(n,n));
        if(!std::isfinite(len)||len<1.e-9)continue;
        normals[i]=scale(n,1./len);
        auto u=normals[i];
        if(u.x< -1.e-6||(std::abs(u.x)<=1.e-6&&(u.y< -1.e-6||(std::abs(u.y)<=1.e-6&&u.z<0))))u=scale(u,-1.);
        const std::array<int32_t,3> key{int32_t(std::lround(u.x*10000.)),int32_t(std::lround(u.y*10000.)),int32_t(std::lround(u.z*10000.))};
        if(keys.insert(key).second)directions.push_back(u);
    }
    struct Interval {double lo,hi;uint32_t face;int cap;};
    std::vector<Group> todo(1),out;
    todo.front().resize(faces.size());std::iota(todo.front().begin(),todo.front().end(),0u);
    while(!todo.empty()){
        auto group=std::move(todo.back());todo.pop_back();
        bool split=false;
        for(const auto& d:directions){
            bool positive=false,negative=false;
            for(auto i:group){const auto n=dot(normals[i],d);positive|=n>.9;negative|=n<-.9;}
            if(!positive||!negative)continue;
            std::vector<Interval> spans;spans.reserve(group.size());
            for(auto i:group){
                const auto& f=faces[i];const double a=dot(f.p[0],d),b=dot(f.p[1],d),c=dot(f.p[2],d);
                const double n=dot(normals[i],d);
                spans.push_back({std::min({a,b,c}),std::max({a,b,c}),i,n>.9?1:n<-.9?-1:0});
            }
            std::sort(spans.begin(),spans.end(),[](const Interval& a,const Interval& b){
                return a.lo!=b.lo?a.lo<b.lo:a.hi!=b.hi?a.hi<b.hi:a.face<b.face;
            });
            const double inf=std::numeric_limits<double>::infinity();
            std::vector<double> rightCap(spans.size()+1,inf);
            for(size_t i=spans.size();i-->0;)
                rightCap[i]=spans[i].cap==-1?std::min(spans[i].lo,rightCap[i+1]):rightCap[i+1];
            double end=-inf,leftCap=-inf;
            for(size_t i=0;i+1<spans.size();++i){
                end=std::max(end,spans[i].hi);
                if(spans[i].cap==1)leftCap=std::max(leftCap,spans[i].hi);
                const double start=spans[i+1].lo;
                if(start-end<=eps||end-leftCap>boundary||rightCap[i+1]-start>boundary)continue;
                Group lo,hi;lo.reserve(i+1);hi.reserve(spans.size()-i-1);
                for(size_t j=0;j<spans.size();++j)(j<=i?lo:hi).push_back(spans[j].face);
                todo.push_back(std::move(hi));todo.push_back(std::move(lo));split=true;break;
            }
            if(split)break;
        }
        if(!split){std::sort(group.begin(),group.end());out.push_back(std::move(group));}
    }
    return out;
}
}
