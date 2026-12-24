#pragma once
#include "PlanetSurface.h"
#include "FaunaFlight.h"
#include "HandlingYardMesh.h"
#include "OceanGeography.h"
#include "SweniPool.h"
#include "RiverSheet.h"
#include "EarthMatter.h"
#include "EarthMaterialCut.h"
#include "EarthSoilAdmission.h"
#include "EarthSoilMesh.h"
#include "TunnelShell.h"
#include "RouteWorks.h"
#include "Road94.h"
#include "Departure94.h"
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
    struct Triangle {WorldPoint a,b,c;float paint{};};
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
    std::shared_ptr<const RouteWorks::FixtureIndex> fixtures_=std::make_shared<RouteWorks::FixtureIndex>(surface_);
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
        if(clear||!waterBlocks_.empty())graphics.SetSoilSpray(waterBlocks_);
    }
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
    Canada::Finish displayedFinish_=Canada::Finish::Asphalt;
    void UpdateTechnical(WorldPoint viewer,double time,double projection,bool residencyChanged,const EarthApproach& view,WorldPoint motion){
        if(!technical_)return;
        technical_->Update(viewer,view,motion,projection);
        const double elapsed=soilTime_>0.?std::max(0.,time-soilTime_):0.;
        technical_->Tick(std::min(elapsed,.1),elapsed);
        soilTime_=time;
        auto changes=technical_->SnapshotChanges();
        const auto eye=surface_.body.Surface(viewer);
        const auto finish=Canada::finish.load();
        const bool changedFinish=finish!=displayedFinish_;
        displayedFinish_=finish;
        if(changedFinish)contact_.reset();
        const bool reload=changedFinish||residencyChanged||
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
                // The bed and deck replace native terrain. Evicting one half
                // would expose the original ground through the excavation.
                const auto pinned=[](const auto& item){
                    return !BridgeTrial::Geographic(std::get<0>(item.first.second).layer);
                };
                if(pinned(a)!=pinned(b))return !pinned(a);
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
    size_t reportPeakMeshes_{},reportSoilFrames_{},reportUploadMisses_{};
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
        if(!mesh)++reportUploadMisses_;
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
            char line[512];std::snprintf(line,sizeof(line),
                "surface_cadence frames=%zu late_intervals=%zu interval_peak_ms=%.3f advance_avg_ms=%.3f advance_peak_ms=%.3f producer_wait_frames=%llu "
                "upload_misses=%zu pages=%zu ready_batches=%zu edits=%zu in_flight=%zu demand=%zu pending=%u preparing=%u\r\n",
                reportAdvanceFrames_,reportLateFrames_,reportIntervalPeakMs_,
                reportAdvanceMs_/double(reportAdvanceFrames_),reportAdvancePeakMs_,
                (unsigned long long)reportWaiting_,reportUploadMisses_,pages_.size(),ready_.size(),
                edits_.size(),inFlight_.size(),demand_.size(),unsigned(pending_.valid()),unsigned(preparing_.valid()));
            reportUploadMisses_=0;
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
    static void AppendVertex(const PlanetSurface& surface,Batch& batch,WorldPoint p,float biome,WorldPoint normal,std::optional<float> coast={},
                             const std::array<float,2>* projected=nullptr){
        const auto rel=p-surface.body.center;
        const auto n=EarthFreeRoam()?normal:surface.body.Up(p);
        const auto uv=projected?*projected:EarthFreeRoam()?EarthGroundUV(rel,batch.anchor-surface.body.center,biome):
            std::array<float,2>{float(p.x/2.1),float(p.z/2.1)};
        const auto v=RelativeTo(p,batch.anchor);
        batch.radius=std::max(batch.radius,float((p-batch.anchor).Length()));
        batch.vertices.push_back(Vertex{{v.x,v.y,v.z},{float(n.x),float(n.y),float(n.z)},
            {uv[0],uv[1]},{biome>=67.f?-100.f:coast?*coast:(EarthFreeRoam()?OceanGeography::EarthCoast(ActiveEarthAtlas->At(rel),rel):OceanGeography::Coast(rel)),biome}});
    }
    static void AppendGround(const PlanetSurface& surface,Batch& batch,WorldPoint x,WorldPoint y,WorldPoint z,std::optional<float> formed={}){
        const auto draw=[&](WorldPoint a,WorldPoint b,WorldPoint c,float paint){
            const float biome=paint?paint:EarthFreeRoam()?EarthTerrainClass((a+b+c)*(1./3.)-surface.body.center):1.f;
            const auto n=EarthFreeRoam()?ReliefNormal(surface,a,b,c):WorldPoint{};
            if(Canada::touring){
                const auto e=b-a,f=c-a;
                const WorldPoint v{e.y*f.z-e.z*f.y,e.z*f.x-e.x*f.z,e.x*f.y-e.y*f.x};
                if(v.Length()<1.e-10)return;

                if(biome==80.f){
                    for(auto q:{a,b,c}){
                        const auto s=Canada::At(q-surface.body.center);
                        const std::array<float,2> uv{float(s.station/2.1),float(surface.body.Altitude(q)/2.1)};
                        AppendVertex(surface,batch,q,biome,n,-100.f,&uv);
                    }
                    return;
                }
            }
            for(auto point:{a,b,c})AppendVertex(surface,batch,point,biome,n,paint?std::optional<float>{-100.f}:std::nullopt);
        };
        if(formed)draw(x,y,z,*formed);
        else if(EarthFreeRoam())Yard::Surface(surface.body,x,y,z,draw);
        else draw(x,y,z,0.f);
    }
    // The plate has no second top face. The normal 10 cm soil mesh above
    // the backing carries gravel and is replaced by the usual edit publisher.
    static void DeckBacking(const PlanetSurface& surface,Batch& batch,const Leaf& leaf){
        using namespace BridgeTrial;
        const double x=leaf.key.x*2.-EarthSoilAdmission::Side*.5;
        const double z=leaf.key.y*2.-EarthSoilAdmission::Side*.5;
        if(x< -HalfSpan||x>=HalfSpan)return;
        const auto point=[&](double dx,double dz,double offset){
            const Matter::Tangent2 uv{x+dx+EarthSoilAdmission::Side*.5,z+dz+EarthSoilAdmission::Side*.5};
            const auto at=leaf.Position(uv,0.);
            const auto grade=surface.RadialContact(at).value_or(at);
            return grade+surface.body.Up(grade)*offset;
        };
        const auto face=[&](WorldPoint a,WorldPoint b,WorldPoint c,WorldPoint d){
            const auto u=b-a,v=c-a;
            const auto normal=BridgeTrial::Unit({u.y*v.z-u.z*v.y,u.z*v.x-u.x*v.z,u.x*v.y-u.y*v.x});
            for(auto p:{a,b,c,a,c,d})AppendVertex(surface,batch,p,68.f,normal,-100.f);
        };
        const auto a=point(0,0,-.50),b=point(2,0,-.50),c=point(2,2,-.50),d=point(0,2,-.50);
        face(a,b,c,d);
        if(z==-HalfWidth)face(a,point(0,0,0),point(2,0,0),b);
        if(z+2.==HalfWidth)face(d,c,point(2,2,0),point(0,2,0));
        // One transverse rib per module. The two identical end shoes sit
        // on the solid, sloping faces of the excavation.
        const auto rib=[&](double l,double r,double bottom){
            const auto u=point(l,0,bottom),v=point(r,0,bottom),w=point(r,2,bottom),t=point(l,2,bottom);
            const auto U=point(l,0,-.50),V=point(r,0,-.50),W=point(r,2,-.50),T=point(l,2,-.50);
            face(u,v,w,t);face(u,t,T,U);face(v,V,W,w);
            if(z==-HalfWidth)face(u,U,V,v);
            if(z+2.==HalfWidth)face(t,w,W,T);
        };
        if(x==-HalfSpan)rib(1.,2.,-1.70);
        else if(x+2.==HalfSpan)rib(0.,1.,-1.70);
        else if((int(x+HalfSpan)%Module)==0)rib(0.,.22,-.76);
    }
    static void TunnelLining(const PlanetSurface& surface,Batch& batch,const Leaf& leaf){
        constexpr double half=EarthSoilAdmission::Side*.5;
        if(leaf.key.y*2.!=half)return;
        const double x=leaf.key.x*2.-half;
        if(x< -BridgeTrial::Portal||x>=BridgeTrial::Portal)return;
        const auto level=[&](double station){
            const auto p=leaf.Position({half+station,half},0.);
            return surface.body.Altitude(surface.RadialContact(p).value_or(p));
        };
        const auto a=level(x),b=level(x+2.);
        const auto point=[&](WorldPoint v){
            return leaf.Position({half+v.x,half+v.z},std::lerp(a,b,(v.x-x)*.5)+v.y);
        };
        BridgeTrial::Lining(x,[&](WorldPoint p,WorldPoint q,WorldPoint r,WorldPoint s,float material){
            const auto A=point(p),B=point(q),C=point(r),D=point(s);
            const auto u=B-A,v=C-A;
            const auto normal=BridgeTrial::Unit({u.y*v.z-u.z*v.y,u.z*v.x-u.x*v.z,u.x*v.y-u.y*v.x});
            // Vertical concrete needs a vertical UV axis, unlike the soil.
            const bool portal=std::abs(BridgeTrial::Dot(normal,leaf.east))>.7;
            const bool horizontal=std::abs(BridgeTrial::Dot(normal,leaf.up))>.7;
            const auto vertex=[&](WorldPoint t,WorldPoint local){
                const std::array<float,2> uv{float((portal?local.z:local.x)/2.1),float((horizontal?local.z:local.y)/2.1)};
                AppendVertex(surface,batch,t,material,normal,-100.f,&uv);
            };
            vertex(A,p);vertex(B,q);vertex(C,r);
            vertex(A,p);vertex(C,r);vertex(D,s);
        });
    }
    // Each strip owns its roadside fixtures once. All positions, including
    // the river, are tied to the original atlas datum, not to loose fill.
    static void Roadside(const PlanetSurface& surface,Batch& batch,const Leaf& leaf){
        constexpr double half=EarthSoilAdmission::Side*.5;
        const auto layer=leaf.region.layer;
        const double row=leaf.key.y*2.-half;
        if(row!=-6.&&row!=4.&&row!=8.)return;
        const double s=BridgeTrial::Station(layer,leaf.key.x*2.-half);
        const auto level=[&](double at){
            const auto p=leaf.Position({half+BridgeTrial::LocalX(layer,at),half},0.);
            return surface.body.Altitude(surface.RadialContact(p).value_or(p));
        };
        const double h=level(s),end=level(s+2.);
        const auto vertex=[&](WorldPoint v){
            return leaf.Position({half+BridgeTrial::LocalX(layer,v.x),half+v.z},std::lerp(h,end,(v.x-s)*.5)+v.y);
        };
        const auto face=[&](WorldPoint a,WorldPoint b,WorldPoint c,float mat){
            const auto A=vertex(a),B=vertex(b),C=vertex(c);
            const auto u=B-A,v=C-A;
            const WorldPoint cross{u.y*v.z-u.z*v.y,u.z*v.x-u.x*v.z,u.x*v.y-u.y*v.x};
            if(cross.Length()<1.e-10)return;
            const auto n=BridgeTrial::Unit(cross);
            for(auto p:{A,B,C})AppendVertex(surface,batch,p,mat,n,mat==17.25f?3.5f:-100.f);
        };
        if(row==-6.){
            for(const auto& sign:Road94::Signs)
                if(sign.station>=s&&sign.station<s+2.)Road94::Board(sign,face);
        }else if(row==4.)Road94::Rail(s,face);
        else{
            // A single water interface intersects the graded banks. The
            // material field below it carries depth and a real excavable bed.
            const WorldPoint a{s,-2.95,6.},b{s,-2.95,16.},c{s+2.,-2.95,16.},d{s+2.,-2.95,6.};
            face(a,b,c,17.25f);face(a,c,d,17.25f);
        }
    }
    // Fixtures have a single owner on the unwarped native lattice. They
    // follow page streaming and survive edits to the supporting soil.
    static void RoadFixture(const PlanetSurface& surface,Batch& batch,size_t i,const Canada::Board* board,
                            const std::vector<EarthSoilCut>* roadCuts=nullptr){
        const auto& path=Canada::Spine();
        const auto& k=path[i];
        const auto base=[&](WorldPoint p){
            const auto q=surface.body.center+p;
            return surface.RadialContact(q).value_or(q);
        };
        const auto axis=[&](size_t j){
            return Canada::UnitVector(path[std::min(j+1,path.size()-1)].p-path[j?j-1:0].p);
        };
        const auto face=[&](WorldPoint a,WorldPoint b,WorldPoint c,float material){
            const auto u=b-a,v=c-a;
            const WorldPoint n{u.y*v.z-u.z*v.y,u.z*v.x-u.x*v.z,u.x*v.y-u.y*v.x};
            if(n.Length()<1.e-10)return;
            const auto normal=Canada::UnitVector(n);
            for(auto p:{a,b,c})AppendVertex(surface,batch,p,material,normal,-100.f);
        };
        const auto along=axis(i),up=Canada::UnitVector(k.p),side=Canada::Across(along,up);
        if(board){
            if(board->kind==Canada::Board::Christmas||board->kind==Canada::Board::Advance){
                Departure94::Build(Canada::Village{k.p,along,side},base,face,
                    board->kind==Canada::Board::Christmas,board->kind==Canada::Board::Advance);
                return;
            }
            if(board->kind==Canada::Board::Services){
                Departure94::Build(Canada::network.village,base,face);
                return;
            }
            const auto plate=board->kind==Canada::Board::Guide?Road94::Plate::Destination:
                board->kind==Canada::Board::Freeway?Road94::Plate::Autoroute:Road94::Plate::Route;
            const auto width=Canada::At(k.p).width;
            const auto span=std::max(board->legend.size(),board->second.size());
            const auto origin=base(k.p-side*(width+std::max(2.2,1.25+.118*double(span))));
            const auto point=[&](WorldPoint v){return origin+along*v.x+up*v.y+side*v.z;};
            Road94::Board({0.,0.,plate,board->legend,EarthGeo::Geographic(k.p).lon> -74.39,board->second},
                [&](WorldPoint a,WorldPoint b,WorldPoint c,float mat){face(point(a),point(b),point(c),mat);});
            return;
        }
        RouteWorks::Build(surface,i,face,roadCuts);
    }
    static bool SameBorder(const Leaf& a,const Leaf& b){
        for(int i=0;i<=20;++i)
            for(int j:{i,420+i,i*21,i*21+20})
                if(a.height[j]!=b.height[j])return false;
        return true;
    }
    static Product Build(const PlanetSurface& surface,GpuTileKey key,const std::vector<BuildingFootprint>& matter,
                         const RouteWorks::FixtureIndex& routeIndex,Leaves leaves={},Terrain previous={}){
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
            // A shared border is published in the same batch by both owners,
            // even if it falls on a 4 m group boundary.
            if(Canada::touring&&!independent&&BridgeTrial::Geographic(l.region.layer)){
                for(int y=-1;y<=1;++y)for(int x=-1;x<=1;++x){
                    if(!x&&!y)continue;
                    auto it=leaves.find({l.region,l.key.x+x,l.key.y+y});
                    if(it!=leaves.end()&&GpuTileKey::At(it->second->Mid()-surface.Origin(),PlanetSurface::Page)==key)
                        changedGroups[Group(*it->second)]=false;
                }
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
                const bool same=SameBorder(*old->second,*l);
                bool exposed=false;
                if(Canada::touring&&!same&&BridgeTrial::Geographic(l->region.layer)){
                    const auto& h=old->second->height;
                    const auto diff=[&](int i){return h[i]!=l->height[i];};
                    const auto open=[&](int x,int y){return !leaves.contains({l->region,l->key.x+x,l->key.y+y});};
                    for(int i=0;i<=20&&!exposed;++i)
                        exposed=(diff(i)&&open(0,-1))||(diff(420+i)&&open(0,1))||
                                (diff(21*i)&&open(-1,0))||(diff(21*i+20)&&open(1,0));
                }
                change(*l,exposed,same);
            }
        }
        for(const auto& [id,l]:previous.leaves)if(!leaves.contains(id))change(*l,true,false);
        std::vector<EarthSoilCut> cuts,roadCuts;
        std::map<GpuTileKey,std::vector<size_t>> localCuts;
        std::map<LeafId,std::vector<LeafPtr>> groups;
        std::set<BridgeTrial::Layer> trialCuts;
        for(const auto& [id,l]:leaves){
            if(changedGroups.contains(Group(*l))&&GpuTileKey::At(l->Mid()-surface.Origin(),PlanetSurface::Page)==key)
                groups[Group(*l)].push_back(l);
            if(changedCells.empty())continue;
            if(l->region.layer==BridgeTrial::Layer::Route){
                roadCuts.emplace_back(l);
                continue;
            }
            if(!BridgeTrial::Geographic(l->region.layer)){
                if(trialCuts.insert(l->region.layer).second){
                    for(const auto& k:changedCells)localCuts[k].push_back(cuts.size());
                    cuts.emplace_back(l);
                }
                continue;
            }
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
        const auto emit=[&](WorldPoint x,WorldPoint y,WorldPoint z,std::optional<float> formed){
            if(EarthFreeRoam()&&(!formed||!*formed)){
                const auto q=EarthGeo::Geographic((x+y+z)*(1./3.)-surface.body.center);
                if(Kenogami::Inside(q.lat,q.lon)){
                    const EarthMaterialCut cut{*ActiveEarthAtlas,surface.body.center,{},0.};
                    cut.Regional(x,y,z,[&](WorldPoint a,WorldPoint b,WorldPoint c){
                        AppendGround(surface,batch,a,b,c,formed);
                    },true);
                    return;
                }
            }
            AppendGround(surface,batch,x,y,z,formed);
        };
        const auto triangle=[&](GpuTileKey cell,WorldPoint a,WorldPoint b,WorldPoint c,std::optional<float> formed={}){
            const auto found=localCuts.find(cell);

            // A complete shoreline can intersect thousands of leaves in one
            // native cell. Walk the same depth-first cut on an explicit stack.
            struct Piece {WorldPoint a,b,c;size_t next;};
            std::vector<Piece> work;
            const auto clip=[&](WorldPoint x,WorldPoint y,WorldPoint z){
                if(found==localCuts.end()){emit(x,y,z,formed);return;}
                std::vector<const EarthSoilCut*> nearby;
                if(formed){
                    for(auto i:found->second)if(cuts[i].Intersects(x,y,z))nearby.push_back(&cuts[i]);
                    if(nearby.empty()){emit(x,y,z,formed);return;}
                }
                const size_t count=formed?nearby.size():found->second.size();
                work.push_back({x,y,z,0});
                while(!work.empty()){
                    const auto t=work.back();work.pop_back();
                    if(t.next==count){
                        EarthSoilCut::NativeFace(t.a,t.b,t.c,nearby,[&](WorldPoint u,WorldPoint v,WorldPoint w){
                            emit(u,v,w,formed);
                        });
                        continue;
                    }
                    const auto start=work.size();
                    const auto& cut=formed?*nearby[t.next]:cuts[found->second[t.next]];
                    cut.Outside(t.a,t.b,t.c,[&](WorldPoint u,WorldPoint v,WorldPoint w){
                        work.push_back({u,v,w,t.next+1});
                    });
                    std::reverse(work.begin()+start,work.end());
                }
            };
            if(formed)clip(a,b,c);
            else EmitOutsideSites(surface,matter,0,surface.Warp(a),surface.Warp(b),surface.Warp(c),clip);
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
        const auto& fixtures=routeIndex.At(key);
        const auto renderCell=[&](GpuTileKey cell,Cell& data){
            batch.vertices.clear();batch.radius=0;
            for(const auto& t:data.source){
                if(Canada::touring)triangle(cell,t.a,t.b,t.c,t.paint);
                else triangle(cell,t.a,t.b,t.c);
            }
            const auto [begin,end]=fixtures.equal_range(cell);
            for(auto it=begin;it!=end;++it)RoadFixture(surface,batch,it->second.first,it->second.second,&roadCuts);
            data.geometry=std::move(batch.vertices);data.radius=batch.radius;
        };
        if(initial){
            auto index=std::make_shared<std::map<GpuTileKey,size_t>>();
            std::map<GpuTileKey,std::shared_ptr<Cell>> cells;
            surface.Generate(key,[&](WorldPoint a,WorldPoint b,WorldPoint c){
                const auto cell=GpuTileKey::At((a+b+c)*(1./3.)-surface.Origin(),PlanetSurface::Step);
                auto& data=cells[cell];
                if(!data)data=std::make_shared<Cell>();
                if(!Canada::touring){data->source.push_back({a,b,c});return;}
                // Form the virgin ground once, before any wheel cuts. Keep
                // those exact faces as the input to every later local edit.
                EmitOutsideSites(surface,matter,0,surface.Warp(a),surface.Warp(b),surface.Warp(c),
                    [&](WorldPoint x,WorldPoint y,WorldPoint z){
                        Yard::Highway(surface.body.center,x,y,z,[&](WorldPoint u,WorldPoint v,WorldPoint w,float paint){
                            data->source.push_back({u,v,w,paint});
                        });
                    });
            });
            // The anchor can fall into a cell with no triangle centroid.
            // Give it an owner even then, including after a detail rebuild.
            for(const auto& fixture:fixtures){
                auto& data=cells[fixture.first];
                if(!data)data=std::make_shared<Cell>();
            }
            size_t count=0,block=0;
            for(auto& [cell,data]:cells){
                const auto cost=std::max<size_t>(1,data->source.size());
                if(count&&count+cost>4096u){++block;count=0;}
                if(!count)modified[block]=std::make_shared<Block>();
                count+=cost;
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
        for(const auto& [group,independent]:changedGroups){
            batch.vertices.clear();batch.radius=0;
            batch.section.detail=group;batch.independent=independent;
            const auto& members=groups[group];
            for(const auto& leaf:members){
                if(leaf->region.layer==BridgeTrial::Layer::Deck)DeckBacking(surface,batch,*leaf);
                if(leaf->region.layer==BridgeTrial::Layer::Tunnel)TunnelLining(surface,batch,*leaf);
                if(BridgeTrial::Road(leaf->region.layer))Roadside(surface,batch,*leaf);
                EarthSoilCut::Neighbours tiles{};
                for(int y=-1;y<=1;++y)for(int x=-1;x<=1;++x){
                    if(!x&&!y)continue;
                    const auto it=state.leaves.find({leaf->region,leaf->key.x+x,leaf->key.y+y});
                    if(it!=state.leaves.end())tiles[4+3*y+x]=it->second.get();
                }
                using Sample=EarthSoilCut::Sample;
                const bool deck=Canada::touring&&leaf->region.layer==BridgeTrial::Layer::Route;
                const auto mid=Canada::touring?Canada::At(leaf->Mid()-surface.body.center):Canada::Site{};
                const bool roadInterior=Canada::touring&&!deck&&!mid.Structure()&&mid.Carriageway()&&
                    mid.end< -1.42&&mid.Distance()+1.42<Canada::halfWidth&&!(mid.flags&Canada::Ramp)&&!Canada::Approach(mid);
                EarthSoilCut(leaf).SmoothDetail(tiles,[&](const Sample& a,const Sample& b,const Sample& c,unsigned cell){
                    const auto cover=leaf->cover[cell];
                    const auto relative=(a.point+b.point+c.point)*(1./3.)-surface.body.center;
                    const auto site=roadInterior?mid:Canada::At(relative);
                    if(deck&&!site.Layered())return;
                    std::optional<float> roadCoast;
                    float biome;
                    if(deck||(Canada::touring&&!site.Structure()&&site.Carriageway())){
                        // An edited road already carries the exposed material.
                        // Never query the buried atlas only to discard its tint.
                        roadCoast=-100.f;
                        biome=cover==9u?67.f:cover==10u?25.f:cover==6u?19.f:cover==5u?20.f:cover==8u?22.f:
                              cover==3u&&deck?68.f:cover==4u?26.f:21.f;
                    }else{
                        auto sample=leaf->mixedBank?ActiveEarthAtlas->At(relative):
                            EarthSample{leaf->biome,0.f,1.f,leaf->facies};
                        if(!leaf->mixedBank)sample.land=leaf->land;
                        const bool loose=cover!=9u&&(relative-Yard::Centre()).Length()<80.;
                        const bool trial=!BridgeTrial::Geographic(leaf->region.layer);
                        biome=trial?(cover==4u?26.f:cover==6u?70.f:cover==3u?68.f:
                            cover==5u?20.f:cover==7u?71.f:EarthDetailClass(sample,cover)):loose?EarthDetailClass(sample,cover):leaf->riverBed&&cover==6u?19.f:
                            leaf->riverBed&&cover==8u?22.f:
                            leaf->riverBed&&cover==5u?20.f:EarthSurfaceClass(relative,EarthDetailClass(sample,cover),site);
                        if(Canada::Formed(site)){
                            if(cover==6u)biome=19.f;
                            else if(cover==7u)biome=21.f;
                            else if(cover==3u&&Canada::Terrain(site).rock)biome=80.f;
                        }
                    }
                    if(BridgeTrial::Road(leaf->region.layer)){
                        const double z=std::abs(leaf->key.y*2.+(cell/20+.5)*.1-EarthSoilAdmission::Side*.5);
                        if(cover==9u)biome=z>.10&&z<.20?73.f:z>3.4&&z<3.55?74.f:67.f;
                        if(cover==3u){
                            // Faces of the cut expose the mineral substrate.
                            const auto stone=[&](const Sample& v){
                                const auto p=leaf->Local(v.point);
                                const std::array<float,2> uv{float(BridgeTrial::Station(leaf->region.layer,p.x-32.)/2.1),
                                    float(surface.body.Altitude(v.point)/2.1)};
                                AppendVertex(surface,batch,v.point,80.f,v.normal,-100.f,&uv);
                            };
                            stone(a);stone(b);stone(c);return;
                        }
                    }
                    AppendVertex(surface,batch,a.point,biome,a.normal,roadCoast);
                    AppendVertex(surface,batch,b.point,biome,b.normal,roadCoast);
                    AppendVertex(surface,batch,c.point,biome,c.normal,roadCoast);
                    if(!leaf->print)return;
                    const auto& mark=(*leaf->print)[cell];
                    if(!mark.code)return;
                    // Never repurpose the signed coastline on a mixed or wet triangle.
                    auto* v=batch.vertices.data()+batch.vertices.size()-3;
                    if(std::max({v[0].uv1.x,v[1].uv1.x,v[2].uv1.x})>=-.16f)return;
                    const double x=leaf->key.x*2.+(cell%20+.5)*.1;
                    const double y=leaf->key.y*2.+(cell/20+.5)*.1;
                    const auto imprint=[&](Vertex& out,WorldPoint p){
                        const auto q=leaf->Local(p);
                        const auto uv=mark.Encode(q.x-x,q.y-y);
                        out.uv1={float(uv.x),biome+float(uv.y)};
                    };
                    imprint(v[0],a.point);imprint(v[1],b.point);imprint(v[2],c.point);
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
            crossing_.resize(FaunaFlight::count+1);
            for(unsigned j=1;j<=FaunaFlight::count;++j){
                const auto eye=FaunaFlight::Sample(surface_,j);
                PlanetCut request{};
                request.surface=surface_.body.Surface(eye);
                request.reach=680.;request.projection=3072.;
                const auto cut=BuildCut(surface_,eye,std::move(request),1000000u,localMatter_);
                if(cut.batches.size()!=1||cut.batches[0].vertices.empty())Fail("Missing Sweni-Lamar surface");
                crossing_[j]=registerBatch(cut.batches[0]);
            }
            for(auto key:surface_.Request(surface_.body.center+FaunaFlight::Hill(),450.))keys.insert(key);
        }
        // Prime the occupied pages with both layers in one publication.
        // The uncut catalogue would otherwise hide the quad until the first edit.
        const auto site=surface_.body.center+BridgeTrial::Frame(surface_.body).Point(0.,0.);
        auto trialPages=surface_.Request(site,86.);
        if(BridgeTrial::enabled)for(auto layer:BridgeTrial::RoadCharts){
            const auto p=surface_.body.center+BridgeTrial::Frame(surface_.body,layer).Point(0.,0.);
            const auto section=surface_.Request(p,38.);
            trialPages.insert(trialPages.end(),section.begin(),section.end());
        }
        for(auto key:keys){
            if(BridgeTrial::enabled&&std::find(trialPages.begin(),trialPages.end(),key)!=trialPages.end())continue;
            auto product=Build(surface_,key,localMatter_,*fixtures_);
            for(const auto& b:product.batches)
                if(!b.vertices.empty())catalogue_[key].push_back(registerBatch(b));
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
        const auto appendOne=[&](WorldPoint x,WorldPoint y,WorldPoint z,float paint){
            if(result.batches.empty()||result.batches.back().vertices.size()>=3ull*capacity){
                Batch block;block.anchor=x;result.batches.push_back(std::move(block));
            }
            auto& batch=result.batches.back();
            if(cut){
                // Global categorical cuts have one coast code per face.
                // Regional cuts instead carry signed distance at every vertex.
                const auto centre=(x+y+z)*(1./3.);
                const auto geo=cut->Material(centre);
                const float biome=paint?paint:EarthSurfaceClass(centre-surface.body.center,EarthClass(geo));
                const auto normal=ReliefNormal(surface,x,y,z);
                for(auto p:{x,y,z}){
                    const auto rel=p-surface.body.center;
                    const auto sample=geo.Regional()?ActiveEarthAtlas->At(rel):geo;
                    AppendVertex(surface,batch,p,biome,normal,biome>=67.f?-100.f:OceanGeography::EarthCoast(sample,rel));
                }
            }else AppendGround(surface,batch,x,y,z);
            ++result.triangles;
        };
        const auto append=[&](WorldPoint x,WorldPoint y,WorldPoint z){
            if(cut)Yard::Surface(surface.body,x,y,z,appendOne);
            else appendOne(x,y,z,0.f);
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
    // Publish the surveyed crossing through the existing native soil pool.
    // Retain the complete preceding surface until every new range is ready.
    struct WaterCut {
        Batch batch;
        std::vector<Page> pages;
        std::array<uint32_t,RiverReach::Count> shape{};
        bool pending{},valid{};
        std::vector<Page> visible;
    } riverWater_,sweniWater_;
    void ReplaceWater(Graphics& graphics,WorldRegistry& world,WaterCut& water){
        std::vector<uint64_t> removed;
        std::vector<WorldObject> added;
        for(const auto& old:water.visible)removed.push_back(old.route);
        for(const auto& page:water.pages)added.push_back(Object(page));
        if(!removed.empty()||!added.empty()){
            const auto ids=world.ApplyBatch({},removed,added,{},{},true);
            for(size_t i=0;i<ids.size();++i)water.pages[i].route=ids[i];
        }
        for(const auto& old:water.visible)graphics.ReleaseRuntimeMesh(old.mesh);
        water.visible.clear();water.visible.swap(water.pages);
        water.pending=false;
    }
    void UpdateSweni(Graphics& graphics,WorldRegistry& world,WorldPoint viewer,bool bootstrap){
        const auto& place=SweniFrame();
        const bool close=place.contains(viewer-surface_.body.center,sweniWater_.valid?3000.:2400.);
        if(sweniWater_.pending&&sweniWater_.batch.vertices.empty()){
            for(const auto& p:sweniWater_.pages)if(!graphics.RuntimeMeshReady(p.mesh))return;
            ReplaceWater(graphics,world,sweniWater_);
        }
        if(!close&&!sweniWater_.pending){
            if(sweniWater_.valid){ReplaceWater(graphics,world,sweniWater_);sweniWater_=WaterCut{};}
            return;
        }
        if(!sweniWater_.valid){
            auto& batch=sweniWater_.batch;
            batch.anchor=surface_.body.center+place.at({});
            Sweni::Pool(surface_,[&](WorldPoint p,WorldPoint up,double depth){
                AppendVertex(surface_,batch,p,17.25f,up,float(depth/.28));
            });
            sweniWater_.valid=sweniWater_.pending=true;
        }
        while(!sweniWater_.batch.vertices.empty()){
            if(!UploadPart(graphics,sweniWater_.batch,sweniWater_.pages)){
                if(bootstrap)Fail("Sweni water pool");
                return;
            }
            sweniWater_.pages.back().radius=sweniWater_.batch.radius;
            if(bootstrap)graphics.WaitBootstrapFrame();
        }
        if(bootstrap)ReplaceWater(graphics,world,sweniWater_);
    }
    void UpdateRiverMesh(Graphics& graphics,WorldRegistry& world,bool bootstrap){
        const auto* region=technical_?technical_->Flowing():nullptr;
        const auto* flow=region?&region->river->flow:nullptr;
        if(!flow||!flow->Works()){
            if(!riverWater_.valid)return;
            for(const auto& part:riverWater_.pages)if(!graphics.RuntimeMeshReady(part.mesh))return;
            for(const auto& part:riverWater_.pages)graphics.ReleaseRuntimeMesh(part.mesh);
            riverWater_.pages.clear();
            ReplaceWater(graphics,world,riverWater_);riverWater_=WaterCut{};
            return;
        }
        if(riverWater_.pending&&riverWater_.batch.vertices.empty()){
            for(const auto& part:riverWater_.pages)if(!graphics.RuntimeMeshReady(part.mesh))return;
            ReplaceWater(graphics,world,riverWater_);
        }
        if(!riverWater_.pending){
            // The existing packed hydraulic representation is millimetric.
            // Soil drying alone must never rebuild the water or its BLAS.
            bool changed=!riverWater_.valid;
            for(int i=0;i<RiverReach::Count;++i){
                const auto code=flow->Cells()[i].water<.001?0u:flow->Pack(i)&0x0fffffffu;
                changed|=riverWater_.shape[i]!=code;
                riverWater_.shape[i]=code;
            }
            if(!changed)return;
            riverWater_.valid=riverWater_.pending=true;
            const auto& site=KenogamiSurvey::Works();
            auto& batch=riverWater_.batch;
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
        while(!riverWater_.batch.vertices.empty()){
            if(!UploadPart(graphics,riverWater_.batch,riverWater_.pages)){
                if(bootstrap)Fail("Initial river mesh upload");
                return;
            }
            riverWater_.pages.back().radius=riverWater_.batch.radius;
            if(bootstrap)graphics.WaitBootstrapFrame();
        }
        if(bootstrap)ReplaceWater(graphics,world,riverWater_);
    }
    void PublishReady(Graphics& graphics,WorldRegistry& world){
        std::vector<WorldObject> added;
        std::vector<Page*> reveal;
        for(auto& [key,parts]:pages_){
            // Published parts already passed their producer fence. A new
            // upload enters with route == 0 until the whole page is ready.
            if(std::all_of(parts.begin(),parts.end(),[](const Page& p){return p.route!=0;}))continue;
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
        preparing_=std::async(std::launch::async,[surface=surface_,matter=localMatter_,fixtures=fixtures_,jobs=std::move(requests)]()mutable{
            std::vector<Product> products;
            for(auto& job:jobs){
                if(!job.state.index)job.state=Build(surface,job.key,matter,*fixtures).terrain;
                products.push_back(Build(surface,job.key,matter,*fixtures,std::move(job.leaves),std::move(job.state)));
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
    static Opening PrepareYard(PlanetSurface surface){
        auto ground=std::make_unique<EarthSoilAdmission>(*ActiveEarthAtlas,surface,TimingEnabled());
        if(!Canada::touring)ground->InstallYard();
        const auto spawn=surface.body.center+(Canada::touring?Canada::Spawn():BridgeTrial::enabled?
            BridgeTrial::Frame(surface.body,BridgeTrial::Layer::WestCut).Point(
                BridgeTrial::LocalX(BridgeTrial::Layer::WestCut,BridgeTrial::DriverS),BridgeTrial::DriverZ):Yard::Point(0.,-43.));
        ground->Admit(surface.RadialContact(spawn).value_or(spawn));
        std::set<std::pair<GpuTileKey,LeafId>> groups;
        for(const auto& leaf:ground->SnapshotChanges())
            groups.emplace(GpuTileKey::At(leaf->Mid()-surface.Origin(),PlanetSurface::Page),Group(*leaf));
        // One additional group per owner for a new contact on the perimeter.
        const auto count=uint32_t(groups.size()+ground->ResidentRegions()+(BridgeTrial::enabled?12u:2u));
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
            ActivePlanetSoil=&*technical_;
        }
    }
    ~SurfaceSupply(){if(technical_&&ActivePlanetSoil==&*technical_)ActivePlanetSoil=nullptr;}
    // Publish the starting patch and its native horizon before the first
    // stereo frame. In flight the replacement pipeline remains asynchronous.
    void Prime(Graphics& graphics,WorldRegistry& world,WorldPoint viewer,double projection){
        started_=Clock::now();
        PublishReady(graphics,world);
        const bool openingDetail=technical_&&(Canada::touring||BridgeTrial::enabled||technical_->Flowing()||(viewer-surface_.body.center-Yard::Centre()).Length()<100.);
        const auto starting=surface_.Request(viewer,openingDetail?
            (BridgeTrial::enabled?BridgeTrial::Length+8.:2.*EarthSoilAdmission::Side):0.);
        if(openingDetail){
            demand_.insert(starting.begin(),starting.end());
            UpdateTechnical(viewer,0.,projection,true,{},{});
        }
        for(const auto key:starting){
            if(catalogue_.contains(key)){demand_.insert(key);continue;}
            auto product=Build(surface_,key,localMatter_,*fixtures_,openingDetail?targets_[key]:Leaves{});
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
        if(technical_&&technical_->Flowing())UpdateRiverMesh(graphics,world,true);
        if(technical_&&Sweni::visit)UpdateSweni(graphics,world,viewer,true);
        if(technical_)SelectTerrain(graphics,world,viewer,projection,true);
    }
    void Advance(Graphics& graphics,WorldRegistry& world,WorldPoint viewer,double time,double projection,double displaySeconds,const EarthApproach& view,unsigned station=0){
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
        // the hill. Do not issue speculative soil requests over the ocean.
        if(station)viewer=FaunaFlight::Sample(surface_,FaunaFlight::count+1);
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
        std::vector<uint64_t> departingRoutes;
        std::vector<uint32_t> departingMeshes;
        for(auto it=pages_.begin();it!=pages_.end();){
            const auto key=it->first;
            if(catalogue_.contains(key)||demand_.contains(key)||(overlap&&active_.fine.contains(key))||preparingKeys_.contains(key)||
               std::any_of(edits_.begin(),edits_.end(),[&](const Edit& e){return e.batch.key==key;})||
               std::any_of(it->second.begin(),it->second.end(),[&](const Page& part){return !graphics.RuntimeMeshReady(part.mesh);})){
                ++it;continue;
            }
            terrain_.erase(key);
            for(const auto& part:it->second){
                if(part.route)departingRoutes.push_back(part.route);
                departingMeshes.push_back(part.mesh);
            }
            it=pages_.erase(it);
        }
        if(!departingRoutes.empty())world.EraseBatch(departingRoutes);
        for(auto mesh:departingMeshes)graphics.ReleaseRuntimeMesh(mesh);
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
            if(technical_){
                UpdateRiverMesh(graphics,world,false);
                if(Sweni::visit)UpdateSweni(graphics,world,viewer,false);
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
        if(pending_.valid()||!ready_.empty())return;
        // Snapshot only the leaves needed by this job. The rest of the
        // resident wheel history stays with the foreground owner.
        std::vector<std::pair<GpuTileKey,Leaves>> missing;
        for(const auto& key:demand_)if(!pages_.contains(key)){
            auto& request=missing.emplace_back();
            request.first=key;
            if(auto it=targets_.find(key);it!=targets_.end())request.second=it->second;
        }
        if(missing.empty())return;
        started_=Clock::now();
        pending_=std::async(std::launch::async,[surface=surface_,matter=localMatter_,fixtures=fixtures_,jobs=std::move(missing),viewer]()mutable{
            std::vector<Product> result;
            result.reserve(jobs.size());
            for(auto& [key,leaves]:jobs)
                result.push_back(Build(surface,key,matter,*fixtures,std::move(leaves)));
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
