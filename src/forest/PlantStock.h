#pragma once
#include "PlantAddress.h"
#include "../core/PlanetSurface.h"

namespace OASIS::Forest {
// Orient the existing botanical lattice along the dominant surface normal.
// These are rotations of recipe coordinates only. Ownership remains in XYZ.
struct PlantStock {
    Planet body;
    double left{},front{},step{};
    static int Face(WorldPoint v){
        const double x=std::abs(v.x),y=std::abs(v.y),z=std::abs(v.z);
        if(y>=x&&y>=z)return v.y>=0?0:1;
        if(x>=z)return v.x>=0?2:3;
        return v.z>=0?4:5;
    }
    static WorldPoint Local(WorldPoint v,int face){
        switch(face){
        case 1:return {v.x,-v.y,-v.z};
        case 2:return {-v.y,v.x,v.z};
        case 3:return {v.y,-v.x,v.z};
        case 4:return {v.x,v.z,-v.y};
        case 5:return {v.x,-v.z,v.y};
        default:return v;
        }
    }
    static WorldPoint Global(WorldPoint v,int face){return Local(v,face<2?face:face^1);}
    double Width()const{return step*PageWidth;}
    WorldPoint Origin()const{return {left,body.center.y+Planet::Radius-Width(),front};}
    WorldPoint Center(GpuTileKey key)const{return Origin()+key.Center(Width());}
    GpuTileKey Box(WorldPoint p,int face)const{return GpuTileKey::At(p-Origin(),Width(),face);}
    // Ownership is determined before jitter and grading. Every family in
    // the same cell therefore has one address even on a page boundary.
    std::optional<GpuTileKey> Owner(int x,int z,int face)const{
        const double u=left+(double(x)+.5)*step-body.center.x;
        const double v=front+(double(z)+.5)*step-body.center.z;
        const double h2=Planet::Radius*Planet::Radius-u*u-v*v;
        if(h2<std::max(u*u,v*v))return {};
        const auto d=Global({u,std::sqrt(h2),v},face);
        if(Face(d)!=face)return {};
        return Box(body.center+d,face);
    }
    PlantPage Page(GpuTileKey key)const{
        const auto p=Local(Center(key)-body.center,key.layer)+body.center;
        const int x=int(SectorIndex(p.x-left,Width()))*PageWidth;
        const int z=int(SectorIndex(p.z-front,Width()))*PageWidth;
        return {x,z,PageWidth,PageWidth,{},key,Center(key)};
    }
    std::vector<GpuTileKey> Contacts(WorldPoint viewer)const{
        // Keep the adjacent recipe cells around the body in every direction.
        if(std::abs((viewer-body.center).Length()-Planet::Radius)>Width())return {};
        return Request(viewer,Width()+std::sqrt(3.)*step);
    }
    std::vector<GpuTileKey> Request(WorldPoint viewer,double arc)const{
        const auto surface=body.Surface(viewer);
        const auto d=surface-body.center;
        const double r=2.*Planet::Radius*std::sin(arc/(2.*Planet::Radius));
        const auto width=Width();
        const auto sq=[](double x){return x*x;};
        std::vector<GpuTileKey> keys;
        for(int face=0;face<6;++face){
            const auto p=Local(d,face);
            if(p.y+r<std::max(std::abs(p.x),std::abs(p.z))-r)continue;
            const double u0=left-body.center.x,v0=front-body.center.z;
            const auto x0=SectorIndex(p.x-r-u0,width),x1=SectorIndex(p.x+r-u0,width);
            const auto z0=SectorIndex(p.z-r-v0,width),z1=SectorIndex(p.z+r-v0,width);
            for(auto z=z0;z<=z1;++z)for(auto x=x0;x<=x1;++x){
                const double a=u0+double(x)*width,b=v0+double(z)*width;
                const double dx=p.x-std::clamp(p.x,a,a+width),dz=p.z-std::clamp(p.z,b,b+width);
                if(sq(dx)+sq(dz)>sq(r))continue;
                const auto closest=[&](double v){return sq(std::clamp(0.,v+.5*step,v+width-.5*step));};
                const auto farthest=[&](double v){return std::max(sq(v),sq(v+width));};
                const double upper=sq(Planet::Radius)-closest(a)-closest(b);
                if(upper<std::max(closest(a),closest(b)))continue;
                const double lower=sq(Planet::Radius)-farthest(a)-farthest(b);
                const double dy=std::sqrt(std::max(0.,sq(r)-sq(dx)-sq(dz)));
                const double low=std::max(p.y-dy,std::sqrt(std::max(0.,lower)));
                const double high=std::min(p.y+dy,std::sqrt(upper));
                if(high<low)continue;
                // The planet radius and campus half-width are whole multiples
                // of this producer's page width on each rotated axis.
                for(auto j=SectorIndex(low,width);j<=SectorIndex(high,width);++j){
                    const auto mid=WorldPoint{a+width*.5,(double(j)+.5)*width,b+width*.5};
                    keys.push_back(Box(body.center+Global(mid,face),face));
                }
            }
        }
        return keys;
    }
};
}
