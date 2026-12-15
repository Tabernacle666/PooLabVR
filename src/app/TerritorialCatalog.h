#pragma once
#include "WorldRegistry.h"
#include "../forest/PlantStock.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <optional>
#include <span>
#include <vector>

namespace OASIS {
// The square is an implicit immutable catalogue, not a million live records.
// Logical coordinates are relative to the fixed southwest corner, independent
// of view, world-registry tile ownership, render IDs and GPU allocation.
class TerritorialCatalog {
public:
    static constexpr int32_t CellsPerSide=1000;
    static constexpr int32_t PageCells=int32_t(ExpansionCanopyPageCells);
    static constexpr int32_t PagesPerSide=CellsPerSide/PageCells;
    static constexpr double Side=TerritorialTileMeters*CellsPerSide;
    static constexpr uint64_t CellCount=uint64_t(CellsPerSide)*CellsPerSide;
    static constexpr uint64_t PageCount=uint64_t(PagesPerSide)*PagesPerSide;
    static_assert(CellsPerSide%PageCells==0);
    struct Cell {int32_t x{},z{},face{};bool operator==(const Cell&)const=default;};
    struct Page {
        int32_t x{},z{};
        bool operator==(const Page&)const=default;
        bool operator<(const Page& p)const noexcept{return x<p.x||(x==p.x&&z<p.z);}
    };
    struct Rect {double left{},front{},right{},back{};};
    // Source recipes refer to already prepared shared geometry/materials.
    // A canopy pair has one logical plant and two consecutive routes.
    struct Recipe {
        std::array<WorldObject,4> routes{};
        uint32_t count{},assembly{Invalid},secondAssembly{Invalid};
    };
    struct Delta {size_t admitted{},retired{},retained{},cellsVisited{};};
private:
    double left_{},front_{};
    Planet planet_;
    std::vector<float> support_;
    // The same diagonal as the two triangles emitted by PermanentTerrain.
    static constexpr int Stride=CellsPerSide/5+1;
    bool ready_{};
public:
    static constexpr double SupportStep=5*TerritorialTileMeters;
    static constexpr int SupportIntervals=Stride-1;
    template<class Grade> void Set(float cx,float cz,float y,Grade grade){
        left_=double(cx)-Side*.5;front_=double(cz)-Side*.5;
        planet_.center={cx,double(y)-Planet::Radius,cz};
        support_.resize(Stride*Stride);
        for(int v=0;v<Stride;++v)for(int u=0;u<Stride;++u){
            const double x=left_+u*SupportStep,z=front_+v*SupportStep;
            support_[v*Stride+u]=float(std::lerp(planet_.TangentHeight(x,z),double(y),grade(x,z)));
        }
        ready_=true;
    }
    const Planet& Body()const{return planet_;}
    float Support(double x,double z)const noexcept{
        if(!Contains(x,z))return float(planet_.TangentHeight(x,z));
        const double u=(x-left_)/SupportStep,v=(z-front_)/SupportStep;
        const int i=std::min(int(u),Stride-2),j=std::min(int(v),Stride-2);
        const auto* h=support_.data()+j*Stride+i;
        const double a=u-i,b=v-j;
        return float((1.-std::max(a,b))*h[0]+std::min(a,b)*h[Stride+1]+
            std::abs(a-b)*h[a>b?1:Stride]);
    }
    bool Ready()const noexcept{return ready_;}
    static constexpr bool Valid(Cell c)noexcept{
        return c.x>=0&&c.z>=0&&c.x<CellsPerSide&&c.z<CellsPerSide;
    }
    static constexpr bool Valid(Page p)noexcept{
        return p.x>=0&&p.z>=0&&p.x<PagesPerSide&&p.z<PagesPerSide;
    }
    static constexpr Page Owner(Cell c)noexcept{return {c.x/PageCells,c.z/PageCells};}
    Rect Domain()const noexcept{return {left_,front_,left_+Side,front_+Side};}
    Rect Bounds(Cell c)const noexcept{
        const double x=left_+c.x*TerritorialTileMeters,z=front_+c.z*TerritorialTileMeters;
        return {x,z,x+TerritorialTileMeters,z+TerritorialTileMeters};
    }
    Rect Bounds(Page p)const noexcept{
        const auto first=Bounds(Cell{p.x*PageCells,p.z*PageCells});
        return {first.left,first.front,first.left+PageCells*TerritorialTileMeters,
                first.front+PageCells*TerritorialTileMeters};
    }
    std::optional<Cell> LocatePlant(XMFLOAT3 position,bool extended)const noexcept{
        if(!extended)return Locate(position.x,position.z);
        const auto delta=WorldPoint{position.x,position.y,position.z}-planet_.center;
        const auto face=Forest::PlantStock::Face(delta);
        const auto p=Forest::PlantStock::Local(delta,face)+planet_.center;
        if(!ready_||!std::isfinite(planet_.TangentHeight(p.x,p.z)))return {};
        return Cell{int32_t(std::floor((p.x-left_)/TerritorialTileMeters)),
                    int32_t(std::floor((p.z-front_)/TerritorialTileMeters)),face};
    }
    std::optional<Cell> Locate(double x,double z)const noexcept{
        if(!ready_||!std::isfinite(x)||!std::isfinite(z)||
           x<left_||z<front_||x>=left_+Side||z>=front_+Side)return std::nullopt;
        const Cell c{int32_t(std::floor((x-left_)/TerritorialTileMeters)),
                     int32_t(std::floor((z-front_)/TerritorialTileMeters))};
        if(!Valid(c))return std::nullopt;
        return c;
    }
    // Inclusive surface edge for collision; the cell lattice is half-open.
    bool Contains(double x,double z)const noexcept{
        return ready_&&std::isfinite(x)&&std::isfinite(z)&&
            x>=left_&&z>=front_&&x<=left_+Side&&z<=front_+Side;
    }
    // Query only the page rectangle intersecting a producer's world demand.
    // Half-open rectangles: touching a boundary alone does not admit a page.
    std::vector<Page> Intersecting(Rect demand)const{
        std::vector<Page> pages;
        if(!ready_||!std::isfinite(demand.left)||!std::isfinite(demand.front)||
           !std::isfinite(demand.right)||!std::isfinite(demand.back))return pages;
        const auto d=Domain();
        const double left=std::max(d.left,demand.left),front=std::max(d.front,demand.front);
        const double right=std::min(d.right,demand.right),back=std::min(d.back,demand.back);
        if(!(left<right&&front<back))return pages;
        constexpr double step=PageCells*TerritorialTileMeters;
        const auto x0=std::clamp(int32_t(std::floor((left-d.left)/step)),0,PagesPerSide-1);
        const auto z0=std::clamp(int32_t(std::floor((front-d.front)/step)),0,PagesPerSide-1);
        const auto x1=std::clamp(int32_t(std::ceil((right-d.left)/step)),0,PagesPerSide);
        const auto z1=std::clamp(int32_t(std::ceil((back-d.front)/step)),0,PagesPerSide);
        pages.reserve(size_t(x1-x0)*size_t(z1-z0));
        for(int32_t x=x0;x<x1;++x)for(int32_t z=z0;z<z1;++z)pages.push_back({x,z});
        return pages;
    }
    static uint64_t Identity(TerritorialProducer producer,Cell c,uint32_t sub=0){
        if(!Valid(c))Fail("TERR-02 cell identity outside domain");
        return TerritorialIdentity(producer,c.x,c.z,sub);
    }
    static uint32_t Seed(Cell c,uint32_t salt)noexcept{
        uint32_t n=uint32_t(c.x)*0x9e3779b9u^uint32_t(c.z)*0x85ebca6bu^salt^(uint32_t(c.face)*0x27d4eb2du);
        n^=n>>16;n*=0x7feb352du;n^=n>>15;n*=0x846ca68bu;n^=n>>16;
        return n;
    }
    WorldPoint PlantPosition(Cell c,uint32_t salt)const noexcept{
        if(!c.face&&Valid(c)){
            const auto p=Position(c,salt);
            return {p.x,p.y,p.z};
        }
        const auto r=Bounds(c);
        const auto unit=[](uint32_t n){return (double(n&0x00ffffffu)+.5)/16777216.;};
        const double x=r.left+TerritorialTileMeters*unit(Seed(c,salt^0x11u));
        const double z=r.front+TerritorialTileMeters*unit(Seed(c,salt^0x22u));
        return {x,planet_.TangentHeight(x,z),z};
    }
    XMFLOAT3 Position(Cell c,uint32_t salt)const noexcept{
        const auto r=Bounds(c);
        const auto unit=[](uint32_t n){return (double(n&0x00ffffffu)+.5)/16777216.;};
        // Quantization to float must not move a plant to its neighbour.
        const auto interior=[](double low,double high,double f){
            float v=float(low+(high-low)*f);
            if(double(v)<low)v=std::nextafter(v,float(high));
            if(double(v)>=high)v=std::nextafter(v,float(low));
            return v;
        };
        const auto x=interior(r.left,r.right,unit(Seed(c,salt^0x11u)));
        const auto z=interior(r.front,r.back,unit(Seed(c,salt^0x22u)));
        return {x,c.face?float(planet_.TangentHeight(x,z)):Support(x,z),z};
    }
    template<class Fn> static void Visit(Page p,Fn&& fn){
        if(!Valid(p))Fail("TERR-02 invalid source page");
        for(int32_t z=p.z*PageCells;z<(p.z+1)*PageCells;++z)
            for(int32_t x=p.x*PageCells;x<(p.x+1)*PageCells;++x)fn(Cell{x,z});
    }
    // Demand selection is deliberately external: the producer supplies the
    // exact pages required by its representation, without a fixed radius or
    // VRAM cap. This function is the render-thread commit point for a bounded
    // batch prepared by that producer. No scan of the continent, no duplicate
    // resident table; WorldRegistry alone answers whether a route is live.
    template<class Build> Delta Publish(WorldRegistry& world,TerritorialProducer producer,
            std::span<const Page> admit,std::span<const Page> evict,Build&& build,bool refresh=false)const{
        if(!ready_)Fail("TERR-02 catalogue not prepared");
        if(producer!=TerritorialProducer::Tree&&producer!=TerritorialProducer::Fruit)
            Fail("TERR-02 unsupported page producer");
        const bool canopy=producer==TerritorialProducer::Tree;
        auto unique=[](std::span<const Page> input){
            std::vector<Page> pages(input.begin(),input.end());
            std::sort(pages.begin(),pages.end());
            pages.erase(std::unique(pages.begin(),pages.end()),pages.end());
            for(const auto p:pages)if(!Valid(p))Fail("TERR-02 page outside domain");
            return pages;
        };
        const auto incoming=unique(admit),outgoing=unique(evict);
        Delta result{};
        std::vector<uint64_t> removed,ids;
        std::vector<WorldObject> objects;
        std::vector<uint32_t> assemblies;
        for(const auto p:outgoing){
            if(std::binary_search(incoming.begin(),incoming.end(),p))continue;
            Visit(p,[&](Cell c){
                ++result.cellsVisited;
                for(uint32_t sub=0;sub<4u;++sub){
                    const auto id=Identity(producer,c,sub);
                    if(world.RenderId(id)!=Invalid)removed.push_back(id);
                }
            });
        }
        if(refresh){
            std::vector<WorldRegistry::Change> changes;
            std::vector<std::pair<uint64_t,uint32_t>> models;
            for(const auto p:incoming)Visit(p,[&](Cell c){
                ++result.cellsVisited;
                const Recipe recipe=build(c);
                if(recipe.count>4u||(canopy?(recipe.count%2u!=0u):recipe.count>1u)||
                   (canopy&&recipe.count&&recipe.assembly==Invalid)||
                   (canopy&&recipe.count==4u&&recipe.secondAssembly==Invalid))
                    Fail("Invalid territorial refresh recipe");
                const unsigned stride=canopy?2u:1u;
                for(unsigned sub=0;sub<(canopy?4u:1u);sub+=stride){
                    const auto id=Identity(producer,c,sub);
                    const bool exists=world.RenderId(id)!=Invalid;
                    if(canopy&&((world.RenderId(id+1u)!=Invalid)!=exists||
                       (exists&&!world.FindCanopyPlant(id))))Fail("Incomplete territorial refresh pair");
                    if(canopy&&exists&&world.FindCanopyPlant(id)->woodLodProtected){result.retained+=stride;continue;}
                    if(sub>=recipe.count){
                        if(exists)for(unsigned k=0;k<stride;++k)removed.push_back(id+k);
                        continue;
                    }
                    bool changed=false;
                    if(exists){
                        for(unsigned k=0;k<stride;++k){
                            if(world.Matches(id+k,recipe.routes[sub+k]))continue;
                            changes.push_back({id+k,recipe.routes[sub+k]});changed=true;
                        }
                        result.retained+=stride;
                    }else{
                        for(unsigned k=0;k<stride;++k){ids.push_back(id+k);objects.push_back(recipe.routes[sub+k]);}
                        changed=true;
                    }
                    if(canopy&&changed)models.emplace_back(id,sub?recipe.secondAssembly:recipe.assembly);
                }
            });
            if(!changes.empty()||!removed.empty()||!objects.empty()){
                if(canopy)world.ApplyCanopyReconcile(changes,removed,objects,ids,models);
                else world.ApplyBatch(changes,removed,objects,ids,{},true);
            }
            result.retired=removed.size();result.admitted=objects.size();
            return result;
        }
        for(const auto p:incoming)Visit(p,[&](Cell c){
            ++result.cellsVisited;
            unsigned live=0;
            for(uint32_t sub=0;sub<4u;++sub)live+=world.RenderId(Identity(producer,c,sub))!=Invalid;
            if(live){
                if(canopy&&((live!=2u&&live!=4u)||world.RenderId(Identity(producer,c,1u))==Invalid||
                            !world.FindCanopyPlant(Identity(producer,c))||
                            (live==4u&&!world.FindCanopyPlant(Identity(producer,c,2u)))||
                            (live==2u&&world.RenderId(Identity(producer,c,2u))!=Invalid)))
                    Fail("TERR-02 incomplete resident canopy pair");
                if(!canopy&&(live!=1u||world.RenderId(Identity(producer,c,0u))==Invalid))
                    Fail("TERR-05 invalid resident low-vegetation route");
                result.retained+=live;return;
            }
            const Recipe recipe=build(c);
            if(!recipe.count)return; // e.g. footprint exclusion
            if(recipe.count>recipe.routes.size()||(canopy&&((recipe.count!=2u&&recipe.count!=4u)||recipe.assembly==Invalid||(recipe.count==4u&&recipe.secondAssembly==Invalid)))||
               (!canopy&&recipe.count!=1u))
                Fail("TERR-02 invalid shared source recipe");
            if(canopy){assemblies.push_back(recipe.assembly);if(recipe.count==4u)assemblies.push_back(recipe.secondAssembly);}
            for(uint32_t sub=0;sub<recipe.count;++sub){
                objects.push_back(recipe.routes[sub]);ids.push_back(Identity(producer,c,sub));
            }
        });
        // Prepare all additions before touching residence; no geometry builds
        // or waits for GPU completion here. WorldRegistry retires through its
        // existing cache/fence machinery when the next image consumes changes.
        if(!removed.empty())result.retired=size_t(world.EraseBatch(removed));
        if(!objects.empty()){
            if(canopy)world.CreateCanopyBatch(objects,assemblies,ids);
            else world.CreateBatch(objects,ids);
            result.admitted=objects.size();
        }
        return result;
    }
};
}
