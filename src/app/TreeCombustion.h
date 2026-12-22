#pragma once
#include "Smoke.h"
#include <numeric>
#include <memory>

// Positions are in assembly metres. Each segment has a unique route from
// the ignition point, even when that route runs backwards towards the trunk.
namespace OASIS::Combustion {
using Smoke::Vec;
constexpr unsigned None=~0u;
struct Wood {
    Vec a,b;
    float r0,r1;
    unsigned parent=None;
    float length{},entry{},arrival=-1.f;
    float project(Vec p)const{return std::clamp((p-a).dot(b-a)/std::max((b-a).squared(),1.e-12f),0.f,1.f);}
    Vec at(float t)const{return a+(b-a)*t;}
    float distance(float t)const{return arrival+length*std::abs(t-entry);}
};
struct Contact {unsigned index=None;float t{},range=1.e10f;};
using TreeMap=std::vector<std::array<float,4>>;
struct Skeleton {
    std::vector<Wood> wood;
    float extent{},volume{};
    Contact hit(Vec start,Vec dir,float range,float spread)const{
        Contact closest;
        for(unsigned i=0;i<wood.size();++i){
            const auto& w=wood[i];
            auto d=w.b-w.a,q=start-w.a;
            const Vec across=d-dir*d.dot(dir);
            const float along=std::clamp(q.dot(across)/std::max(1.e-10f,across.squared()),0.f,1.f);
            const float s=std::clamp((w.at(along)-start).dot(dir),0.f,range);
            if(s>=closest.range)continue;
            const auto p=start+dir*s;
            const float t=w.project(p),r=spread+std::lerp(w.r0,w.r1,t);
            if((w.at(t)-p).squared()<=r*r)closest={i,t,s};
        }
        return closest;
    }
    void ignite(Contact spark){
        extent=volume=0;
        for(auto& w:wood){
            w.length=std::sqrt((w.b-w.a).squared());
            w.arrival=-1;
            volume+=1.04719755f*w.length*(w.r0*w.r0+w.r1*w.r1+w.r0*w.r1);
        }
        float t=spark.t,cost=0;
        for(auto i=spark.index;i!=None;i=wood[i].parent){
            auto& w=wood[i];
            w.entry=t;w.arrival=cost;
            if(w.parent!=None){
                auto& parent=wood[w.parent];
                t=parent.project(w.a);
                cost=w.distance(0)+std::sqrt((parent.at(t)-w.a).squared());
            }
        }
        for(auto& w:wood){
            if(w.arrival<0){
                const auto& p=wood[w.parent==None?0:w.parent];
                w.entry=0;
                const float u=p.project(w.a);
                w.arrival=p.distance(u)+std::sqrt((p.at(u)-w.a).squared());
            }
            extent=std::max({extent,w.distance(0),w.distance(1)});
        }
    }
    // Flat preorder tree. Interior nodes escape past both children. Leaves
    // retain the exact tapered axis and metric, independent of MG2 cuts.
    void pack(TreeMap& rows)const{
        std::vector<unsigned> order(wood.size());
        std::iota(order.begin(),order.end(),0u);
        auto build=[&](auto&& self,size_t first,size_t end)->void{
            const size_t root=rows.size();
            std::array<float,4> lo{1.e10f,1.e10f,1.e10f},hi{-1.e10f,-1.e10f,-1.e10f};
            auto coord=[](Vec v,unsigned k){return k==0?v.x:k==1?v.y:v.z;};
            for(size_t i=first;i<end;++i){
                const auto& w=wood[order[i]];
                for(unsigned k=0;k<3;++k){
                    lo[k]=std::min({lo[k],coord(w.a,k)-w.r0,coord(w.b,k)-w.r1});
                    hi[k]=std::max({hi[k],coord(w.a,k)+w.r0,coord(w.b,k)+w.r1});
                }
            }
            rows.push_back(lo);rows.push_back(hi);
            if(end-first<=3){
                rows[root+1][3]=float(end-first);
                for(size_t i=first;i<end;++i){
                    const auto& w=wood[order[i]];
                    rows.push_back({w.a.x,w.a.y,w.a.z,w.r0});
                    rows.push_back({w.b.x,w.b.y,w.b.z,w.r1});
                    rows.push_back({w.arrival,w.entry,w.length,1.f/std::max(1.e-12f,w.length*w.length)});
                }
            }else{
                unsigned axis=0;
                for(unsigned k=1;k<3;++k)if(hi[k]-lo[k]>hi[axis]-lo[axis])axis=k;
                size_t mid=(first+end)/2;
                std::nth_element(order.begin()+first,order.begin()+mid,order.begin()+end,[&](unsigned a,unsigned b){
                    return coord(wood[a].at(.5f),axis)<coord(wood[b].at(.5f),axis);
                });
                self(self,first,mid);self(self,mid,end);
            }
            rows[root][3]=float(rows.size());
        };
        if(!order.empty())build(build,0,order.size());
    }
};
struct Burn {
    static constexpr float speed=.42f,coalSeconds=6.f;
    float age{},duration{},heat{},wet{},dose{};
    bool burning{};
    bool spent()const{return duration>0&&age>=duration;}
    float front()const{return age*speed;}
    float scale()const{
        if(duration<=0||age<=.9f*duration)return 1.f;
        const float t=std::clamp(10.f*(age/duration-.9f),0.f,1.f);
        return 1.f-t*t*(3.f-2.f*t);
    }
    void light(float metres){
        if(spent()||wet>.05f)return;
        duration=(metres/speed+coalSeconds)/.9f;
        heat=1;burning=true;
    }
    void water(float litres){
        if(scale()<1||spent())return;
        wet=std::min(1.f,wet+litres*.09f);
        heat=std::max(0.f,heat-litres*.07f);
        if(heat<.2f)burning=false;
    }
    void tick(float dt){
        wet=std::max(0.f,wet-.035f*dt);
        if(burning){
            age=std::min(duration,age+dt*heat);
            heat=std::min(1.f,heat+.09f*dt);
            if(spent()){burning=false;heat=0;}
        }else heat=std::max(0.f,heat-1.7f*dt);
    }
};
}
