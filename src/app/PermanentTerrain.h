#pragma once
#include "Assets.h"
#include "TerritorialCatalog.h"
#include <algorithm>
#include <cmath>
#include <limits>
#include <optional>
#include <map>
#include <cstdio>

namespace OASIS {
void DiagnosticLine(const char*) noexcept;
// TERR-01: one immutable square, independent of the viewer and of SF8.
// TERR-02 may partition this exact domain without changing its surface.
class PermanentTerrain {
    static constexpr float Half=float(TerritorialCatalog::Side*.5);
    TerritorialCatalog catalogue_;
    float cx_{},cz_{},y_{};
    std::vector<BuildingFootprint> sites_;
    bool ready_{};
    bool InSite(float x,float z)const noexcept{
        for(const auto& s:sites_)
            if(x>s.origin.x&&x<s.origin.x+s.width&&z>s.origin.z&&z<s.origin.z+s.depth)return true;
        return false;
    }
public:
    void PrepareSource(SceneData& scene,std::span<const BuildingFootprint> sites,XMFLOAT2 emptyCenter={}){
        sites_.assign(sites.begin(),sites.end());
        float lx=sites.empty()?emptyCenter.x:sites.front().origin.x,rx=lx;
        float lz=sites.empty()?emptyCenter.y:sites.front().origin.z,rz=lz;
        for(const auto& s:sites_){
            lx=std::min(lx,s.origin.x);rx=std::max(rx,s.origin.x+s.width);
            lz=std::min(lz,s.origin.z);rz=std::max(rz,s.origin.z+s.depth);
        }
        cx_=(lx+rx)*.5f;cz_=(lz+rz)*.5f;
        if(rx-lx>=2.f*Half||rz-lz>=2.f*Half)Fail("TERR-01 footprint exceeds continent");
        uint32_t material=Invalid;
        y_=-std::numeric_limits<float>::max();
        for(const auto& o:scene.objects){
            if(o.material>=scene.materialNames.size()||scene.materialNames[o.material]!="Island soil")continue;
            if(material==Invalid)material=o.material;
            const auto& r=scene.meshes.ranges.at(o.mesh);
            for(uint32_t i=r.firstIndex;i<r.firstIndex+r.indexCount;++i){
                const auto p=scene.meshes.vertices.at(scene.meshes.indices.at(i)).position;
                const auto world=TransformPoint({p.x*o.scale.x,p.y*o.scale.y,p.z*o.scale.z},Matrix(o.current));
                y_=std::max(y_,world.y);
            }
        }
        if(material==Invalid||y_==-std::numeric_limits<float>::max()||!std::isfinite(y_))Fail("TERR-01 missing soil datum");
        // Keep only the soil material and its referenced textures; no legacy
        // river, vegetation, ship or original logo geometry reaches Configure.
        SceneData clean;
        clean.assetDegraded=scene.assetDegraded;
        clean.samplers=scene.samplers;
        auto soil=scene.materials.at(material);
        std::map<uint32_t,uint32_t> textures;
        auto retain=[&](uint32_t& id){
            if(id==Invalid)return;
            const auto original=id;
            const auto found=textures.find(original);
            if(found!=textures.end()){id=found->second;return;}
            id=uint32_t(clean.textures.size());
            clean.textures.push_back(std::move(scene.textures.at(original)));
            textures.emplace(original,id);
        };
        retain(soil.albedo);retain(soil.normal);retain(soil.metalRough);
        retain(soil.emissive);retain(soil.occlusion);retain(soil.roughnessOverride);
        clean.materials.push_back(soil);clean.materialNames.emplace_back("Island soil");
        scene=std::move(clean);
        catalogue_.Set(cx_,cz_,y_);
        ready_=true;
    }
    const TerritorialCatalog& Catalogue()const noexcept{return catalogue_;}
    bool AllowsTree(XMFLOAT3 p,float radius)const noexcept{
        if(!catalogue_.Contains(p.x,p.z))return false;
        for(const auto& site:sites_){
            const float x=std::clamp(p.x,site.origin.x,site.origin.x+site.width);
            const float z=std::clamp(p.z,site.origin.z,site.origin.z+site.depth);
            if(std::hypot(p.x-x,p.z-z)<radius)return false;
        }
        return true;
    }
    XMFLOAT4 Bounds()const noexcept{return {cx_,cz_,y_,ready_?Half:0.f};}
    std::optional<float> Height(XMFLOAT3 p)const noexcept{
        // Preserve the original TERR-01 collision predicate exactly.
        if(!ready_||!std::isfinite(p.x)||!std::isfinite(p.z)||
           std::abs(p.x-cx_)>Half||std::abs(p.z-cz_)>Half||InSite(p.x,p.z))return std::nullopt;
        return y_;
    }
    double OpticalReach(XMFLOAT3 p)const noexcept{
        if(!ready_)return 0.;
        return std::hypot(std::hypot(double(std::abs(p.x-cx_)+Half),double(std::abs(p.z-cz_)+Half)),double(p.y-y_))+10.;
    }
    void Install(SceneData& scene,WorldRegistry& world)const{
        if(!ready_)Fail("TERR-01 source not prepared");
        const auto mat=std::find(scene.materialNames.begin(),scene.materialNames.end(),"Island soil");
        if(mat==scene.materialNames.end())Fail("TERR-01 soil material missing");
        // Split only at the basement footprints: a few native quads, not a
        // million 10 m instances. Physical height uses the same rectangles.
        std::vector<float> xs{cx_-Half,cx_+Half},zs{cz_-Half,cz_+Half};
        for(const auto& s:sites_){
            xs.insert(xs.end(),{s.origin.x,s.origin.x+s.width});
            zs.insert(zs.end(),{s.origin.z,s.origin.z+s.depth});
        }
        auto sortUnique=[](auto& a){std::sort(a.begin(),a.end());a.erase(std::unique(a.begin(),a.end()),a.end());};
        sortUnique(xs);sortUnique(zs);
        auto& m=scene.meshes;MeshRange range{};
        range.firstVertex=uint32_t(m.vertices.size());range.firstIndex=uint32_t(m.indices.size());
        range.firstMeshlet=uint32_t(m.meshlets.size());
        for(size_t x=1;x<xs.size();++x)for(size_t z=1;z<zs.size();++z){
            const float a=xs[x-1],b=xs[x],c=zs[z-1],d=zs[z];
            if(InSite((a+b)*.5f,(c+d)*.5f))continue;
            const uint32_t i=uint32_t(m.vertices.size());
            auto vertex=[&](float px,float pz){return Vertex{{px-cx_,0.f,pz-cz_},{0.f,1.f,0.f},{px*.25f,pz*.25f}};};
            m.vertices.insert(m.vertices.end(),{vertex(a,c),vertex(a,d),vertex(b,d),vertex(b,c)});
            m.indices.insert(m.indices.end(),{i,i+1,i+2,i,i+2,i+3});
        }
        FinishRange(m,range);
        WorldObject object{};
        object.mesh=uint32_t(m.ranges.size());object.material=uint32_t(mat-scene.materialNames.begin());
        object.current.p={cx_,y_,cz_};object.previous=object.current;
        object.boundRadius=std::hypot(Half,Half)+1.f;
        object.tileLayer=TerrainTileLayer;
        m.ranges.push_back(range);m.deformations.emplace_back();m.motions.emplace_back();m.skin.resize(m.vertices.size());
        if(!scene.triangleSolids.empty())scene.triangleSolids.resize(m.indices.size()/3u,Invalid);
        // The support is permanent, not a million render routes. The
        // logical grid is used for content which actually needs streaming.
        const auto id=TerritorialCatalog::Identity(TerritorialProducer::PermanentGround,{0,0});
        world.CreateBatch(std::span<const WorldObject>(&object,1),std::span<const uint64_t>(&id,1));
        if(world.RenderId(id)==Invalid)Fail("TERR-02 permanent support not published");
        const auto domain=catalogue_.Domain();
        const auto first=catalogue_.Locate(domain.left,domain.front);
        const auto last=catalogue_.Locate(domain.right-.001,domain.back-.001);
        const auto corner=catalogue_.Bounds(TerritorialCatalog::Page{0,0});
        const auto cornerPages=catalogue_.Intersecting(corner);
        if(!first||!last||*first!=TerritorialCatalog::Cell{0,0}||
           *last!=TerritorialCatalog::Cell{999,999}||
           catalogue_.Locate(domain.right,domain.back)||
           cornerPages.size()!=1u||cornerPages.front()!=TerritorialCatalog::Page{0,0})
            Fail("TERR-02 grid coverage");
        char audit[320];std::snprintf(audit,sizeof(audit),
            "terr02_catalog cells=%llu pages=%llu cell_m=%.0f page_m=%.0f support_routes=1 plant_routes=0 source_meshes=1 source_triangles=%u implicit=1 validated=1\r\n",
            static_cast<unsigned long long>(TerritorialCatalog::CellCount),
            static_cast<unsigned long long>(TerritorialCatalog::PageCount),TerritorialTileMeters,
            TerritorialTileMeters*TerritorialCatalog::PageCells,range.indexCount/3u);
        DiagnosticLine(audit);
        char line[256];std::snprintf(line,sizeof(line),
            "terr01_ground center_x=%.3f center_z=%.3f y=%.3f side_m=10000 area_km2=100 routes=1 triangles=%u extents=0\r\n",
            cx_,cz_,y_,range.indexCount/3u);DiagnosticLine(line);
    }
};
}
