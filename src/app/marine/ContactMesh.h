#pragma once
#include "Anatomy.h"
#include <optional>
namespace OASIS::Pelagic {
// Local broad phase for rigid dive sites. Contact uses the same vertices as
// the opaque pass. No terrestrial body or terrain collision state is changed.
class ContactMesh {
    struct Face {V a,b,c;};
    std::vector<Face> faces_;
    using Cell=std::array<int,3>;
    std::map<Cell,std::vector<uint32_t>> cells_;
    static Cell key(V p){return {int(std::floor(p.x*2)),int(std::floor(p.y*2)),int(std::floor(p.z*2))};}
    static V edge(V p,V x,V y){
        V d=y-x;return x+d*sat(dot(p-x,d)/std::max(1.e-20,dot(d,d)));
    }
    static V closest(V p,Face f){
        V u=f.b-f.a,v=f.c-f.a,w=p-f.a,n=cross(u,v);
        double det=dot(n,n);
        if(det>1.e-20){
            double s=dot(cross(w,v),n)/det,t=dot(cross(u,w),n)/det;
            if(s>=0.&&t>=0.&&s+t<=1.)return f.a+u*s+v*t;
        }
        V result=edge(p,f.a,f.b);
        for(auto h:{edge(p,f.b,f.c),edge(p,f.c,f.a)})
            if(dot(h-p,h-p)<dot(result-p,result-p))result=h;
        return result;
    }
    template<class Visit> static void box(Cell lo,Cell hi,Visit visit){
        for(int x=lo[0];x<=hi[0];x++)for(int y=lo[1];y<=hi[1];y++)
            for(int z=lo[2];z<=hi[2];z++)visit(Cell{x,y,z});
    }
public:
    void insert(const Form& form,V origin){
        for(auto& [m,s]:form.surfaces)for(size_t i=0;i<s.i.size();i+=3){
            V a=origin+s.v[s.i[i]].p,b=origin+s.v[s.i[i+1]].p,c=origin+s.v[s.i[i+2]].p;
            auto l=key(a),h=l;
            for(auto v:{key(b),key(c)})for(int k=0;k<3;k++){
                l[k]=std::min(l[k],v[k]);h[k]=std::max(h[k],v[k]);
            }
            auto id=uint32_t(faces_.size());faces_.push_back({a,b,c});
            box(l,h,[&](Cell k){cells_[k].push_back(id);});
        }
    }
    std::optional<V> contact(V point,double reach)const{
        std::optional<V> hit;
        double best=sq(reach);
        const V d{reach,reach,reach};
        box(key(point-d),key(point+d),[&](Cell k){
            if(auto it=cells_.find(k);it!=cells_.end())for(auto i:it->second){
                auto p=closest(point,faces_[i]);
                if(double r=dot(p-point,p-point);r<best){best=r;hit=p;}
            }
        });
        return hit;
    }
};
}
