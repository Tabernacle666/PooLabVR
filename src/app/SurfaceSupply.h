#pragma once
#include "PlanetSurface.h"
#include "Jobs.h"
#include "SurfacePageJobs.h"
#include "World50Gpu.h"
#include "OceanGeography.h"
#include "EarthMatter.h"
#include "EarthMaterialCut.h"
#include "EarthSoilAdmission.h"
#include "EarthSoilMesh.h"
#include "Graphics.h"
#include "WorldRegistry.h"
#include <future>
#include <map>
#include <set>
#include <cstdio>
#include <deque>
#include <cstring>
#include <tuple>
#include <utility>

namespace OASIS {
void DiagnosticLine(const char*) noexcept;
class SurfaceSupply {
    using Clock=std::chrono::steady_clock;
    using Leaf=EarthSoilAdmission::Leaf;
    using LeafPtr=std::shared_ptr<const Leaf>;
    using LeafId=std::tuple<EarthSoilAdmission::Key,int64_t,int64_t>;
    using Leaves=std::map<LeafId,LeafPtr>;
    static LeafId Group(const Leaf& l){return {l.region,l.key.x/2,l.key.y/2};}
    struct Section {
        size_t native{};
        std::optional<LeafId> detail;
        bool operator==(const Section&)const=default;
    };
    struct Triangle {WorldPoint a,b,c;};
    struct Cell {
        std::vector<Triangle> source;
        std::vector<Vertex> geometry;
        float radius{};
    };
    using Block=std::map<GpuTileKey,std::shared_ptr<const Cell>>;
    // Only the last edit per resident page is cached. Off-road history
    // must never retain expanded vertex buffers for the length of a trip.
    struct DetailCache {
        LeafPtr source;
        std::array<LeafPtr,9> neighbours;
        std::array<size_t,401> offsets{};
        std::vector<Vertex> vertices;
        float radius{};
    };
    using DetailHistory=std::map<LeafId,std::shared_ptr<const DetailCache>>;
    // The index and untouched blocks survive successive wheel contacts.
    struct Terrain {
        DetailHistory recent;
        std::shared_ptr<const std::map<GpuTileKey,size_t>> index;
        std::vector<std::shared_ptr<const Block>> blocks;
        Leaves leaves;
    };
    struct Batch {
        GpuTileKey key{};
        WorldPoint anchor{};
        std::vector<Vertex> vertices;
        float radius{};
        Section section{};
        bool independent{};
    };
    struct Page {
        uint32_t mesh{};
        uint64_t route{};
        WorldPoint anchor{};
        Clock::time_point requested;
        float radius=float(std::sqrt(3.)*PlanetSurface::Page*.5);
        Section section{};
        bool catalogued{};
    };
    struct Product {
        GpuTileKey key{};
        Terrain terrain;
        std::vector<Batch> batches;
        size_t rebuiltCells{},reusedCells{};
    };
    struct Edit {
        Batch batch;
        std::vector<Page> parts;
        bool published{};
    };
    PlanetSurface surface_;
    JobSystem* pageJobs_{};
    std::unique_ptr<EarthSoilAdmission> technical_;
    std::array<std::unique_ptr<EarthSoilAdmission>,2> savedSoil_;
    int soilSource_{};
    std::vector<Page> outgoing_;
    void StartSoil(){
        wchar_t mode[2]{};
        const bool legacy=GetEnvironmentVariableW(L"OASIS_MT2_SOIL",mode,2)==1&&mode[0]==L'0';
        if(!technical_)technical_=std::make_unique<EarthSoilAdmission>(*ActiveEarthAtlas,surface_,!legacy);
        ActivePlanetSoil=technical_.get();
    }
    std::map<GpuTileKey,Terrain> terrain_;
    std::map<GpuTileKey,Leaves> targets_;
    std::future<std::vector<Product>> preparing_;
    std::vector<Edit> edits_;
    std::set<GpuTileKey> preparingKeys_;
    double soilTime_{};
    std::vector<SoilSprayBlock> sprayBlocks_;
    void PublishSpray(Graphics& graphics){
        const bool clear=!sprayBlocks_.empty();
        sprayBlocks_.clear();
        for(const auto& w:technical_->Wakes()){
            const auto p=SplitPosition(w.at);
            // Same packed planetary water, impact and ring flags as CAPACITES.
            const uint32_t code=3u|4u|8u|(w.effect<<4)|0xffdc9900u;
            const float grain=w.effect==3?.018f:.018f*float(w.radius);
            sprayBlocks_.push_back({{p.high.x,p.high.y,p.high.z,float(w.radius)},
                {float(w.up.x),float(w.up.y),float(w.up.z),float(w.age/w.life)},
                {p.low.x,p.low.y,p.low.z,0.f},
                {w.seed*2654435761u,64u,code,std::bit_cast<uint32_t>(grain)}});
        }
        for(const auto& cloud:technical_->PowderClouds()){
            const auto p=SplitPosition(cloud.Center());
            const auto velocity=cloud.velocity-cloud.up*(cloud.gravity*cloud.age);
            // Bit 6 selects tyre powder; preserve the shared water packets.
            constexpr uint32_t code=2u|8u|64u|0xffffff00u;
            sprayBlocks_.push_back({{p.high.x,p.high.y,p.high.z,float(cloud.width*.5)},
                {float(velocity.x),float(velocity.y),float(velocity.z),float(cloud.age)},
                {p.low.x,p.low.y,p.low.z,float(cloud.age/cloud.life)},
                {cloud.seed*2654435761u,cloud.count,code,std::bit_cast<uint32_t>(float(cloud.grain))}});
        }
        if(clear||!sprayBlocks_.empty())graphics.SetSoilSpray(sprayBlocks_);
    }
    size_t rebuiltCells_{},reusedCells_{};
    size_t visibleLeaves_{},detailSlots_{},poolSlots_{};
    struct DetailGroup {
        Leaves leaves;
        uint64_t lastChange{};
        double distance{};
    };
    std::map<std::pair<GpuTileKey,LeafId>,DetailGroup> detail_;
    uint64_t revision_{};
    std::optional<WorldPoint> pressureCenter_;
    LeafPtr contact_;
    void UpdateTechnical(WorldPoint viewer,double time,double projection,bool residencyChanged,const EarthApproach& view,WorldPoint motion){
        if(!technical_)return;
        technical_->Update(viewer,view,motion);
        technical_->Tick(soilTime_>0.?std::clamp(time-soilTime_,0.,.1):0.,viewer);
        soilTime_=time;
        auto changes=technical_->SnapshotChanges();
        const auto eye=surface_.body.Surface(viewer);
        const bool reload=residencyChanged||
            (pressureCenter_&&(eye-*pressureCenter_).Length()>=EarthSoilAdmission::ChartStep);
        auto contact=technical_->ContactLeaf(viewer,projection,contact_);
        if(changes.empty()&&!reload&&contact==contact_)return;
        contact_=std::move(contact);
        ++revision_;
        const auto remember=[&](const LeafPtr& leaf,uint64_t revision){
            const auto mid=leaf->Mid();
            const auto owner=GpuTileKey::At(mid-surface_.Origin(),PlanetSurface::Page);
            if(!demand_.contains(owner))return;
            auto& g=detail_[{owner,Group(*leaf)}];
            const double d=PlanetSurface::Distance2(mid-eye);
            if(g.leaves.empty()||d<g.distance)g.distance=d;
            g.leaves[{leaf->region,leaf->key.x,leaf->key.y}]=leaf;
            g.lastChange=revision;
        };
        // Rehydrate from physical history on entry. Between transitions only
        // changed leaves enter the working set, regardless of head position.
        if(reload){
            detail_.clear();pressureCenter_.reset();
            technical_->VisitLeaves(demand_,[&](const LeafPtr& leaf){remember(leaf,0);});
        }
        for(const auto& leaf:changes){
            const auto owner=GpuTileKey::At(leaf->Mid()-surface_.Origin(),PlanetSurface::Page);
            if(pressureCenter_&&!detail_.contains({owner,Group(*leaf)}))
                technical_->VisitGroup(*leaf,[&](const LeafPtr& other){remember(other,revision_);});
            else remember(leaf,revision_);
        }
        if(detail_.size()>detailSlots_){
            if(!pressureCenter_)pressureCenter_=eye;
            // Evict visual copies only. Fresh contacts outrank old work.
            const auto older=[](const auto& a,const auto& b){
                if(a.second.lastChange!=b.second.lastChange)return a.second.lastChange<b.second.lastChange;
                return a.second.distance>b.second.distance;
            };
            using Entry=decltype(detail_)::iterator;
            std::vector<Entry> order;
            for(auto it=detail_.begin();it!=detail_.end();++it)order.push_back(it);
            std::stable_sort(order.begin(),order.end(),[&](Entry a,Entry b){return older(*a,*b);});
            for(size_t i=0;i<order.size()-detailSlots_;++i)detail_.erase(order[i]);
        }
        targets_.clear();visibleLeaves_=0;
        const auto request=[&](const LeafId& id,const LeafPtr& leaf){
            bool added=false;
            for(auto key:surface_.Request(leaf->Mid(),4.))
                if(demand_.contains(key)&&targets_[key].try_emplace(id,leaf).second)added=true;
            if(added)++visibleLeaves_;
        };
        for(const auto& [group,g]:detail_)for(const auto& [id,leaf]:g.leaves)request(id,leaf);
        // A virgin contact shares the same cut and atomic publication as edits.
        // It never enters history and is released on departure.
        if(contact_)request({contact_->region,contact_->key.x,contact_->key.y},contact_);
    }
    std::vector<BuildingFootprint> localMatter_;
    // Fences protect the individual reserved ranges. Keep one following
    // submission available without queuing an unbounded backlog.
    std::deque<uint64_t> inFlight_;
    uint32_t lastMesh_{};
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
            lastMesh_=*mesh; // all ranges in a batch receive this same fence
            if(batchOpen_){batchTriangles_+=triangles;++batchMeshes_;}
        }
        return mesh;
    }
    void ReportSupply(Clock::time_point now){
        if(reportStart_==Clock::time_point{})reportStart_=now;
        if(std::chrono::duration<double>(now-reportStart_).count()<1.)return;
#ifdef OASIS_NVCOMP
        if(pageJobs_){
            const auto stats=TakeWorldDecodeStats();
            if(stats.batches||stats.peakPending){
                char line[192];
                std::snprintf(line,sizeof(line),
                    "world50_decode batches=%llu blocks=%llu peak_batch=%u peak_streams_pending=%u\r\n",
                    (unsigned long long)stats.batches,(unsigned long long)stats.blocks,
                    stats.peakBatch,stats.peakPending);
                DiagnosticLine(line);
            }
        }
#endif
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
        if(rebuiltCells_||reusedCells_){
            char line[160];
            std::snprintf(line,sizeof(line),"soil_geometry rebuilt_cells=%zu reused_cells=%zu\r\n",rebuiltCells_,reusedCells_);
            DiagnosticLine(line);
            rebuiltCells_=reusedCells_=0;
        }
        if(reportSoilFrames_&&technical_){
            const auto traces=technical_->TakeTraceStats();
            char line[512];std::snprintf(line,sizeof(line),
                "planet_soil cpu_avg_ms=%.3f cpu_peak_ms=%.3f regions=%zu ahead=%zu preloads_total=%zu reused_total=%zu visible_leaves=%zu preparing_pages=%zu "
                "mt2=%u changed_region_frames=%zu sampled_region_frames=%zu leaf_versions=%zu passive_cells=%zu snow_transfers=%zu\r\n",
                reportSoilMs_/double(reportSoilFrames_),reportSoilPeakMs_,
                technical_->ResidentRegions(),technical_->PreparedRegions(),technical_->Prepares(),technical_->Reuses(),
                visibleLeaves_,preparingKeys_.size(),
                unsigned(technical_->TraceTiming()),traces.changedFrames,traces.sampledFrames,
                traces.publishedLeaves,traces.passiveCells,traces.snowTransfers);
            DiagnosticLine(line);
            const auto rel=previous_-surface_.body.center;
            const auto geo=EarthGeo::Geographic(rel);
            const auto floor=technical_->Floor(previous_);
            const auto mid=contact_?contact_->Mid():surface_.body.Surface(previous_);
            const auto owner=GpuTileKey::At(mid-surface_.Origin(),PlanetSurface::Page);
            bool native=false,detail=false;
            if(auto it=pages_.find(owner);it!=pages_.end())for(const auto& page:it->second){
                if(!page.route)continue;
                if(!page.section.detail)native=true;
                else if(contact_&&*page.section.detail==Group(*contact_))detail=true;
            }
            const auto crust=ActiveEarthAtlas->EnvironmentAt(geo);
            const auto ground=ActiveEarthAtlas->At(geo);
            std::snprintf(line,sizeof(line),
                "planet_landing lat=%.6f lon=%.6f biome=%u floor=%d distance_m=%.3f native_route=%d contact_requested=%d detail_group_route=%d "
                "facies=%u river=%d ocean_m=%.1f rock_m=%.2f glim=%u koppen=%u flora=%u fauna=%u\r\n",
                geo.lat,geo.lon,unsigned(ground.biome),int(bool(floor)),
                floor?(*floor-previous_).Length():-1.,int(native),int(bool(contact_)),int(detail),
                unsigned(ground.facies),int(crust.riverAxis),crust.oceanDepthM.value_or(-1.f),crust.rockDepthM.value_or(-1.f),
                unsigned(crust.lithology),unsigned(crust.koppen),unsigned(crust.flora),unsigned(crust.fauna));
            DiagnosticLine(line);
        }
        reportSoilFrames_=0;reportSoilMs_=reportSoilPeakMs_=0.;
        reportStart_=now;reportBatches_=reportMeshes_=reportTriangles_=reportWaiting_=reportReused_=0;reportPeakMeshes_=0;
    }
    uint32_t material_{},capacity_{};
    std::map<GpuTileKey,std::vector<Page>> pages_;
    std::set<GpuTileKey> demand_;
    std::future<std::vector<Product>> pending_;
    std::vector<Batch> ready_;
    Clock::time_point started_;
    double latency_{},previousTime_{};
    WorldPoint previous_{};
    // The planet owns the surrounding support. Cut only the local matter
    // footprint from every selected part of the terrain.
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
    // The catalogue, editable cells and procedural nodes share material,
    // normal, coastline and anchor-relative vertex encoding.
    static void AppendVertex(const PlanetSurface& surface,Batch& batch,WorldPoint p,float biome,WorldPoint normal,std::optional<float> coast={}){
        const auto rel=p-surface.body.center;
        const auto n=EarthFreeRoam()?normal:surface.body.Up(p);
        const auto uv=EarthFreeRoam()?EarthGroundUV(rel,batch.anchor-surface.body.center,biome):
            std::array<float,2>{float(p.x/2.1),float(p.z/2.1)};
        const auto v=RelativeTo(p,batch.anchor);
        batch.radius=std::max(batch.radius,float((p-batch.anchor).Length()));
        batch.vertices.push_back(Vertex{{v.x,v.y,v.z},{float(n.x),float(n.y),float(n.z)},
            {uv[0],uv[1]},{coast?*coast:(EarthFreeRoam()?OceanGeography::EarthCoast(ActiveEarthAtlas->At(rel),rel):OceanGeography::Coast(rel)),biome}});
    }
    static void AppendGround(const PlanetSurface& surface,Batch& batch,WorldPoint x,WorldPoint y,WorldPoint z){
        const float biome=EarthFreeRoam()?EarthTerrainClass((x+y+z)*(1./3.)-surface.body.center):1.f;
        const auto n=EarthFreeRoam()?ReliefNormal(surface,x,y,z):WorldPoint{};
        for(auto point:{x,y,z})AppendVertex(surface,batch,point,biome,n);
    }
    static bool SameBorder(const Leaf& a,const Leaf& b){
        for(int i=0;i<=20;++i)
            for(int j:{i,420+i,i*21,i*21+20})
                if(a.height[j]!=b.height[j])return false;
        return true;
    }
    static Product Build(const PlanetSurface& surface,GpuTileKey key,const std::vector<BuildingFootprint>& matter,
                         Leaves leaves={},Terrain previous={}){
        Product result;result.key=key;
        const bool initial=!previous.index;
        std::set<GpuTileKey> changedCells;
        std::map<LeafId,bool> changedGroups;
        std::set<LeafId> activeGroups;
        const auto change=[&](const Leaf& l,bool footprint,bool independent){
            if(footprint){
                const auto cell=GpuTileKey::At(l.Mid()-surface.Origin(),PlanetSurface::Step);
                for(int y=-1;y<=1;++y)for(int z=-1;z<=1;++z)for(int x=-1;x<=1;++x)
                    changedCells.insert({cell.x+x,cell.z+z,0,cell.y+y});
            }
            if(GpuTileKey::At(l.Mid()-surface.Origin(),PlanetSurface::Page)==key){
                auto it=changedGroups.try_emplace(Group(l),independent).first;
                if(!independent)it->second=false;
            }
        };
        for(const auto& [id,l]:leaves){
            const auto old=previous.leaves.find(id);
            if(old==previous.leaves.end())change(*l,true,false);
            else if(old->second!=l){
                activeGroups.insert(Group(*l));
                change(*l,false,SameBorder(*old->second,*l));
            }
        }
        for(const auto& [id,l]:previous.leaves)if(!leaves.contains(id))change(*l,true,false);
        std::vector<EarthSoilCut> cuts;
        std::map<GpuTileKey,std::vector<size_t>> localCuts;
        std::map<LeafId,std::vector<LeafPtr>> groups;
        for(const auto& [id,l]:leaves){
            if(changedGroups.contains(Group(*l))&&GpuTileKey::At(l->Mid()-surface.Origin(),PlanetSurface::Page)==key)
                groups[Group(*l)].push_back(l);
            if(changedCells.empty())continue;
            const auto cell=GpuTileKey::At(l->Mid()-surface.Origin(),PlanetSurface::Step);
            const size_t i=cuts.size();cuts.emplace_back(l);
            for(int y=-1;y<=1;++y)for(int z=-1;z<=1;++z)for(int x=-1;x<=1;++x){
                const GpuTileKey k{cell.x+x,cell.z+z,0,cell.y+y};
                if(changedCells.contains(k))localCuts[k].push_back(i);
            }
        }
        Batch batch;batch.key=key;
        const auto half=PlanetSurface::Page*.5;
        batch.anchor=surface.Lower(key)+WorldPoint{half,half,half};
        const auto emit=[&](WorldPoint x,WorldPoint y,WorldPoint z){
            AppendGround(surface,batch,x,y,z);
        };
        const auto triangle=[&](GpuTileKey cell,WorldPoint a,WorldPoint b,WorldPoint c){
            const auto found=localCuts.find(cell);
            a=surface.Warp(a);b=surface.Warp(b);c=surface.Warp(c);
            const auto outside=[&](auto&& self,size_t i,WorldPoint x,WorldPoint y,WorldPoint z)->void{
                if(found==localCuts.end()||i==found->second.size()){emit(x,y,z);return;}
                cuts[found->second[i]].Outside(x,y,z,[&](WorldPoint u,WorldPoint v,WorldPoint w){self(self,i+1,u,v,w);});
            };
            EmitOutsideSites(surface,matter,0,a,b,c,
                [&](WorldPoint x,WorldPoint y,WorldPoint z){outside(outside,0,x,y,z);});
        };
        if(!EarthFreeRoam()){
            // Other planets have no editable charts. Stream their geometry
            // directly without constructing or caching any per-cell data.
            surface.Generate(key,[&](WorldPoint a,WorldPoint b,WorldPoint c){
                triangle({},a,b,c);
            });
            result.batches.push_back(std::move(batch));
            return result;
        }
        auto& state=result.terrain;
        state=std::move(previous);state.leaves=std::move(leaves);
        // Group complete 50 m cells in stable native ranges. Generate the
        // lattice once. Later cut changes re-evaluate only indexed neighbours.
        std::map<size_t,std::shared_ptr<Block>> modified;
        const auto renderCell=[&](GpuTileKey cell,Cell& data){
            batch.vertices.clear();batch.radius=0;
            for(const auto& t:data.source)triangle(cell,t.a,t.b,t.c);
            data.geometry=std::move(batch.vertices);data.radius=batch.radius;
        };
        if(initial){
            auto index=std::make_shared<std::map<GpuTileKey,size_t>>();
            std::map<GpuTileKey,std::shared_ptr<Cell>> cells;
            surface.Generate(key,[&](WorldPoint a,WorldPoint b,WorldPoint c){
                const auto cell=GpuTileKey::At((a+b+c)*(1./3.)-surface.Origin(),PlanetSurface::Step);
                auto& data=cells[cell];
                if(!data)data=std::make_shared<Cell>();
                data->source.push_back({a,b,c});
            });
            size_t count=0,block=0;
            for(auto& [cell,data]:cells){
                if(count+data->source.size()>4096u){++block;count=0;}
                if(!count)modified[block]=std::make_shared<Block>();
                count+=data->source.size();
                renderCell(cell,*data);(*index)[cell]=block;
                modified.at(block)->emplace(cell,std::move(data));
            }
            state.index=std::move(index);state.blocks.resize(modified.size());
            // A tangential page may legitimately have no crossing triangles.
            if(modified.empty())result.batches.push_back(batch);
        }else for(const auto cell:changedCells){
            const auto it=state.index->find(cell);if(it==state.index->end())continue;
            const size_t block=it->second;
            const auto& old=state.blocks.at(block)->at(cell);
            auto data=std::make_shared<Cell>();data->source=old->source;
            renderCell(cell,*data);
            if(data->geometry.size()==old->geometry.size()&&
               (data->geometry.empty()||std::memcmp(data->geometry.data(),old->geometry.data(),
                    data->geometry.size()*sizeof(Vertex))==0))continue;
            auto& next=modified[block];
            if(!next)next=std::make_shared<Block>(*state.blocks.at(block));
            next->at(cell)=std::move(data);
        }
        for(auto& [block,cells]:modified){
            state.blocks[block]=cells;
            Batch part;part.key=key;part.anchor=batch.anchor;part.section.native=block;
            for(const auto& [cell,data]:*cells){
                part.radius=std::max(part.radius,data->radius);
                part.vertices.insert(part.vertices.end(),data->geometry.begin(),data->geometry.end());
            }
            result.batches.push_back(std::move(part));
        }
        auto recent=std::exchange(state.recent,DetailHistory{});
        for(const auto& [group,independent]:changedGroups){
            batch.vertices.clear();batch.radius=0;
            batch.section.detail=group;batch.independent=independent;
            // Re-entering a large area can restore many untouched groups at
            // once. Only retain expanded data after a real revision.
            const bool retain=activeGroups.contains(group);
            const auto& members=groups[group];
            for(const auto& leaf:members){
                const LeafId id{leaf->region,leaf->key.x,leaf->key.y};
                const auto found=recent.find(id);
                const auto* prior=found==recent.end()?nullptr:found->second.get();
                auto cache=std::make_shared<DetailCache>();
                cache->source=leaf;
                EarthSoilCut::Neighbours tiles{};
                bool seamChanged=false;
                for(int y=-1;y<=1;++y)for(int x=-1;x<=1;++x){
                    if(!x&&!y)continue;
                    const auto it=state.leaves.find({leaf->region,leaf->key.x+x,leaf->key.y+y});
                    const auto n=4+3*y+x;
                    if(it!=state.leaves.end())cache->neighbours[n]=it->second;
                    tiles[n]=cache->neighbours[n].get();
                    if(prior&&tiles[n]!=prior->neighbours[n].get())seamChanged=true;
                }
                if(prior&&prior->source==leaf&&!seamChanged){
                    batch.vertices.insert(batch.vertices.end(),prior->vertices.begin(),prior->vertices.end());
                    batch.radius=std::max(batch.radius,prior->radius);
                    if(retain)state.recent.emplace(id,found->second);
                    result.reusedCells+=leaf->cover.size();
                    continue;
                }
                // Compare the actual published snapshots. Several simulation
                // ticks can be coalesced while the previous group uploads.
                std::array<bool,400> dirty{};
                const auto start=batch.vertices.size();
                const float earlierRadius=batch.radius;
                batch.radius=0;
                if(prior){
                    const auto& old=*prior->source;
                    if(old.biome!=leaf->biome||old.facies!=leaf->facies)dirty.fill(true);
                    const auto invalidate=[&](int x,int y){
                        for(int j=std::max(0,y-1);j<=std::min(19,y);++j)
                            for(int i=std::max(0,x-1);i<=std::min(19,x);++i)dirty[j*20+i]=true;
                    };
                    if(seamChanged)for(int i=0;i<20;++i)
                        dirty[i]=dirty[380+i]=dirty[20*i]=dirty[20*i+19]=true;
                    if(&old!=leaf.get()){
                        // A height affects its own position and four normal stencils.
                        for(int y=0;y<=20;++y)for(int x=0;x<=20;++x){
                            const int i=y*21+x;
                            if(old.height[i]==leaf->height[i]&&old.Bank(x,y)==leaf->Bank(x,y))continue;
                            invalidate(x,y);invalidate(x-1,y);invalidate(x+1,y);
                            invalidate(x,y-1);invalidate(x,y+1);
                        }
                        for(unsigned i=0;i<400;++i){
                            if(old.cover[i]!=leaf->cover[i])dirty[i]=true;
                            if(old.print!=leaf->print){
                                const auto a=old.print?(*old.print)[i]:FourTraxPrint::Mark{};
                                const auto b=leaf->print?(*leaf->print)[i]:FourTraxPrint::Mark{};
                                if(a.side!=b.side||a.arc!=b.arc||a.fx!=b.fx||a.fy!=b.fy||a.code!=b.code)dirty[i]=true;
                            }
                        }
                    }
                }
                // Copy contiguous runs once, retaining clipped cell boundaries.
                unsigned run=0;
                const auto flush=[&](unsigned end){
                    if(run==end)return;
                    const auto begin=prior->vertices.begin();
                    batch.vertices.insert(batch.vertices.end(),begin+prior->offsets[run],begin+prior->offsets[end]);
                    batch.radius=std::max(batch.radius,prior->radius);
                };
                using Sample=EarthSoilCut::Sample;
                EarthSoilCut(leaf).SmoothDetail(tiles,[&](const Sample& a,const Sample& b,const Sample& c,unsigned cell){
                    const float biome=EarthDetailClass(EarthSample{leaf->biome,0.f,1.f,leaf->facies},leaf->cover[cell]);
                    AppendVertex(surface,batch,a.point,biome,a.normal);
                    AppendVertex(surface,batch,b.point,biome,b.normal);
                    AppendVertex(surface,batch,c.point,biome,c.normal);
                    if(!leaf->print)return;
                    const auto& mark=(*leaf->print)[cell];
                    if(!mark.code)return;
                    // Never repurpose the signed coastline on a mixed or wet triangle.
                    auto* v=batch.vertices.data()+batch.vertices.size()-3;
                    if(v[0].uv1.x!=-100.f||v[1].uv1.x!=-100.f||v[2].uv1.x!=-100.f)return;
                    const double x=leaf->key.x*2.+(cell%20+.5)*.1;
                    const double y=leaf->key.y*2.+(cell/20+.5)*.1;
                    const auto imprint=[&](Vertex& out,WorldPoint p){
                        const auto q=leaf->Local(p);
                        const auto uv=mark.Encode(q.x-x,q.y-y);
                        out.uv1={float(uv.x),biome+float(uv.y)};
                    };
                    imprint(v[0],a.point);imprint(v[1],b.point);imprint(v[2],c.point);
                },[&](unsigned k){
                    if(!prior||dirty[k]){
                        flush(k);
                        cache->offsets[k]=batch.vertices.size()-start;
                        run=k+1;
                        ++result.rebuiltCells;
                        return false;
                    }
                    cache->offsets[k]=batch.vertices.size()-start+prior->offsets[k]-prior->offsets[run];
                    ++result.reusedCells;
                    return true;
                });
                flush(400);
                cache->offsets.back()=batch.vertices.size()-start;
                if(retain)cache->vertices.assign(batch.vertices.begin()+start,batch.vertices.end());
                cache->radius=batch.radius;
                batch.radius=std::max(batch.radius,earlierRadius);
                if(retain)state.recent.emplace(id,std::move(cache));
            }
            auto& part=result.batches.emplace_back();
            part.key=key;part.anchor=batch.anchor;part.radius=batch.radius;
            part.independent=independent;part.section=batch.section;
            part.vertices.swap(batch.vertices);
        }

        return result;
    }
    // Catalogue pages have the same sections and local origins as Build().
    // A physical edit replaces only the sections it actually cuts.
    std::map<GpuTileKey,std::vector<Page>> catalogue_;
    void RegisterTerrain(SceneData& scene){
        auto& m=scene.meshes;
        const bool solids=!scene.triangleSolids.empty();
        size_t triangles=0;
        const auto keys=surface_.MeasuredPages();
        for(auto key:keys){
            auto product=Build(surface_,key,localMatter_);
            for(const auto& b:product.batches){
                if(b.vertices.empty())continue;
                MeshRange range{};
                range.firstVertex=uint32_t(m.vertices.size());
                range.firstIndex=uint32_t(m.indices.size());
                range.firstMeshlet=uint32_t(m.meshlets.size());
                for(const auto& v:b.vertices){
                    m.indices.push_back(uint32_t(m.vertices.size()));
                    m.vertices.push_back(v);
                }
                FinishRange(m,range);
                const auto mesh=uint32_t(m.ranges.size());
                m.ranges.push_back(range);m.deformations.emplace_back();m.motions.emplace_back();
                if(solids)scene.triangleSolids.insert(scene.triangleSolids.end(),range.indexCount/3,Invalid);
                scene.mg2ForestParts.push_back({mesh,material_});
                catalogue_[key].push_back({mesh,0,b.anchor,{},b.radius,b.section,true});
                triangles+=range.indexCount/3;
            }
        }
        m.skin.resize(m.vertices.size());
        pages_=catalogue_;
        char line[192];
        std::snprintf(line,sizeof(line),"mg2_terrain catalogue_pages=%zu source_triangles=%zu step_m=%.0f\r\n",
            catalogue_.size(),triangles,PlanetSurface::Step);
        DiagnosticLine(line);
    }
    struct PlanetCut {
        WorldPoint surface{};
        double reach{},projection{},buildMs{};
        // Bound the actual selected triangles in the same unwarped space as
        // native page keys. Edge cells can extend beyond the requested reach.
        double extent2{};
        bool IntersectsPage(WorldPoint lower)const{
            return extent2>0.&&PlanetSurface::Distance2(
                PlanetSurface::Nearest(surface,lower,PlanetSurface::Page)-surface)<=extent2;
        }
        size_t triangles{},sourceTriangles{};
        bool reportedPressure{};
        std::set<GpuTileKey> fine;
        std::vector<Batch> batches;
        std::vector<Page> meshes;
    };
    PlanetCut active_;
    std::optional<PlanetCut> staging_;
    std::future<PlanetCut> horizon_;
    static PlanetCut BuildCut(PlanetSurface surface,WorldPoint eye,PlanetCut result,uint32_t capacity,std::vector<BuildingFootprint> matter){
        const auto start=Clock::now();
        std::optional<EarthMaterialCut> cut;
        if(EarthFreeRoam())cut.emplace(EarthMaterialCut{*ActiveEarthAtlas,surface.body.center,eye,result.projection});
        const auto append=[&](WorldPoint x,WorldPoint y,WorldPoint z){
            if(result.batches.empty()||result.batches.back().vertices.size()>=3ull*capacity){
                Batch block;block.anchor=x;result.batches.push_back(std::move(block));
            }
            auto& batch=result.batches.back();
            if(cut){
                // Categorical per face, including water: re-sampling the three
                // edge vertices would put a second shoreline inside the face.
                const auto geo=cut->Material((x+y+z)*(1./3.));
                const auto normal=ReliefNormal(surface,x,y,z);
                for(auto p:{x,y,z})AppendVertex(surface,batch,p,EarthClass(geo),normal,OceanGeography::EarthCoast(geo,p-surface.body.center));
            }else AppendGround(surface,batch,x,y,z);
            ++result.triangles;
        };
        surface.Select(eye,result.reach,result.projection,result.fine,[&](WorldPoint a,WorldPoint b,WorldPoint c){
            for(auto p:{a,b,c})result.extent2=std::max(result.extent2,PlanetSurface::Distance2(p-result.surface));
            EmitOutsideSites(surface,matter,0,surface.Warp(a),surface.Warp(b),surface.Warp(c),[&](WorldPoint x,WorldPoint y,WorldPoint z){
                ++result.sourceTriangles;
                if(cut)cut->Visit(x,y,z,append);
                else append(x,y,z);
            });
        });
        result.buildMs=std::chrono::duration<double,std::milli>(Clock::now()-start).count();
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
        if(std::any_of(ready_.begin(),ready_.end(),[&](const Batch& b){return b.key==key;}))return false;
        return std::all_of(parts.begin(),parts.end(),[&](const Page& p){return p.catalogued||graphics.RuntimeMeshReady(p.mesh);});
    }
    bool UploadPart(Graphics& graphics,Batch& batch,std::vector<Page>& parts){
        const size_t count=std::min(batch.vertices.size(),size_t(capacity_)*3u);
        if(!count)return true; // a removed section has no successor
        auto mesh=Upload(graphics,std::span<const Vertex>(batch.vertices).last(count));
        if(!mesh)return false;
        parts.push_back({*mesh,0,batch.anchor,started_,
            std::max(batch.radius,float(std::sqrt(3.)*PlanetSurface::Page*.5)),batch.section});
        batch.vertices.resize(batch.vertices.size()-count);
        return true;
    }
    void PublishReady(Graphics& graphics,WorldRegistry& world){
        std::vector<WorldObject> added;
        std::vector<Page*> reveal;
        for(auto& [key,parts]:pages_){
            // Only a published parent can overlap this page. A flight to a
            // disjoint region need not wait for a new horizon to finish.
            if(!catalogue_.contains(key)&&!active_.fine.contains(key)&&
               active_.IntersectsPage(surface_.Lower(key)))continue;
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
            if(!reveal[i]->catalogued)latency_=std::chrono::duration<double>(Clock::now()-reveal[i]->requested).count();
        }
    }
    void FinishReplacement(Graphics& graphics,WorldRegistry& world){
        if(edits_.empty())return;
        const auto ready=[&](const Edit& e){
            return e.batch.vertices.empty()&&std::all_of(e.parts.begin(),e.parts.end(),
                [&](const Page& p){return p.catalogued||graphics.RuntimeMeshReady(p.mesh);});
        };
        // An unchanged perimeter can meet the old neighbours exactly.
        // New holes, their fills and changed seams switch in one transaction.
        const bool joinedReady=std::all_of(edits_.begin(),edits_.end(),
            [&](const Edit& e){return e.batch.independent||ready(e);});
        std::vector<WorldObject> added;
        std::vector<uint64_t> removed;
        std::vector<uint32_t> obsolete;
        std::vector<Page*> reveal;
        std::vector<Edit*> publish;
        for(auto& e:edits_){
            if(!(e.batch.independent?ready(e):joinedReady))continue;
            auto& current=pages_.at(e.batch.key);
            const bool visible=std::any_of(current.begin(),current.end(),[](const Page& p){return p.route!=0;});
            for(const auto& p:current)if(p.section==e.batch.section){
                if(p.route)removed.push_back(p.route);
                if(!p.catalogued)obsolete.push_back(p.mesh);
            }
            if(visible)for(auto& p:e.parts){added.push_back(Object(p));reveal.push_back(&p);}
            publish.push_back(&e);
        }
        if(publish.empty())return;
        if(!added.empty()||!removed.empty()){
            const auto ids=world.ApplyBatch({},removed,added,{},{},true);
            for(size_t i=0;i<reveal.size();++i)reveal[i]->route=ids.at(i);
        }
        for(auto e:publish){
            auto& current=pages_.at(e->batch.key);
            std::erase_if(current,[&](const Page& p){return p.section==e->batch.section;});
            current.insert(current.end(),e->parts.begin(),e->parts.end());
            e->published=true;
        }
        for(auto mesh:obsolete)graphics.ReleaseRuntimeMesh(mesh);
        std::erase_if(edits_,[](const Edit& e){return e.published;});
    }
    void PrepareEdits(Graphics& graphics){
        using namespace std::chrono;
        if(!technical_)return;
        if(preparing_.valid()){
            if(!edits_.empty()||preparing_.wait_for(seconds(0))!=std::future_status::ready)return;
            for(auto& product:preparing_.get()){
                rebuiltCells_+=product.rebuiltCells;
                reusedCells_+=product.reusedCells;
                if(catalogue_.contains(product.key)&&product.terrain.leaves.empty()){
                    // Restore the original MG2 sections atomically with removal
                    // of the last live cuts. Never release immutable GPU meshes.
                    std::vector<Section> restored;
                    for(const auto& p:pages_.at(product.key))if(!p.catalogued){
                        if(std::find(restored.begin(),restored.end(),p.section)!=restored.end())continue;
                        restored.push_back(p.section);
                        Batch b;b.key=product.key;b.section=p.section;
                        Edit e{std::move(b),{}};
                        for(auto original:catalogue_.at(product.key))
                            if(original.section==p.section)e.parts.push_back(original);
                        edits_.push_back(std::move(e));
                    }
                    terrain_.erase(product.key);
                    continue;
                }
                terrain_[product.key]=std::move(product.terrain);
                for(const auto& p:pages_.at(product.key))
                    if(std::none_of(product.batches.begin(),product.batches.end(),
                        [&](const Batch& b){return b.section==p.section;}))++reportReused_;
                for(auto& b:product.batches)edits_.push_back({std::move(b),{}});
            }
            preparingKeys_.clear();
            std::stable_partition(edits_.begin(),edits_.end(),[](const Edit& e){return e.batch.independent;});
        }
        if(Lean::state.SwitchPending())return;
        // A single look-ahead uses the last prepared immutable state. Keep
        // coalescing newer wheel edits while its uploads are in flight.
        struct Request {GpuTileKey key;Leaves leaves;Terrain state;};
        std::vector<Request> requests;
        const Leaves empty;
        for(const auto& [key,leaves]:targets_)
            if(catalogue_.contains(key)&&!leaves.empty())terrain_.try_emplace(key);
        for(const auto& [key,state]:terrain_){
            if((!demand_.contains(key)&&!catalogue_.contains(key))||!pages_.contains(key))continue;
            const auto it=targets_.find(key);
            const auto& leaves=it==targets_.end()?empty:it->second;
            if(state.leaves==leaves||!CompleteFine(graphics,key,pages_.at(key)))continue;
            requests.push_back({key,leaves,state});preparingKeys_.insert(key);
        }
        if(requests.empty())return;
        preparing_=std::async(std::launch::async,[surface=surface_,matter=localMatter_,pool=pageJobs_,jobs=std::move(requests)]()mutable{
            return BuildSurfacePages<Product>(pool,jobs.size(),[&](size_t i){
                auto& job=jobs[i];
                if(!job.state.index)job.state=Build(surface,job.key,matter).terrain;
                return Build(surface,job.key,matter,std::move(job.leaves),std::move(job.state));
            });
        });
    }
    void PublishCut(Graphics& graphics,WorldRegistry& world,bool bootstrap){
        auto& next=*staging_;
        // Discard an obsolete launch without removing the current cut.
        for(auto key:next.fine)if(!pages_.contains(key)||!CompleteFine(graphics,key,pages_.at(key))){
            for(const auto& part:next.meshes)Retire(graphics,world,part);
            staging_.reset();return;
        }
        while(!next.batches.empty()){
            auto& block=next.batches.back();
            auto mesh=Upload(graphics,block.vertices);
            if(!mesh){
                if(!batchLimited_&&!next.reportedPressure){
                    char line[224];std::snprintf(line,sizeof(line),
                        "planet_cut pressure=1 pool=%zu active=%zu pending=%zu remaining=%zu triangles=%zu projection=%.1f\r\n",
                        poolSlots_,active_.meshes.size(),next.meshes.size(),next.batches.size(),next.triangles,next.projection);
                    DiagnosticLine(line);next.reportedPressure=true;
                }
                return;
            }
            next.meshes.push_back({*mesh,0,block.anchor,{},block.radius});
            next.batches.pop_back();
        }
        if(bootstrap)graphics.WaitBootstrapFrame();
        for(auto& part:next.meshes)if(!graphics.RuntimeMeshReady(part.mesh))return;
        // Atomically replace the old cut and all changed page owners.
        std::vector<uint64_t> removed;
        std::vector<WorldObject> added;
        std::vector<Page*> reveal;
        for(const auto& part:active_.meshes)if(part.route)removed.push_back(part.route);
        for(auto& [key,parts]:pages_)for(auto& part:parts){
            if(next.fine.contains(key)){
                if(!part.route){added.push_back(Object(part));reveal.push_back(&part);}
            }else if(part.route&&(!demand_.contains(key)||next.IntersectsPage(surface_.Lower(key)))){
                removed.push_back(part.route);part.route=0;
            }
        }
        for(auto& part:next.meshes){added.push_back(Object(part));reveal.push_back(&part);}
        const auto ids=world.ApplyBatch({},removed,added,{},{},true);
        for(size_t i=0;i<reveal.size();++i)reveal[i]->route=ids.at(i);
        for(const auto& part:active_.meshes)graphics.ReleaseRuntimeMesh(part.mesh);
        char line[224];std::snprintf(line,sizeof(line),
            "planet_cut projection=%.1f reach_m=%.0f cpu_build_ms=%.3f triangles=%zu pages=%zu pool=%zu source_triangles=%zu\r\n",
            next.projection,next.reach,next.buildMs,next.triangles,next.meshes.size(),poolSlots_,next.sourceTriangles);
        DiagnosticLine(line);
        active_=std::move(next);staging_.reset();
    }
    void SelectTerrain(Graphics& graphics,WorldRegistry& world,WorldPoint eye,double projection,bool bootstrap=false){
        using namespace std::chrono;
        if(horizon_.valid()){
            if(horizon_.wait_for(seconds(0))!=std::future_status::ready)return;
            staging_=horizon_.get();
        }
        if(staging_){
            PublishCut(graphics,world,false);
            if(staging_)return;
        }
        if(Lean::state.SwitchPending()&&!bootstrap)return;
        const auto chord=surface_.HorizonChord(eye);
        if(chord<=surface_.fineReach){
            for(const auto& part:active_.meshes)Retire(graphics,world,part);
            active_={};return;
        }
        const auto point=surface_.body.Surface(eye);
        const auto drift=(point-active_.surface).Length();
        const double page=PlanetSurface::Page;
        std::set<GpuTileKey> complete;
        for(const auto& [key,parts]:pages_)if((demand_.contains(key)||catalogue_.contains(key))&&CompleteFine(graphics,key,parts))
            complete.insert(key);
        if(active_.fine==complete&&chord+drift<=active_.reach&&active_.reach-chord<=2.*page&&
            projection<=active_.projection)return;
        PlanetCut request;
        request.surface=point;request.reach=std::ceil(chord/page)*page+page;
        request.projection=std::ceil(projection/64.)*64.; // conservative reuse despite subpixel FOV jitter
        request.fine=std::move(complete);
        // Reserve the landing page even while its upload is pending. PublishCut
        // checks readiness before swapping, so this cannot open a hole.
        if(contact_)request.fine.insert(GpuTileKey::At(contact_->Mid()-surface_.Origin(),PlanetSurface::Page));
        if(bootstrap){
            staging_=BuildCut(surface_,eye,std::move(request),capacity_,localMatter_);
            PublishCut(graphics,world,true);
            if(!active_.reach)Fail("Initial native Earth horizon publication");
        }else horizon_=std::async(std::launch::async,BuildCut,surface_,eye,std::move(request),capacity_,localMatter_);
    }
public:
    SurfaceSupply(SceneData& scene,const Planet& body,double half,std::vector<BuildingFootprint> matter={},
                  JobSystem* pageJobs=nullptr):
        surface_{body,half,FirstPlanetReception?ReceptionResidentRadius:PlanetSurface::Stock},
        pageJobs_(Lean::state.enabled?pageJobs:nullptr),localMatter_(matter){
        const auto it=std::find(scene.materialNames.begin(),scene.materialNames.end(),"Island soil");
        if(it==scene.materialNames.end()||scene.runtimeMeshPages.empty())Fail("Missing native surface resources");
        material_=uint32_t(it-scene.materialNames.begin());
        capacity_=scene.runtimeMeshPages.front().triangleCapacity;
        triangleBudget_=capacity_;
        // Use at most a quarter of the shared pool for live detail. Leave
        // room for replacements, native stock and both procedural cuts.
        poolSlots_=scene.runtimeMeshPages.size();
        detailSlots_=poolSlots_/4u;
        if(EarthFreeRoam()){
            // A baked Montreal page cannot represent two different height fields.
            if(!Lean::state.enabled)RegisterTerrain(scene);
            StartSoil();
        }
    }
    ~SurfaceSupply(){if(technical_&&ActivePlanetSoil==&*technical_)ActivePlanetSoil=nullptr;}
    bool CanSwitch(Graphics& graphics)const{
        if(!technical_||pending_.valid()||preparing_.valid()||horizon_.valid()||staging_||
           !ready_.empty()||!edits_.empty()||!outgoing_.empty())return false;
        if(!inFlight_.empty()&&graphics.CompletedRuntimeMeshBatch()<inFlight_.back())return false;
        for(const auto& [_,parts]:pages_)for(const auto& part:parts)
            if(!part.catalogued&&!graphics.RuntimeMeshReady(part.mesh))return false;
        return true;
    }
    void ChangeSurface(Graphics& graphics){
        Lean::state.surfacePercent=0;
        Lean::state.refreshing=true;
        // Keep displayed pages until their replacements have reached the registry.
        for(auto& [_,parts]:pages_)for(auto& part:parts){
            if(part.route)outgoing_.push_back(part);
            else if(!part.catalogued)graphics.ReleaseRuntimeMesh(part.mesh);
        }
        pages_.clear();demand_.clear();terrain_.clear();targets_.clear();detail_.clear();
        contact_.reset();pressureCenter_.reset();previousTime_=soilTime_=0.;
        active_.projection=0.; // Invalidate even if the eye never moved.
        const int next=Lean::state.active==0?0:1;
        if(next!=soilSource_){
            savedSoil_[soilSource_]=std::move(technical_);
            technical_=std::move(savedSoil_[next]);soilSource_=next;StartSoil();
        }
    }
    void FinishSwitch(Graphics& graphics,WorldRegistry& world,WorldPoint viewer){
        if(!Lean::state.refreshing)return;
        const bool distant=surface_.HorizonChord(viewer)>surface_.fineReach;
        const size_t required=demand_.size()+unsigned(distant);
        size_t ready=unsigned(distant&&active_.projection>0.);
        for(auto key:demand_){
            const auto it=pages_.find(key);
            if(it!=pages_.end()&&CompleteFine(graphics,key,it->second))++ready;
        }
        Lean::state.surfacePercent=required?int(100*ready/required):100;
        if(ready!=required)return;
        for(const auto& part:outgoing_)Retire(graphics,world,part);
        outgoing_.clear();Lean::state.refreshing=false;
    }
    // Publish the starting patch and its native horizon before the first
    // stereo frame. In flight the replacement pipeline remains asynchronous.
    void Prime(Graphics& graphics,WorldRegistry& world,WorldPoint viewer,double projection){
        started_=Clock::now();
        PublishReady(graphics,world);
        for(const auto key:surface_.Request(viewer,0.)){
            if(catalogue_.contains(key)){demand_.insert(key);continue;}
            auto product=Build(surface_,key,localMatter_);
            if(technical_)terrain_[key]=std::move(product.terrain);
            auto& parts=pages_[key];
            for(auto& batch:product.batches)while(!batch.vertices.empty()){
                if(!UploadPart(graphics,batch,parts))Fail("Initial native surface upload");
                if(FirstPlanetReception){
                    graphics.WaitBootstrapFrame();
                    if(!graphics.RuntimeMeshReady(lastMesh_))Fail("Initial native surface publication");
                }
            }
            PublishReady(graphics,world);
            if(technical_)demand_.insert(key);
        }
        if(technical_)SelectTerrain(graphics,world,viewer,projection,true);
    }
    void Advance(Graphics& graphics,WorldRegistry& world,WorldPoint viewer,double time,double projection,double displaySeconds,const EarthApproach& view){
        using namespace std::chrono;
        AdvanceTimer timer{*this,Clock::now()};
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
        const bool residencyChanged=desired!=demand_;
        demand_=std::move(desired);
        const auto soilStart=Clock::now();
        UpdateTechnical(viewer,time,projection,residencyChanged,view,dt>0.?displacement:WorldPoint{});
        if(technical_)PublishSpray(graphics);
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
        if(!inFlight_.empty()){
            const auto completed=graphics.CompletedRuntimeMeshBatch();
            const bool ready=completed>=inFlight_.front();
            const bool late=displaySeconds>0.&&interval>displaySeconds*1.05;
            if(!ready||late)triangleBudget_=std::max(size_t(capacity_),triangleBudget_/2u);
            else if(batchLimited_&&displaySeconds>0.&&interval>0.)
                triangleBudget_+=size_t(capacity_);
            while(!inFlight_.empty()&&completed>=inFlight_.front())inFlight_.pop_front();
        }
        batchLimited_=false;batchTriangles_=batchMeshes_=0;
        // A departing page still owns part of the published cut.
        // Retire it only after the replacement reaches the registry.
        const bool overlap=(surface_.body.Surface(viewer)-active_.surface).Length()<=
            active_.reach+surface_.HorizonChord(viewer);
        for(auto it=pages_.begin();it!=pages_.end();){
            const auto key=it->first;
            if(catalogue_.contains(key)||demand_.contains(key)||(overlap&&active_.fine.contains(key))||preparingKeys_.contains(key)||
               std::any_of(edits_.begin(),edits_.end(),[&](const Edit& e){return e.batch.key==key;})||
               std::any_of(it->second.begin(),it->second.end(),[&](const Page& part){return !graphics.RuntimeMeshReady(part.mesh);})){
                ++it;continue;
            }
            terrain_.erase(key);
            for(const auto& part:it->second)Retire(graphics,world,part);
            it=pages_.erase(it);
        }
        if(pending_.valid()&&pending_.wait_for(seconds(0))==std::future_status::ready){
            for(auto& product:pending_.get()){
                if(!demand_.contains(product.key))continue;
                if(technical_)terrain_[product.key]=std::move(product.terrain);
                for(auto& b:product.batches)ready_.push_back(std::move(b));
            }
        }
        // On landing, don't wait for an pending cut before showing local pages.
        const bool localOnly=bool(technical_)&&surface_.HorizonChord(viewer)<=surface_.fineReach;
        if(localOnly){
            if(staging_){
                for(const auto& part:staging_->meshes)Retire(graphics,world,part);
                staging_.reset();
            }
            if(active_.reach>0.){
                for(const auto& part:active_.meshes)Retire(graphics,world,part);
                active_={};
            }
            if(horizon_.valid()&&horizon_.wait_for(seconds(0))==std::future_status::ready)
                (void)horizon_.get();
        }
        PublishReady(graphics,world);
        FinishReplacement(graphics,world);
        PrepareEdits(graphics);
        if(inFlight_.size()<(technical_&&graphics.HasDedicatedRuntimeMeshQueue()?2u:1u)){
            batchOpen_=true;batchRecording_=false;
            for(auto& e:edits_){
                while(!e.batch.vertices.empty()&&UploadPart(graphics,e.batch,e.parts)){}
                if(!e.batch.vertices.empty())break;
            }
            while(!ready_.empty()){
                auto& batch=ready_.back();
                // Finish an already started page, even if demand changed
                // mid-upload. A partial page must never close a gap.
                if(!demand_.contains(batch.key)&&!pages_.contains(batch.key)){
                    terrain_.erase(batch.key);ready_.pop_back();continue;
                }
                if(!UploadPart(graphics,batch,pages_[batch.key]))break;
                if(batch.vertices.empty())ready_.pop_back();
            }
            if(!localOnly)SelectTerrain(graphics,world,viewer,projection);
            const auto submitted=batchRecording_?graphics.EndRuntimeMeshBatch():0;
            batchOpen_=batchRecording_=false;
            if(batchMeshes_){
                inFlight_.push_back(submitted);
                ++reportBatches_;reportMeshes_+=batchMeshes_;reportTriangles_+=batchTriangles_;
                reportPeakMeshes_=std::max(reportPeakMeshes_,batchMeshes_);
            }
        }else ++reportWaiting_;
        FinishSwitch(graphics,world,viewer);
        if(Lean::state.SwitchPending()||pending_.valid()||!ready_.empty())return;
        std::vector<GpuTileKey> missing;
        for(auto key:demand_)if(!pages_.contains(key))missing.push_back(key);
        if(missing.empty())return;
        started_=Clock::now();
        pending_=std::async(std::launch::async,[surface=surface_,matter=localMatter_,pool=pageJobs_,keys=std::move(missing),viewer,targets=targets_]{
            auto result=BuildSurfacePages<Product>(pool,keys.size(),[&](size_t i){
                const auto key=keys[i];
                const auto it=targets.find(key);
                return Build(surface,key,matter,it==targets.end()?Leaves{}:it->second);
            });
            std::sort(result.begin(),result.end(),[&](const Product& a,const Product& b){
                const double half=PlanetSurface::Page*.5;
                const auto eye=viewer-WorldPoint{half,half,half};
                return PlanetSurface::Distance2(surface.Lower(a.key)-eye)>PlanetSurface::Distance2(surface.Lower(b.key)-eye);
            });
            return result;
        });
    }
};
}
