#pragma once
#include "Assets.h"
#include "WorldRegistry.h"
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
    static constexpr float Half=5000.f;
    static constexpr unsigned GridIntervals=160u;
    static constexpr float GridStep=2.f*Half/float(GridIntervals);
    float cx_{},cz_{},y_{};
    std::vector<BuildingFootprint> sites_;
    bool ready_{};
    bool InSite(float x,float z)const noexcept{
        for(const auto& s:sites_)
            if(x>s.origin.x&&x<s.origin.x+s.width&&z>s.origin.z&&z<s.origin.z+s.depth)return true;
        return false;
    }
public:
    void PrepareSource(SceneData& scene,std::span<const BuildingFootprint> sites){
        if(sites.empty())Fail("TERR-01 requires OASIS footprint");
        sites_.assign(sites.begin(),sites.end());
        float lx=sites.front().origin.x,rx=lx,lz=sites.front().origin.z,rz=lz;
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
        ready_=true;
    }
    XMFLOAT4 Bounds()const noexcept{return {cx_,cz_,y_,ready_?Half:0.f};}
    std::optional<float> Height(XMFLOAT3 p)const noexcept{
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
        // Bound the former kilometre-long primitives with a fixed grid.
        // Footprint cuts share exact axes; no camera-dependent topology.
        std::vector<float> xs,zs;
        xs.reserve(GridIntervals+1u+2u*sites_.size());
        zs.reserve(GridIntervals+1u+2u*sites_.size());
        for(unsigned i=0;i<=GridIntervals;++i){
            const float offset=-Half+float(i)*GridStep;
            xs.push_back(cx_+offset);
            zs.push_back(cz_+offset);
        }
        for(const auto& s:sites_){
            xs.insert(xs.end(),{s.origin.x,s.origin.x+s.width});
            zs.insert(zs.end(),{s.origin.z,s.origin.z+s.depth});
        }
        auto sortUnique=[](auto& a){std::sort(a.begin(),a.end());a.erase(std::unique(a.begin(),a.end()),a.end());};
        sortUnique(xs);sortUnique(zs);
        auto& m=scene.meshes;MeshRange range{};
        range.firstVertex=uint32_t(m.vertices.size());range.firstIndex=uint32_t(m.indices.size());
        range.firstMeshlet=uint32_t(m.meshlets.size());
        // Spatial 4x4 blocks: 16 quads / 64 vertices per full meshlet.
        float maxEdge=0.f;
        for(size_t bx=1;bx<xs.size();bx+=4u)for(size_t bz=1;bz<zs.size();bz+=4u)
            for(size_t x=bx;x<std::min(bx+4u,xs.size());++x)
                for(size_t z=bz;z<std::min(bz+4u,zs.size());++z){
                    const float a=xs[x-1],b=xs[x],c=zs[z-1],d=zs[z];
                    if(InSite((a+b)*.5f,(c+d)*.5f))continue;
                    maxEdge=std::max(maxEdge,std::max(b-a,d-c));
                    const uint32_t i=uint32_t(m.vertices.size());
                    auto vertex=[&](float px,float pz){return Vertex{{px-cx_,0.f,pz-cz_},{0.f,1.f,0.f},{px*.25f,pz*.25f}};};
                    m.vertices.insert(m.vertices.end(),{vertex(a,c),vertex(a,d),vertex(b,d),vertex(b,c)});
                    m.indices.insert(m.indices.end(),{i,i+1,i+2,i,i+2,i+3});
                }
        if(maxEdge>GridStep+.01f)Fail("TERR-01 ground primitive exceeds fixed grid");
        FinishRange(m,range);
        WorldObject object{};
        object.mesh=uint32_t(m.ranges.size());object.material=uint32_t(mat-scene.materialNames.begin());
        object.current.p={cx_,y_,cz_};object.previous=object.current;
        object.boundRadius=std::hypot(Half,Half)+1.f;
        object.tileLayer=TerrainTileLayer;
        m.ranges.push_back(range);m.deformations.emplace_back();m.motions.emplace_back();m.skin.resize(m.vertices.size());
        if(!scene.triangleSolids.empty())scene.triangleSolids.resize(m.indices.size()/3u,Invalid);
        world.Create(object);
        char line[256];std::snprintf(line,sizeof(line),
            "terr01_ground center_x=%.3f center_z=%.3f y=%.3f side_m=10000 area_km2=100 routes=1 triangles=%u meshlets=%u max_quad_edge_m=%.3f extents=0\r\n",
            cx_,cz_,y_,range.indexCount/3u,range.meshletCount,maxEdge);DiagnosticLine(line);
    }
};
}
