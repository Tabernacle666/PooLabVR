#pragma once
#include "PlanetSurface.h"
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
    };
    struct Page {
        uint32_t mesh{};
        uint64_t route{};
        WorldPoint anchor{};
        Clock::time_point requested;
    };
    PlanetSurface surface_;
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
                {float(p.x/2.1),float(p.z/2.1)}});
        };
        surface.Generate(key,[&](WorldPoint a,WorldPoint b,WorldPoint c){
            vertex(a);vertex(b);vertex(c);
        });
        return batch;
    }
public:
    SurfaceSupply(const SceneData& scene,const Planet& body,double half):surface_{body,half}{
        const auto it=std::find(scene.materialNames.begin(),scene.materialNames.end(),"Island soil");
        if(it==scene.materialNames.end()||scene.runtimeMeshPages.empty())Fail("Missing native surface resources");
        material_=uint32_t(it-scene.materialNames.begin());
        capacity_=scene.runtimeMeshPages.front().triangleCapacity;
    }
    void Advance(Graphics& graphics,WorldRegistry& world,WorldPoint viewer,double time){
        using namespace std::chrono;
        const auto dt=time-previousTime_;
        const auto displacement=viewer-previous_;
        const auto predicted=previousTime_>0.&&dt>0.?viewer+displacement*(latency_/dt):viewer;
        previous_=viewer;previousTime_=time;
        const auto current=surface_.Request(viewer,PlanetSurface::Stock);
        std::set<GpuTileKey> desired(current.begin(),current.end());
        if(latency_>0.&&PlanetSurface::Distance2(predicted-viewer)>0.){
            const auto ahead=surface_.Request(predicted,PlanetSurface::Stock);
            desired.insert(ahead.begin(),ahead.end());
        }
        if(desired!=demand_){
            demand_=std::move(desired);
            for(auto it=pages_.begin();it!=pages_.end();){
                if(demand_.contains(it->first)){++it;continue;}
                for(const auto& part:it->second){
                    if(part.route)world.Erase(part.route);
                    graphics.ReleaseRuntimeMesh(part.mesh);
                }
                it=pages_.erase(it);
            }
        }
        if(pending_.valid()&&pending_.wait_for(seconds(0))==std::future_status::ready)
            ready_=pending_.get();
        while(!ready_.empty()){
            auto& batch=ready_.back();
            if(!demand_.contains(batch.key)){ready_.pop_back();continue;}
            const size_t count=std::min(batch.vertices.size(),size_t(capacity_)*3u);
            auto& page=pages_[batch.key];
            if(count){
                auto mesh=graphics.CreateRuntimeMesh(std::span<const Vertex>(batch.vertices).last(count));
                if(!mesh)break; // still in use by a previous submission
                page.push_back({*mesh,0,batch.anchor,started_});
                batch.vertices.resize(batch.vertices.size()-count);
            }
            if(batch.vertices.empty())ready_.pop_back();
        }
        for(auto& [key,parts]:pages_)for(auto& part:parts){
            if(part.route||!graphics.RuntimeMeshReady(part.mesh))continue;
            WorldObject o{};
            o.current.p={float(part.anchor.x),float(part.anchor.y),float(part.anchor.z)};
            o.previous=o.current;o.material=material_;o.mesh=part.mesh;
            o.tileLayer=TerrainTileLayer;o.boundRadius=float(std::sqrt(3.)*PlanetSurface::Page*.5);
            part.route=world.Create(o);
            latency_=duration<double>(Clock::now()-part.requested).count();
        }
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
