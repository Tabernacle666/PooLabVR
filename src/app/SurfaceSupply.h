#pragma once
#include "PlanetSurface.h"
#include "FaunaFlight.h"
#include "OceanGeography.h"
#include "SweniPool.h"
#include "RiverSheet.h"
#include "EarthMatter.h"
#include "EarthMaterialCut.h"
#include "EarthSoilAdmission.h"
#include "HandlingYardMesh.h"
#include "Graphics.h"
#include "WorldRegistry.h"
#include <future>
#include <map>
#include <set>
#include <cstdio>
#include <deque>
#include <cstring>
#include <tuple>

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
    // The index and untouched blocks survive successive wheel contacts.
    struct Terrain {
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
    };
    struct Edit {
        Batch batch;
        std::vector<Page> parts;
        bool published{};
    };
    PlanetSurface surface_;
    std::unique_ptr<EarthSoilAdmission> technical_;
    std::map<GpuTileKey,Terrain> terrain_;
    std::map<GpuTileKey,Leaves> targets_;
    std::future<std::vector<Product>> preparing_;
    std::vector<Edit> edits_;
    std::set<GpuTileKey> preparingKeys_;
    double soilTime_{};
    std::vector<SoilSprayBlock> waterBlocks_;
    void PublishWater(Graphics& graphics){
        const bool clear=!waterBlocks_.empty();
        waterBlocks_.clear();
        for(const auto& w:technical_->Wakes()){
            const auto p=SplitPosition(w.at);
            // Same packed planetary water, impact and ring flags as CAPACITES.
            const uint32_t code=3u|4u|8u|(w.effect<<4)|0xffdc9900u;
            const float grain=w.effect==3?.018f:.018f*float(w.radius);
            waterBlocks_.push_back({{p.high.x,p.high.y,p.high.z,float(w.radius)},
                {float(w.up.x),float(w.up.y),float(w.up.z),float(w.age/w.life)},
                {p.low.x,p.low.y,p.low.z,0.f},
                {w.seed*2654435761u,64u,code,std::bit_cast<uint32_t>(grain)}});
        }
        technical_->VisitSpray([&](WorldPoint at,WorldPoint v,const Matter::SoilHistory& h,
                                   double age,double r,uint32_t seed,unsigned effect){
            const auto pos=SplitPosition(at);
            const bool ring=effect==3,splash=effect==2,mist=effect==1;
            const auto total=mist?24u:64u;
            const auto water=uint32_t(std::lround(std::clamp(h.waterFraction,0.,1.)*total));
            const auto snow=std::min(total-water,uint32_t(std::lround(std::clamp(h.snowFraction,0.,1.)*total)));
            const auto dry=total-water-snow;
            const auto byte=[](double a){return uint32_t(std::clamp(a,0.,1.)*255.+.5);};
            for(unsigned i=0;i<3;++i){
                const uint32_t count=i==0?dry:i==1?snow:water;
                if(!count)continue;
                auto part=h;
                if(i==0){
                    part.waterFraction+=part.snowFraction;
                    part.snowFraction=0.;part=part.Solids();
                }else{
                    part={};if(i==1)part.snowFraction=1.;else part.waterFraction=1.;
                }
                const auto rgb=Matter::MatterColor(part);
                const uint32_t kind=i==2?3u:i==1?2u:
                    part.sandFraction+part.gravelFraction+part.dryEarthFraction>=.5?1u:0u;
                const auto code=kind|4u|8u|(effect<<4)|(byte(rgb[0])<<8)|(byte(rgb[1])<<16)|(byte(rgb[2])<<24);
                const float grain=float(ring?.018:splash?(i==2?.018:.048)*r:
                    mist?(i==2?.010:r*.39):std::min(i==2?.014:.026,r*.24));
                waterBlocks_.push_back({{pos.high.x,pos.high.y,pos.high.z,float(r)},
                    {float(v.x),float(v.y),float(v.z),float(age)},
                    {pos.low.x,pos.low.y,pos.low.z,0.f},
                    {seed*2654435761u+i*0x5312au,count,code,std::bit_cast<uint32_t>(grain)}});
            }
        });
        if(clear||!waterBlocks_.empty())graphics.SetSoilSpray(waterBlocks_);
    }
    size_t visibleLeaves_{},detailSlots_{},poolSlots_{};
    struct DetailGroup {
        Leaves leaves;
        bool stock{};
        uint64_t lastChange{};
        double distance{};
    };
    std::map<std::pair<GpuTileKey,LeafId>,DetailGroup> detail_;
    uint64_t revision_{};
    std::optional<WorldPoint> pressureCenter_;
    LeafPtr contact_;
    void UpdateTechnical(WorldPoint viewer,double time,double projection,bool residencyChanged,const EarthApproach& view,WorldPoint motion){
        if(!technical_)return;
        technical_->Update(viewer,view,motion,projection);
        const double elapsed=soilTime_>0.?std::max(0.,time-soilTime_):0.;
        technical_->Tick(std::min(elapsed,.1),elapsed);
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
            if(leaf->region==EarthSoilAdmission::YardKey())
                g.stock=Yard::StockGroup(double(leaf->key.x/2)*4.+2.-Yard::Mid,double(leaf->key.y/2)*4.+2.-Yard::Mid);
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
            const bool inYard=EarthSoilAdmission::Locate(eye-surface_.body.center)==EarthSoilAdmission::YardKey();
            const auto older=[this,inYard](const auto& a,const auto& b){
                if(inYard&&a.second.stock!=b.second.stock)return !a.second.stock;
                if(inYard&&(a.second.lastChange==revision_)!=(b.second.lastChange==revision_))
                    return a.second.lastChange!=revision_;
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
                "facies=%u land=%u river=%d ocean_m=%.1f rock_m=%.2f glim=%u koppen=%u flora=%u fauna=%u\r\n",
                geo.lat,geo.lon,unsigned(ground.biome),int(bool(floor)),
                floor?(*floor-previous_).Length():-1.,int(native),int(bool(contact_)),int(detail),
                unsigned(ground.facies),unsigned(ground.land),int(crust.riverAxis),crust.oceanDepthM.value_or(-1.f),crust.rockDepthM.value_or(-1.f),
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
    // The owner of a bridge segment is the native page under its middle.
    // It survives soil edits and switches with that page in PublishCut.
    static auto BridgePage(const PlanetSurface& surface,size_t i){
        const auto& path=Canada::Spine();
        const auto mid=Canada::UnitVector(path[i].p+path[i+1].p)*Planet::Radius;
        return GpuTileKey::At(mid+surface.body.center-surface.Origin(),PlanetSurface::Page);
    }
    static void Span(const PlanetSurface& surface,size_t i,Batch& batch){
        Canada::Mesh(i,[&](WorldPoint a,WorldPoint b,WorldPoint c,unsigned material){
            const auto u=b-a,v=c-a;
            auto n=WorldPoint{u.y*v.z-u.z*v.y,u.z*v.x-u.x*v.z,u.x*v.y-u.y*v.x};
            if(n.Length()<1.e-9)return;
            n=Canada::UnitVector(n);
            for(auto p:{a,b,c})AppendVertex(surface,batch,p+surface.body.center,float(material),n,-100.f);
        });
    }
    template<class Body,class Emit> static bool Partition(const Body& body,WorldPoint a,WorldPoint b,WorldPoint c,Emit emit){
        if(EarthFreeRoam()&&PlanetSurface::Distance2(a-body.center-Yard::Centre())<250.*250.){
            Yard::Paint(body.center,a,b,c,[&](auto x,auto y,auto z,bool paved){
                emit(x,y,z,paved?Pavement::Bed::Asphalt:Pavement::Bed::Native);
            });
            return true;
        }
        return Pavement::Partition(body,a,b,c,emit);
    }
    static void AppendGround(const PlanetSurface& surface,Batch& batch,WorldPoint x,WorldPoint y,WorldPoint z){
        if(Partition(surface.body,x,y,z,[&](WorldPoint a,WorldPoint b,WorldPoint c,Pavement::Bed bed){
            const bool hard=bed!=Pavement::Bed::Native;
            const float kind=hard?float(Pavement::Paint(surface.body,(a+b+c)*(1./3.),bed)):EarthTerrainClass((a+b+c)*(1./3.)-surface.body.center);
            const auto n=ReliefNormal(surface,a,b,c);
            for(auto p:{a,b,c})AppendVertex(surface,batch,p,kind,n,hard?std::optional<float>(-100.f):std::nullopt);
        }))return;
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
            else if(old->second!=l)change(*l,false,SameBorder(*old->second,*l));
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
            if(EarthFreeRoam()){
                const auto q=EarthGeo::Geographic((x+y+z)*(1./3.)-surface.body.center);
                if(Kenogami::Inside(q.lat,q.lon)){
                    const EarthMaterialCut cut{*ActiveEarthAtlas,surface.body.center,{},0.};
                    cut.Regional(x,y,z,[&](WorldPoint a,WorldPoint b,WorldPoint c){
                        AppendGround(surface,batch,a,b,c);
                    },true);
                    return;
                }
            }
            AppendGround(surface,batch,x,y,z);
        };
        const auto triangle=[&](GpuTileKey cell,WorldPoint a,WorldPoint b,WorldPoint c){
            const auto found=localCuts.find(cell);
            a=surface.Warp(a);b=surface.Warp(b);c=surface.Warp(c);
            // A complete shoreline can intersect thousands of leaves in one
            // native cell. Walk the same depth-first cut on an explicit stack.
            struct Piece {WorldPoint a,b,c;size_t next;};
            std::vector<Piece> work;
            EmitOutsideSites(surface,matter,0,a,b,c,[&](WorldPoint x,WorldPoint y,WorldPoint z){
                if(found==localCuts.end()){emit(x,y,z);return;}
                work.push_back({x,y,z,0});
                while(!work.empty()){
                    const auto t=work.back();work.pop_back();
                    if(t.next==found->second.size()){emit(t.a,t.b,t.c);continue;}
                    const auto start=work.size();
                    cuts[found->second[t.next]].Outside(t.a,t.b,t.c,[&](WorldPoint u,WorldPoint v,WorldPoint w){
                        work.push_back({u,v,w,t.next+1});
                    });
                    std::reverse(work.begin()+start,work.end());
                }
            });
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
            // Decks have no soil leaves and never replace the water below.
            const auto mid=batch.anchor-surface.body.center;
            if(Canada::At(mid).Distance()<2500.){
                Batch decks;decks.anchor=batch.anchor;decks.key=key;
                decks.section.native=std::numeric_limits<size_t>::max();
                const auto& path=Canada::Spine();
                const int n=int(path.size())-1;
                const auto w=-EarthGeo::Geographic(mid).lon;
                const auto j=int((w-Canada::stops[0].west)/Canada::step);
                for(int i=std::max(0,j-24);i<std::min(n,j+25);++i)
                    if(path[i].span&&BridgePage(surface,i)==key)Span(surface,i,decks);
                if(!decks.vertices.empty())result.batches.push_back(std::move(decks));
            }
            size_t count=0,block=0;
            for(auto& [cell,data]:cells){
                renderCell(cell,*data);
                const size_t triangles=data->geometry.size()/3;
                if(count&&count+triangles>4096u){++block;count=0;}
                if(!modified.contains(block))modified[block]=std::make_shared<Block>();
                count+=triangles;
                (*index)[cell]=block;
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
            if(block==0&&EarthFreeRoam()&&GpuTileKey::At(surface.body.center+Yard::Centre()-surface.Origin(),PlanetSurface::Page)==key){
                Yard::Hearths(surface,[&](auto a,auto b,auto c,auto normal,float paint){
                    for(auto p:{a,b,c})AppendVertex(surface,part,p,paint,normal);
                });
            }
            result.batches.push_back(std::move(part));
        }
        for(const auto& [group,independent]:changedGroups){
            batch.vertices.clear();batch.radius=0;
            batch.section.detail=group;batch.independent=independent;
            const auto& members=groups[group];
            for(const auto& leaf:members){
                EarthSoilCut::Neighbours tiles{};
                for(int y=-1;y<=1;++y)for(int x=-1;x<=1;++x){
                    if(!x&&!y)continue;
                    const auto it=state.leaves.find({leaf->region,leaf->key.x+x,leaf->key.y+y});
                    if(it!=state.leaves.end())tiles[4+3*y+x]=it->second.get();
                }
                using Sample=EarthSoilCut::Sample;
                EarthSoilCut(leaf).SmoothDetail(tiles,[&](const Sample& a,const Sample& b,const Sample& c,unsigned cell){
                    auto sample=leaf->mixedBank?ActiveEarthAtlas->At((a.point+b.point+c.point)*(1./3.)-surface.body.center):
                        EarthSample{leaf->biome,0.f,1.f,leaf->facies};
                    if(!leaf->mixedBank)sample.land=leaf->land;
                    const auto cover=leaf->cover[cell];
                    const float biome=cover==12u?17.25f:cover==9u&&leaf->region==EarthSoilAdmission::YardKey()?60.f:cover==11u?70.f:leaf->riverBed&&cover==6u?19.f:
                        leaf->riverBed&&cover==8u?22.f:
                        leaf->riverBed&&cover==5u?20.f:EarthDetailClass(sample,cover);
                    const auto draw=[&](WorldPoint x,WorldPoint y,WorldPoint z,Pavement::Bed bed,bool original){
                        const unsigned cover=leaf->cover[cell];
                        using Bed=Pavement::Bed;
                        const bool paved=bed!=Bed::Native;
                        float kind=biome;
                        if(paved){
                            const bool touched=(leaf->touched[cell/20]&(1u<<(cell%20)))!=0;
                            if(!touched||cover==9u||(bed==Bed::Gravel&&cover==6u)||(bed==Bed::Grass&&cover==1u)||
                               (bed==Bed::Earth&&cover==7u))kind=float(Pavement::Paint(surface.body,(x+y+z)*(1./3.),bed));
                            else if(cover==3u||cover==10u)kind=25.f;
                            else if(cover==4u||cover==0u)kind=26.f;
                        }
                        if(original){
                            if(cover==12u){
                                const float depth=float((Matter::SoilPatch::WashLevel-Matter::SoilPatch::Basin(
                                    2.*leaf->key.x+.1*(cell%20+.5),2.*leaf->key.y+.1*(cell/20+.5)))/.28);
                                AppendVertex(surface,batch,x,kind,a.normal,depth);
                                AppendVertex(surface,batch,y,kind,b.normal,depth);
                                AppendVertex(surface,batch,z,kind,c.normal,depth);
                                return;
                            }
                            AppendVertex(surface,batch,x,kind,a.normal);
                            AppendVertex(surface,batch,y,kind,b.normal);
                            AppendVertex(surface,batch,z,kind,c.normal);
                        }else{
                            const auto n=ReliefNormal(surface,x,y,z);
                            for(auto p:{x,y,z})AppendVertex(surface,batch,p,kind,n,paved?std::optional<float>(-100.f):std::nullopt);
                        }
                        if(!leaf->print||cover>=9u)return;
                        const auto& mark=(*leaf->print)[cell];
                        if(!mark.code)return;
                        auto* v=batch.vertices.data()+batch.vertices.size()-3;
                        if(v[0].uv1.x!=-100.f||v[1].uv1.x!=-100.f||v[2].uv1.x!=-100.f)return;
                        const auto imprint=[&](Vertex& out,WorldPoint p){
                            const auto q=leaf->Local(p);
                            const auto uv=mark.Encode(q.x-leaf->key.x*2.-(cell%20+.5)*.1,
                                                      q.y-leaf->key.y*2.-(cell/20+.5)*.1);
                            out.uv1={float(uv.x),kind+float(uv.y)};
                        };
                        imprint(v[0],x);imprint(v[1],y);imprint(v[2],z);
                    };
                    if(leaf->region==EarthSoilAdmission::YardKey())draw(a.point,b.point,c.point,Pavement::Bed::Native,true);
                    else if(!Partition(surface.body,a.point,b.point,c.point,
                        [&](WorldPoint x,WorldPoint y,WorldPoint z,Pavement::Bed bed){draw(x,y,z,bed,false);}))
                        draw(a.point,b.point,c.point,Pavement::Bed::Native,true);
                });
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
    std::vector<Page> crossing_;
    unsigned displayed_{};
    void RegisterTerrain(SceneData& scene){
        auto& m=scene.meshes;
        const bool solids=!scene.triangleSolids.empty();
        size_t triangles=0;
        auto registerBatch=[&](const Batch& b)->Page{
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
            triangles+=range.indexCount/3;
            return {mesh,0,b.anchor,{},b.radius,b.section,true};
        };
        auto keys=surface_.MeasuredPages();
        if(Sweni::visit){
            // The viewer covers tens of kilometres per frame. Bake the native
            // downward cuts once, sharing the exact same radial samples as XR.
            // Only the seven directed legs, never the Cartesian product of stops.
            crossing_.resize(FaunaFlight::Stops*FaunaFlight::count+1);
            for(unsigned leg:FaunaFlight::order){
                const auto endpoint=surface_.body.center+FaunaFlight::Point(FaunaFlight::Next(leg),surface_.body);
                const auto contact=surface_.RadialContact(endpoint);
                if(!contact)Fail("Planet tour landing outside terrain");
                const auto site=ActiveEarthAtlas->At(*contact-surface_.body.center);
                if((site.Water()||site.NativeWater())&&!FaunaFlight::DryDeck(FaunaFlight::Next(leg),endpoint-surface_.body.center,site.height))
                    Fail("Planet tour requires dry foot support");
                if(!FaunaFlight::Local(leg,surface_.body))for(unsigned j=1;j<=FaunaFlight::count;++j){
                    const auto eye=FaunaFlight::Sample(surface_,j,leg);
                    PlanetCut request{};
                    request.surface=surface_.body.Surface(eye);
                    request.reach=680.;request.projection=3072.;
                    const auto cut=BuildCut(surface_,eye,std::move(request),1000000u,localMatter_);
                    if(cut.batches.size()!=1||cut.batches[0].vertices.empty())Fail("Missing planet tour surface");
                    crossing_[FaunaFlight::Encode(leg,j)]=registerBatch(cut.batches[0]);
                }
                for(auto key:surface_.Request(endpoint,450.))keys.insert(key);
            }
        }
        for(auto key:keys){
            auto product=Build(surface_,key,localMatter_);
            for(const auto& b:product.batches)
                if(!b.vertices.empty())catalogue_[key].push_back(registerBatch(b));
        }
        // The appended catalogue is rigid. The deformation shader only
        // reads influences for ranges with bones, using their original indices.
        // Keep aliases intact and do not manufacture skin for terrain pages.
        size_t end=1;
        for(size_t i=0;i<m.motions.size();++i)if(m.motions[i].boneCount){
            const auto& r=m.ranges.at(i);
            end=std::max(end,size_t(r.firstVertex)+r.vertexCount);
        }
        if(end>m.skin.size()&&end>1)Fail("Missing bone weights in the terrain scene");
        m.skin.resize(end);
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
        const auto appendOne=[&](WorldPoint x,WorldPoint y,WorldPoint z,Pavement::Bed bed){
            if(result.batches.empty()||result.batches.back().vertices.size()>=3ull*capacity){
                Batch block;block.anchor=x;result.batches.push_back(std::move(block));
            }
            auto& batch=result.batches.back();
            if(cut){
                // Global categorical cuts have one coast code per face.
                // Regional cuts instead carry signed distance at every vertex.
                const auto geo=cut->Material((x+y+z)*(1./3.));
                const auto normal=ReliefNormal(surface,x,y,z);
                bed=Pavement::Paint(surface.body,(x+y+z)*(1./3.),bed);
                const bool hard=bed!=Pavement::Bed::Native;
                for(auto p:{x,y,z}){
                    const auto rel=p-surface.body.center;
                    auto sample=geo.Regional()?ActiveEarthAtlas->At(rel):geo;
                    if(geo.inferredLake){
                        // A boundary vertex can belong to either side. Keep
                        // the face wet, interpolating zero depth at its rim.
                        const auto v=ActiveEarthAtlas->At(rel);
                        sample.waterDepth=v.inferredLake?v.Depth():0.f;
                    }
                    AppendVertex(surface,batch,p,hard?float(bed):EarthClass(geo),normal,hard?-100.f:OceanGeography::EarthCoast(sample,rel));
                }
            }else AppendGround(surface,batch,x,y,z);
            ++result.triangles;
        };
        const auto append=[&](WorldPoint x,WorldPoint y,WorldPoint z){
            if(!cut||!Partition(surface.body,x,y,z,appendOne))
                appendOne(x,y,z,Pavement::Bed::Native);
        };
        surface.Select(eye,result.reach,result.projection,result.fine,[&](WorldPoint a,WorldPoint b,WorldPoint c){
            for(auto p:{a,b,c})result.extent2=std::max(result.extent2,PlanetSurface::Distance2(p-result.surface));
            EmitOutsideSites(surface,matter,0,surface.Warp(a),surface.Warp(b),surface.Warp(c),[&](WorldPoint x,WorldPoint y,WorldPoint z){
                ++result.sourceTriangles;
                if(cut)cut->Visit(x,y,z,append);
                else append(x,y,z);
            });
        });
        if(cut){
            const auto& path=Canada::Spine();
            const auto viewer=result.surface-surface.body.center;
            const double reach2=(result.reach+PlanetSurface::Page)*(result.reach+PlanetSurface::Page);
            for(size_t i=0;i+1<path.size();++i){
                if(!path[i].span||PlanetSurface::Distance2(path[i].p-viewer)>reach2||
                   result.fine.contains(BridgePage(surface,i)))continue;
                if(result.batches.empty()||result.batches.back().vertices.size()+60>3ull*capacity){
                    Batch b;b.anchor=path[i].p+surface.body.center;result.batches.push_back(std::move(b));
                }
                auto& batch=result.batches.back();
                const auto before=batch.vertices.size();
                Span(surface,i,batch);
                result.triangles+=(batch.vertices.size()-before)/3;
            }
        }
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
    // Publish the surveyed crossing through the existing native soil pool.
    // Retain the complete preceding surface until every new range is ready.
    struct WaterCut {
        Batch batch;
        std::vector<Page> pages;
        std::array<uint32_t,RiverReach::Count> shape{};
        bool pending{},valid{};
    } water_,pool_;
    std::vector<Page> visibleWater_,visiblePool_;
    void ReplaceWater(Graphics& graphics,WorldRegistry& world,WaterCut& cut,std::vector<Page>& visible){
        std::vector<uint64_t> removed;
        std::vector<WorldObject> added;
        for(const auto& old:visible)removed.push_back(old.route);
        for(const auto& page:cut.pages)added.push_back(Object(page));
        if(!removed.empty()||!added.empty()){
            const auto ids=world.ApplyBatch({},removed,added,{},{},true);
            for(size_t i=0;i<ids.size();++i)cut.pages[i].route=ids[i];
        }
        for(const auto& old:visible)graphics.ReleaseRuntimeMesh(old.mesh);
        visible.clear();visible.swap(cut.pages);
        cut.pending=false;
    }
    void UpdateSweni(Graphics& graphics,WorldRegistry& world,WorldPoint viewer,bool bootstrap){
        const auto& place=SweniFrame();
        const bool close=place.contains(viewer-surface_.body.center,pool_.valid?3000.:2400.);
        if(pool_.pending&&pool_.batch.vertices.empty()){
            for(const auto& p:pool_.pages)if(!graphics.RuntimeMeshReady(p.mesh))return;
            ReplaceWater(graphics,world,pool_,visiblePool_);
        }
        if(!close&&!pool_.pending){
            if(pool_.valid){ReplaceWater(graphics,world,pool_,visiblePool_);pool_=WaterCut{};}
            return;
        }
        if(!pool_.valid){
            auto& batch=pool_.batch;
            batch.anchor=surface_.body.center+place.at({});
            Sweni::Pool(surface_,[&](WorldPoint p,WorldPoint up,double depth){
                AppendVertex(surface_,batch,p,17.25f,up,float(depth/.28));
            });
            pool_.valid=pool_.pending=true;
        }
        while(!pool_.batch.vertices.empty()){
            if(!UploadPart(graphics,pool_.batch,pool_.pages)){
                if(bootstrap)Fail("Sweni water pool");
                return;
            }
            pool_.pages.back().radius=pool_.batch.radius;
            if(bootstrap)graphics.WaitBootstrapFrame();
        }
        if(bootstrap)ReplaceWater(graphics,world,pool_,visiblePool_);
    }
    void UpdateRiverMesh(Graphics& graphics,WorldRegistry& world,bool bootstrap){
        const auto* region=technical_?technical_->Flowing():nullptr;
        const auto* flow=region?&region->river->flow:nullptr;
        if(!flow||!flow->Works()){
            if(!water_.valid)return;
            for(const auto& part:water_.pages)if(!graphics.RuntimeMeshReady(part.mesh))return;
            for(const auto& part:water_.pages)graphics.ReleaseRuntimeMesh(part.mesh);
            water_.pages.clear();
            ReplaceWater(graphics,world,water_,visibleWater_);water_=WaterCut{};
            return;
        }
        if(water_.pending&&water_.batch.vertices.empty()){
            for(const auto& part:water_.pages)if(!graphics.RuntimeMeshReady(part.mesh))return;
            ReplaceWater(graphics,world,water_,visibleWater_);
        }
        if(!water_.pending){
            // The existing packed hydraulic representation is millimetric.
            // Soil drying alone must never rebuild the water or its BLAS.
            bool changed=!water_.valid;
            for(int i=0;i<RiverReach::Count;++i){
                const auto code=flow->Cells()[i].water<.001?0u:flow->Pack(i)&0x0fffffffu;
                changed|=water_.shape[i]!=code;
                water_.shape[i]=code;
            }
            if(!changed)return;
            water_.valid=water_.pending=true;
            const auto& site=KenogamiSurvey::Works();
            auto& batch=water_.batch;
            batch.anchor=surface_.body.center+site.center;
            const auto up=site.center*(1./Planet::Radius);
            const auto vertex=[&](const RiverSheet::Vertex& v){
                const auto radial=site.At(v.s,v.n);
                const auto point=surface_.body.center+radial*((Planet::Radius+site.datum+v.h)/radial.Length());
                const auto normal=up+site.along*v.ds+site.across*v.dn;
                // 17.25 retains lake ID 17 after rounding in all material paths.
                AppendVertex(surface_,batch,point,17.25f,normal*(1./normal.Length()),float(v.depth/.28));
            };
            RiverSheet::Build(*flow,[&](const auto& a,const auto& b,const auto& c){
                vertex(a);vertex(b);vertex(c);
            });
        }
        while(!water_.batch.vertices.empty()){
            if(!UploadPart(graphics,water_.batch,water_.pages)){
                if(bootstrap)Fail("Initial river mesh upload");
                return;
            }
            water_.pages.back().radius=water_.batch.radius;
            if(bootstrap)graphics.WaitBootstrapFrame();
        }
        if(bootstrap)ReplaceWater(graphics,world,water_,visibleWater_);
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
        preparing_=std::async(std::launch::async,[surface=surface_,matter=localMatter_,jobs=std::move(requests)]()mutable{
            std::vector<Product> products;
            for(auto& job:jobs){
                if(!job.state.index)job.state=Build(surface,job.key,matter).terrain;
                products.push_back(Build(surface,job.key,matter,std::move(job.leaves),std::move(job.state)));
            }
            return products;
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
    struct Opening {
        std::unique_ptr<EarthSoilAdmission> ground;
        uint32_t groups{};
    };
    static bool TimingEnabled(){
        wchar_t mode[2]{};
        return !(GetEnvironmentVariableW(L"OASIS_MT2_SOIL",mode,2)==1&&mode[0]==L'0');
    }
    static Opening PrepareWorks(PlanetSurface surface){
        auto ground=std::make_unique<EarthSoilAdmission>(*ActiveEarthAtlas,surface,TimingEnabled());
        const auto spawn=surface.body.center+KenogamiSurvey::Works().Machine();
        ground->Admit(surface.RadialContact(spawn).value_or(spawn));
        std::set<std::pair<GpuTileKey,LeafId>> groups;
        for(const auto& leaf:ground->SnapshotChanges())
            groups.emplace(GpuTileKey::At(leaf->Mid()-surface.Origin(),PlanetSurface::Page),Group(*leaf));
        if(!ground->Flowing()||groups.empty())Fail("Missing opening river");
        // One additional group per owner for a new contact on the perimeter.
        const auto count=uint32_t(groups.size()+ground->ResidentRegions()+2u);
        return {std::move(ground),count};
    }
    SurfaceSupply(SceneData& scene,const Planet& body,double half,std::vector<BuildingFootprint> matter,Opening opening):surface_{body,half,FirstPlanetReception?ReceptionResidentRadius:PlanetSurface::Stock},localMatter_(matter){
        const auto it=std::find(scene.materialNames.begin(),scene.materialNames.end(),"Island soil");
        if(it==scene.materialNames.end()||scene.runtimeMeshPages.empty())Fail("Missing native surface resources");
        material_=uint32_t(it-scene.materialNames.begin());
        capacity_=scene.runtimeMeshPages.front().triangleCapacity;
        triangleBudget_=capacity_;
        // The opening has matching page reservations in ReserveRuntimeMeshPages.
        poolSlots_=scene.runtimeMeshPages.size();
        detailSlots_=std::max(poolSlots_/4u,size_t(opening.groups));
        if(EarthFreeRoam()){
            RegisterTerrain(scene);
            technical_=opening.ground?std::move(opening.ground):
                std::make_unique<EarthSoilAdmission>(*ActiveEarthAtlas,surface_,TimingEnabled());
            // Prepare immutable working ground during loading. Only resident
            // pages receive its triangles and only ongoing edits request ticks.
            technical_->OpenYard();
            if(UrbanReception()&&!technical_->InstallPool())Fail("Urban pool requires a level soil chart");
            ActivePlanetSoil=&*technical_;
        }
    }
    ~SurfaceSupply(){if(technical_&&ActivePlanetSoil==&*technical_)ActivePlanetSoil=nullptr;}
    // Publish the starting patch and its native horizon before the first
    // stereo frame. In flight the replacement pipeline remains asynchronous.
    void Prime(Graphics& graphics,WorldRegistry& world,WorldPoint viewer,double projection){
        started_=Clock::now();
        PublishReady(graphics,world);
        const bool works=technical_&&KenoMode==KenoPass::Works&&technical_->Flowing();
        const bool workshop=technical_&&EarthSoilAdmission::Locate(viewer-surface_.body.center)==EarthSoilAdmission::YardKey();
        const auto starting=surface_.Request(viewer,workshop?Yard::Span:works?2.*EarthSoilAdmission::Side:0.);
        if(works||workshop){
            demand_.insert(starting.begin(),starting.end());
            UpdateTechnical(viewer,0.,projection,true,{},{});
        }
        for(const auto key:starting){
            if(catalogue_.contains(key)){demand_.insert(key);continue;}
            auto product=Build(surface_,key,localMatter_,(works||workshop)?targets_[key]:Leaves{});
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
        if(works)UpdateRiverMesh(graphics,world,true);
        if(technical_&&KenoMode!=KenoPass::Works)UpdateSweni(graphics,world,viewer,true);
        if(technical_)SelectTerrain(graphics,world,viewer,projection,true);
    }
    void Advance(Graphics& graphics,WorldRegistry& world,WorldPoint viewer,double time,double projection,double displaySeconds,const EarthApproach& view,unsigned station=0,WorldPoint destination={}){
        using namespace std::chrono;
        if(station!=displayed_){
            std::vector<uint64_t> removed;
            std::vector<WorldObject> added;
            if(displayed_)removed.push_back(crossing_[displayed_].route);
            if(station)added.push_back(Object(crossing_[station]));
            const auto ids=world.ApplyBatch({},removed,added,{},{},true);
            if(station)crossing_[station].route=ids.front();
            displayed_=station;
        }
        // The normal editable ground supply has the entire crossing to prepare
        // the destination. Do not issue speculative soil requests over the ocean.
        if(station)viewer=destination;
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
        if(technical_)PublishWater(graphics);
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
        const bool localOnly=station||(technical_&&surface_.HorizonChord(viewer)<=surface_.fineReach);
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
            if(KenogamiHasWorks())UpdateRiverMesh(graphics,world,false);
            if(technical_)UpdateSweni(graphics,world,viewer,false);
            if(!localOnly)SelectTerrain(graphics,world,viewer,projection);
            const auto submitted=batchRecording_?graphics.EndRuntimeMeshBatch():0;
            batchOpen_=batchRecording_=false;
            if(batchMeshes_){
                inFlight_.push_back(submitted);
                ++reportBatches_;reportMeshes_+=batchMeshes_;reportTriangles_+=batchTriangles_;
                reportPeakMeshes_=std::max(reportPeakMeshes_,batchMeshes_);
            }
        }else ++reportWaiting_;
        if(pending_.valid()||!ready_.empty())return;
        std::vector<GpuTileKey> missing;
        for(auto key:demand_)if(!pages_.contains(key))missing.push_back(key);
        if(missing.empty())return;
        started_=Clock::now();
        pending_=std::async(std::launch::async,[surface=surface_,matter=localMatter_,keys=std::move(missing),viewer,targets=targets_]{
            std::vector<Product> result;
            for(const auto key:keys){
                const auto it=targets.find(key);
                result.push_back(Build(surface,key,matter,it==targets.end()?Leaves{}:it->second));
            }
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
