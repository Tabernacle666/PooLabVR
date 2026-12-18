#pragma once
#include "PlanetSurface.h"
#include "OceanGeography.h"
#include "EarthMatter.h"
#include "EarthSoilAdmission.h"
#include "EarthSoilMesh.h"
#include "EarthRoadMesh.h"
#include "Graphics.h"
#include "WorldRegistry.h"
#include <future>
#include <map>
#include <set>
#include <cstdio>
#include <cstring>
#include <tuple>

namespace OASIS {
void DiagnosticLine(const char*) noexcept;
class SurfaceSupply {
    using Clock=std::chrono::steady_clock;
    struct Batch {
        GpuTileKey key{};
        WorldPoint anchor{};
        std::vector<Vertex> vertices;
        std::vector<size_t> boundaries;
        float radius{};
        bool replacement{};
    };
    struct Page {
        uint32_t mesh{};
        uint64_t route{};
        WorldPoint anchor{};
        Clock::time_point requested;
        float radius=float(std::sqrt(3.)*PlanetSurface::Page*.5);
        std::shared_ptr<const std::vector<Vertex>> payload;
    };
    PlanetSurface surface_;
    std::optional<EarthSoilAdmission> technical_;
    using SoilLeaves=std::vector<std::shared_ptr<const EarthSoilAdmission::Leaf>>;
    SoilLeaves soilLeaves_;
    std::set<GpuTileKey> soilDirty_;
    std::map<GpuTileKey,std::vector<Page>> replacements_;
    bool replacing_{};
    double soilTime_{},soilSnapshotTime_{};
    void UpdateTechnical(WorldPoint viewer,double time){
        if(!technical_)return;
        technical_->Update(viewer);
        technical_->Tick(soilTime_>0.?std::clamp(time-soilTime_,0.,.1):0.);
        soilTime_=time;
        if(time-soilSnapshotTime_<(replacing_?.25:.10))return;
        soilSnapshotTime_=time;
        auto next=technical_->Snapshot(viewer,16.);
        if(next==soilLeaves_)return;
        const auto dirty=[&](const auto& list,const auto& other){
            std::set<const EarthSoilAdmission::Leaf*> known;
            for(const auto& l:other)known.insert(l.get());
            for(const auto& l:list)if(!known.contains(l.get()))
                for(auto k:surface_.Request(l->Mid(),4.))soilDirty_.insert(k);
        };
        dirty(soilLeaves_,next);dirty(next,soilLeaves_);
        soilLeaves_=std::move(next);
    }
    std::vector<BuildingFootprint> localMatter_;
    std::optional<uint32_t> inFlight_;
    // One shared-buffer submission in flight; group independent ranges under
    // the existing runtime mesh batch fence. Grow the work allowance only
    // when the preceding saturated batch completed at display cadence.
    bool batchOpen_{},batchRecording_{},batchLimited_{};
    size_t triangleBudget_{},batchTriangles_{},batchMeshes_{};
    Clock::time_point lastAdvance_{},reportStart_{};
    uint64_t reportBatches_{},reportMeshes_{},reportTriangles_{},reportWaiting_{},reportReused_{};
    size_t reportPeakMeshes_{},reportSoilFrames_{};
    double reportSoilMs_{},reportSoilPeakMs_{};
    size_t reportAdvanceFrames_{},reportLateFrames_{};
    double reportAdvanceMs_{},reportAdvancePeakMs_{},reportIntervalPeakMs_{};
    struct AdvanceTimer{
        SurfaceSupply& owner;Clock::time_point start;
        ~AdvanceTimer(){
            const auto ms=std::chrono::duration<double,std::milli>(Clock::now()-start).count();
            ++owner.reportAdvanceFrames_;owner.reportAdvanceMs_+=ms;
            owner.reportAdvancePeakMs_=std::max(owner.reportAdvancePeakMs_,ms);
        }
    };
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
        if(reportAdvanceFrames_){
            char line[320];std::snprintf(line,sizeof(line),
                "surface_cadence frames=%zu late_intervals=%zu interval_peak_ms=%.3f advance_avg_ms=%.3f advance_peak_ms=%.3f producer_wait_frames=%llu\r\n",
                reportAdvanceFrames_,reportLateFrames_,reportIntervalPeakMs_,
                reportAdvanceMs_/double(reportAdvanceFrames_),reportAdvancePeakMs_,
                (unsigned long long)reportWaiting_);
            DiagnosticLine(line);
        }
        reportAdvanceFrames_=reportLateFrames_=0;
        reportAdvanceMs_=reportAdvancePeakMs_=reportIntervalPeakMs_=0.;
        if(reportBatches_||reportWaiting_||reportReused_){
            char line[320];std::snprintf(line,sizeof(line),
                "surface_supply batches=%llu meshes=%llu triangles=%llu peak_meshes=%zu wait_frames=%llu budget_tri=%zu reused_meshes=%llu\r\n",
                (unsigned long long)reportBatches_,(unsigned long long)reportMeshes_,
                (unsigned long long)reportTriangles_,reportPeakMeshes_,
                (unsigned long long)reportWaiting_,triangleBudget_,(unsigned long long)reportReused_);
            DiagnosticLine(line);
        }
        if(reportSoilFrames_&&technical_){
            char line[256];std::snprintf(line,sizeof(line),
                "planet_soil cpu_avg_ms=%.3f cpu_peak_ms=%.3f regions=%zu visible_leaves=%zu dirty_pages=%zu\r\n",
                reportSoilMs_/double(reportSoilFrames_),reportSoilPeakMs_,
                technical_->ResidentRegions(),soilLeaves_.size(),soilDirty_.size());
            DiagnosticLine(line);
        }
        reportSoilFrames_=0;reportSoilMs_=reportSoilPeakMs_=0.;
        reportStart_=now;reportBatches_=reportMeshes_=reportTriangles_=reportWaiting_=reportReused_=0;reportPeakMeshes_=0;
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
    static Batch Build(const PlanetSurface& surface,GpuTileKey key,const std::vector<BuildingFootprint>& matter,
                       const SoilLeaves& leaves={},bool replacement=false){
        std::vector<EarthSoilCut> cuts;
        for(const auto& l:leaves){
            const auto keys=surface.Request(l->Mid(),4.);
            if(std::find(keys.begin(),keys.end(),key)!=keys.end())cuts.emplace_back(l);
        }
        // Native triangles belong to a 50 m Cartesian cell. A 2 m leaf
        // can only intersect that cell or an immediate neighbour, even
        // after radial relief: both cuts depend on angle, not altitude.
        std::map<GpuTileKey,std::vector<size_t>> localCuts;
        for(size_t i=0;i<cuts.size();++i){
            const auto cell=GpuTileKey::At(cuts[i].leaf->Mid()-surface.Origin(),PlanetSurface::Step);
            for(int y=-1;y<=1;++y)for(int z=-1;z<=1;++z)for(int x=-1;x<=1;++x)
                localCuts[{cell.x+x,cell.z+z,0,cell.y+y}].push_back(i);
        }
        Batch batch;batch.key=key;batch.replacement=replacement;
        const auto half=PlanetSurface::Page*.5;
        batch.anchor=surface.Lower(key)+WorldPoint{half,half,half};
        const auto vertex=[&](WorldPoint p,float biome,WorldPoint reliefNormal){
            const auto n=EarthFreeRoam()?reliefNormal:surface.body.Up(p);
            batch.radius=std::max(batch.radius,float((p-batch.anchor).Length()));
            const auto v=RelativeTo(p,batch.anchor);
            batch.vertices.push_back(Vertex{{v.x,v.y,v.z},{float(n.x),float(n.y),float(n.z)},
                {float((p.x-(EarthFreeRoam()?surface.body.center.x:0.))/2.1),float((p.z-(EarthFreeRoam()?surface.body.center.z:0.))/2.1)},{OceanGeography::Coast(p-surface.body.center),biome}});
        };
        const auto emit=[&](WorldPoint x,WorldPoint y,WorldPoint z){
            const float biome=EarthFreeRoam()?EarthTerrainClass((x+y+z)*(1./3.)-surface.body.center):1.f;
            const auto n=EarthFreeRoam()?ReliefNormal(surface,x,y,z):WorldPoint{};
            vertex(x,biome,n);vertex(y,biome,n);vertex(z,biome,n);
        };
        // Stable source-triangle groups: a cut cannot shift the upload boundaries
        // of every subsequent native triangle. Fine leaves have separate groups.
        const auto boundary=[&]{
            if(batch.boundaries.empty()||batch.boundaries.back()!=batch.vertices.size())
                batch.boundaries.push_back(batch.vertices.size());
        };
        size_t native=0;
        surface.Generate(key,[&](WorldPoint a,WorldPoint b,WorldPoint c){
            if(native++%4096u==0u)boundary();
            const auto cell=GpuTileKey::At((a+b+c)*(1./3.)-surface.Origin(),PlanetSurface::Step);
            const auto found=localCuts.find(cell);
            a=surface.Warp(a);b=surface.Warp(b);c=surface.Warp(c);
            const auto outside=[&](auto&& self,size_t i,WorldPoint x,WorldPoint y,WorldPoint z)->void{
                if(found==localCuts.end()||i==found->second.size()){emit(x,y,z);return;}
                cuts[found->second[i]].Outside(x,y,z,[&](WorldPoint u,WorldPoint v,WorldPoint w){self(self,i+1,u,v,w);});
            };
            EmitOutsideSites(surface,matter,0,a,b,c,
                [&](WorldPoint x,WorldPoint y,WorldPoint z){outside(outside,0,x,y,z);});
            if(EarthFreeRoam())MontrealRoadTriangles(surface.body,a,b,c,[&](WorldPoint x,WorldPoint y,WorldPoint z,float material){
                const auto n=ReliefNormal(surface,x,y,z);vertex(x,material,n);vertex(y,material,n);vertex(z,material,n);
            });
        });
        // Fine material is the current physical column, not the climate
        // colour or the virgin recipe. All 800 triangles per 2m leaf are real.
        using LeafGroup=std::tuple<EarthSoilAdmission::Key,int64_t,int64_t>;
        std::map<LeafGroup,std::vector<const EarthSoilCut*>> groups;
        for(const auto& cut:cuts){
            if(GpuTileKey::At(cut.leaf->Mid()-surface.Origin(),PlanetSurface::Page)!=key)continue;
            groups[{cut.leaf->region,cut.leaf->key.x/2,cut.leaf->key.y/2}].push_back(&cut);
        }
        for(const auto& [group,members]:groups){
            boundary();
            for(const auto* cut:members)cut->Detail([&](WorldPoint a,WorldPoint b,WorldPoint c,unsigned kind){
                constexpr float classes[]{21,18,18,19,21,20,19,21,22,23};
                const auto n=ReliefNormal(surface,a,b,c);
                const float biome=classes[std::min(kind,9u)];
                vertex(a,biome,n);vertex(b,biome,n);vertex(c,biome,n);
            });
        }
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
    WorldObject Object(const Page& part)const{
        WorldObject o{};
        o.origin=part.anchor;
        o.previous=o.current;o.material=material_;o.mesh=part.mesh;
        o.tileLayer=TerrainTileLayer;o.boundRadius=part.radius;
        return o;
    }
    bool CompleteFine(Graphics& graphics,GpuTileKey key,const std::vector<Page>& parts)const{
        if(std::any_of(ready_.begin(),ready_.end(),[&](const Batch& b){return !b.replacement&&b.key==key;}))return false;
        return std::all_of(parts.begin(),parts.end(),[&](const Page& p){return graphics.RuntimeMeshReady(p.mesh);});
    }
    bool UploadPart(Graphics& graphics,Batch& batch){
        while(!batch.boundaries.empty()&&batch.boundaries.back()>=batch.vertices.size())
            batch.boundaries.pop_back();
        const size_t start=batch.boundaries.empty()?0:batch.boundaries.back();
        const size_t count=std::min(batch.vertices.size()-start,size_t(capacity_)*3u);
        auto& page=(batch.replacement?replacements_:pages_)[batch.key];
        if(count){
            const auto vertices=std::span<const Vertex>(batch.vertices).last(count);
            // Keep exact identical geometry and its existing registry route/BLAS.
            // No hash collision, no GPU upload, no residency invalidation.
            if(batch.replacement){
                if(const auto old=pages_.find(batch.key);old!=pages_.end()){
                    for(const auto& p:old->second){
                        if(!p.payload||p.payload->size()!=count||
                           std::any_of(page.begin(),page.end(),[&](const Page& q){return q.mesh==p.mesh;}))continue;
                        if(std::memcmp(p.payload->data(),vertices.data(),vertices.size_bytes())==0){
                            ++reportReused_;page.push_back(p);batch.vertices.resize(batch.vertices.size()-count);return true;
                        }
                    }
                }
            }
            auto mesh=Upload(graphics,vertices);
            if(!mesh)return false;
            Page part{*mesh,0,batch.anchor,started_,std::max(batch.radius,float(std::sqrt(3.)*PlanetSurface::Page*.5))};
            if(technical_)part.payload=std::make_shared<const std::vector<Vertex>>(vertices.begin(),vertices.end());
            page.push_back(std::move(part));
            batch.vertices.resize(batch.vertices.size()-count);
        }
        return true;
    }
    void PublishReady(Graphics& graphics,WorldRegistry& world){
        std::vector<WorldObject> added;
        std::vector<Page*> reveal;
        for(auto& [key,parts]:pages_){
            // A visible coarse shell owns every cell except its exact holes.
            // Hold newly uploaded fine pages until the matching shell swap.
            if((active_.reach>0.||horizon_.valid()||staging_)&&!active_.fine.contains(key))continue;
            if(!CompleteFine(graphics,key,parts))continue;
            for(auto& part:parts)if(!part.route){
                added.push_back(Object(part));reveal.push_back(&part);
            }
        }
        // One publication for the complete producer batch, not one registry
        // topology transaction and cache invalidation per mesh.
        if(added.empty())return;
        const auto ids=world.ApplyBatch({},{},added,{},{},true);
        for(size_t i=0;i<reveal.size();++i){
            reveal[i]->route=ids.at(i);
            latency_=std::chrono::duration<double>(Clock::now()-reveal[i]->requested).count();
        }
    }
    void FinishReplacement(Graphics& graphics,WorldRegistry& world){
        if(!replacing_||pending_.valid()||!ready_.empty())return;
        for(const auto& [key,parts]:replacements_)for(const auto& part:parts)
            if(!graphics.RuntimeMeshReady(part.mesh))return;
        std::vector<WorldObject> added;
        std::vector<uint64_t> removed;
        std::vector<uint32_t> obsolete;
        std::vector<Page*> reveal;
        for(auto& [key,parts]:replacements_){
            if(auto old=pages_.find(key);old!=pages_.end()){
                bool visible=false;
                for(const auto& p:old->second){
                    visible|=p.route!=0;
                    auto retained=std::find_if(parts.begin(),parts.end(),[&](const Page& q){return q.mesh==p.mesh;});
                    if(retained!=parts.end()){retained->route=p.route;continue;}
                    if(p.route)removed.push_back(p.route);
                    obsolete.push_back(p.mesh);
                }
                if(visible)for(auto& p:parts)if(!p.route){added.push_back(Object(p));reveal.push_back(&p);}
            }else for(const auto& p:parts)obsolete.push_back(p.mesh);
        }
        if(!added.empty()||!removed.empty()){
            const auto ids=world.ApplyBatch({},removed,added,{},{},true);
            for(size_t i=0;i<reveal.size();++i)reveal[i]->route=ids.at(i);
        }
        for(auto& [key,parts]:replacements_)if(pages_.contains(key))pages_[key]=std::move(parts);
        for(auto mesh:obsolete)graphics.ReleaseRuntimeMesh(mesh);
        replacements_.clear();replacing_=false;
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
            for(auto key:next.fine)if(!pages_.contains(key)||!CompleteFine(graphics,key,pages_.at(key))){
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
            // One registry transaction: remove the old coarse shell and any
            // fine routes not owned by the new one; reveal only exact holes.
            std::vector<uint64_t> removed;
            std::vector<WorldObject> added;
            std::vector<Page*> reveal;
            for(const auto& part:active_.meshes)if(part.route)removed.push_back(part.route);
            for(auto& [key,parts]:pages_)for(auto& part:parts){
                if(next.fine.contains(key)){
                    if(!part.route){added.push_back(Object(part));reveal.push_back(&part);}
                }else if(part.route){removed.push_back(part.route);part.route=0;}
            }
            for(auto& part:next.meshes){added.push_back(Object(part));reveal.push_back(&part);}
            const auto ids=world.ApplyBatch({},removed,added,{},{},true);
            for(size_t i=0;i<reveal.size();++i)reveal[i]->route=ids.at(i);
            for(const auto& part:active_.meshes)graphics.ReleaseRuntimeMesh(part.mesh);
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
        std::set<GpuTileKey> complete;
        for(const auto& [key,parts]:pages_)if(demand_.contains(key)&&CompleteFine(graphics,key,parts))
            complete.insert(key);
        if(active_.fine==complete&&chord+drift<=active_.reach&&active_.reach-chord<=2.*page&&
            projection<=active_.projection)return;
        Extension request;
        request.surface=point;request.reach=std::ceil(chord/page)*page+page;
        request.projection=std::ceil(projection/64.)*64.; // conservative reuse despite subpixel FOV jitter
        request.fine=std::move(complete);
        horizon_=std::async(std::launch::async,BuildExtension,surface_,eye,std::move(request),capacity_,localMatter_);
    }
public:
    SurfaceSupply(const SceneData& scene,const Planet& body,double half,std::vector<BuildingFootprint> matter={}):surface_{body,half,FirstPlanetReception?ReceptionResidentRadius:PlanetSurface::Stock},localMatter_(matter){
        const auto it=std::find(scene.materialNames.begin(),scene.materialNames.end(),"Island soil");
        if(it==scene.materialNames.end()||scene.runtimeMeshPages.empty())Fail("Missing native surface resources");
        material_=uint32_t(it-scene.materialNames.begin());
        capacity_=scene.runtimeMeshPages.front().triangleCapacity;
        triangleBudget_=capacity_;
        if(EarthFreeRoam()){technical_.emplace(*ActiveEarthAtlas,surface_);ActivePlanetSoil=&*technical_;}
    }
    ~SurfaceSupply(){if(technical_&&ActivePlanetSoil==&*technical_)ActivePlanetSoil=nullptr;}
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
        const auto soilStart=Clock::now();
        AdvanceTimer timer{*this,soilStart};
        UpdateTechnical(viewer,time);
        const auto now=Clock::now();
        if(technical_){
            const double ms=duration<double,std::milli>(now-soilStart).count();
            reportSoilMs_+=ms;reportSoilPeakMs_=std::max(reportSoilPeakMs_,ms);++reportSoilFrames_;
        }
        const double interval=lastAdvance_==Clock::time_point{}?displaySeconds:duration<double>(now-lastAdvance_).count();
        lastAdvance_=now;
        ReportSupply(now);
        reportIntervalPeakMs_=std::max(reportIntervalPeakMs_,interval*1000.);
        if(displaySeconds>0.&&interval>displaySeconds*1.5)++reportLateFrames_;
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
            if(replacing_||demand_.contains(it->first)||(overlap&&active_.fine.contains(it->first))){++it;continue;}
            for(const auto& part:it->second)Retire(graphics,world,part);
            it=pages_.erase(it);
        }
        if(pending_.valid()&&pending_.wait_for(seconds(0))==std::future_status::ready)
            ready_=pending_.get();
        // Retired ranges are collected before opening the shared command list.
        // Publish completed work before recording new writes.
        PublishReady(graphics,world);
        FinishReplacement(graphics,world);
        batchOpen_=true;batchRecording_=false;
        while(!ready_.empty()){
            auto& batch=ready_.back();
            if(!batch.replacement&&!demand_.contains(batch.key)){ready_.pop_back();continue;}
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
        if(pending_.valid()||!ready_.empty()||replacing_)return;
        std::vector<GpuTileKey> dirty;
        for(auto it=soilDirty_.begin();it!=soilDirty_.end();){
            if(pages_.contains(*it)&&demand_.contains(*it))dirty.push_back(*it);
            it=soilDirty_.erase(it);
        }
        if(!dirty.empty()){
            replacing_=true;started_=Clock::now();
            pending_=std::async(std::launch::async,[surface=surface_,matter=localMatter_,keys=std::move(dirty),leaves=soilLeaves_]{
                std::vector<Batch> result;
                for(auto key:keys)result.push_back(Build(surface,key,matter,leaves,true));
                return result;
            });
            return;
        }
        std::vector<GpuTileKey> missing;
        for(auto key:demand_)if(!pages_.contains(key))missing.push_back(key);
        if(missing.empty())return;
        started_=Clock::now();
        pending_=std::async(std::launch::async,[surface=surface_,matter=localMatter_,keys=std::move(missing),viewer,leaves=soilLeaves_]{
            std::vector<Batch> result;
            for(const auto key:keys)result.push_back(Build(surface,key,matter,leaves));
            std::sort(result.begin(),result.end(),[&](const Batch& a,const Batch& b){
                return PlanetSurface::Distance2(a.anchor-viewer)>PlanetSurface::Distance2(b.anchor-viewer);
            });
            return result;
        });
    }
};
}
