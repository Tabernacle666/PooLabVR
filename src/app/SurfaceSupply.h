#pragma once
#include "PlanetSurface.h"
#include "OceanGeography.h"
#include "EarthMatter.h"
#include "EarthSoilAdmission.h"
#include "Graphics.h"
#include "WorldRegistry.h"
#include <future>
#include <map>
#include <set>
#include <cstdio>

namespace OASIS {
void DiagnosticLine(const char*) noexcept;
class SurfaceSupply {
    using Clock=std::chrono::steady_clock;
    struct Batch {
        GpuTileKey key{};
        WorldPoint anchor{};
        std::vector<Vertex> vertices;
        float radius{};
    };
    struct Page {
        uint32_t mesh{};
        uint64_t route{};
        WorldPoint anchor{};
        Clock::time_point requested;
        float radius=float(std::sqrt(3.)*PlanetSurface::Page*.5);
    };
    PlanetSurface surface_;
    std::optional<EarthSoilAdmission> technical_;
    std::vector<BuildingFootprint> localMatter_;
    std::optional<uint32_t> inFlight_;
    // One shared-buffer submission in flight; group independent ranges under
    // the existing runtime mesh batch fence. Grow the work allowance only
    // when the preceding saturated batch completed at display cadence.
    bool batchOpen_{},batchRecording_{},batchLimited_{};
    size_t triangleBudget_{},batchTriangles_{},batchMeshes_{};
    Clock::time_point lastAdvance_{},reportStart_{};
    uint64_t reportBatches_{},reportMeshes_{},reportTriangles_{},reportWaiting_{};
    size_t reportPeakMeshes_{};
    std::optional<uint32_t> Upload(Graphics& graphics,std::span<const Vertex> vertices){
        const size_t triangles=vertices.size()/3u;
        if(batchOpen_&&batchMeshes_&&batchTriangles_+triangles>triangleBudget_){
            batchLimited_=true;return {};
        }
        if(batchOpen_&&!batchRecording_){graphics.BeginRuntimeMeshBatch();batchRecording_=true;}
        auto mesh=graphics.CreateRuntimeMesh(vertices);
        if(mesh&&(FirstPlanetReception||batchOpen_)){
            inFlight_=mesh; // all ranges in a batch receive this same fence
            if(batchOpen_){batchTriangles_+=triangles;++batchMeshes_;}
        }
        return mesh;
    }
    void ReportSupply(Clock::time_point now){
        if(reportStart_==Clock::time_point{})reportStart_=now;
        if(std::chrono::duration<double>(now-reportStart_).count()<1.)return;
        if(reportBatches_||reportWaiting_){
            char line[320];std::snprintf(line,sizeof(line),
                "surface_supply batches=%llu meshes=%llu triangles=%llu peak_meshes=%zu wait_frames=%llu budget_tri=%zu\r\n",
                (unsigned long long)reportBatches_,(unsigned long long)reportMeshes_,
                (unsigned long long)reportTriangles_,reportPeakMeshes_,
                (unsigned long long)reportWaiting_,triangleBudget_);
            DiagnosticLine(line);
        }
        reportStart_=now;reportBatches_=reportMeshes_=reportTriangles_=reportWaiting_=0;reportPeakMeshes_=0;
    }
    uint32_t material_{},capacity_{};
    std::map<GpuTileKey,std::vector<Page>> pages_;
    std::set<GpuTileKey> demand_;
    std::future<std::vector<Batch>> pending_;
    std::vector<Batch> ready_;
    Clock::time_point started_;
    double latency_{},previousTime_{};
    WorldPoint previous_{};
    // The planet owns the surrounding support. Cut only the local matter
    // footprint from both the detailed pages and the horizon shell.
    template<class Emit> static void EmitOutsideMatter(const PlanetSurface& surface,
        const BuildingFootprint& r,WorldPoint a,WorldPoint b,WorldPoint c,Emit emit){
        if(std::max({a.y,b.y,c.y})<surface.body.center.y){emit(a,b,c);return;}
        const double left=r.origin.x,right=left+r.width,front=r.origin.z,back=front+r.depth;
        if(std::max({a.x,b.x,c.x})<=left||std::min({a.x,b.x,c.x})>=right||
           std::max({a.z,b.z,c.z})<=front||std::min({a.z,b.z,c.z})>=back){emit(a,b,c);return;}
        std::vector<WorldPoint> inside{a,b,c};
        for(unsigned edge=0;edge<4&&!inside.empty();++edge){
            auto distance=[&](WorldPoint p){
                switch(edge){case 0:return p.x-left;case 1:return right-p.x;
                    case 2:return p.z-front;default:return back-p.z;}
            };
            std::vector<WorldPoint> next,outside;
            auto previous=inside.back();double d0=distance(previous);
            for(auto current:inside){
                const double d1=distance(current);
                if((d0>=0.)!=(d1>=0.)){
                    const auto cut=previous+(current-previous)*(d0/(d0-d1));
                    next.push_back(cut);outside.push_back(cut);
                }
                if(d1>=0.)next.push_back(current);else outside.push_back(current);
                previous=current;d0=d1;
            }
            for(size_t k=1;k+1<outside.size();++k){
                const auto u=outside[k]-outside[0],v=outside[k+1]-outside[0];
                if(std::abs(u.x*v.z-u.z*v.x)>1.e-12)emit(outside[0],outside[k],outside[k+1]);
            }
            inside=std::move(next);
        }
    }
    template<class Emit> static void EmitOutsideSites(const PlanetSurface& surface,
        const std::vector<BuildingFootprint>& sites,size_t i,WorldPoint a,WorldPoint b,WorldPoint c,const Emit& emit){
        const auto visit=[&](auto&& self,size_t n,WorldPoint x,WorldPoint y,WorldPoint z)->void{
            if(n==sites.size()){emit(x,y,z);return;}
            EmitOutsideMatter(surface,sites[n],x,y,z,[&](WorldPoint u,WorldPoint v,WorldPoint w){
                self(self,n+1,u,v,w);
            });
        };
        visit(visit,i,a,b,c);
    }
    static WorldPoint ReliefNormal(const PlanetSurface& surface,WorldPoint a,WorldPoint b,WorldPoint c){
        const auto u=b-a,v=c-a;
        auto n=WorldPoint{u.y*v.z-u.z*v.y,u.z*v.x-u.x*v.z,u.x*v.y-u.y*v.x};
        const auto up=surface.body.Up(a);
        const auto len=n.Length();
        if(len<1.e-9)return up;
        if(n.x*up.x+n.y*up.y+n.z*up.z<0.)n=n*(-1.);
        return n*(1./len);
    }
    static Batch Build(const PlanetSurface& surface,GpuTileKey key,const std::vector<BuildingFootprint>& matter){
        Batch batch;batch.key=key;
        const auto half=PlanetSurface::Page*.5;
        batch.anchor=surface.Lower(key)+WorldPoint{half,half,half};
        const auto vertex=[&](WorldPoint p,float biome,WorldPoint reliefNormal){
            const auto n=EarthFreeRoam()?reliefNormal:surface.body.Up(p);
            batch.radius=std::max(batch.radius,float((p-batch.anchor).Length()));
            const auto v=RelativeTo(p,batch.anchor);
            batch.vertices.push_back(Vertex{{v.x,v.y,v.z},{float(n.x),float(n.y),float(n.z)},
                {float((p.x-(EarthFreeRoam()?surface.body.center.x:0.))/2.1),float((p.z-(EarthFreeRoam()?surface.body.center.z:0.))/2.1)},{OceanGeography::Coast(p-surface.body.center),biome}});
        };
        surface.Generate(key,[&](WorldPoint a,WorldPoint b,WorldPoint c){
            EmitOutsideSites(surface,matter,0,surface.Warp(a),surface.Warp(b),surface.Warp(c),[&](WorldPoint x,WorldPoint y,WorldPoint z){
                const float biome=EarthFreeRoam()?EarthTerrainClass((x+y+z)*(1./3.)-surface.body.center):1.f;
                const auto n=EarthFreeRoam()?ReliefNormal(surface,x,y,z):WorldPoint{};
                vertex(x,biome,n);vertex(y,biome,n);vertex(z,biome,n);
            });
        });
        return batch;
    }
    struct Extension {
        WorldPoint surface{};
        double reach{},projection{};
        std::set<GpuTileKey> fine;
        std::vector<Batch> batches;
        std::vector<Page> meshes;
    };
    Extension active_;
    std::optional<Extension> staging_;
    std::future<Extension> horizon_;
    static Extension BuildExtension(PlanetSurface surface,WorldPoint eye,Extension result,uint32_t capacity,std::vector<BuildingFootprint> matter){
        auto vertex=[&](WorldPoint p,float biome,WorldPoint reliefNormal){
            auto& batch=result.batches.back();
            const auto n=EarthFreeRoam()?reliefNormal:surface.body.Up(p);
            const auto v=RelativeTo(p,batch.anchor);
            batch.radius=std::max(batch.radius,float((p-batch.anchor).Length()));
            batch.vertices.push_back(Vertex{{v.x,v.y,v.z},{float(n.x),float(n.y),float(n.z)},
                {float((p.x-(EarthFreeRoam()?surface.body.center.x:0.))/2.1),float((p.z-(EarthFreeRoam()?surface.body.center.z:0.))/2.1)},{OceanGeography::Coast(p-surface.body.center),biome}});
        };
        surface.Extend(eye,result.reach,result.projection,result.fine,[&](WorldPoint a,WorldPoint b,WorldPoint c){
            EmitOutsideSites(surface,matter,0,surface.Warp(a),surface.Warp(b),surface.Warp(c),[&](WorldPoint x,WorldPoint y,WorldPoint z){
                const float biome=EarthFreeRoam()?EarthTerrainClass((x+y+z)*(1./3.)-surface.body.center):1.f;
                if(result.batches.empty()||result.batches.back().vertices.size()>=3ull*capacity){
                    Batch block;block.anchor=x;result.batches.push_back(std::move(block));
                }
                const auto n=EarthFreeRoam()?ReliefNormal(surface,x,y,z):WorldPoint{};
                vertex(x,biome,n);vertex(y,biome,n);vertex(z,biome,n);
            });
        });
        return result;
    }
    static void Retire(Graphics& graphics,WorldRegistry& world,const Page& part){
        if(part.route)world.Erase(part.route);
        graphics.ReleaseRuntimeMesh(part.mesh);
    }
    void Publish(WorldRegistry& world,Page& part)const{
        WorldObject o{};
        o.origin=part.anchor;
        o.previous=o.current;o.material=material_;o.mesh=part.mesh;
        o.tileLayer=TerrainTileLayer;o.boundRadius=part.radius;
        part.route=world.Create(o);
    }
    bool UploadPart(Graphics& graphics,Batch& batch){
        const size_t count=std::min(batch.vertices.size(),size_t(capacity_)*3u);
        auto& page=pages_[batch.key];
        if(count){
            auto mesh=Upload(graphics,std::span<const Vertex>(batch.vertices).last(count));
            if(!mesh)return false;
            page.push_back({*mesh,0,batch.anchor,started_,std::max(batch.radius,float(std::sqrt(3.)*PlanetSurface::Page*.5))});
            batch.vertices.resize(batch.vertices.size()-count);
        }
        return true;
    }
    void PublishReady(Graphics& graphics,WorldRegistry& world){
        for(auto& [key,parts]:pages_)for(auto& part:parts){
            if(part.route||!graphics.RuntimeMeshReady(part.mesh))continue;
            Publish(world,part);
            latency_=std::chrono::duration<double>(Clock::now()-part.requested).count();
        }
    }
    void Extend(Graphics& graphics,WorldRegistry& world,WorldPoint eye,double projection){
        using namespace std::chrono;
        if(horizon_.valid()){
            if(horizon_.wait_for(seconds(0))!=std::future_status::ready)return;
            staging_=horizon_.get();
        }
        if(staging_){
            auto& next=*staging_;
            // Discard an obsolete launch without removing the current shell.
            for(auto key:next.fine)if(!pages_.contains(key)){
                for(const auto& part:next.meshes)Retire(graphics,world,part);
                staging_.reset();return;
            }
            while(!next.batches.empty()){
                auto& block=next.batches.back();
                auto mesh=Upload(graphics,block.vertices);
                if(!mesh)return;
                next.meshes.push_back({*mesh,0,block.anchor,{},block.radius});
                next.batches.pop_back();
            }
            for(auto& part:next.meshes)if(!graphics.RuntimeMeshReady(part.mesh))return;
            for(auto& part:next.meshes)Publish(world,part);
            for(const auto& part:active_.meshes)Retire(graphics,world,part);
            active_=std::move(next);staging_.reset();
        }
        const auto chord=surface_.HorizonChord(eye);
        if(chord<=surface_.fineReach){
            for(const auto& part:active_.meshes)Retire(graphics,world,part);
            active_={};return;
        }
        const auto point=surface_.body.Surface(eye);
        const auto drift=(point-active_.surface).Length();
        const double page=PlanetSurface::Page;
        std::set<GpuTileKey> published;
        for(const auto& [key,parts]:pages_)if(demand_.contains(key)&&
            std::all_of(parts.begin(),parts.end(),[](const Page& part){return part.route!=0;}))
            published.insert(key);
        for(const auto& batch:ready_)published.erase(batch.key);
        if(active_.fine==published&&chord+drift<=active_.reach&&active_.reach-chord<=2.*page&&
            projection<=active_.projection)return;
        Extension request;
        request.surface=point;request.reach=std::ceil(chord/page)*page+page;
        request.projection=std::ceil(projection);request.fine=std::move(published);
        horizon_=std::async(std::launch::async,BuildExtension,surface_,eye,std::move(request),capacity_,localMatter_);
    }
public:
    SurfaceSupply(const SceneData& scene,const Planet& body,double half,std::vector<BuildingFootprint> matter={}):surface_{body,half,FirstPlanetReception?ReceptionResidentRadius:PlanetSurface::Stock},localMatter_(matter){
        const auto it=std::find(scene.materialNames.begin(),scene.materialNames.end(),"Island soil");
        if(it==scene.materialNames.end()||scene.runtimeMeshPages.empty())Fail("Missing native surface resources");
        material_=uint32_t(it-scene.materialNames.begin());
        capacity_=scene.runtimeMeshPages.front().triangleCapacity;
        triangleBudget_=capacity_;
        if(EarthFreeRoam())technical_.emplace(*ActiveEarthAtlas,surface_);
    }
    // Bootstrap only the page containing the initial eye's surface point,
    // using the very same resident page and retirement path as later movement.
    // The rest of the requested stock is supplied by Advance as usual.
    void Prime(Graphics& graphics,WorldRegistry& world,WorldPoint viewer){
        started_=Clock::now();
        for(const auto key:surface_.Request(viewer,0.)){
            auto batch=Build(surface_,key,localMatter_);
            do{
                if(!UploadPart(graphics,batch))Fail("Initial native surface upload");
                if(inFlight_){
                    graphics.WaitBootstrapFrame();
                    if(!graphics.RuntimeMeshReady(*inFlight_))Fail("Initial native surface publication");
                    inFlight_.reset();
                }
                PublishReady(graphics,world);
            }while(!batch.vertices.empty());
        }
    }
    void Advance(Graphics& graphics,WorldRegistry& world,WorldPoint viewer,double time,double projection,double displaySeconds){
        using namespace std::chrono;
        if(technical_)technical_->Update(viewer);
        const auto now=Clock::now();
        const double interval=lastAdvance_==Clock::time_point{}?displaySeconds:duration<double>(now-lastAdvance_).count();
        lastAdvance_=now;
        ReportSupply(now);
        if(inFlight_){
            const bool ready=graphics.RuntimeMeshReady(*inFlight_);
            const bool late=displaySeconds>0.&&interval>displaySeconds*1.05;
            if(!ready||late)triangleBudget_=std::max(size_t(capacity_),triangleBudget_/2u);
            else if(batchLimited_&&displaySeconds>0.&&interval>0.)
                triangleBudget_+=size_t(capacity_);
            if(!ready){++reportWaiting_;return;}
            inFlight_.reset();
        }
        batchLimited_=false;batchTriangles_=batchMeshes_=0;
        const auto dt=time-previousTime_;
        const auto displacement=viewer-previous_;
        const auto predicted=previousTime_>0.&&dt>0.?viewer+displacement*(latency_/dt):viewer;
        previous_=viewer;previousTime_=time;
        const auto current=surface_.Request(viewer,surface_.fineReach);
        std::set<GpuTileKey> desired(current.begin(),current.end());
        if(!FirstPlanetReception&&latency_>0.&&PlanetSurface::Distance2(predicted-viewer)>0.&&displacement.Length()<surface_.fineReach){
            const auto ahead=surface_.Request(predicted,surface_.fineReach);
            desired.insert(ahead.begin(),ahead.end());
        }
        demand_=std::move(desired);
        // A departing fine page still closes a hole in the published shell.
        // Retire it only after the replacement reaches the registry.
        const bool overlap=(surface_.body.Surface(viewer)-active_.surface).Length()<=
            active_.reach+surface_.HorizonChord(viewer);
        for(auto it=pages_.begin();it!=pages_.end();){
            if(demand_.contains(it->first)||(overlap&&active_.fine.contains(it->first))){++it;continue;}
            for(const auto& part:it->second)Retire(graphics,world,part);
            it=pages_.erase(it);
        }
        if(pending_.valid()&&pending_.wait_for(seconds(0))==std::future_status::ready)
            ready_=pending_.get();
        // Retired ranges are collected before opening the shared command list.
        // Publish completed work before recording new writes.
        PublishReady(graphics,world);
        batchOpen_=true;batchRecording_=false;
        while(!ready_.empty()){
            auto& batch=ready_.back();
            if(!demand_.contains(batch.key)){ready_.pop_back();continue;}
            if(!UploadPart(graphics,batch))break; // still in use by a previous submission
            if(batch.vertices.empty())ready_.pop_back();
        }
        Extend(graphics,world,viewer,projection);
        if(batchRecording_)graphics.EndRuntimeMeshBatch();
        batchOpen_=batchRecording_=false;
        if(batchMeshes_){
            ++reportBatches_;reportMeshes_+=batchMeshes_;reportTriangles_+=batchTriangles_;
            reportPeakMeshes_=std::max(reportPeakMeshes_,batchMeshes_);
        }
        if(pending_.valid()||!ready_.empty())return;
        std::vector<GpuTileKey> missing;
        for(auto key:demand_)if(!pages_.contains(key))missing.push_back(key);
        if(missing.empty())return;
        started_=Clock::now();
        pending_=std::async(std::launch::async,[surface=surface_,matter=localMatter_,keys=std::move(missing),viewer]{
            std::vector<Batch> result;
            for(const auto key:keys)result.push_back(Build(surface,key,matter));
            std::sort(result.begin(),result.end(),[&](const Batch& a,const Batch& b){
                return PlanetSurface::Distance2(a.anchor-viewer)>PlanetSurface::Distance2(b.anchor-viewer);
            });
            return result;
        });
    }
};
}
