#pragma once
#include "ForestPopulation.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <memory>
#include <vector>

namespace OASIS {
// The mug is the demonstrator, not the owner of the transformation engine.
// Contacts are against the admitted botanical catalogue, never a second
// visual population. A loose swept model box is enough for this interaction.
class FernBowling {
    std::shared_ptr<const Forest::Population> population_;
    struct Fall {uint32_t id;float yaw,dx,dz;double start;};
    std::vector<Fall> falling_;
    std::array<std::array<XMFLOAT3,2>,3> bounds_{};
    float reach_{};
    bool boundsReady_{};
    static constexpr float Duration=.48f,Angle=78.f*XM_PI/180.f;
    bool Prepare(Graphics& graphics){
        if(boundsReady_)return true;
        reach_=0.f;
        for(uint32_t i=0;i<3;++i){
            const auto b=graphics.ContinentalModelBounds(8u+i);
            if(!b)return false;
            bounds_[i]=*b;
            const float x=std::max(std::abs((*b)[0].x),std::abs((*b)[1].x));
            const float z=std::max(std::abs((*b)[0].z),std::abs((*b)[1].z));
            // BuildPopulation's fern scales: 1 without hydrography, 2 with it.
            reach_=std::max(reach_,2.f*std::hypot(x,z));
        }
        boundsReady_=true;return true;
    }
    static bool SweepBox(XMFLOAT3 a,XMFLOAT3 b,const std::array<XMFLOAT3,2>& bounds,
                         float scale,float radius,float& first){
        const float av[3]{a.x,a.y,a.z},bv[3]{b.x,b.y,b.z};
        const float lo[3]{bounds[0].x,bounds[0].y,bounds[0].z};
        const float hi[3]{bounds[1].x,bounds[1].y,bounds[1].z};
        float enter=0.f,exit=1.f;
        for(unsigned d=0;d<3;++d){
            const float l=lo[d]*scale-radius,h=hi[d]*scale+radius,v=bv[d]-av[d];
            if(std::abs(v)<1.e-6f){if(av[d]<l||av[d]>h)return false;continue;}
            float t0=(l-av[d])/v,t1=(h-av[d])/v;
            if(t0>t1)std::swap(t0,t1);
            enter=std::max(enter,t0);exit=std::min(exit,t1);
            if(enter>exit)return false;
        }
        first=enter;return true;
    }
public:
    explicit FernBowling(std::shared_ptr<const Forest::Population> population):population_(std::move(population)){}
    void Tick(Graphics& graphics,double time){
        for(auto it=falling_.begin();it!=falling_.end();){
            const float t=std::clamp(float((time-it->start)/Duration),0.f,1.f);
            const float remain=1.f-t;
            const float angle=Angle*(1.f-remain*remain*remain);
            // Up is (-sin(roll)*cos(pitch),cos(roll)*cos(pitch),sin(pitch)).
            // Choose the two angles so it tilts in the cup's travel direction,
            // independently of the fern's original random yaw.
            const float pitch=std::asin(std::clamp(it->dz*std::sin(angle),-1.f,1.f));
            const float roll=std::atan2(-it->dx*std::sin(angle),std::cos(angle));
            const bool ok=graphics.SetContinentalOrientation(it->id,it->yaw,pitch,roll);
            if(!ok||t>=1.f)it=falling_.erase(it);else ++it;
        }
    }
    void Sweep(Graphics& graphics,const BuildingCampus& campus,XMFLOAT3 old,XMFLOAT3 next,
               float radius,float fernDensity,double time){
        if(!population_||!Prepare(graphics)||Length(Sub(next,old))<1.e-5f)return;
        const float density=std::clamp(fernDensity/std::max(1.f,population_->fernBakedDensity),0.f,1.f);
        if(density<=0.f)return;
        const auto domain=campus.Territory().Domain();
        const double margin=reach_+radius;
        const double x0=std::min(old.x,next.x)-margin,x1=std::max(old.x,next.x)+margin;
        const double z0=std::min(old.z,next.z)-margin,z1=std::max(old.z,next.z)+margin;
        if(x1<domain.left||x0>=domain.right||z1<domain.front||z0>=domain.back)return;
        const auto cell=[](double p,double origin){
            return int(std::clamp(std::floor((p-origin)/TerritorialTileMeters),0.,
                double(TerritorialCatalog::CellsPerSide-1)));
        };
        const Forest::Instance* hit=nullptr;float best=2.f;
        for(int z=cell(z0,domain.front);z<=cell(z1,domain.front);++z)
            for(int x=cell(x0,domain.left);x<=cell(x1,domain.left);++x){
                for(const auto& fern:Forest::ContinentalCellFerns(*population_,{x,z})){
                    if(fern.species<8u||fern.species>=11u||!Forest::ContinentalFruitVisible(fern,density))continue;
                    // Already fallen / falling plants cannot be hit at their
                    // former standing pose. No invisible upright collider.
                    const auto orientation=population_->OrientationOf(fern);
                    if(orientation.pitch!=0.f||orientation.roll!=0.f||
                       std::any_of(falling_.begin(),falling_.end(),[&](const Fall& f){return f.id==fern.id;}))continue;
                    const auto inv=XMMatrixInverse(nullptr,Matrix(Forest::ContinentalPose(*population_,fern)));
                    float t{};
                    if(SweepBox(TransformPoint(old,inv),TransformPoint(next,inv),
                        bounds_[fern.species-8u],fern.scale,radius,t)&&t<best){best=t;hit=&fern;}
                }
            }
        if(!hit)return;
        float dx=next.x-old.x,dz=next.z-old.z;
        float length=std::hypot(dx,dz);
        if(length<1.e-4f){
            dx=hit->x-old.x;dz=hit->z-old.z;length=std::hypot(dx,dz);
            if(length<1.e-4f){dx=0.f;dz=1.f;length=1.f;}
        }
        const auto orientation=population_->OrientationOf(*hit);
        falling_.push_back({hit->id,orientation.yaw,dx/length,dz/length,time});
    }
};
}
