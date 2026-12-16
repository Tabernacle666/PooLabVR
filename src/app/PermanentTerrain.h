#pragma once
#include "Assets.h"
#include "PlanetSurface.h"
#include "NativeMudTerrain.h"
#include <memory>
#include "PlanetReception.h"
#include "TerritorialCatalog.h"
#include <algorithm>
#include <cmath>
#include <limits>
#include <optional>
#include <map>
#include <cstdio>

namespace OASIS {
void DiagnosticLine(const char*) noexcept;
// Historical soil datum, materials and territorial lattice. Only legacy
// non-BETA sessions install the original permanent support mesh.
class PermanentTerrain {
    static constexpr float Half=float(TerritorialCatalog::Side*.5);
    TerritorialCatalog catalogue_;
    float cx_{},cz_{},y_{};
    std::vector<BuildingFootprint> sites_;
    bool ready_{};
    std::shared_ptr<NativeMudTerrain> mud_;
    static XMFLOAT3 SiteLocal(const BuildingFootprint& site,float x,float z)noexcept{
        const float dx=x-site.origin.x,dz=z-site.origin.z;
        const float c=std::cos(site.yaw),s=std::sin(site.yaw);
        return {c*dx-s*dz,0.f,s*dx+c*dz};
    }
    static XMFLOAT3 SiteWorld(const BuildingFootprint& site,float x,float z)noexcept{
        const float c=std::cos(site.yaw),s=std::sin(site.yaw);
        return {site.origin.x+c*x+s*z,site.origin.y,site.origin.z-s*x+c*z};
    }
    bool InSite(float x,float z)const noexcept{
        for(const auto& site:sites_){
            if(site.yaw==0.f){
                if(x>site.origin.x&&x<site.origin.x+site.width&&z>site.origin.z&&z<site.origin.z+site.depth)return true;
            }else{
                const auto p=SiteLocal(site,x,z);
                if(p.x>0.f&&p.x<site.width&&p.z>0.f&&p.z<site.depth)return true;
            }
        }
        return false;
    }
    using Polygon=std::vector<XMFLOAT3>;
    // Subtract oriented basement rectangles from the permanent support.
    // Split convex pieces by the four half-planes; retain only outside
    // pieces, so neither a rectangular hole nor a duplicate ground route
    // appears around a rotated building.
    static std::vector<Polygon> SubtractSite(std::vector<Polygon> input,const BuildingFootprint& site){
        std::vector<Polygon> output;
        const auto distance=[&](XMFLOAT3 p,unsigned edge){
            const auto q=SiteLocal(site,p.x,p.z);
            switch(edge){case 0:return q.x;case 1:return site.width-q.x;case 2:return q.z;default:return site.depth-q.z;}
        };
        const auto clip=[&](const Polygon& polygon,unsigned edge,bool inside){
            Polygon result;if(polygon.empty())return result;
            auto a=polygon.back();float da=distance(a,edge)*(inside?1.f:-1.f);
            for(const auto b:polygon){
                const float db=distance(b,edge)*(inside?1.f:-1.f);
                if((da>=0.f)!=(db>=0.f)){
                    const double k=double(da)/(double(da)-double(db));
                    result.push_back({float(double(a.x)+(double(b.x)-a.x)*k),a.y,
                                      float(double(a.z)+(double(b.z)-a.z)*k)});
                }
                if(db>=0.f)result.push_back(b);
                a=b;da=db;
            }
            return result;
        };
        for(auto& polygon:input){
            for(unsigned edge=0;edge<4&&polygon.size()>=3;++edge){
                auto outside=clip(polygon,edge,false);
                if(outside.size()>=3)output.push_back(std::move(outside));
                polygon=clip(polygon,edge,true);
            }
        }
        return output;
    }
public:
    void PrepareSource(SceneData& scene,std::span<const BuildingFootprint> sites,std::optional<XMFLOAT3> fixedCenter={}){
        if(sites.empty()&&!fixedCenter)Fail("TERR-01 requires a ground origin");
        sites_.assign(sites.begin(),sites.end());
        float lx=sites.empty()?fixedCenter->x:sites.front().origin.x,rx=lx,
            lz=sites.empty()?fixedCenter->z:sites.front().origin.z,rz=lz;
        for(const auto& site:sites_)for(float x:{0.f,site.width})for(float z:{0.f,site.depth}){
            const auto p=SiteWorld(site,x,z);
            lx=std::min(lx,p.x);rx=std::max(rx,p.x);lz=std::min(lz,p.z);rz=std::max(rz,p.z);
        }
        cx_=fixedCenter?fixedCenter->x:(lx+rx)*.5f;cz_=fixedCenter?fixedCenter->z:(lz+rz)*.5f;
        if(lx<=cx_-Half||rx>=cx_+Half||lz<=cz_-Half||rz>=cz_+Half)Fail("TERR-01 footprint exceeds continent");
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
        catalogue_.Set(cx_,cz_,y_,[&](double x,double z){
            // A level apron covers every triangle clipped by a foundation.
            // Blend the graded soil back into the surrounding surface.
            double nearest=std::numeric_limits<double>::infinity();
            for(const auto& site:sites_){
                const auto p=SiteLocal(site,float(x),float(z));
                nearest=std::min(nearest,std::hypot(double(p.x-std::clamp(p.x,0.f,site.width)),
                    double(p.z-std::clamp(p.z,0.f,site.depth))));
            }
            const double apron=std::sqrt(2.)*TerritorialCatalog::SupportStep;
            const double t=std::clamp((nearest-apron)/(3.*apron),0.,1.);
            return 1.-t*t*(3.-2.*t);
        });
        ready_=true;
    }
    const TerritorialCatalog& Catalogue()const noexcept{return catalogue_;}
    void PrepareMud(XMFLOAT3 center,bool longX,bool reverse=false){
        // The experiment is an explicit site, separate from building footprints.
        auto candidate=std::make_shared<NativeMudTerrain>(center.x,center.z,y_,longX,reverse);
        const auto b=candidate->Bounds();
        if(b.origin.x<cx_-Half||b.origin.z<cz_-Half||
           b.origin.x+b.width>cx_+Half||b.origin.z+b.depth>cz_+Half)
            Fail("CAPACITES mud site outside support");
        for(const auto& site:sites_){
            float lx=1.e20f,lz=1.e20f,rx=-1.e20f,rz=-1.e20f;
            for(float x:{0.f,site.width})for(float z:{0.f,site.depth}){
                const auto q=SiteWorld(site,x,z);
                lx=std::min(lx,q.x);rx=std::max(rx,q.x);lz=std::min(lz,q.z);rz=std::max(rz,q.z);
            }
            if(lx<b.origin.x+b.width&&rx>b.origin.x&&lz<b.origin.z+b.depth&&rz>b.origin.z)
                Fail("CAPACITES mud site overlaps architecture");
        }
        mud_=std::move(candidate);
    }
    NativeMudTerrain* Mud()const noexcept{return mud_.get();}
    bool AllowsTree(XMFLOAT3 p,float radius)const noexcept{
        if(!catalogue_.Contains(p.x,p.z))return false;
        if(mud_&&(!mud_->InReceptionRadius(p)||mud_->Intersects(p,radius)))return false;
        for(const auto& site:sites_){
            if(site.yaw==0.f){
                const float x=std::clamp(p.x,site.origin.x,site.origin.x+site.width);
                const float z=std::clamp(p.z,site.origin.z,site.origin.z+site.depth);
                if(std::hypot(p.x-x,p.z-z)<radius)return false;
            }else{
                const auto q=SiteLocal(site,p.x,p.z);
                if(std::hypot(q.x-std::clamp(q.x,0.f,site.width),q.z-std::clamp(q.z,0.f,site.depth))<radius)return false;
            }
        }
        return true;
    }
    XMFLOAT4 Bounds()const noexcept{return {cx_,cz_,y_,ready_?Half:0.f};}
    std::optional<float> Height(XMFLOAT3 p)const noexcept{
        if(!ready_||!std::isfinite(p.x)||!std::isfinite(p.z)||InSite(p.x,p.z))return std::nullopt;
        if(mud_&&catalogue_.Contains(p.x,p.z))return mud_->Height(p);
        if(!FirstPlanetReception&&catalogue_.Contains(p.x,p.z)&&p.y>=catalogue_.Body().center.y)
            return catalogue_.Support(p.x,p.z);
        const auto contact=PlanetSurface{catalogue_.Body(),Half}.ContactHeight({p.x,p.y,p.z});
        return contact?std::optional<float>{float(*contact)}:std::nullopt;
    }
    double OpticalReach(XMFLOAT3 p)const noexcept{
        if(!ready_)return 0.;
        const auto altitude=(WorldPoint{p.x,p.y,p.z}-catalogue_.Body().center).Length()-Planet::Radius;
        const auto horizon=std::sqrt(std::max(0.,altitude*(2.*Planet::Radius+altitude)));
        if(FirstPlanetReception)return std::max(horizon,PlanetSurface::Stock+std::abs(altitude));
        const auto campus=std::hypot(std::hypot(double(std::abs(p.x-cx_)+Half),double(std::abs(p.z-cz_)+Half)),double(p.y-y_))+10.;
        return std::max({campus,horizon,PlanetSurface::Stock+std::abs(altitude)});
    }
    void InstallMudSupport(SceneData& scene,WorldRegistry& world)const{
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
        // Ground037 captures a real 2.1 m square; keep all three maps on the same metric UVs.
        constexpr float soilUv=1.f/2.1f;
        auto& m=scene.meshes;MeshRange range{};
        range.firstVertex=uint32_t(m.vertices.size());range.firstIndex=uint32_t(m.indices.size());
        range.firstMeshlet=uint32_t(m.meshlets.size());
        const bool oriented=mud_||std::any_of(sites_.begin(),sites_.end(),[](const auto& site){return site.yaw!=0.f;});
        if(oriented){
            std::vector<Polygon> pieces{{{cx_-Half,0,cz_-Half},{cx_-Half,0,cz_+Half},
                                         {cx_+Half,0,cz_+Half},{cx_+Half,0,cz_-Half}}};
            for(const auto& site:sites_)pieces=SubtractSite(std::move(pieces),site);
            if(mud_)pieces=SubtractSite(std::move(pieces),mud_->Bounds());
            for(const auto& polygon:pieces){
                const auto first=uint32_t(m.vertices.size());
                for(const auto p:polygon)m.vertices.push_back(Vertex{{p.x-cx_,0.f,p.z-cz_},{0.f,1.f,0.f},{p.x*soilUv,p.z*soilUv}});
                for(uint32_t k=1;k+1<polygon.size();++k){
                    const auto a=polygon[0],b=polygon[k],c=polygon[k+1];
                    const double area=(double(b.z)-a.z)*(double(c.x)-a.x)-(double(b.x)-a.x)*(double(c.z)-a.z);
                    if(area>1.e-8)m.indices.insert(m.indices.end(),{first,first+k,first+k+1});
                }
            }
        }else for(size_t x=1;x<xs.size();++x)for(size_t z=1;z<zs.size();++z){
            const float a=xs[x-1],b=xs[x],c=zs[z-1],d=zs[z];
            if(InSite((a+b)*.5f,(c+d)*.5f))continue;
            const uint32_t i=uint32_t(m.vertices.size());
            auto vertex=[&](float px,float pz){return Vertex{{px-cx_,0.f,pz-cz_},{0.f,1.f,0.f},{px*soilUv,pz*soilUv}};};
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
        if(mud_)mud_->Install(scene,world,object.material);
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
    void Install(SceneData& scene,WorldRegistry& world)const{
        if(mud_){InstallMudSupport(scene,world);return;}
        if(!ready_)Fail("TERR-01 source not prepared");
        const auto mat=std::find(scene.materialNames.begin(),scene.materialNames.end(),"Island soil");
        if(mat==scene.materialNames.end())Fail("TERR-01 soil material missing");
        const auto domain=catalogue_.Domain();
        // Ground037 captures a real 2.1 m square; keep all three maps on the same metric UVs.
        constexpr float soilUv=1.f/2.1f;
        auto& m=scene.meshes;MeshRange range{};
        range.firstVertex=uint32_t(m.vertices.size());range.firstIndex=uint32_t(m.indices.size());
        range.firstMeshlet=uint32_t(m.meshlets.size());
        const auto vertex=[&](float x,float z){
            const auto height=catalogue_.Support(x,z);
            const float dx=catalogue_.Support(x-1.,z)-catalogue_.Support(x+1.,z);
            const float dz=catalogue_.Support(x,z-1.)-catalogue_.Support(x,z+1.);
            const float inv=1.f/std::sqrt(4.f+dx*dx+dz*dz);
            return Vertex{{x-cx_,height-y_,z-cz_},{dx*inv,2.f*inv,dz*inv},{x*soilUv,z*soilUv}};
        };
        constexpr auto step=TerritorialCatalog::SupportStep;
        for(int j=0;j<TerritorialCatalog::SupportIntervals;++j)
        for(int i=0;i<TerritorialCatalog::SupportIntervals;++i){
            const float x=float(domain.left+i*step),z=float(domain.front+j*step);
            const float right=float(domain.left+(i+1)*step),back=float(domain.front+(j+1)*step);
            std::vector<Polygon> pieces;
            bool clipped=false;
            for(const auto& site:sites_){
                const auto q=SiteLocal(site,(x+right)*.5f,(z+back)*.5f);
                const float radius=float(step*.7071067811865476)+.01f;
                if(q.x< -radius||q.x>site.width+radius||q.z< -radius||q.z>site.depth+radius)continue;
                if(!clipped){
                    pieces={{{x,0,z},{x,0,back},{right,0,back},{right,0,z}}};
                    clipped=true;
                }
                pieces=SubtractSite(std::move(pieces),site);
                if(pieces.empty())break;
            }
            if(!clipped){
                const auto base=uint32_t(m.vertices.size());
                m.vertices.insert(m.vertices.end(),{vertex(x,z),vertex(x,back),vertex(right,back),vertex(right,z)});
                m.indices.insert(m.indices.end(),{base,base+1,base+2,base,base+2,base+3});
                continue;
            }
            for(const auto& polygon:pieces){
                const auto first=uint32_t(m.vertices.size());
                for(const auto p:polygon)m.vertices.push_back(vertex(p.x,p.z));
                for(uint32_t k=1;k+1<polygon.size();++k){
                    const auto a=polygon[0],b=polygon[k],c=polygon[k+1];
                    const double area=(double(b.z)-a.z)*(double(c.x)-a.x)-(double(b.x)-a.x)*(double(c.z)-a.z);
                    if(area>1.e-8)m.indices.insert(m.indices.end(),{first,first+k,first+k+1});
                }
            }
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
