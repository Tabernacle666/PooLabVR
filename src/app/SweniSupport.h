#pragma once
#include "PlanetSurface.h"

namespace OASIS::Sweni {
// Spatial index over the native planet's support faces. A central projection
// maps each ray to one point and each face to one triangle. The height still
// comes from the original 3D plane. Nothing here enters the render scene.
class Support {
    static constexpr int half=84,side=half*2;
    static constexpr double step=4.;
    struct Face {P a,b,c;double inv;WorldPoint normal;double distance;};
    std::vector<Face> faces;
    std::vector<std::vector<unsigned>> grid{size_t(side*side)};
    static int tile(double d){return int(std::floor(d/step))+half;}
    static double area(P a,P b){return a.x*b.z-a.z*b.x;}
public:
    explicit Support(const PlanetSurface& surface){
        const auto& f=SweniFrame();const auto center=surface.body.center;
        surface.LocalTriangles(center+f.at({}),480.,[&](WorldPoint a,WorldPoint b,WorldPoint c){
            a=a-center;b=b-center;c=c-center;
            const auto u=f.local(a),v=f.local(b),w=f.local(c);
            const int x0=std::max(0,tile(std::min({u.x,v.x,w.x}))),x1=std::min(side-1,tile(std::max({u.x,v.x,w.x})));
            const int z0=std::max(0,tile(std::min({u.z,v.z,w.z}))),z1=std::min(side-1,tile(std::max({u.z,v.z,w.z})));
            if(x0>x1||z0>z1)return;
            const auto e=b-a,r=c-a;
            const WorldPoint n{e.y*r.z-e.z*r.y,e.z*r.x-e.x*r.z,e.x*r.y-e.y*r.x};
            const double det=area(v-u,w-u);
            if(std::abs(det)<1.e-13)return;
            const auto id=unsigned(faces.size());
            faces.push_back({u,v-u,w-u,1./det,n,Frame::dot(n,a)});
            for(int z=z0;z<=z1;++z)for(int x=x0;x<=x1;++x)grid[z*side+x].push_back(id);
        });
    }
    WorldPoint ground(const PlanetSurface& surface,P p)const{
        const auto base=SweniFrame().at(p);
        const int x=tile(p.x),z=tile(p.z);
        if(x>=0&&x<side&&z>=0&&z<side)for(auto id:grid[z*side+x]){
            const auto& face=faces[id];
            const auto d=p-face.a;
            const double u=area(d,face.c)*face.inv,v=area(face.b,d)*face.inv;
            if(u>=-1.e-9&&v>=-1.e-9&&u+v<=1.+1.e-9)
                return surface.body.center+base*(face.distance/Frame::dot(face.normal,base));
        }
        const auto q=surface.body.center+base;const auto h=surface.RadialContact(q);
        return h?*h:surface.Warp(q);
    }
};
}
