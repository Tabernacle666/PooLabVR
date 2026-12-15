#pragma once
#include "PlantStock.h"
#include <queue>
#include <functional>

namespace OASIS::Forest {
// Rows match the player-relative, row-vector reverse-Z VP used by ForestSelect.
struct PlantView {
    struct Plane {
        WorldPoint normal;
        double offset,extent;
        bool Outside(WorldPoint p,double half)const{
            return p.x*normal.x+p.y*normal.y+p.z*normal.z+offset < -half*extent;
        }
    };
    Plane planes[2][6]{};
    explicit PlantView(const float (&vp)[2][16]){
        for(int eye=0;eye<2;++eye)for(int i=0;i<6;++i){
            const auto component=[&](int row){
                const auto* m=vp[eye]+row*4;
                if(i==4)return double(m[2]);
                return double(m[3])+(i%2?-1.:1.)*m[i/2];
            };
            const WorldPoint n{component(0),component(1),component(2)};
            planes[eye][i]={n,component(3),std::abs(n.x)+std::abs(n.y)+std::abs(n.z)};
        }
    }
    bool Visible(WorldPoint p,double half)const{
        for(const auto& eye:planes){
            bool inside=true;
            for(const auto& plane:eye)if(plane.Outside(p,half)){inside=false;break;}
            if(inside)return true;
        }
        return false;
    }

    double envelope{},limb{};
    PlantView Reserve(double margin)const{
        auto out=*this;
        out.limb+=margin;
        for(auto& eye:out.planes)for(auto& plane:eye)plane.offset+=margin*plane.extent;
        return out;
    }
    // A candidate in the new view lies at most one box half-diagonal beyond
    // its limb. Bound the plane change there, including eye translation,
    // rotation, projection jitter and the box support term.
    bool Covers(const PlantView& next,WorldPoint delta,double half)const{
        if(limb<next.limb+delta.Length())return false;
        const double distance=next.limb+std::sqrt(3.)*half;
        for(int e=0;e<2;++e)for(int i=0;i<6;++i){
            const auto& a=planes[e][i];
            const auto& b=next.planes[e][i];
            const double shift=a.normal.x*delta.x+a.normal.y*delta.y+a.normal.z*delta.z;
            const double slack=a.offset-b.offset+shift+
                (half+envelope)*a.extent-(half+next.envelope)*b.extent;
            if(slack<distance*(a.normal-b.normal).Length())return false;
        }
        return true;
    }
    void Configure(const PlantStock& stock,WorldPoint viewer,double extent){
        envelope=extent;
        const double radius=Planet::Radius;
        limb=std::sqrt(std::max(0.,PlanetSurface::Distance2(viewer-stock.body.center)-radius*radius))+
             std::sqrt(extent*(2*radius+extent))+extent;
    }
    // A caster lies on a segment from a visible receiver to the emitter.
    // Sweep the stereo half-spaces toward that point, bounded by the exit
    // from the botanical shell. No camera-distance threshold is involved.
    double IncludeLight(const Planet& body,WorldPoint viewer,WorldPoint light){
        const auto radial=viewer-body.center;
        const auto dot=[](WorldPoint a,WorldPoint b){return a.x*b.x+a.y*b.y+a.z*b.z;};
        const double distance=light.Length(),radius=Planet::Radius;
        if(!(distance>0.)||!(envelope>0.))return 0.;
        const double receiver=limb+envelope;
        const double nearLight=std::max(0.,distance-receiver);
        // Lower bound for dot(P,L) over P in the visible shell, where
        // L = normalize(light - receiverOffset) and P is planet-relative.
        const double numerator=dot(radial,light)-receiver*(distance+radius+envelope);
        const double along=numerator>0.?numerator/(distance+receiver):0.;
        const double gap=4.*radius*envelope;
        const double span=along>0.?gap/(std::sqrt(along*along+gap)+along):2.*std::sqrt(gap);
        const double fraction=nearLight>span?span/nearLight:1.;
        for(auto& eye:planes)for(auto& plane:eye)
            plane.offset+=fraction*std::max(0.,-dot(plane.normal,light)-plane.offset);
        limb+=span;
        return span;
    }
    bool Includes(WorldPoint relative,double half)const{
        const auto closest=[&](double x){return std::max(0.,std::abs(x)-half);};
        return PlanetSurface::Distance2({closest(relative.x),closest(relative.y),closest(relative.z)})<=limb*limb&&
            Visible(relative,half+envelope);
    }
    // Front-to-back traversal avoids allocating a list of the whole limb.
    using Habitat=std::function<bool(WorldPoint,double)>;
    template<class Emit>
    bool Visit(const PlantStock& stock,WorldPoint viewer,Emit emit,const Habitat& habitat={})const{
        const auto width=stock.Width();
        const auto center=stock.body.center;
        const auto sq=[](double x){return x*x;};
        const double radius=Planet::Radius;
        struct Node {
            GpuTileKey key;
            int64_t span;
            double distance;
            bool operator<(const Node& b)const{return distance>b.distance;}
        };
        std::priority_queue<Node> queue;
        const auto first=GpuTileKey::At(center-stock.Origin()-WorldPoint{radius,radius,radius},width);
        int64_t side=1;
        while(double(side)*width<2*radius+2*width)side*=2;
        const auto enqueue=[&](GpuTileKey key,int64_t span){
            const double half=.5*double(span)*width;
            const double shift=half-.5*width;
            const auto mid=stock.Center(key)+WorldPoint{shift,shift,shift};
            const auto root=mid-center;
            const auto nearest=[&](double x){return sq(std::max(0.,std::abs(x)-half));};
            const auto farthest=[&](double x){return sq(std::abs(x)+half);};
            if(nearest(root.x)+nearest(root.y)+nearest(root.z)>sq(radius)||
               farthest(root.x)+farthest(root.y)+farthest(root.z)<sq(radius))return;
            const auto p=mid-viewer;
            const double distance=nearest(p.x)+nearest(p.y)+nearest(p.z);
            if(distance>sq(limb)||!Visible(p,half+envelope))return;
            if(habitat&&!habitat(root,std::sqrt(3.)*half+2.*stock.step))return;
            queue.push({key,span,distance});
        };
        enqueue(first,side);
        while(!queue.empty()){
            auto node=queue.top();queue.pop();
            auto key=node.key;
            if(node.span==1){
                const auto root=stock.Center(key)-center;
                const double half=.5*width;
                for(int face=0;face<6;++face){
                    const auto v=PlantStock::Local(root,face);
                    if(v.y+half<std::max(std::abs(v.x),std::abs(v.z))-half)continue;
                    key.layer=face;
                    if(!emit(key))return false;
                }
                continue;
            }
            const auto step=node.span/2;
            for(int i=0;i<8;++i){
                auto child=key;
                if(i&1)child.x+=step;
                if(i&2)child.y+=step;
                if(i&4)child.z+=step;
                enqueue(child,step);
            }
        }
        return true;
    }
};
}
