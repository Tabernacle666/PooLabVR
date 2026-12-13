#pragma once
#include "BuildingCampus.h"
#include "BotanicalVariation.h"
#include "UrbanLayout.h"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstdint>
#include <vector>

namespace OASIS {
// Classify habitat before the first botanical candidate is admitted.
// The same immutable region map drives the visual water texture and placement.
struct VisualHydrography {
    static constexpr int N=2048;
    static constexpr float Step=float(TerritorialCatalog::Side)/float(N);
    enum Habitat:uint8_t {Forest=0u,Clearing=2u,Marsh=3u,Lake=4u,Urban=5u};
    TerritorialCatalog::Rect domain{};
    std::vector<uint8_t> region;
    const UrbanLayout* urban{};
    bool BlocksVegetation(XMFLOAT3 p,float radius)const{return urban&&urban->Reserved(p,radius);}
    bool BlocksGrassCell(XMFLOAT3 p)const{return urban&&urban->BlocksGrassCell(p);}
    Habitat At(XMFLOAT3 p)const noexcept{
        if(urban&&urban->Reserved(p))return Urban;
        const int x=int(std::floor((double(p.x)-domain.left)/Step));
        const int z=int(std::floor((double(p.z)-domain.front)/Step));
        if(x<0||x>=N||z<0||z>=N)return Forest;
        return static_cast<Habitat>(region[size_t(z)*N+x]);
    }
};
inline VisualHydrography InstallVisualHydrography(SceneData& scene,const BuildingCampus& building,UrbanLayout* urban=nullptr){
    const auto domain=building.Territory().Domain();
    constexpr int N=VisualHydrography::N;
    constexpr float Step=VisualHydrography::Step;
    const float groundY=building.Territory().Position({0,0},0u).y;
    constexpr size_t Count=size_t(N)*N;
    constexpr uint16_t Infinity=30000;
    // The existing grass habitat begins its transition at density .15.
    // Use that same boundary; never expand it or introduce a second noise field.
    VisualHydrography hydro{domain,std::vector<uint8_t>(Count),urban};
    auto& region=hydro.region;
    std::vector<uint16_t> distance(Count);
    for(int z=0;z<N;++z)for(int x=0;x<N;++x){
        const size_t k=size_t(z)*N+x;
        const float d=BotanicalVariation::ForestDensity((float(x)+.5f)*Step,(float(z)+.5f)*Step);
        const XMFLOAT3 p{float(domain.left)+(float(x)+.5f)*Step,groundY,
                         float(domain.front)+(float(z)+.5f)*Step};
        // Keep the existing building/spawn exclusion zones dry.
        const bool open=d<.15f&&building.AllowsTree(p,Step*.75f);
        region[k]=open?1u:0u;
        distance[k]=open?Infinity:0u;
    }
    // Chamfer distance to the existing forest edge, in 3/4 metric units.
    // The island edge is a shore, not an invitation to extend water outside.
    const auto relax=[&](int x,int z,int dx,int dz,uint16_t cost){
        const size_t k=size_t(z)*N+x;
        if(!distance[k])return;
        const int u=x+dx,v=z+dz;
        const uint16_t other=(u<0||v<0||u>=N||v>=N)?0u:distance[size_t(v)*N+u];
        distance[k]=std::min(distance[k],uint16_t(other+cost));
    };
    for(int z=0;z<N;++z)for(int x=0;x<N;++x){
        relax(x,z,-1,0,3);relax(x,z,0,-1,3);relax(x,z,-1,-1,4);relax(x,z,1,-1,4);
    }
    for(int z=N-1;z>=0;--z)for(int x=N-1;x>=0;--x){
        relax(x,z,1,0,3);relax(x,z,0,1,3);relax(x,z,1,1,4);relax(x,z,-1,1,4);
    }
    // Classify connected existing openings by their largest inscribed width.
    // 2=small dry clearing, 3=grass-only marsh, 4=unvegetated lake.
    // A narrow but very long opening must not become an immense dry glade.
    std::vector<uint32_t> queue;
    size_t dryOpen=0,marsh=0,lake=0,marshCells=0,lakeCells=0;
    for(uint32_t seed=0;seed<Count;++seed){
        if(region[seed]!=1u)continue;
        queue.clear();queue.push_back(seed);region[seed]=255u;
        uint16_t radius=0;
        for(size_t at=0;at<queue.size();++at){
            const uint32_t k=queue[at];radius=std::max(radius,distance[k]);
            const int x=int(k%N),z=int(k/N);
            const auto visit=[&](int u,int v){
                if(u<0||u>=N||v<0||v>=N)return;
                const uint32_t p=uint32_t(v*N+u);
                if(region[p]==1u){region[p]=255u;queue.push_back(p);}
            };
            visit(x-1,z);visit(x+1,z);visit(x,z-1);visit(x,z+1);
        }
        const float width=2.f*Step*float(radius)/3.f;
        const double area=double(queue.size())*Step*Step;
        const uint8_t type=width<30.f&&area<=1500.?2u:width<200.f?3u:4u;
        if(type==2u)++dryOpen;else if(type==3u){++marsh;marshCells+=queue.size();}
        else{++lake;lakeCells+=queue.size();}
        for(auto k:queue)region[k]=type;
    }
    if(urban)urban->Populate([&](const UrbanLayout::CityRect& r){
        // Test all raw hydro texels touched by the reserved footprint, plus
        // one texel for bilinear shoreline filtering. Do not move a lake.
        const int x0=int(std::floor((double(r.center.x)-r.hx-domain.left)/Step))-1;
        const int x1=int(std::floor((double(r.center.x)+r.hx-domain.left)/Step))+1;
        const int z0=int(std::floor((double(r.center.z)-r.hz-domain.front)/Step))-1;
        const int z1=int(std::floor((double(r.center.z)+r.hz-domain.front)/Step))+1;
        if(x0<0||z0<0||x1>=N||z1>=N)return false;
        for(int z=z0;z<=z1;++z)for(int x=x0;x<=x1;++x)
            if(region[size_t(z)*N+x]>=3u)return false;
        return true;
    });
    const auto smooth=[](float a,float b,float x){const float t=std::clamp((x-a)/(b-a),0.f,1.f);return t*t*(3.f-2.f*t);};
    const auto depthAt=[&](size_t k){
        if(region[k]<3u)return 0.f;
        const float shore=Step*float(distance[k])/3.f;
        return region[k]==4u?std::lerp(.045f,1.f,smooth(22.f,100.f,shore)):.045f+.025f*smooth(3.f,35.f,shore);
    };
    const auto byte=[](float v){return std::byte(uint8_t(std::clamp(v,0.f,1.f)*255.f+.5f));};
    TextureData mask{};mask.width=mask.height=N;mask.format=DXGI_FORMAT_R8G8B8A8_UNORM;
    mask.offsets.push_back(0);mask.bytes.resize(Count*4u);
    for(size_t k=0;k<Count;++k){
        const float shore=Step*float(distance[k])/3.f;
        // Override only the constructed footprint in the visual mask, after
        // classifying the original unmodified lakes and marshes. Half a texel
        // diagonal covers bilinear filtering at the paved edge.
        const XMFLOAT3 p{float(domain.left)+(float(k%N)+.5f)*Step,groundY,
                         float(domain.front)+(float(k/N)+.5f)*Step};
        const bool reserved=urban&&urban->Reserved(p,Step*.707107f);
        const float wet=region[k]>=3u&&!reserved?smooth(0.f,9.f,shore):0.f;
        mask.bytes[k*4u]=byte(wet);
        mask.bytes[k*4u+1u]=byte(wet*depthAt(k));
        mask.bytes[k*4u+2u]=std::byte{0};
        mask.bytes[k*4u+3u]=std::byte{255};
    }
    // Complete linear mip chain: preserve fractional shoreline coverage in flight.
    for(unsigned side=N;side>1u;side/=2u){
        const size_t src=size_t(mask.offsets.back()),dst=mask.bytes.size();
        const unsigned next=side/2u;
        mask.offsets.push_back(dst);mask.bytes.resize(dst+size_t(next)*next*4u);
        for(unsigned z=0;z<next;++z)for(unsigned x=0;x<next;++x)for(unsigned c=0;c<4u;++c){
            const size_t p=src+(size_t(2u*z)*side+2u*x)*4u+c;
            const unsigned sum=std::to_integer<unsigned>(mask.bytes[p])+std::to_integer<unsigned>(mask.bytes[p+4u])+
                std::to_integer<unsigned>(mask.bytes[p+size_t(side)*4u])+std::to_integer<unsigned>(mask.bytes[p+size_t(side)*4u+4u]);
            mask.bytes[dst+(size_t(z)*next+x)*4u+c]=std::byte(uint8_t((sum+2u)/4u));
        }
    }
    mask.mips=uint32_t(mask.offsets.size());
    const uint32_t image=uint32_t(scene.textures.size()),sampler=uint32_t(scene.samplers.size());
    bool bound=false;
    for(size_t k=0;k<scene.materialNames.size()&&k<scene.materials.size();++k){
        if(scene.materialNames[k]!="Island soil")continue;
        auto& m=scene.materials[k];
        if(m.emissive!=Invalid)Fail("HYDRO-01 soil emissive slot already in use");
        // Role 17 consumes the otherwise unused emissive descriptor as a
        // world-aligned hydro map. Existing soil UVs are metres / 2.1.
        m.unlit=17u;m.emissive=image;m.samplers[3]=sampler;
        m.mapping[3].offsetScale={float(-domain.left/TerritorialCatalog::Side),
            float(-domain.front/TerritorialCatalog::Side),2.1f/float(TerritorialCatalog::Side),2.1f/float(TerritorialCatalog::Side)};
        m.opticalPolicy.x=1.f;m.opticalPolicy.z=.04f;
        bound=true;
    }
    if(!bound)Fail("HYDRO-01 missing permanent soil");
    SamplerData sampling{};sampling.wrapS=sampling.wrapT=33071u;
    scene.samplers.push_back(sampling);scene.textures.push_back(std::move(mask));
    char line[320];std::snprintf(line,sizeof(line),
        "hydro02 visual_only=1 preclassified=1 dry_openings=%zu marshes=%zu lakes=%zu marsh_km2=%.3f lake_km2=%.3f\r\n",
        dryOpen,marsh,lake,double(marshCells)*Step*Step/1.e6,double(lakeCells)*Step*Step/1.e6);
    DiagnosticLine(line);
    return hydro;
}
}
