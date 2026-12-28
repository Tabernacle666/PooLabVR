#pragma once
#include "Scene.h"
namespace Relief {
// Diagnostic only, after the last answer. Rasterize the reference from its
// nominal centre, with the angular sample pitch of the primary eye. This is
// not gaze tracking or an estimate of the headset's optical transfer.
inline void visibility(Answer& a,float focal){
    if(!(focal>0))return;
    auto& t=a.trial;Pair pair(t);Scene scene(pair.ref,t,pair.base());
    float tilt=float(t.angle()*pi/180),c=cosf(tilt),s=sinf(tilt);
    struct Projected {float x,y,depth,error;};
    struct Pixel {float depth{},error{};bool terrain{},covered{};};
    auto project=[&](Vertex vertex){
        auto p=vertex.p;
        float error=sample(pair.alt,p.x+5,5-p.z)-p.y;
        // Same wind field as Rendu.h at the first instant of the comparison.
        float w=vertex.flex*(sinf(.88f*p.x+.39f*p.z)+.43f*sinf(p.z*1.9f-p.x));
        p.x+=.16f*w;p.z+=.05f*w;
        float d=1.f/(t.distance()+c*p.z-s*p.y);
        return Projected{focal*p.x*d,focal*(s*p.z+c*p.y)*d,d,error*d};
    };
    float left=0,right=0,low=0,high=0;
    for(size_t j=0;j<scene.topVertices;++j){
        auto p=project(scene.mesh[j]);
        left=std::min(left,p.x);right=std::max(right,p.x);
        low=std::min(low,p.y);high=std::max(high,p.y);
    }
    int x0=int(floorf(left)),x1=int(ceilf(right)),y0=int(floorf(low)),y1=int(ceilf(high));
    std::vector<Pixel> image(size_t(x1-x0)*(y1-y0));
    for(size_t j=0;j<scene.mesh.size();j+=3){
        auto u=project(scene.mesh[j]),v=project(scene.mesh[j+1]),w=project(scene.mesh[j+2]);
        float ax=v.x-u.x,ay=v.y-u.y,bx=w.x-u.x,by=w.y-u.y;
        float det=ax*by-ay*bx;
        if(det==0)continue;
        int l=std::max(x0,int(floorf(std::min({u.x,v.x,w.x}))));
        int r=std::min(x1,int(ceilf(std::max({u.x,v.x,w.x}))));
        int b=std::max(y0,int(floorf(std::min({u.y,v.y,w.y}))));
        int h=std::min(y1,int(ceilf(std::max({u.y,v.y,w.y}))));
        for(int y=b;y<h;++y)for(int x=l;x<r;++x){
            float dx=x+.5f-u.x,dy=y+.5f-u.y;
            float i=(dx*by-dy*bx)/det,k=(dy*ax-dx*ay)/det,m=1-i-k;
            if(i<0||k<0||m<0)continue;
            float depth=m*u.depth+i*v.depth+k*w.depth;
            auto& q=image[size_t(y-y0)*(x1-x0)+(x-x0)];
            if(depth<=q.depth)continue;
            q.depth=depth;
            if(j<scene.groundVertices){
                q.terrain=j<scene.topVertices;
                q.error=(m*u.error+i*v.error+k*w.error)/depth;
            }else q.covered=true;
        }
    }
    size_t total=0,visible=0;
    double squares=0;
    for(auto& q:image)if(q.terrain){
        ++total;
        if(!q.covered){++visible;squares+=q.error*q.error;}
    }
    if(total)a.exposed=100.*visible/total;
    if(visible)a.exposedError=sqrt(squares/visible)*100;
}
}
