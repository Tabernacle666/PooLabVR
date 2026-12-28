#pragma once
#include "PlantAddress.h"
#include "GrassProjection.h"

namespace OASIS::Forest {
inline constexpr uint32_t ModelSlots=32; // trees, understory and shared grass foot recipes
struct Bounds {float lo[4]{},hi[4]{};};
struct Partition {float lo[4],hi[4];uint32_t range[4]{},demand[ModelSlots]{},state[4]{};float classifiedEyes[2][4]{};};
static_assert(sizeof(Partition)==224);
struct PartitionedPopulation {
    std::vector<Instance> instances;
    std::vector<Partition> partitions;
    uint32_t largest{},blocks{};
    float fernBakedDensity=1.f;
    static void Validate(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
    static constexpr uint32_t BlockSize=256;
    static constexpr size_t MaxBlocks=0x1000000u/BlockSize;
    size_t Available()const{return freeBlocks.size()+MaxBlocks-blocks;}
    std::map<uint32_t,std::vector<uint32_t>> sectors;
    std::vector<uint32_t> freeBlocks,changed;
    size_t live{},retiring{};
    // Distinguish a new high-water mark from the same population moving
    // across a boundary while old GPU readers still own its former slots.
    size_t ReserveAdmission(size_t demand,size_t contacts){
        const size_t free=freeBlocks.size();
        const size_t reusable=free+retiring;
        const size_t extra=std::max(demand>reusable?demand-reusable:0,
                                    contacts>free?contacts-free:0);
        if(extra&&blocks<MaxBlocks){
            const auto growth=std::max<size_t>(extra,blocks/2);
            Grow(blocks+std::min(MaxBlocks-blocks,growth));
        }
        return freeBlocks.size();
    }
    void Grow(size_t count);
    template<class Models> void Add(const PlantPage&,const Models&,Grass::Chart chart={});
    void Remove(const PlantPage&,std::vector<uint32_t>& retired);
    void Recycle(std::span<const uint32_t> retired){
        Validate(retired.size()<=retiring,"forest partition fence returned twice");
        retiring-=retired.size();
        freeBlocks.insert(freeBlocks.end(),retired.begin(),retired.end());
    }
    std::vector<WorldPoint> centers;
    // Locate a stable source ID inside its spatial partition, whose IDs
    // remain sorted. No second continental ID-index array is necessary.
    uint32_t SortedIndex(const Instance& source) const;
};
inline uint32_t PartitionedPopulation::SortedIndex(const Instance& source) const {
    const auto page=sectors.find((source.id-1)/PageSlots);
    if(page==sectors.end())return Invalid;
    for(auto part:page->second){
        const auto& range=partitions[part].range;
        const auto first=instances.begin()+range[0],last=first+range[2];
        if(source.id>(last-1)->id)continue;
        const auto found=std::lower_bound(first,last,source.id,[](const Instance& i,uint32_t id){return i.id<id;});
        return found!=last&&found->id==source.id?uint32_t(found-instances.begin()):Invalid;
    }
    return Invalid;
}
inline void PartitionedPopulation::Grow(size_t count){
    Validate(count<=MaxBlocks,"DXR InstanceID capacity");
    const auto old=blocks;
    blocks=uint32_t(count);largest=BlockSize;
    partitions.resize(count);centers.resize(count);instances.resize(count*BlockSize);
    for(uint32_t j=blocks;j>old;){
        const auto id=--j;
        freeBlocks.push_back(id);
        auto& p=partitions[id];p.range[0]=id*BlockSize;p.range[1]=BlockSize;
        for(auto& i:std::span(instances).subspan(p.range[0],BlockSize)){i.partition=id;i.scale=1.f;}
    }
}
inline void PartitionedPopulation::Remove(const PlantPage& page,std::vector<uint32_t>& retired){
    if(page.plants.empty())return;
    const auto slot=(page.plants.front().id-1)/PageSlots;
    retiring+=sectors.at(slot).size();
    for(auto part:sectors.at(slot)){
        const auto start=part*BlockSize;
        auto& p=partitions[part];p={};p.range[0]=start;p.range[1]=BlockSize;p.state[0]=1;
        for(auto& i:std::span(instances).subspan(start,BlockSize)){i={};i.scale=1.f;i.partition=part;}
        retired.push_back(part);changed.push_back(part);
    }
    live-=page.plants.size();sectors.erase(slot);
}
template<class Models> inline void PartitionedPopulation::Add(const PlantPage& page,const Models& models,Grass::Chart chart){
    if(page.plants.empty())return;
    auto& parts=sectors[(page.plants.front().id-1)/PageSlots];
    live+=page.plants.size();
    for(size_t j=0;j<page.plants.size();++j){
        const auto& plant=page.plants[j];
        Validate(plant.id&&plant.species<models.size()&&plant.scale>0.f&&std::isfinite(plant.scale)&&
            std::isfinite(plant.yaw),"forest instance identity/model/transform");
        if(j%BlockSize==0){
            if(freeBlocks.empty())Grow(std::min<size_t>(MaxBlocks,blocks+std::max(1u,blocks/2)));
            Validate(!freeBlocks.empty(),"DXR InstanceID capacity");
            auto id=freeBlocks.back();freeBlocks.pop_back();
            parts.push_back(id);changed.push_back(id);
            centers[id]=page.origin;
            auto& part=partitions[id];
            for(int d=0;d<3;++d){part.lo[d]=1e30f;part.hi[d]=-1e30f;}
            part.state[0]=1;
        }
        auto& p=partitions[parts.back()];
        // range.z is the CPU live count. The GPU owns its last-visit serial.
        auto& i=instances[p.range[0]+p.range[2]++];
        // range.z becomes the GPU visit serial. Retain the occupied prefix
        // separately so classification never walks padding after initial build.
        p.lo[3]=float(p.range[2]);
        i=plant;i.partition=parts.back();
        const auto& b=models[i.species].bounds;
        const float vertical=i.species==14u?GrassHeight(i.attribute):i.scale;
        Validate(std::isfinite(vertical)&&vertical>0.f,"forest vertical scale");
        // Same column transform as ForestRotation and the explicit tracing AABB.
        const float cy=std::cos(i.yaw),sy=std::sin(i.yaw),cp=std::cos(i.pitch),sp=std::sin(i.pitch);
        const float cr=std::cos(i.roll),sr=std::sin(i.roll);
        float rotation[3][3]{{cr*cy-sr*sp*sy,-sr*cp,cr*sy+sr*sp*cy},
            {sr*cy+cr*sp*sy,cr*cp,sr*sy-cr*sp*cy},{-cp*sy,sp,cp*cy}};
        if(i.species==14u){
            const auto basis=Grass::Project(chart,page.origin+WorldPoint{i.x,i.y,i.z},InstanceOrientation(i),i.scale);
            basis.Encode(i);
            const auto x=basis.x*(1./i.scale),z=basis.z*(1./i.scale);
            rotation[0][0]=float(x.x);rotation[1][0]=float(x.y);rotation[2][0]=float(x.z);
            rotation[0][2]=float(z.x);rotation[1][2]=float(z.y);rotation[2][2]=float(z.z);
        }
        const float scale[]{i.scale,vertical,i.scale};
        float low[]{i.x-.02f,i.y-.02f,i.z-.02f},high[]{i.x+.02f,i.y+.02f,i.z+.02f};
        for(unsigned axis=0;axis<3;++axis)for(unsigned k=0;k<3;++k){
            const float m=rotation[axis][k]*scale[k];
            low[axis]+=std::min(m*b.lo[k],m*b.hi[k]);
            high[axis]+=std::max(m*b.lo[k],m*b.hi[k]);
        }
        for(int d=0;d<3;++d){p.lo[d]=std::min(p.lo[d],low[d]);p.hi[d]=std::max(p.hi[d],high[d]);}
    }
}
}
