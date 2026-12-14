#pragma once
#include "PlantAddress.h"
#include "../core/PlanetSurface.h"

namespace OASIS::Forest {
// The campus recipe grows on the upper branch of the terrain. Use the chord
// of the requested arc to reject whole pages, including their height range.
struct PlantStock {
    Planet body;
    double left{},front{},step{};
    std::vector<GpuTileKey> Request(WorldPoint viewer,double arc=PlanetSurface::Stock)const{
        const auto p=body.Surface(viewer);
        const double r=2.*Planet::Radius*std::sin(arc/(2.*Planet::Radius));
        std::vector<GpuTileKey> keys;
        if(p.y+r<body.center.y)return keys;
        const double width=step*PageWidth;
        const auto x0=SectorIndex(p.x-r-left,width),x1=SectorIndex(p.x+r-left,width);
        const auto z0=SectorIndex(p.z-r-front,width),z1=SectorIndex(p.z+r-front,width);
        const auto sq=[](double x){return x*x;};
        for(auto z=z0;z<=z1;++z)for(auto x=x0;x<=x1;++x){
            const double a=left+double(x)*width,b=front+double(z)*width;
            const double dx=p.x-std::clamp(p.x,a,a+width),dz=p.z-std::clamp(p.z,b,b+width);
            if(sq(dx)+sq(dz)>sq(r))continue;
            const auto closest=[&](double v,double c){return sq(c-std::clamp(c,v,v+width));};
            const auto farthest=[&](double v,double c){return std::max(sq(v-c),sq(v+width-c));};
            const auto c=body.center;
            const double upper=sq(Planet::Radius)-closest(a,c.x)-closest(b,c.z);
            if(upper<0.)continue;
            const double lower=sq(Planet::Radius)-farthest(a,c.x)-farthest(b,c.z);
            const double dy=p.y-c.y-std::clamp(p.y-c.y,std::sqrt(std::max(0.,lower)),std::sqrt(upper));
            if(sq(dx)+sq(dz)+sq(dy)<=sq(r))keys.push_back({x,z});
        }
        return keys;
    }
};
}
