#pragma once
#include "building/UrbanRecipes.h"
#include "DiskBake.h"
namespace OASIS {
// Saved XYZ origin of each recipe; no mesh duplication or render-slot IDs.
struct UrbanPlacement {uint32_t recipe{},id{}; XMFLOAT3 origin{}; float yaw{};};
inline bool ValidUrbanPlacement(const UrbanPlacement& p){
    return p.recipe>0&&p.recipe<=Buildings::Urban::Count&&p.id>=0x10000u&&
        std::isfinite(p.origin.x)&&std::isfinite(p.origin.y)&&std::isfinite(p.origin.z)&&std::isfinite(p.yaw);
}
inline bool StoreUrbanPlacements(const std::filesystem::path& path,const std::vector<UrbanPlacement>& entries){
    if(path.empty())return true;
    DiskBake::Writer out(path);
    return out.Pod(uint32_t(1))&&out.Vec(entries)&&out.Finish();
}
inline bool RestoreUrbanPlacements(const std::filesystem::path& path,std::vector<UrbanPlacement>& entries){
    if(path.empty()||!std::filesystem::exists(path))return true;
    uint32_t version{};std::vector<UrbanPlacement> next;DiskBake::Reader in(path);
    if(!in.Pod(version)||version!=1||!in.Vec(next)||!in.Finish())return false;
    uint32_t last=0xffffu;
    for(const auto& p:next){if(!ValidUrbanPlacement(p)||p.id<=last)return false;last=p.id;}
    entries=std::move(next);return true;
}
inline std::array<XMFLOAT3,4> UrbanCorners(XMFLOAT3 origin,float yaw,float w,float d){
    const auto transform=XMMatrixRotationY(yaw)*XMMatrixTranslation(origin.x,origin.y,origin.z);
    return {TransformPoint({0,0,0},transform),TransformPoint({w,0,0},transform),
            TransformPoint({w,0,d},transform),TransformPoint({0,0,d},transform)};
}
// Separating-axis test using oriented lot rectangles (including just touching
// as legal). This also prevents placing another building over an old one.
inline bool UrbanLotsOverlap(const std::array<XMFLOAT3,4>& a,const std::array<XMFLOAT3,4>& b){
    for(const auto* q:{&a,&b})for(unsigned i=0;i<2;++i){
        auto v=Sub((*q)[i+1],(*q)[i]);v.y=0;
        const auto project=[&](const auto& corners){
            float lo=Dot(corners[0],v),hi=lo;
            for(auto p:corners){const float t=Dot(p,v);lo=std::min(lo,t);hi=std::max(hi,t);}
            return std::pair{lo,hi};
        };
        const auto [l,r]=project(a);const auto [x,z]=project(b);
        if(r<=x||z<=l)return false;
    }
    return true;
}
}
