#pragma once
#include "PlanetSurface.h"
#include "OceanGeography.h"
#include "Graphics.h"
#include "WorldRegistry.h"
#include <future>
#include <map>
#include <set>

namespace OASIS {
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
    std::optional<uint32_t> inFlight_;
    bool submittedThisFrame_{};
    std::optional<uint32_t> Upload(Graphics& graphics,std::span<const Vertex> vertices){
        // One outstanding shared-buffer write: wait by returning to XR,
        // never by submitting a whole wave of cross-queue dependencies.
        if(FirstPlanetReception&&(inFlight_||submittedThisFrame_))return {};
        auto mesh=graphics.CreateRuntimeMesh(vertices);
        if(mesh&&FirstPlanetReception){inFlight_=mesh;submittedThisFrame_=true;}
        return mesh;
    }
    uint32_t material_{},capacity_{};
    std::map<GpuTileKey,std::vector<Page>> pages_;
    std::set<GpuTileKey> demand_;
    std::future<std::vector<Batch>> pending_;
    std::vector<Batch> ready_;
    Clock::time_point started_;
    double latency_{},previousTime_{};
    WorldPoint previous_{};
    static Batch Build(const PlanetSurface& surface,GpuTileKey key){
        Batch batch;batch.key=key;
        const auto half=PlanetSurface::Page*.5;
        batch.anchor=surface.Lower(key)+WorldPoint{half,half,half};
        const auto vertex=[&](WorldPoint p){
            const auto n=surface.body.Up(p);
            const auto v=RelativeTo(p,batch.anchor);
            batch.vertices.push_back(Vertex{{v.x,v.y,v.z},{float(n.x),float(n.y),float(n.z)},
                {float(p.x/2.1),float(p.z/2.1)},{OceanGeography::Coast(p-surface.body.center),1.f}});
        };
        surface.Generate(key,[&](WorldPoint a,WorldPoint b,WorldPoint c){
            vertex(a);vertex(b);vertex(c);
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
    static Extension BuildExtension(PlanetSurface surface,WorldPoint eye,Extension result,uint32_t capacity){
        auto vertex=[&](WorldPoint p){
            auto& batch=result.batches.back();
            const auto n=surface.body.Up(p);
            const auto v=RelativeTo(p,batch.anchor);
            batch.radius=std::max(batch.radius,float((p-batch.anchor).Length()));
            batch.vertices.push_back(Vertex{{v.x,v.y,v.z},{float(n.x),float(n.y),float(n.z)},
                {float(p.x/2.1),float(p.z/2.1)},{OceanGeography::Coast(p-surface.body.center),1.f}});
        };
        surface.Extend(eye,result.reach,result.projection,result.fine,[&](WorldPoint a,WorldPoint b,WorldPoint c){
            if(result.batches.empty()||result.batches.back().vertices.size()>=3ull*capacity){
                // Keep the source anchor until the common publication splits it.
                Batch block;block.anchor=a;
                result.batches.push_back(std::move(block));
            }
            vertex(a);vertex(b);vertex(c);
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
            page.push_back({*mesh,0,batch.anchor,started_});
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
        horizon_=std::async(std::launch::async,BuildExtension,surface_,eye,std::move(request),capacity_);
    }
public:
    SurfaceSupply(const SceneData& scene,const Planet& body,double half):surface_{body,half,FirstPlanetReception?ReceptionResidentRadius:PlanetSurface::Stock}{
        const auto it=std::find(scene.materialNames.begin(),scene.materialNames.end(),"Island soil");
        if(it==scene.materialNames.end()||scene.runtimeMeshPages.empty())Fail("Missing native surface resources");
        material_=uint32_t(it-scene.materialNames.begin());
        capacity_=scene.runtimeMeshPages.front().triangleCapacity;
    }
    // Bootstrap only the page containing the initial eye's surface point,
    // using the very same resident page and retirement path as later movement.
    // The rest of the requested stock is supplied by Advance as usual.
    void Prime(Graphics& graphics,WorldRegistry& world,WorldPoint viewer){
        started_=Clock::now();
        for(const auto key:surface_.Request(viewer,0.)){
            auto batch=Build(surface_,key);
            do{
                submittedThisFrame_=false;
                if(!UploadPart(graphics,batch))Fail("Initial native surface upload");
                if(inFlight_){
                    graphics.WaitBootstrapFrame();
                    if(!graphics.RuntimeMeshReady(*inFlight_))Fail("Initial native surface publication");
                    inFlight_.reset();
                }
                PublishReady(graphics,world);
            }while(!batch.vertices.empty());
        }
        submittedThisFrame_=false;
    }
    void Advance(Graphics& graphics,WorldRegistry& world,WorldPoint viewer,double time,double projection){
        using namespace std::chrono;
        submittedThisFrame_=false;
        if(inFlight_){if(!graphics.RuntimeMeshReady(*inFlight_))return;inFlight_.reset();}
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
        while(!ready_.empty()){
            auto& batch=ready_.back();
            if(!demand_.contains(batch.key)){ready_.pop_back();continue;}
            if(!UploadPart(graphics,batch))break; // still in use by a previous submission
            if(batch.vertices.empty())ready_.pop_back();
        }
        PublishReady(graphics,world);
        Extend(graphics,world,viewer,projection);
        if(pending_.valid()||!ready_.empty())return;
        std::vector<GpuTileKey> missing;
        for(auto key:demand_)if(!pages_.contains(key))missing.push_back(key);
        if(missing.empty())return;
        started_=Clock::now();
        pending_=std::async(std::launch::async,[surface=surface_,keys=std::move(missing),viewer]{
            std::vector<Batch> result;
            for(const auto key:keys)result.push_back(Build(surface,key));
            std::sort(result.begin(),result.end(),[&](const Batch& a,const Batch& b){
                return PlanetSurface::Distance2(a.anchor-viewer)>PlanetSurface::Distance2(b.anchor-viewer);
            });
            return result;
        });
    }
};
}
