#pragma once
#include "PlanetSurface.h"
#include "OceanGeography.h"
#include "EarthMatter.h"
#include "EarthSoilAdmission.h"
#include "EarthSoilMesh.h"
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
    std::optional<EarthSoilAdmission> technical_;
    std::map<GpuTileKey,Terrain> terrain_;
    std::map<GpuTileKey,Leaves> targets_;
    std::future<std::vector<Product>> preparing_;
    std::vector<Edit> edits_;
    std::set<GpuTileKey> preparingKeys_;
    double soilTime_{};
    std::vector<SoilSprayBlock> blowerBlocks_;
    void PublishBlower(Graphics& graphics){
        const bool clearPrevious=!blowerBlocks_.empty();
        blowerBlocks_.clear();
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
                blowerBlocks_.push_back({{pos.high.x,pos.high.y,pos.high.z,float(r)},
                    {float(v.x),float(v.y),float(v.z),float(age)},
                    {pos.low.x,pos.low.y,pos.low.z,0.f},
                    {seed*2654435761u+i*0x5312au,count,code,std::bit_cast<uint32_t>(grain)}});
            }
        });
        if(clearPrevious||!blowerBlocks_.empty())graphics.SetSoilSpray(blowerBlocks_);
    }
    size_t visibleLeaves_{},detailSlots_{};
    struct DetailGroup {
        Leaves leaves;
        uint64_t lastChange{};
        bool stock{};
        double distance{};
    };
    std::map<std::pair<GpuTileKey,LeafId>,DetailGroup> detail_;
    uint64_t revision_{};
    std::optional<WorldPoint> pressureCenter_;
    void UpdateTechnical(WorldPoint viewer,double time,bool residencyChanged){
        if(!technical_)return;
        technical_->Update(viewer);
        technical_->Tick(soilTime_>0.?std::clamp(time-soilTime_,0.,.1):0.);
        soilTime_=time;
        auto changes=technical_->SnapshotChanges();
        const auto eye=surface_.body.Surface(viewer);
        const bool reload=residencyChanged||
            (pressureCenter_&&(eye-*pressureCenter_).Length()>=EarthSoilAdmission::ChartStep);
        if(changes.empty()&&!reload)return;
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
            // Keep both the original stock and the municipal work site visible.
            if(leaf->region==EarthSoilAdmission::YardKey()){
                const auto x=double(leaf->key.x/2)*4.+2.-Yard::Mid;
                const auto z=double(leaf->key.y/2)*4.+2.-Yard::Mid;
                g.stock=std::abs(x)<48.&&std::abs(z+30.)<=12.;
            }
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
                if(inYard&&(a.second.lastChange==revision_)!=(b.second.lastChange==revision_))
                    return a.second.lastChange!=revision_;
                if(inYard&&a.second.stock!=b.second.stock)return !a.second.stock;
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
        for(const auto& [group,g]:detail_)for(const auto& [id,leaf]:g.leaves){
            ++visibleLeaves_;
            for(auto key:surface_.Request(leaf->Mid(),4.))
                if(demand_.contains(key))targets_[key][id]=leaf;
        }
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
                "planet_soil cpu_avg_ms=%.3f cpu_peak_ms=%.3f regions=%zu visible_leaves=%zu preparing_pages=%zu "
                "mt2=%u changed_region_frames=%zu sampled_region_frames=%zu leaf_versions=%zu passive_cells=%zu snow_transfers=%zu\r\n",
                reportSoilMs_/double(reportSoilFrames_),reportSoilPeakMs_,
                technical_->ResidentRegions(),visibleLeaves_,preparingKeys_.size(),
                unsigned(technical_->TraceTiming()),traces.changedFrames,traces.sampledFrames,
                traces.publishedLeaves,traces.passiveCells,traces.snowTransfers);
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
        const auto vertex=[&](WorldPoint p,float biome,WorldPoint reliefNormal){
            const auto n=EarthFreeRoam()?reliefNormal:surface.body.Up(p);
            batch.radius=std::max(batch.radius,float((p-batch.anchor).Length()));
            const auto v=RelativeTo(p,batch.anchor);
            batch.vertices.push_back(Vertex{{v.x,v.y,v.z},{float(n.x),float(n.y),float(n.z)},
                {float((p.x-(EarthFreeRoam()?surface.body.center.x:0.))/2.1),float((p.z-(EarthFreeRoam()?surface.body.center.z:0.))/2.1)},{OceanGeography::Coast(p-surface.body.center),biome}});
        };
        const bool nearYard=EarthFreeRoam()&&
            (batch.anchor-surface.body.center-Yard::Centre()).Length()<PlanetSurface::Page+200.;
        const auto emit=[&](WorldPoint a,WorldPoint b,WorldPoint c){
            const auto paint=[&](WorldPoint x,WorldPoint y,WorldPoint z,bool paved){
                const float biome=paved?23.f:EarthFreeRoam()?EarthTerrainClass((x+y+z)*(1./3.)-surface.body.center):1.f;
                const auto n=EarthFreeRoam()?ReliefNormal(surface,x,y,z):WorldPoint{};
                vertex(x,biome,n);vertex(y,biome,n);vertex(z,biome,n);
            };
            const auto draw=[&](WorldPoint x,WorldPoint y,WorldPoint z,bool paved){
                if(!EarthFreeRoam()||paved){paint(x,y,z,paved);return;}
                Yard::Highway(surface.body.center,x,y,z,[&](WorldPoint u,WorldPoint v,WorldPoint w,float colour){
                    if(!colour){paint(u,v,w,false);return;}
                    const auto n=ReliefNormal(surface,u,v,w);
                    for(auto p:{u,v,w}){vertex(p,colour,n);batch.vertices.back().uv1.x=-100.f;}
                });
            };
            if(nearYard)Yard::Paint(surface.body.center,a,b,c,draw);
            else draw(a,b,c,false);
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
            if(block==0&&nearYard&&GpuTileKey::At(surface.body.center+Yard::Centre()-surface.Origin(),PlanetSurface::Page)==key){
                batch.vertices.clear();batch.radius=0;
                Yard::Signs(surface,[&](WorldPoint a,WorldPoint b,WorldPoint c,WorldPoint normal,float paint){
                    vertex(a,paint,normal);vertex(b,paint,normal);vertex(c,paint,normal);
                });
                part.radius=std::max(part.radius,batch.radius);
                part.vertices.insert(part.vertices.end(),batch.vertices.begin(),batch.vertices.end());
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
                    constexpr float classes[]{21,18,2,19,21,20,19,21,22,23};
                    const auto code=leaf->cover[cell];
                    const auto cover=Leaf::BedKind(code);
                    const float film=Leaf::FilmM(code);
                    const bool mud=Matter::IslandMud(leaf->substrate)&&(cover==0||cover==4||cover==3);
                    // Give the shared hydro shader the bed colour instead of
                    // ocean black. Barren biomes bypass wet roughness, so use
                    // their ordinary pigment equivalents below the surface.
                    const float biome=film>0.f?(cover==5?13.f:cover==8?25.f:classes[cover]):
                        mud?26.f:classes[cover];
                    vertex(a.point,biome,a.normal);vertex(b.point,biome,b.normal);vertex(c.point,biome,c.normal);
                    if(cover==9u||(cover==3u&&leaf->substrate==Matter::FieldMaterial::Bedrock)){
                        auto* v=batch.vertices.data()+batch.vertices.size()-3;
                        for(unsigned i=0;i<3;++i)v[i].uv1.x=-100.f;
                    }
                    if(film>0.f){
                        // Invert the linear part of OceanDepth. The same MG2
                        // triangle carries both the bed tint and reflection.
                        auto* wet=batch.vertices.data()+batch.vertices.size()-3;
                        const float coast=std::min(.54f,film)*(22.f/.54f);
                        for(unsigned i=0;i<3;++i)wet[i].uv1.x=coast;
                        return;
                    }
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
                });
            }
            auto& part=result.batches.emplace_back();
            part.key=key;part.anchor=batch.anchor;part.radius=batch.radius;
            part.independent=independent;part.section=batch.section;
            part.vertices.swap(batch.vertices);
        }

        return result;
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
        if(std::any_of(ready_.begin(),ready_.end(),[&](const Batch& b){return b.key==key;}))return false;
        return std::all_of(parts.begin(),parts.end(),[&](const Page& p){return graphics.RuntimeMeshReady(p.mesh);});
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
    void PublishReady(Graphics& graphics,WorldRegistry& world,bool localOnly=false){
        std::vector<WorldObject> added;
        std::vector<Page*> reveal;
        for(auto& [key,parts]:pages_){
            // A visible coarse shell owns every cell except its exact holes.
            // Hold newly uploaded fine pages until the matching shell swap.
            if((active_.reach>0.||(!localOnly&&horizon_.valid())||staging_)&&!active_.fine.contains(key))continue;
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
        if(edits_.empty())return;
        const auto ready=[&](const Edit& e){
            return e.batch.vertices.empty()&&std::all_of(e.parts.begin(),e.parts.end(),
                [&](const Page& p){return graphics.RuntimeMeshReady(p.mesh);});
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
                obsolete.push_back(p.mesh);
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
        for(const auto& [key,state]:terrain_){
            if(!demand_.contains(key)||!pages_.contains(key))continue;
            const auto it=targets_.find(key);
            const auto& leaves=it==targets_.end()?empty:it->second;
            if(state.leaves==leaves||!CompleteFine(graphics,key,pages_.at(key)))continue;
            requests.push_back({key,leaves,state});preparingKeys_.insert(key);
        }
        if(requests.empty())return;
        preparing_=std::async(std::launch::async,[surface=surface_,matter=localMatter_,jobs=std::move(requests)]()mutable{
            std::vector<Product> products;
            for(auto& job:jobs)products.push_back(Build(surface,job.key,matter,std::move(job.leaves),std::move(job.state)));
            return products;
        });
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
        // Use at most a quarter of the shared pool for live detail. Leave
        // room for a complete successor, native stock and both horizon shells.
        detailSlots_=scene.runtimeMeshPages.size()/4u;
        if(EarthFreeRoam()){
            wchar_t mode[2]{};
            const bool legacy=GetEnvironmentVariableW(L"OASIS_MT2_SOIL",mode,2)==1&&mode[0]==L'0';
            technical_.emplace(*ActiveEarthAtlas,surface_,!legacy);
            technical_->OpenYard();
            ActivePlanetSoil=&*technical_;
        }
    }
    ~SurfaceSupply(){if(technical_&&ActivePlanetSoil==&*technical_)ActivePlanetSoil=nullptr;}
    // Bootstrap only the page containing the initial eye's surface point,
    // using the very same resident page and retirement path as later movement.
    // The rest of the requested stock is supplied by Advance as usual.
    void Prime(Graphics& graphics,WorldRegistry& world,WorldPoint viewer){
        started_=Clock::now();
        for(const auto key:surface_.Request(viewer,0.)){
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
        }
    }
    void Advance(Graphics& graphics,WorldRegistry& world,WorldPoint viewer,double time,double projection,double displaySeconds){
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
        UpdateTechnical(viewer,time,residencyChanged);
        if(technical_)PublishBlower(graphics);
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
        // A departing fine page still closes a hole in the published shell.
        // Retire it only after the replacement reaches the registry.
        const bool overlap=(surface_.body.Surface(viewer)-active_.surface).Length()<=
            active_.reach+surface_.HorizonChord(viewer);
        for(auto it=pages_.begin();it!=pages_.end();){
            const auto key=it->first;
            if(demand_.contains(key)||(overlap&&active_.fine.contains(key))||preparingKeys_.contains(key)||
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
        // On landing, don't wait for an orbital shell before showing local pages.
        const bool localOnly=technical_.has_value()&&surface_.HorizonChord(viewer)<=surface_.fineReach;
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
        PublishReady(graphics,world,localOnly);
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
                // mid-upload. A partial page must never close a shell hole.
                if(!demand_.contains(batch.key)&&!pages_.contains(batch.key)){
                    terrain_.erase(batch.key);ready_.pop_back();continue;
                }
                if(!UploadPart(graphics,batch,pages_[batch.key]))break;
                if(batch.vertices.empty())ready_.pop_back();
            }
            if(!localOnly)Extend(graphics,world,viewer,projection);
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
