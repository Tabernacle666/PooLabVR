#pragma once
#include "EarthMatter.h"
#include "HandlingYard.h"
#include "BridgeTrial.h"
#include "SweniSupport.h"
#include <bitset>
#include "RiverChart.h"
#include "RiverBasin.h"
#include "EarthApproach.h"
#include "../core/EarthArrival.h"
#include "../core/Mg2Error.h"
#include "TraceCadence.h"
#include <bit>
#include "SoilMobility.h"
#include "VehicleBigRedSoil.h"
#include "../core/PlanetSurface.h"
#include <compare>
#include <deque>
#include <map>

namespace OASIS {
// Stable, local metric physical pages. The cube addresses select ownership;
// they are not physical metres. A separate orthonormal tangent chart is used
// for the CAPACITES 10 cm cells. Nothing is allocated for a virgin continent.
class EarthSoilAdmission {
public:
    static constexpr double ChartStep=32.;
    static constexpr double Cell=.1;
    static constexpr double Side=64.;
    static constexpr int64_t Cells=int64_t(Side/Cell);
    struct Key {
        int face{};
        int64_t u{},v{};
        BridgeTrial::Layer layer{};
        auto operator<=>(const Key&)const=default;
    };
private:
    const EarthAtlas& atlas_;
    PlanetSurface surface_;
    static double Coord(WorldPoint p,int i){return i==0?p.x:i==1?p.y:p.z;}
    static void Set(WorldPoint& p,int i,double x){if(i==0)p.x=x;else if(i==1)p.y=x;else p.z=x;}
    static WorldPoint Cross(WorldPoint a,WorldPoint b){return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};}
    static WorldPoint Unit(WorldPoint p){return p*(1./p.Length());}
    static double Dot(WorldPoint a,WorldPoint b){return EarthGeo::Dot(a,b);}
    static WorldPoint Direction(Key k){
        WorldPoint p{};const int a=k.face/2;
        Set(p,a,k.face%2?-Planet::Radius:Planet::Radius);
        Set(p,(a+1)%3,(double(k.u)+.5)*ChartStep-Planet::Radius);
        Set(p,(a+2)%3,(double(k.v)+.5)*ChartStep-Planet::Radius);
        return Unit(p);
    }
public:
    static Key Locate(WorldPoint relative){
        const int a=std::abs(relative.x)>=std::abs(relative.y)&&std::abs(relative.x)>=std::abs(relative.z)?0:
            std::abs(relative.y)>=std::abs(relative.z)?1:2;
        const double n=Coord(relative,a),s=Planet::Radius/std::abs(n);
        const auto index=[](double x){return std::clamp<int64_t>(int64_t(std::floor((x+Planet::Radius)/ChartStep)),0,
            int64_t(std::ceil(2.*Planet::Radius/ChartStep))-1);};
        return {2*a+int(n<0.),index(Coord(relative,(a+1)%3)*s),index(Coord(relative,(a+2)%3)*s)};
    }
    struct GroundTriangle {
        Matter::Tangent2 a,b,c;
        WorldPoint normal;
        double plane{};
        bool Contains(Matter::Tangent2 p)const{
            const auto cross=[](Matter::Tangent2 u,Matter::Tangent2 v,Matter::Tangent2 w){
                return (v.x-u.x)*(w.y-u.y)-(v.y-u.y)*(w.x-u.x);
            };
            if(std::abs(cross(a,b,c))<1.e-8)return false;
            const double x=cross(a,b,p),y=cross(b,c,p),z=cross(c,a,p);
            return (x>=-1.e-7&&y>=-1.e-7&&z>=-1.e-7)||(x<=1.e-7&&y<=1.e-7&&z<=1.e-7);
        }
    };
    struct TraceStats {
        size_t changedFrames{},sampledFrames{},publishedLeaves{},passiveCells{},snowTransfers{};
    };
    struct Leaf {
        Key region;
        Matter::SoilCellKey key;
        WorldPoint center,up,east,north;
        std::array<float,441> height{};
        std::array<uint8_t,400> cover{};
        Matter::FieldMaterial substrate{};
        uint8_t biome{};
        EarthFacies facies{};
        EarthCover land{};
        bool mixedBank{},riverBed{};
        FourTraxPrint::Image print;
        Matter::Tangent2 Local(WorldPoint p)const{
            const auto q=p-center;const double scale=Planet::Radius/Dot(q,up);
            return {Dot(q,east)*scale+Side*.5,Dot(q,north)*scale+Side*.5};
        }
        WorldPoint Radial(Matter::Tangent2 p)const{
            return Unit(up*Planet::Radius+east*(p.x-Side*.5)+north*(p.y-Side*.5));
        }
        WorldPoint Position(Matter::Tangent2 p,double altitude)const{
            return center+Radial(p)*(Planet::Radius+altitude);
        }
        WorldPoint Mid()const{return center+Radial({key.x*2.+1.,key.y*2.+1.})*Planet::Radius;}
    };
    class Region {
        const EarthAtlas& atlas_;
        PlanetSurface surface_;
        std::shared_ptr<const Sweni::Support> support_;
        std::shared_ptr<std::vector<GroundTriangle>> ground_=std::make_shared<std::vector<GroundTriangle>>();
        static constexpr size_t RecipeSide=size_t(Side/2.);
        std::bitset<RecipeSide*RecipeSide> bankCells_;
        std::array<Matter::FieldMaterial,RecipeSide*RecipeSide> recipes_{};
        using CellKey=Matter::SoilCellKey;
        static constexpr int N=20;
        static_assert(RecipeSide*N==Cells);
        // Only mixed recipes need per-cell material. Resolve these before
        // publication so contact queries never allocate or touch the atlas.
        using Bank=std::array<Matter::FieldMaterial,N*N>;
        std::vector<std::unique_ptr<Bank>> banks_;
        void ResolveBank(size_t index,int x,int y){
            if(banks_.empty())banks_.resize(recipes_.size());
            auto& bank=banks_[index];
            bank=std::make_unique<Bank>();
            // A signed distance larger than the half-diagonal proves all
            // cell centres in this block are on the same side of the bank.
            for(int j=0;j<N;j+=5)for(int i=0;i<N;i+=5){
                const auto sample=[&](int u,int v){
                    return atlas_.At(Radial({(x+i+u+.5)*Cell,(y+j+v+.5)*Cell}));
                };
                const auto mid=sample(2,2);
                for(int v=0;v<5;++v)for(int u=0;u<5;++u){
                    const auto geo=std::abs(mid.bank)>.30?mid:sample(u,v);
                    (*bank)[(j+v)*N+i+u]=EarthMatter::Recipe(geo);
                }
            }
        }
        bool timed_{},roadTrace_{},changing_{},held_{},beforeRiverTiming_{};
        uint64_t seenRevision_{};
        TraceCadence cadence_;
        bool passiveStep_{};
        double settleElapsed_{};
        // Ownership is immutable. Remember the result of the geographic
        // query only in the 2 m squares visited by physical operations.
        using Ownership=std::array<int8_t,N*N>;
        std::array<std::unique_ptr<Ownership>,RecipeSide*RecipeSide> ownership_{};
        bool OwnsCell(CellKey c){
            const auto query=[&]{return Owns({(double(c.x)+.5)*Cell,(double(c.y)+.5)*Cell});};
            if(!timed_&&!roadTrace_&&!patch.HasNeighbour())return query();
            if(c.x<0||c.y<0||c.x>=Cells||c.y>=Cells)return false;
            auto& map=ownership_[size_t(c.y/N)*RecipeSide+size_t(c.x/N)];
            if(!map)map=std::make_unique<Ownership>();
            auto& owner=(*map)[size_t(c.y%N)*N+size_t(c.x%N)];
            if(!owner)owner=query()?1:-1;
            return owner>0;
        }
        // Cache only the fixed lane boundary under each tyre. Test the live
        // edits separately on every step, including the interpolation halo.
        struct LaneBounds {CellKey lo{},hi{-1,-1};};
        bool IntactAsphalt(LaneBounds& last,CellKey lo,CellKey hi){
            if(river||RoadRecipe()!=Matter::FieldMaterial::Asphalt||
               lo.x<0||lo.y<0||hi.x>=Cells||hi.y>=Cells)return false;
            const auto& edits=patch.Edits();
            if(!edits.empty()){
                auto it=edits.lower_bound(lo);
                while(it!=edits.end()&&it->first.x<=hi.x){
                    const auto k=it->first;
                    if(k.y>=lo.y&&k.y<=hi.y)return false;
                    it=edits.lower_bound({k.x+(k.y>hi.y),lo.y});
                }
            }
            if(lo.x>=last.lo.x&&hi.x<=last.hi.x&&lo.y>=last.lo.y&&hi.y<=last.hi.y)return true;
            for(auto y=lo.y;y<=hi.y;++y)for(auto x=lo.x;x<=hi.x;++x){
                if(y>=last.lo.y&&y<=last.hi.y&&x>=last.lo.x&&x<=last.hi.x){
                    x=last.hi.x;
                    continue;
                }
                const CellKey c{x,y};
                if(!OwnsCell(c))return false;
                const auto r=Radial({(x+.5)*Cell,(y+.5)*Cell});
                const auto site=Canada::At(r);
                if(!site.Carriageway()||site.Structure()!=(key.layer==BridgeTrial::Layer::Route))return false;
                if(!site.Structure()&&(!Canada::Formed(site)||
                    EarthMatter::RecipeAt(r,atlas_,site)!=Matter::FieldMaterial::Asphalt))return false;
            }
            last={lo,hi};
            return true;
        }
        // A column controls its material and four grid vertices. A vertex
        // on an edge belongs to both leaves, a corner to all four.
        struct Dirty {
            std::array<uint32_t,N+1> heights{};
            std::array<uint32_t,N> covers{};
            void Mark(int x,int y){
                const auto bits=(1u<<std::max(0,x))|(1u<<std::min(N,x+1));
                if(y>=0)heights[y]|=bits;
                if(y<N)heights[y+1]|=bits;
                if(x>=0&&x<N&&y>=0&&y<N)covers[y]|=1u<<x;
            }
        };
        using LeafList=std::vector<std::shared_ptr<const Leaf>>;
        bool Printing()const{
            return drive.tirePrint.Moving()||(gtDrive&&gtDrive->tirePrint.Moving())||(trike&&trike->tirePrint.Moving());
        }
        void FinishPrints(){
            drive.tirePrint.Finish();
            if(gtDrive)gtDrive->tirePrint.Finish();
            if(trike)trike->tirePrint.Finish();
        }
        void Print(Leaf& next,const Leaf* old,const std::array<uint32_t,N>* covers=nullptr){
            if(next.substrate==Matter::FieldMaterial::PlanetMarsh)return;
            drive.tirePrint.Apply(next,old,covers);
            if(gtDrive)gtDrive->tirePrint.Apply(next,static_cast<const Leaf*>(nullptr));
            if(trike)trike->tirePrint.Apply(next,static_cast<const Leaf*>(nullptr));
        }
        void SnapshotTrace(LeafList* changes){
            std::map<CellKey,Dirty> dirty;
            for(auto cell:patch.TakeSurfaceChanges()){
                for(auto y=std::max<int64_t>(0,cell.y-1)/N;y<Cells/N&&y<=(cell.y+1)/N;++y)
                    for(auto x=std::max<int64_t>(0,cell.x-1)/N;x<Cells/N&&x<=(cell.x+1)/N;++x)
                        dirty[{x,y}].Mark(int(cell.x-x*N),int(cell.y-y*N));
            }
            for(const auto& [k,d]:dirty){
                const auto it=leaves_.find(k);
                const auto* old=it==leaves_.end()?nullptr:it->second.get();
                Leaf next;
                if(old)next=*old;
                bool changed=false;
                for(int y=0;y<=N;++y)for(auto mask=d.heights[y];mask;mask&=mask-1){
                    const int x=std::countr_zero(mask);
                    const CellKey v{k.x*N+x,k.y*N+y};
                    const auto i=y*(N+1)+x;
                    if(!old){
                        // Stock in a remblai is part of the initial level, not a wheel edit.
                        const double delta=roadTrace_&&patch.FieldAt(v)!=Matter::FieldMaterial::Water?
                            soil.GridRelief(v):VisibleRelief(v);
                        changed|=std::abs(delta)>=.001;
                    }else{
                        const float value=PublishedHeight(v);
                        changed|=std::abs(value-old->height[i])>=.001f;
                        next.height[i]=value;
                    }
                }
                for(int y=0;y<N;++y)for(auto mask=d.covers[y];mask;mask&=mask-1){
                    const int x=std::countr_zero(mask);
                    const CellKey cell{k.x*N+x,k.y*N+y};
                    const uint8_t kind=uint8_t(patch.SurfaceKind(cell));
                    changed|=kind!=(old?old->cover[y*N+x]:patch.InitialKind(cell));
                    next.cover[y*N+x]=kind;
                }
                if(!changed)continue;
                if(!old)FillLeaf(k,next);
                Print(next,old,&d.covers);
                auto leaf=std::make_shared<const Leaf>(std::move(next));
                leaves_[k]=leaf;
                if(changes)changes->push_back(std::move(leaf));
            }
        }
        std::map<Matter::SoilCellKey,std::shared_ptr<const Leaf>> leaves_;

        static double Background(const void* context,Matter::Tangent2 p){
            return static_cast<const Region*>(context)->Ground(p);
        }
    public:
        std::unique_ptr<RiverChart> river;
        std::set<CellKey> riverLeaves;
        const Key key;
        const WorldPoint up,east,north,anchor;
        Matter::SoilPatch patch{Cell,Cells,.01,Cells};
        Matter::SoilSurface soil{patch,20};
        Matter::SoilMobility mobility{patch,Matter::ReceptionMud};
        // Each chassis owns its suspension, wheel contacts and tread IDs.
        // The patch and its mobile parcels remain common to both drivers.
        std::unique_ptr<VehicleLab::AtcSoilDrive> trike,gtDrive;
        VehicleLab::AtcSoilDrive& GTDrive(){
            if(!gtDrive){
                gtDrive=std::make_unique<VehicleLab::AtcSoilDrive>(patch,Matter::ReceptionMud,0.,0.,0.);
                gtDrive->BindMobility(mobility);
                if(roadTrace_)gtDrive->intactAsphalt=[this,bounds=std::array<LaneBounds,4>{}]
                    (unsigned wheel,CellKey lo,CellKey hi)mutable{
                    return IntactAsphalt(bounds[wheel],lo,hi);
                };
                gtDrive->SetGroundQuery(this,[](const void* r,double x,double z,double){
                    return static_cast<const Region*>(r)->Ground({x,z});
                },true);
                mobility.SetBackground(this,&Background);
            }
            return *gtDrive;
        }
        VehicleLab::AtcSoilDrive& TrikeDrive(){
            if(!trike){
                trike=std::make_unique<VehicleLab::AtcSoilDrive>(patch,Matter::ReceptionMud,0.,0.,0.);
                trike->BindMobility(mobility);
                trike->SetGroundQuery(this,[](const void* r,double x,double z,double){
                    return static_cast<const Region*>(r)->Ground({x,z});
                },true);
                mobility.SetBackground(this,&Background);
            }
            return *trike;
        }
        VehicleLab::AtcSoilDrive drive{patch,Matter::ReceptionMud,0.,0.,0.};
        Region(Key k,const EarthAtlas& atlas,PlanetSurface surface,bool enableTiming=true,
               std::shared_ptr<const Sweni::Support> support={})
            :atlas_(atlas),surface_(surface),key(k),
             up(BridgeTrial::Geographic(k.layer)?Direction(k):BridgeTrial::Frame(surface.body,k.layer).up),
             east(BridgeTrial::Geographic(k.layer)?Unit(Cross(std::abs(up.y)<.9?WorldPoint{0,1,0}:WorldPoint{0,0,1},up)):
                  BridgeTrial::Frame(surface.body,k.layer).east),
             north(Cross(east,up)),anchor(surface.body.center+up*Planet::Radius){
            if(support&&SweniFrame().contains(anchor-surface.body.center))support_=std::move(support);
            patch.LimitTransportToHalo(0);
            patch.SetMatterDomain([this](Matter::SoilCellKey cell)noexcept{
                return OwnsCell(cell);
            });
            // The gravel belongs to this location, even while another reach
            // is simulated. Only boundary recipes need 10 cm classification.
            const auto* works=KenoMode==KenoPass::Works?&KenogamiSurvey::Works():nullptr;
            if(works&&(anchor-surface.body.center-works->center).Length()>100.)works=nullptr;
            const auto margin=[&](WorldPoint r){
                const auto v=r-works->center;
                return RiverChart::Lot({Dot(v,works->along),Dot(v,works->across)});
            };
            bool standingWater=false;
            for(size_t z=0;z<RecipeSide;++z)for(size_t x=0;x<RecipeSide;++x){
                const auto p=Radial({(double(x)+.5)*2.,(double(z)+.5)*2.});
                const auto index=z*RecipeSide+x;
                if(k.layer==BridgeTrial::Layer::Route){
                    recipes_[index]=RoadRecipe();
                    continue;
                }
                const auto sample=atlas_.At(p);
                if(!BridgeTrial::Geographic(k.layer)){
                    using M=Matter::FieldMaterial;
                    const double dx=std::abs((x+.5)*2.-Side*.5),dz=std::abs((z+.5)*2.-Side*.5);
                    if(BridgeTrial::Road(k.layer)){
                        const auto q=BridgeTrial::Profile(BridgeTrial::Station(k.layer,(x+.5)*2.-Side*.5),(z+.5)*2.-Side*.5);
                        recipes_[index]=q.paved?M::Asphalt:q.rock?M::Outcrop:M::Dry;
                        continue;
                    }
                    if(k.layer==BridgeTrial::Layer::Hill){
                        recipes_[index]=BridgeTrial::Sand({(x+.5)*2.-Side*.5,(z+.5)*2.-Side*.5})?M::PlanetSand:M::PlanetMud;
                        continue;
                    }
                    recipes_[index]=k.layer==BridgeTrial::Layer::Deck||k.layer==BridgeTrial::Layer::Tunnel?M::Gravel:
                        dx<6.&&dz<22.?M::PlanetMud:dz<BridgeTrial::HalfWidth?M::Outcrop:M::Dry;
                    continue;
                }
                standingWater|=sample.Lake()||MarineSurvey::seabed(sample)||(sample.Regional()&&std::abs(sample.bank)<1.5f);
                recipes_[index]=EarthMatter::RecipeAt(p,sample);
                const double d=works?margin(p):INFINITY;
                if(d< -1.42){recipes_[index]=Matter::FieldMaterial::Gravel;continue;}
                if(SweniFrame().contains(p)&&SweniFrame().local(p).norm()<75.){
                    // Flag mixed tiles. Resolve 10 cm samples only on demand.
                    // A speculative sightline never touches a whole bank.
                    const auto local=SweniFrame().local(p);
                    if(std::abs(Sweni::bank(local)+1.6)<4.||std::abs(local.x+7.)<1.6||std::abs(local.x-12.)<1.6)
                        bankCells_.set(index);
                }else if(sample.Regional()&&std::abs(sample.bank)<=1.5)ResolveBank(index,int(x)*N,int(z)*N);
                if(d<=1.42){
                    if(banks_.empty())banks_.resize(recipes_.size());
                    auto& bank=banks_[index];
                    if(!bank){bank=std::make_unique<Bank>();bank->fill(recipes_[index]);}
                    for(int y=0;y<N;++y)for(int i=0;i<N;++i)
                        if(margin(Radial({x*2.+(i+.5)*Cell,z*2.+(y+.5)*Cell}))<=0.)
                            (*bank)[y*N+i]=Matter::FieldMaterial::Gravel;
                    if(d<=0.)recipes_[index]=Matter::FieldMaterial::Gravel;
                }
            }
            std::function<Matter::FieldMaterial(CellKey)> detail;
            if(!banks_.empty()||bankCells_.any())detail=[this](CellKey k)noexcept{
                const auto i=size_t(k.y/N)*RecipeSide+size_t(k.x/N);
                if(bankCells_[i])return EarthMatter::RecipeAt(Radial({(k.x+.5)*Cell,(k.y+.5)*Cell}),atlas_);
                return !banks_.empty()&&banks_[i]?(*banks_[i])[size_t(k.y%N)*N+size_t(k.x%N)]:recipes_[i];
            };
            if(k.layer==BridgeTrial::Layer::Hill)detail=[](CellKey cell)noexcept{
                using M=Matter::FieldMaterial;
                return BridgeTrial::Sand({(cell.x+.5)*Cell-Side*.5,(cell.y+.5)*Cell-Side*.5})?M::PlanetSand:M::PlanetMud;
            };
            if(BridgeTrial::Road(k.layer))detail=[layer=k.layer](CellKey cell)noexcept{
                using M=Matter::FieldMaterial;
                const double s=BridgeTrial::Station(layer,(cell.x+.5)*Cell-Side*.5);
                const double z=(cell.y+.5)*Cell-Side*.5;
                if(std::abs(z)<3.7&&(s<56.||s>=112.))return M::Asphalt;
                if(z< -4.8&&BridgeTrial::Profile(s,z).rock)return M::Outcrop;
                if(std::abs(z)<5.&&layer!=BridgeTrial::Layer::Fill)return M::Gravel;
                return M::Dry;
            };
            roadTrace_=Canada::touring&&(k.layer==BridgeTrial::Layer::Route||
                (k.layer==BridgeTrial::Layer::Planet&&Canada::At(anchor-surface.body.center).Distance()<105.));
            if(roadTrace_&&k.layer==BridgeTrial::Layer::Planet){
                auto prior=std::move(detail);
                detail=[this,prior=std::move(prior)](CellKey c){
                    const auto r=Radial({(c.x+.5)*Cell,(c.y+.5)*Cell});
                    const auto site=Canada::At(r);
                    if(Canada::Formed(site))return EarthMatter::RecipeAt(r,atlas_,site);
                    if(prior)return prior(c);
                    return recipes_[size_t(c.y/N)*RecipeSide+size_t(c.x/N)];
                };
                patch.BindGravelStock([this](Matter::Tangent2 p){
                    const auto s=Canada::At(Radial(p));
                    return Canada::Formed(s)?Canada::Terrain(s).gravel:0.;
                });
            }
            if(roadTrace_)patch.BindRoad([this](CellKey c){return RoadCell(c);});
            patch.ConfigureProceduralField([this](int64_t x,int64_t z)noexcept{
                if(roadTrace_&&(key.layer==BridgeTrial::Layer::Route||RoadCell({x*N+N/2,z*N+N/2})))
                    return RoadRecipe();
                return recipes_[size_t(z)*RecipeSide+size_t(x)];
            },true,std::move(detail));
            // River samples win where a reach is live. The rest of the chart
            // uses the actual deformed bottom, including material from tools.
            if(BridgeTrial::Road(k.layer))patch.BindStandingWater([this](CellKey cell){
                const double z=(cell.y+.5)*Cell-Side*.5;
                if(z<=5.4)return 0.;
                const auto q=BridgeTrial::Profile(BridgeTrial::Station(key.layer,(cell.x+.5)*Cell-Side*.5),z);
                return q.water>0.?std::max(0.,q.water+q.fill-patch.SurfaceRelief(cell)):0.;
            });
            if(standingWater)patch.BindStandingWater([this](CellKey cell){
                const Matter::Tangent2 point{(cell.x+.5)*Cell,(cell.y+.5)*Cell};
                const auto rel=Radial(point);
                const auto geo=atlas_.At(rel);
                if(!geo.Lake()&&!MarineSurvey::seabed(geo))return -1.;
                const auto road=Canada::At(rel);
                if(road.Paved()&&!road.bridge)return 0.;
                return std::max(0.,geo.WaterLevel()-Ground(point)-patch.SurfaceDelta(cell));
            });
            if(SweniFrame().contains(anchor-surface.body.center)){
                patch.SetMarshDepth([this](CellKey k){
                    const auto p=SweniFrame().local(Radial({(k.x+.5)*Cell,(k.y+.5)*Cell}));
                    return p.norm()<80.?Sweni::mud(p):.60;
                });
            }
            const auto kind=recipes_.front();
            timed_=!roadTrace_&&enableTiming&&(kind==Matter::FieldMaterial::PlanetSnow||kind==Matter::FieldMaterial::PlanetSand)
                &&std::all_of(recipes_.begin(),recipes_.end(),[kind](auto r){return r==kind;});
            // One chart can straddle both muds and the firm shoreline.
            // Wet and dry columns may share the same physical chart.
            using Material=Matter::FieldMaterial;
            const bool island=enableTiming&&!timed_&&!roadTrace_&&
                std::any_of(recipes_.begin(),recipes_.end(),Matter::IslandMud)&&
                std::all_of(recipes_.begin(),recipes_.end(),[](auto r){
                    return Matter::IslandMud(r)||r==Material::Water;
                });
            if(island){
                const bool marsh=std::find(recipes_.begin(),recipes_.end(),Material::PlanetMarsh)!=recipes_.end();
                patch.SetPlanetTrace(marsh?Material::PlanetMarsh:Material::PlanetMud);
                timed_=true;
            }else if(timed_)patch.SetPlanetTrace(kind);
            if(!support_)surface_.LocalTriangles(anchor,Side,[&](WorldPoint a,WorldPoint b,WorldPoint c){
                const auto x=Local(a),y=Local(b),z=Local(c);
                if(std::max({x.x,y.x,z.x})< -4.||std::min({x.x,y.x,z.x})>Side+4.||
                   std::max({x.y,y.y,z.y})< -4.||std::min({x.y,y.y,z.y})>Side+4.)return;
                const auto n=Cross(b-a,c-a);
                if(n.Length()<1.e-8)return;
                ground_->push_back({x,y,z,n,Dot(n,a-surface_.body.center)});
            });
            soil.SetBackground(this,&Background);
            drive.BindMobility(mobility);
            drive.SetGroundQuery(this,[](const void* r,double x,double z,double){
                return static_cast<const Region*>(r)->Ground({x,z});
            },true);
            mobility.SetBackground(this,&Background);
        }
        Region(const Region&)=delete;
        Region& operator=(const Region&)=delete;
        // Gnomonic tangent chart, locally metric independently of face or
        // latitude. The chart origin is its lower corner, not sea level.
        WorldPoint Radial(Matter::Tangent2 p)const{
            return Unit(up*Planet::Radius+east*(p.x-Side*.5)+north*(p.y-Side*.5))*Planet::Radius;
        }
        Matter::Tangent2 Local(WorldPoint world)const{
            const auto p=world-surface_.body.center;
            const double scale=Planet::Radius/Dot(p,up);
            return {Dot(p,east)*scale+Side*.5,Dot(p,north)*scale+Side*.5};
        }
        bool Owns(Matter::Tangent2 p)const{
            if(p.x<0.||p.x>=Side||p.y<0.||p.y>=Side)return false;
            const auto r=Radial(p);
            if(key.layer==BridgeTrial::Layer::Route){
                auto owner=Locate(r);owner.layer=key.layer;
                return owner==key&&Canada::At(r).Layered();
            }
            if(BridgeTrial::Road(key.layer))
                return BridgeTrial::RoadAt(BridgeTrial::Frame(surface_.body).Local(r))==key.layer;
            if(key.layer!=BridgeTrial::Layer::Planet)
                return BridgeTrial::Contains(key.layer,{p.x-Side*.5,p.y-Side*.5});
            if(BridgeTrial::enabled){
                const BridgeTrial::Frame chart(surface_.body);
                if(r.y>0.&&BridgeTrial::RoadAt(chart.Local(r))!=BridgeTrial::Layer::Planet)return false;
                if(chart.Nearby(r)&&!BridgeTrial::Contains(key.layer,chart.Local(r)))return false;
                const BridgeTrial::Frame mountain(surface_.body,BridgeTrial::Layer::Hill);
                if(mountain.Nearby(r)){
                    const auto p2=mountain.Local(r);
                    if(BridgeTrial::Inside(BridgeTrial::Layer::Tunnel,p2)||BridgeTrial::Inside(BridgeTrial::Layer::Hill,p2))return false;
                }
            }
            return Locate(r)==key&&EarthMatter::Technical(r,atlas_);
        }
        double Ground(Matter::Tangent2 p)const{
            if(river&&river->flow.Works()&&river->Margin(river->Coordinates(p))<=-6.)
                return river->Ground(p,0.);
            if(Canada::touring&&BridgeTrial::Geographic(key.layer)){
                const auto site=Canada::At(Radial(p));
                if(Canada::Formed(site)){
                    if(key.layer==BridgeTrial::Layer::Route)return site.height;
                    const auto f=Canada::Terrain(site);
                    return f.surface-f.gravel;
                }
            }
            const double h=NativeGround(p);
            if(BridgeTrial::Road(key.layer))
                return h+BridgeTrial::Profile(BridgeTrial::Station(key.layer,p.x-Side*.5),p.y-Side*.5).ground;
            if(key.layer==BridgeTrial::Layer::Cut)
                return h-BridgeTrial::Drop({p.x-Side*.5,p.y-Side*.5});
            if(key.layer==BridgeTrial::Layer::Hill)
                return h+BridgeTrial::Rise({p.x-Side*.5,p.y-Side*.5});
            return river?river->Ground(p,h):h;
        }
        double NativeGround(Matter::Tangent2 p)const{
            if(support_)return surface_.body.Altitude(support_->ground(surface_,SweniFrame().local(Radial(p))));
            const auto d=Radial(p)*(1./Planet::Radius);
            for(const auto& tri:*ground_)if(tri.Contains(p)){
                const double denom=Dot(tri.normal,d);
                if(std::abs(denom)<1.e-12)continue;
                const double radius=tri.plane/denom;
                if(std::isfinite(radius)&&radius>0.)return radius-Planet::Radius;
            }
            const auto q=surface_.body.center+Radial(p);
            const auto h=surface_.RadialContact(q);
            return h?surface_.body.Altitude(*h):surface_.body.Altitude(surface_.Warp(q));
        }
        WorldPoint Position(Matter::Tangent2 p,double altitude)const{
            return surface_.body.center+Unit(Radial(p))*(Planet::Radius+altitude);
        }
        // Queue the old footprint too when another reach takes over the
        // same page. Native terrain and any moved earth are then restored.
        void QueueBanks(){
            for(int y=0;y<Cells/N;++y)for(int x=0;x<Cells/N;++x){
                if(river->Margin(river->Coordinates({2.*x+1.,2.*y+1.}))>1.42)continue;
                // Cull only when all four corners are beyond one ownership
                // plane. The final triangles are clipped by EarthSoilCut.
                const int axis=key.face/2;
                const double u=key.u*ChartStep-Planet::Radius,v=key.v*ChartStep-Planet::Radius;
                unsigned outside=15;
                for(int j:{0,2})for(int i:{0,2}){
                    const auto p=Radial({2.*x+i,2.*y+j});
                    const auto k=Planet::Radius/std::abs(Coord(p,axis));
                    const double a=Coord(p,(axis+1)%3)*k-u,b=Coord(p,(axis+2)%3)*k-v;
                    outside&=(a<0.)|((a>ChartStep)<<1)|((b<0.)<<2)|((b>ChartStep)<<3);
                }
                if(!outside)riverLeaves.insert({x,y});
            }
        }
        void ReleaseRiver(){
            QueueBanks();
            patch.BindRiver({});
            patch.BindNeighbour({});
            river.reset();
            timed_=beforeRiverTiming_;
        }
        void BindRiver(const RiverSite& site){
            const auto location=Local(surface_.body.center+site.center);
            const double a=Dot(site.along,east),b=Dot(site.along,north),len=std::hypot(a,b);
            river=std::make_unique<RiverChart>(location,Matter::Tangent2{a/len,b/len},site);
            patch.BindRiver([this](CellKey k,bool moisture){
                return river->Sample({(k.x+.5)*Cell,(k.y+.5)*Cell},moisture);
            });
            beforeRiverTiming_=timed_;timed_=false;
            QueueBanks();
        }
        void ConnectBanks(const std::vector<std::shared_ptr<Region>>& owners){
            if(owners.size()<2)return;
            std::vector<std::weak_ptr<Region>> peers;
            for(const auto& other:owners)if(other.get()!=this)peers.push_back(other);
            patch.BindNeighbour([this,peers=std::move(peers)](CellKey k)->Matter::SoilPatch::Address{
                const auto world=Position({(k.x+.5)*Cell,(k.y+.5)*Cell},0.);
                const auto owner=Locate(world-surface_.body.center);
                for(auto& ref:peers)if(auto other=ref.lock();other&&other->key==owner){
                    const auto uv=other->Local(world);
                    const auto dest=other->patch.Key(uv);
                    if(other->patch.InMatterDomain(dest))return {&other->patch,dest};
                    // The two 10 cm grids have different phases. Rounding to
                    // the nearest centre may have crossed back over the cut.
                    Matter::SoilPatch::Address found{};
                    double best=INFINITY;
                    for(int y=-1;y<=1;++y)for(int x=-1;x<=1;++x){
                        const CellKey alt{dest.x+x,dest.y+y};
                        if(!other->patch.InMatterDomain(alt))continue;
                        const double d=std::hypot((alt.x+.5)*Cell-uv.x,(alt.y+.5)*Cell-uv.y);
                        if(d<best){best=d;found={&other->patch,alt};}
                    }
                    return found;
                }
                return {};
            });
        }
        void StockBank(){
            if(river->flow.Works()){
                // A rounded windrow on the upstream side. Dry sand at 1:1.67.
                const auto base=patch.Key(river->Local({-12.,-18.}));
                Matter::SoilHistory sand{};sand.sandFraction=1.;
                for(int j=-102;j<=102;++j)for(int i=-102;i<=102;++i){
                    const CellKey k{base.x+i,base.y+j};
                    if(!patch.InMatterDomain(k))continue;
                    const auto p=river->Coordinates({(k.x+.5)*Cell,(k.y+.5)*Cell});
                    const double d=std::hypot(p.s+12.,std::max(0.,std::abs(p.n+18.)-4.));
                    if(d<5.)patch.SeedStock(k,{.6*(5.-d),sand});
                }
                return;
            }
            // Loose actual columns. Leave a blade's width of approach, and
            // keep the inner toe above the water line even on wider reaches.
            const double offset=std::max(2.62,river->flow.radius+.96);
            const auto base=patch.Key(river->Local({0.,-offset}));
            Matter::SoilHistory earth{};earth.dryEarthFraction=1.;
            for(int j=-26;j<=26;++j)for(int i=-26;i<=26;++i){
                const CellKey k{base.x+i,base.y+j};
                const auto p=river->Coordinates({(k.x+.5)*Cell,(k.y+.5)*Cell});
                const double d=std::hypot(std::max(0.,std::abs(p.s)-1.52),p.n+offset);
                if(d<.96)patch.Deposit(k,{.52*(1.-d/.96),earth});
            }
        }
        void Tick(double dt){
            // Only marsh levelling uses the publication clock. Contact,
            // ejection and parcel flight still use their real physical step.
            if(dt<=0.)return;
            const bool wasSettling=passiveStep_;
            passiveStep_=(river||(patch.IslandTrace()&&patch.WheelSettlement()))&&
                (mobility.ActiveCells()||patch.PendingMobility()||!mobility.Parcels().empty());
            if(passiveStep_){
                settleElapsed_+=dt;
                const bool due=cadence_.Due(std::llround((patch.TimeS()+dt)*1.e9),!wasSettling);
                mobility.Step(dt,due?std::exchange(settleElapsed_,0.):0.);
            }else{
                settleElapsed_=0.;
                mobility.Step(dt);
            }
        }
        void Publish(LeafList& changes,TraceStats& stats,bool held){
            for(const auto k:riverLeaves){
                auto l=std::make_shared<Leaf>();
                FillLeaf(k,*l);
                leaves_[k]=l;
                changes.push_back(std::move(l));
            }
            riverLeaves.clear();
            const bool leaving=held_&&!held;
            held_=held;
            const bool printing=Printing();
            const bool fresh=printing||seenRevision_!=patch.SurfaceRevision();
            seenRevision_=patch.SurfaceRevision();
            if(fresh)++stats.changedFrames;
            if(!printing&&!patch.PendingSurface()){changing_=false;FinishPrints();return;}
            // Finalize any unsampled tail on the first quiet frame or departure.
            // Until then the patch retains a union of keys, never old meshes.
            const bool take=(!timed_&&!river)||leaving||!fresh||
                (passiveStep_?(!changing_||settleElapsed_==0.):cadence_.Due(std::llround(patch.TimeS()*1.e9),!changing_));
            changing_=fresh&&!leaving;
            if(!take)return;
            ++stats.sampledFrames;
            const auto before=changes.size();
            Snapshot(&changes);
            stats.publishedLeaves+=changes.size()-before;
        }
        double VisibleRelief(CellKey v)const{
            const double h=soil.GridHeight(v);
            // The native mesh is the air/water interface. Keep the lowered
            // hard floor in the contact solver only, including at tile seams.
            if(patch.FieldAt(v)==Matter::FieldMaterial::Water)return std::max(0.,h);
            // The opaque slurry masks the submerged rut. Keep the displaced
            // banks and the true bed under the wheels. Test the four touching
            // columns so adjacent meshes agree even at a material boundary.
            if(h>=0.||!patch.IslandTrace())return h;
            for(int y=-1;y<=0;++y)for(int x=-1;x<=0;++x)
                if(patch.FieldAt({v.x+x,v.y+y})!=Matter::FieldMaterial::PlanetMarsh)return h;
            return std::max(-.02,h);
        }
        float PublishedHeight(CellKey v)const{
            const Matter::Tangent2 p{v.x*Cell,v.y*Cell};
            if(roadTrace_&&!river){
                // Terrain.surface already includes the same virgin stock that
                // Ground subtracts and BaseVertexHeight adds back.
                const auto site=Canada::At(Radial(p));
                if(Canada::Formed(site)){
                    if(key.layer==BridgeTrial::Layer::Route)return float(site.height+soil.GridRelief(v));
                    if(!site.Structure()&&site.Carriageway())return float(Canada::Terrain(site).surface+soil.GridRelief(v));
                }
            }
            return float(Ground(p)+VisibleRelief(v));
        }
        void FillLeaf(CellKey k,Leaf& l)const{
            l.substrate=patch.FieldTile(k.x,k.y);
            l.riverBed=river&&river->Touches({2.*k.x+1.,2.*k.y+1.},1.42);
            l.key=k;l.region=key;l.center=surface_.body.center;l.up=up;l.east=east;l.north=north;
            // One geographic lookup per 2 m recipe instead of per triangle.
            const auto sample=atlas_.At(l.Mid()-l.center);
            l.biome=sample.biome;l.facies=sample.facies;l.land=sample.land;
            l.mixedBank=sample.Regional()&&std::abs(sample.bank)<=1.5;
            for(int y=0;y<=N;++y)for(int x=0;x<=N;++x){
                const CellKey v{k.x*N+x,k.y*N+y};
                l.height[y*(N+1)+x]=PublishedHeight(v);
            }
            for(int y=0;y<N;++y)for(int x=0;x<N;++x)
                l.cover[y*N+x]=uint8_t(patch.SurfaceKind({k.x*N+x,k.y*N+y}));
        }
        void Snapshot(LeafList* changes=nullptr){
            if(timed_){SnapshotTrace(changes);FinishPrints();return;}

            // Hard surfaces transfer rubber without displacing a soil column.
            std::set<CellKey> contact;
            const auto touch=[&](int x,int y){
                if(x<0||y<0||x>=Cells/N||y>=Cells/N)return;
                const auto bed=patch.FieldTile(x,y);
                if(bed==Matter::FieldMaterial::Asphalt||bed==Matter::FieldMaterial::Outcrop){
                    contact.insert({x,y});
                }
            };
            drive.tirePrint.ContactPages(touch);
            if(gtDrive)gtDrive->tirePrint.ContactPages(touch);
            if(trike)trike->tirePrint.ContactPages(touch);
            // Share sparse publication with sand and snow. Keep gravel physics,
            // rock/asphalt rubber transfer and hydraulic snapshots unchanged.
            if(roadTrace_&&!river&&contact.empty()){SnapshotTrace(changes);FinishPrints();return;}
            auto dirty=soil.AffectedPages(patch.TakeSurfaceChanges(),2);
            dirty.insert(contact.begin(),contact.end());
            for(auto k:dirty){
                if(k.x<0||k.y<0||k.x>=Cells/N||k.y>=Cells/N)continue;
                if(!BridgeTrial::Geographic(key.layer)&&!Owns({k.x*2.+1.,k.y*2.+1.}))continue;
                auto l=std::make_shared<Leaf>();
                FillLeaf(k,*l);
                // Same one-millimetre publication tolerance as CAPACITES.
                // Physical columns retain their full precision.
                const auto previous=leaves_.find(k);
                const auto* old=previous==leaves_.end()?nullptr:previous->second.get();
                bool unchanged=false;
                if(auto it=previous;it!=leaves_.end()&&it->second->cover==l->cover){
                    float error=0.f;
                    for(size_t i=0;i<l->height.size();++i)error=std::max(error,std::abs(l->height[i]-it->second->height[i]));
                    unchanged=error<.001f;
                    if(unchanged&&!contact.contains(k))continue;
                }
                Print(*l,old);
                if(unchanged&&l->print==old->print)continue;
                leaves_[k]=std::move(l);
                if(changes)changes->push_back(leaves_.at(k));
            }
            FinishPrints();
        }
        void SeedRoad(){
            // The base field stays Dry. SeedStock adds a separately removable
            // loose stratum without scheduling any passive granular work.
            if(key.layer==BridgeTrial::Layer::Fill){
                const auto gravel=Matter::BedHistory(Matter::Bed::Gravel);
                constexpr int mid=Cells/2,across=int(12./Cell),along=int(25./Cell);
                for(int y=mid-across;y<mid+across;++y)for(int x=mid-along;x<mid+along;++x){
                    const double h=BridgeTrial::Aggregate(BridgeTrial::Station(key.layer,(x+.5)*Cell-Side*.5),(y+.5)*Cell-Side*.5);
                    if(h>0.)patch.SeedStock({x,y},{h,gravel});
                }
                // The complete initial snapshot below already includes this stock.
                patch.TakeSurfaceChanges();
            }
            SeedSurface();
        }
        void SeedSurface(){
            for(int y=0;y<Cells/N;++y)for(int x=0;x<Cells/N;++x)
                if(Owns({x*2.+1.,y*2.+1.}))riverLeaves.insert({x,y});
        }
        bool RoadCell(CellKey c)const{
            if(!roadTrace_)return false;
            const auto s=Canada::At(Radial({(c.x+.5)*Cell,(c.y+.5)*Cell}));
            return s.Carriageway()&&s.Structure()==(key.layer==BridgeTrial::Layer::Route);
        }
        void ResetRoad(){
            if(!roadTrace_)return;
            patch.ResetRoad();
            if(gtDrive)gtDrive->ClearContacts();
            mobility.ResetRoad([this](CellKey c){return RoadCell(c);});
            // A 2 m publication can contain both lane and verge. Discard only
            // lane cells, including their rubber transfer, retaining other edits.
            for(auto it=leaves_.begin();it!=leaves_.end();){
                auto& old=it->second;
                const auto k=it->first;
                const auto s=Canada::At(old->Mid()-old->center);
                if(s.Distance()>10.5||s.end>1.5){++it;continue;}
                if(s.Carriageway()&&!s.Structure()&&key.layer==BridgeTrial::Layer::Planet&&
                   !(s.flags&Canada::Ramp)&&s.Distance()+1.42<Canada::halfWidth&&s.end< -1.42&&!Canada::Approach(s)){
                    it=leaves_.erase(it);continue;
                }
                std::shared_ptr<FourTraxPrint::Page> ink;
                if(old->print)ink=std::make_shared<FourTraxPrint::Page>(*old->print);
                int count=0;
                for(int y=0;y<N;++y)for(int x=0;x<N;++x)
                    if(RoadCell({k.x*N+x,k.y*N+y})){
                        ++count;
                        if(ink)(*ink)[y*N+x]={};
                    }
                if(count==N*N||key.layer==BridgeTrial::Layer::Route){it=leaves_.erase(it);continue;}
                if(count){
                    auto next=std::make_shared<Leaf>();
                    FillLeaf(k,*next);next->print=std::move(ink);old=std::move(next);
                }
                ++it;
            }
        }
        const auto& Leaves()const{return leaves_;}
        bool Virgin()const{return BridgeTrial::Geographic(key.layer)&&patch.Edits().empty()&&mobility.MobileVolume()==0.;}
    };
private:
    std::map<Key,std::shared_ptr<Region>> regions_;
    // Index already published history by the exact same planetary page
    // footprint used on reload. Keys alone must not keep a region active.
    std::map<GpuTileKey,std::set<Key>> historyPages_;
    void IndexHistory(const Region& region){
        for(auto page:surface_.Request(region.anchor,Side))
            historyPages_[page].insert(region.key);
    }
    void DropVirgin(std::map<Key,std::shared_ptr<Region>>::iterator it){
        if(!it->second->Leaves().empty()){
            for(auto page:surface_.Request(it->second->anchor,Side)){
                auto h=historyPages_.find(page);
                if(h==historyPages_.end())continue;
                h->second.erase(it->first);
                if(h->second.empty())historyPages_.erase(h);
            }
        }
        regions_.erase(it);
    }
    Region* active_{};
    std::shared_ptr<Region> flowing_;
    std::vector<std::shared_ptr<Region>> banks_;
    // Appending a nearby reach must preserve the selected anchor during
    // descent, including the frames when the solver is suspended.
    std::map<Key,std::deque<RiverSite>> sites_;
    RiverSite* lastSite_{};
    RiverBasin basin_;
    bool landing_{};
    double riverProjection_{1000.};
    std::set<Key> working_;
    bool enableTiming_{};
    TraceStats stats_{};
    std::optional<WorldPoint> lastProbe_;
    double clearance_{};
    std::array<std::optional<Key>,EarthApproach::Count> ahead_{};
    struct Sample {WorldPoint eye,ray;};
    std::array<std::optional<Sample>,EarthApproach::Count> samples_{};
    size_t nextProbe_{};
    size_t prepared_{},reused_{};
    bool Prepared(Key k)const{return std::find(ahead_.begin(),ahead_.end(),k)!=ahead_.end();}
    std::shared_ptr<const Sweni::Support> support_;
    std::shared_ptr<EarthMatter::Passage> traffic_=ActiveEarthMatter?ActiveEarthMatter->passage:
        std::make_shared<EarthMatter::Passage>();
    std::shared_ptr<Region> cut_,deck_,tunnel_,hill_;
    std::array<std::shared_ptr<Region>,3> road_{};
    Key SupportKey(WorldPoint world,BridgeTrial::Layer previous=BridgeTrial::Layer::Planet)const{
        const auto rel=world-surface_.body.center;
        if(Canada::touring){
            auto k=Locate(rel);
            const auto site=Canada::At(rel);
            if(Canada::OnRoadLevel(site,surface_.body.Altitude(world)))k.layer=BridgeTrial::Layer::Route;
            return k;
        }
        if(road_[0]&&rel.y>0.){
            const auto layer=BridgeTrial::RoadAt(BridgeTrial::Frame(surface_.body).Local(rel));
            if(BridgeTrial::Road(layer))return road_[int(layer)-int(BridgeTrial::Layer::WestCut)]->key;
        }
        if(cut_&&BridgeTrial::Frame(surface_.body).Nearby(rel)){
            const auto p=cut_->Local(world);
            const BridgeTrial::UV uv{p.x-Side*.5,p.y-Side*.5};
            if(BridgeTrial::InCut(uv)||BridgeTrial::OnDeck(uv)){
                const double clearance=surface_.body.Altitude(world)-deck_->NativeGround(p);
                return BridgeTrial::Resolve(uv,clearance,previous)==BridgeTrial::Layer::Deck?deck_->key:cut_->key;
            }
        }
        if(tunnel_&&BridgeTrial::Frame(surface_.body,BridgeTrial::Layer::Tunnel).Nearby(rel)){
            const auto p=tunnel_->Local(world);
            const BridgeTrial::UV uv{p.x-Side*.5,p.y-Side*.5};
            if(BridgeTrial::Inside(BridgeTrial::Layer::Hill,uv)||BridgeTrial::Inside(BridgeTrial::Layer::Tunnel,uv)){
                const double height=surface_.body.Altitude(world)-tunnel_->NativeGround(p);
                return BridgeTrial::TunnelLayer(uv,height,previous)==BridgeTrial::Layer::Hill?hill_->key:tunnel_->key;
            }
        }
        return Locate(rel);
    }
    Region* Ensure(Key k){
        auto it=regions_.find(k);
        if(it==regions_.end()){
            it=regions_.emplace(k,std::make_shared<Region>(k,atlas_,surface_,enableTiming_,support_)).first;
            auto* region=it->second.get();
            if(Lamar::population&&(region->anchor-surface_.body.center-traffic_->valley.up*Planet::Radius).Length()<30000.)
                region->patch.SetTraffic([region,traffic=traffic_](Matter::SoilCellKey cell){
                    return traffic->Work(region->Radial({(cell.x+.5)*Cell,(cell.y+.5)*Cell}));
                });
        }
        return it->second.get();
    }
    void InstallStock(const Yard::Stock& pile){
        const auto centre=Yard::Point(pile.x,pile.z);
        const int n=int(std::ceil(pile.radius/Cell))+1;
        std::set<Key> owners;
        for(int i:{-1,0,1})for(int j:{-1,0,1})
            owners.insert(Locate(Yard::Point(pile.x+i*pile.radius,pile.z+j*pile.radius)));
        for(auto key:owners){
            auto& r=*Ensure(key);
            const auto mid=r.patch.Key(r.Local(surface_.body.center+centre));
            for(int j=-n;j<=n;++j)for(int i=-n;i<=n;++i){
                const Matter::SoilCellKey k{mid.x+i,mid.y+j};
                const double t=(r.Radial({(k.x+.5)*Cell,(k.y+.5)*Cell})-centre).Length()/pile.radius;
                if(t<1.)r.patch.PlaceStock(k,Yard::Column(pile,t));
            }
            working_.insert(key);
        }
    }
    void Target(size_t slot,std::optional<WorldPoint> p){
        auto& old=ahead_[slot];
        std::optional<Key> key;
        if(p){
            const auto rel=*p-surface_.body.center;
            if(EarthMatter::Technical(rel,atlas_))key=Locate(rel);
        }
        if(old==key)return;
        const auto previous=old;
        old=key;
        if(previous&&!Prepared(*previous)&&!working_.contains(*previous)){
            auto it=regions_.find(*previous);
            if(it!=regions_.end()&&Idle(it->second)&&it->second->Virgin())DropVirgin(it);
        }
        if(key&&!regions_.contains(*key)){
            Ensure(*key); // Dormant until contact. No simulation or mesh publication.
            ++prepared_;
        }
    }
    void ClearTargets(){
        for(size_t i=0;i<ahead_.size();++i)Target(i,{});
        samples_={};nextProbe_=0;
    }
    bool Idle(const std::shared_ptr<Region>& r)const{
        const long owners=BridgeTrial::Road(r->key.layer)?2:1;
        return r.get()!=active_&&r.use_count()==owners&&r->mobility.Parcels().empty()&&
               !r->mobility.ActiveCells()&&!r->patch.PendingMobility();
    }
    void Prune(){
        for(auto i=working_.begin();i!=working_.end();){
            auto it=regions_.find(*i);
            const auto& r=it->second;
            if(!Idle(r)||r->patch.PendingSurface()||!r->riverLeaves.empty()){++i;continue;}
            if(r->Virgin()&&!Prepared(*i))DropVirgin(it);
            i=working_.erase(i);
        }
    }
public:
    EarthSoilAdmission(const EarthAtlas& atlas,PlanetSurface surface,bool enableTiming=true)
        :atlas_(atlas),surface_(surface),enableTiming_(enableTiming){
        if(Sweni::visit)support_=std::make_shared<Sweni::Support>(surface_);
    }
    const Planet& Body()const{return surface_.body;}
    void InstallYard(){
        if(BridgeTrial::enabled){
            const auto install=[&](BridgeTrial::Layer layer){
                auto key=Locate(BridgeTrial::Frame(surface_.body,layer).up*Planet::Radius);
                key.layer=layer;
                auto* region=Ensure(key);
                if(BridgeTrial::Road(layer))region->SeedRoad();
                else region->SeedSurface();
                working_.insert(key);
                return regions_.at(key);
            };
            cut_=install(BridgeTrial::Layer::Cut);
            deck_=install(BridgeTrial::Layer::Deck);
            tunnel_=install(BridgeTrial::Layer::Tunnel);
            hill_=install(BridgeTrial::Layer::Hill);
            for(size_t i=0;i<road_.size();++i)road_[i]=install(BridgeTrial::RoadCharts[i]);
            return;
        }
        for(const auto& stock:Yard::Stocks)InstallStock(stock);
        InstallStock(Yard::Quarry);InstallStock(Yard::Backfill);
    }
    const Sweni::Support* SweniGround()const{return support_.get();}
    TraceStats TakeTraceStats(){return std::exchange(stats_,{});}
    bool TraceTiming()const{return enableTiming_;}
    size_t PreparedRegions()const{
        size_t count=0;
        for(auto i=ahead_.begin();i!=ahead_.end();++i)
            if(*i&&std::find(ahead_.begin(),i,*i)==i)++count;
        return count;
    }
    size_t Prepares()const{return prepared_;}
    size_t Reuses()const{return reused_;}
private:
    double Clearance(WorldPoint p)const{
        if((p-surface_.body.center).Length()==0.)return INFINITY;
        const auto ground=surface_.RadialContact(p);
        return ground?surface_.body.Altitude(p)-surface_.body.Altitude(*ground):INFINITY;
    }
    void ReleaseRiver(){
        if(flowing_)SyncBed(); // Capture edits made since the last hydraulic step.
        for(auto& r:banks_)r->ReleaseRiver();
        banks_.clear();flowing_.reset();
    }
    void BindRiver(RiverSite& site){
        ReleaseRiver();
        // 0.5 m guard around the 1 m blending apron. A sub-metre perimeter
        // walk also finds tiny corner intersections across cube faces.
        const auto across=Cross(site.along,Unit(site.center));
        std::set<Key> owners{Locate(site.center)};
        for(int y=-13;y<=13;++y)for(int x=-19;x<=19;++x){
            if(std::abs(x)<19&&std::abs(y)<13&&((x%6)||(y%6)))continue;
            owners.insert(Locate(site.center+site.along*(x*.5)+across*(y*.5)));
        }
        for(int y=14;y<=17;++y)for(int x=-9;x<=9;++x)
            owners.insert(Locate(site.center+site.along*(x*.5)-across*(y*.5)));
        if(site.state->Works()){
            // Include every owner of the channel, shoulders and parking apron.
            for(int n=-49;n<=17;++n)for(int s=-52;s<=52;++s)
                if((std::abs(s)<=site.state->extent+7.&&std::abs(n)<=17.)||RiverChart::Lot({double(s),double(n)})<=7.)
                    owners.insert(Locate(site.center+site.along*s+across*n));
        }
        for(const auto k:owners){
            auto* r=Ensure(k);
            r->BindRiver(site);
            if(!site.stocked)r->StockBank();
            working_.insert(k);
            banks_.push_back(regions_.at(k));
        }
        for(auto& r:banks_)r->ConnectBanks(banks_);
        site.stocked=true;
        lastSite_=&site;
        flowing_=regions_.at(Locate(site.center));
    }
    void SelectRiver(WorldPoint point,double height){
        if(!active_||!Mg2Refine(RiverReach::Dx,std::max(0.,height),riverProjection_,1.1)){
            if(flowing_)ReleaseRiver();
            return;
        }
        const auto p=Unit(point-surface_.body.center)*Planet::Radius;
        if(KenoMode==KenoPass::Works&&(p-KenogamiSurvey::Works().center).Length()<100.){
            const auto& w=KenogamiSurvey::Works();
            const auto v=p-w.center;
            const RiverReach::Point here{Dot(v,w.along),Dot(v,w.across)};
            if((std::abs(here.s)<=w.half+7.&&std::abs(here.n)<=17.)||RiverChart::Lot(here)<=7.){
                auto& sites=sites_[Locate(w.center)];
                auto it=std::find_if(sites.begin(),sites.end(),[](const auto& s){return s.state->Works();});
                if(it==sites.end()){
                    auto flow=std::make_shared<RiverReach>(4.,w.grade,basin_.Scale(w.axis,true),w.half,w.thalweg);
                    sites.push_back({w.center,w.along,w.datum,std::move(flow),false,w.axis});
                    it=std::prev(sites.end());
                }
                if(!flowing_||lastSite_!=&*it)BindRiver(*it);
                return;
            }
        }
        if(lastSite_){
            const auto delta=p-lastSite_->center;
            const double distance=delta.Length();
            if(distance<Side){
                // The landing ends on the dry bank, possibly outside the
                // river mask or closer to a different arm of a meander.
                const auto across=Cross(lastSite_->along,Unit(lastSite_->center));
                const RiverReach::Point here{Dot(delta,lastSite_->along),Dot(delta,across)};
                if((std::abs(here.s)<=RiverReach::Half+1.5&&std::abs(here.n)<=RiverReach::Bank+1.5)||
                    RiverChart::Approach(here)){
                    if(!flowing_)BindRiver(*lastSite_);
                    return;
                }
            }
            if(flowing_&&distance>Side)ReleaseRiver();
        }
        // Resolve at the actual observer/landing ray, never the page centre.
        const bool pilot=(p-KenogamiSurvey::Centre()).Length()<7.;
        const bool start=KenoMode==KenoPass::Basin&&(p-KenogamiSurvey::BasinCentre()).Length()<7.;
        const auto query=pilot?KenogamiSurvey::Pilot:EarthGeo::Geographic(start?KenogamiSurvey::BasinCentre():p);
        const auto axis=RiverSite::Axis(atlas_,query);
        if(!(axis.radius>0.))return;
        const auto d=EarthGeo::Direction(axis.lat,axis.lon);
        const auto center=d*Planet::Radius;
        // Search the spatial neighbourhood as the centre can lie across a
        // page edge. This also prevents repeat deposits on a return flight.
        const auto east=EarthGeo::LongitudeEast(axis.lon),north=Cross(east,d);
        std::set<Key> nearby;
        for(int y=-10;y<=10;y+=5)for(int x=-10;x<=10;x+=5)
            nearby.insert(Locate(center+east*x+north*y));
        RiverSite* nearest=nullptr;
        double best=RiverReach::Half;
        for(const auto k:nearby){
            const auto it=sites_.find(k);
            if(it==sites_.end())continue;
            for(auto& site:it->second){
                if(site.axis.arc!=axis.arc)continue;
                const double distance=(center-site.center).Length();
                if(distance<best&&std::abs(Dot(p-site.center,Cross(site.along,d)))<7.){
                    nearest=&site;best=distance;
                }
            }
        }
        if(nearest){
            if(!flowing_||&flowing_->river->flow!=nearest->state.get())BindRiver(*nearest);
            return;
        }
        const auto along=Unit(east*axis.east+north*axis.north);
        const auto key=Locate(center);
        auto* owner=Ensure(key);
        const auto altitude=[&](double s){
            return owner->NativeGround(owner->Local(surface_.body.center+center+along*s));
        };
        const double grade=pilot?KenogamiSurvey::Grade:(altitude(-8.)-altitude(8.))/16.;
        auto state=std::make_shared<RiverReach>(axis.radius,grade,basin_.Scale(axis,true));
        if(pilot&&KenoMode==KenoPass::River)state->Connect(KenogamiSurvey::SourceArea,KenogamiSurvey::MoiseArea,
            .42,KenogamiSurvey::Length,KenogamiSurvey::Station);
        BindRiver(sites_[key].emplace_back(RiverSite{center,along,altitude(0.),std::move(state),false,axis}));
    }
    void SyncBed(){
        auto& flow=flowing_->river->flow;
        uint64_t rev=0;
        for(const auto& r:banks_)rev+=r->patch.SurfaceRevision();
        const bool changed=flow.ReadBed(rev,[&](auto add){
            for(const auto& r:banks_)for(const auto& entry:r->patch.Edits()){
                const auto k=entry.first;
                const auto p=r->river->Coordinates({(k.x+.5)*Cell,(k.y+.5)*Cell});
                if(flow.Contains(p))add(p,r->patch.SurfaceRelief(k)*Cell*Cell);
            }
        });
        if(changed)basin_.ReadBed(lastSite_->axis,flow);
    }
    void StepRiver(double dt,double elapsed){
        if(flowing_&&lastSite_->state->Due(dt))SyncBed();
        basin_.Advance(elapsed);
        if(!flowing_)return;
        auto& flow=*lastSite_->state;
        flow.inflowScale=basin_.Scale(lastSite_->axis,true);
        flow.Advance(dt,dryingRate);
    }
    Region* Activate(WorldPoint point,double height,BridgeTrial::Layer previous=BridgeTrial::Layer::Planet){
        active_=nullptr;
        const auto rel=point-surface_.body.center;
        if(std::isfinite(height)&&EarthMatter::Technical(rel,atlas_)){
            const auto key=SupportKey(point,previous);
            if(Prepared(key)&&!working_.contains(key))++reused_;
            active_=Ensure(key);
            working_.insert(key);
        }
        if(!landing_&&KenoMode!=KenoPass::Beach){
            if(!active_||active_->key.layer==BridgeTrial::Layer::Planet)SelectRiver(point,height);
            else if(flowing_&&lastSite_&&active_->key.layer==BridgeTrial::Layer::Route&&
                    (Unit(rel)*Planet::Radius-lastSite_->center).Length()>Side)ReleaseRiver();
        }
        Prune();return active_;
    }
public:
    void CycleRoad(int step){
        if(!Canada::touring||!step)return;
        const auto f=Canada::finish.load();
        int i=0;
        while(i<3&&Canada::finishes[i]!=f)++i;
        Canada::finish.store(Canada::finishes[(i+step+4)%4]);
        for(auto& entry:regions_){
            auto& region=*entry.second;
            const bool indexed=!region.Leaves().empty();
            region.ResetRoad();
            if(indexed&&region.Leaves().empty()){
                for(auto page:surface_.Request(region.anchor,Side)){
                    auto it=historyPages_.find(page);
                    if(it==historyPages_.end())continue;
                    it->second.erase(region.key);
                    if(it->second.empty())historyPages_.erase(it);
                }
                working_.insert(entry.first);
            }
        }
    }
    // During an automatic trip the landing bank owns the one contact grid.
    // Passing over another bend must not stock it or change the destination.
    void Landing(bool on){landing_=on;}
    Region* Admit(WorldPoint point){return Activate(point,Clearance(point));}
    void Update(WorldPoint viewer,const EarthApproach& view={},WorldPoint motion={},double projection=0.){
        const bool opticsChanged=projection>0.&&projection!=riverProjection_;
        if(opticsChanged)riverProjection_=projection;
        // Re-evaluate even when stationary: a head turn moves the ground
        // footprint. Water under the viewer does not exclude land ahead.
        const auto delta=lastProbe_?(viewer-*lastProbe_).Length():0.;
        // A final sub-stride move can cross a chart boundary or a coast.
        // Acquire() can also have selected a different chart for a vehicle.
        const auto rel=viewer-surface_.body.center;
        const bool valid=rel.Length()>0.&&EarthMatter::Technical(rel,atlas_);
        if(opticsChanged||!lastProbe_||delta>=2.||valid!=bool(active_)||(valid&&active_&&SupportKey(viewer)!=active_->key)){
            lastProbe_=viewer;
            clearance_=Clearance(viewer);
            Activate(viewer,clearance_);
        }
        if(!(clearance_>0.)||!std::isfinite(clearance_)||!view.Valid()){
            ClearTargets();return;
        }
        const auto slot=nextProbe_;
        nextProbe_=(nextProbe_+1)%ahead_.size();
        if(slot==EarthApproach::Track){
            const auto length=motion.Length();
            if(length<.01||!std::isfinite(length)){Target(slot,{});return;}
            const auto direction=motion*(1./length);
            auto hit=EarthApproach::Ground(surface_,viewer,direction,clearance_);
            if(!hit)hit=surface_.RadialContact(viewer+direction*ChartStep);
            Target(slot,hit);
        }else{
            const auto ray=view.Ray(slot);
            auto& last=samples_[slot];
            if(last&&PlanetSurface::Distance2(last->eye-viewer)==0.&&
               PlanetSurface::Distance2(last->ray-ray)==0.)return;
            last=Sample{viewer,ray};
            Target(slot,EarthApproach::Ground(surface_,viewer,ray,clearance_));
        }
    }
    // A camera request is not a soil edit. Reuse the same immutable snapshot
    // until the footprint moves or physics publishes an actual replacement.
    // The projection only selects tessellation. Update prepares land at any height.
    std::shared_ptr<const Leaf> ContactLeaf(WorldPoint eye,double projection,
                                           const std::shared_ptr<const Leaf>& previous={})const{
        if(!active_||!(projection>0.))return {};
        const auto p=active_->Local(eye);
        if(!active_->Owns(p))return {};
        const double depth=surface_.body.Altitude(eye)-active_->Ground(p);
        if(!Mg2Refine(Cell,std::max(0.,depth),projection,1.))return {};
        const auto cell=active_->patch.Key(p);
        const Matter::SoilCellKey key{cell.x/20,cell.y/20};
        const auto& edits=active_->Leaves();
        if(auto i=edits.find(key);i!=edits.end())return i->second;
        // The water interface is already drawn by the native terrain.
        // Its rigid submerged support never needs a moving 2 m cut.
        const auto material=active_->patch.FieldAt(cell);
        if(material==Matter::FieldMaterial::Water)return {};
        // The native road already has exact edges, markings and elevation.
        // A camera footprint must not replace intact pavement with 10 cm
        // triangles. Real edits/prints above still own their surface.
        if(Canada::touring&&(material==Matter::FieldMaterial::Asphalt||material==RoadRecipe())){
            if(active_->key.layer==BridgeTrial::Layer::Route)return {};
            const auto road=Canada::At(eye-surface_.body.center);
            if(material==Matter::FieldMaterial::Asphalt?road.Paved():road.Carriageway()&&!road.Structure())return {};
        }
        if(previous&&previous->region==active_->key&&previous->key==key)return previous;
        auto leaf=std::make_shared<Leaf>();
        active_->FillLeaf(key,*leaf);
        return leaf;
    }
    std::shared_ptr<Region> AcquireChassis(WorldPoint p,BridgeTrial::Layer previous){
        const auto rel=p-surface_.body.center;
        if(Canada::touring&&Canada::Approach(Canada::At(rel))){
            auto k=Locate(rel);k.layer=BridgeTrial::Layer::Route;
            Ensure(k);working_.insert(k);
            return regions_.at(k);
        }
        return Acquire(p,previous);
    }
    bool Supports(const Region& region,WorldPoint p)const{
        if(Canada::touring){
            const auto rel=p-surface_.body.center;
            auto k=SupportKey(p);
            if(Canada::Approach(Canada::At(rel)))k.layer=BridgeTrial::Layer::Route;
            return k==region.key;
        }
        return region.Owns(region.Local(p));
    }
    std::shared_ptr<Region> AcquireGround(WorldPoint tangent){
        if(Canada::touring){
            const auto s=Canada::At(tangent-surface_.body.center);
            if(Canada::Formed(s)){
                const double level=s.Layered()?s.height:Canada::Terrain(s).surface;
                return Acquire(surface_.body.center+surface_.body.Up(tangent)*(Planet::Radius+level));
            }
        }
        const auto ground=surface_.RadialContact(tangent);
        return ground?Acquire(*ground):nullptr;
    }
    std::shared_ptr<Region> Acquire(WorldPoint point,BridgeTrial::Layer previous=BridgeTrial::Layer::Planet){
        auto* region=Activate(point,Clearance(point),previous);
        return region?regions_.at(region->key):nullptr;
    }
    // CAPACITES spray packets, with positions in the permanent Earth frame.
    struct Wake {
        WorldPoint at,up;
        double age,life,radius;
        uint32_t seed,effect;
    };
private:
    std::vector<Wake> wakes_;
    uint32_t seed_{};
    void WheelWater(Region& region,double dt){
        auto& drive=region.drive;
        drive.wakeClock=std::max(0.,drive.wakeClock-dt);
        if(drive.wakeClock>0.){drive.wetContacts={};return;}
        for(auto& wet:drive.wetContacts){
            if(wet.depth>.008&&wet.speed>.08){
                const auto k=region.patch.Key(wet.point);
                const double level=region.Ground(wet.point)+region.patch.SurfaceDelta(k)+wet.depth;
                const auto at=region.Position(wet.point,level+.013);
                const auto up=surface_.body.Up(at);
                wakes_.push_back({at,up,0.,.84,.38+std::min(.85,wet.speed*.14),++seed_,3});
                const double force=std::clamp(wet.speed/11.,0.,1.5)*std::min(1.,wet.depth/EarthFilmDepth());
                if(force>.035)wakes_.push_back({at,up,0.,.24+.20*force,.08+.78*force,++seed_,2});
                drive.wakeClock=std::clamp(.35-.06*wet.speed,.105,.35);
            }
            wet={};
        }
    }
public:
    void Ring(Region& r,Matter::Tangent2 p,double radius){
        const auto k=r.patch.Key(p);
        const auto at=r.Position(p,r.Ground(p)+r.patch.SurfaceDelta(k)+r.patch.WaterDepth(k)+.013);
        wakes_.push_back({at,surface_.body.Up(at),0.,.84,radius,++seed_,3});
    }
    void JetWake(WorldPoint stern,WorldPoint across,double speed,double throttle){
        const auto up=surface_.body.Up(stern);
        const double force=std::clamp(speed/15.,0.,1.);
        for(double side:{-.43,.43})
            wakes_.push_back({stern+across*side,up,0.,.72, .35+force*.96,++seed_,3});
        wakes_.push_back({stern,up,0.,.26+.18*force,.12+force*(.4+.6*throttle),++seed_,2});
    }
    double dryingRate{1.};
    const auto& Wakes()const{return wakes_;}
    void Tick(double dt,double elapsed=-1.){
        StepRiver(dt,elapsed<0.?dt:elapsed);
        std::erase_if(wakes_,[&](Wake& w){w.age+=dt;return w.age>=w.life;});
        for(const auto& key:working_){
            const auto& region=regions_.at(key);
            if(Idle(region))continue;
            if((BridgeTrial::Road(key.layer)||key.layer==BridgeTrial::Layer::Route)&&!region->mobility.ActiveCells()&&
                !region->patch.PendingMobility()&&region->mobility.Parcels().empty()){
                region->patch.AdvanceTime(dt);
                continue;
            }
            region->Tick(dt);
            WheelWater(*region,dt);
            stats_.passiveCells+=region->mobility.LastWork();
            stats_.snowTransfers+=region->mobility.LastSnowTransfers();
        }
    }
    // Keep the persistent regions for revisits. Only current interactions,
    // material in motion and unsent changes are in the frame's working set.
    std::vector<std::shared_ptr<const Leaf>> SnapshotChanges(){
        std::vector<std::shared_ptr<const Leaf>> changes;
        for(const auto& key:working_){
            const auto& region=regions_.at(key);
            const bool first=region->Leaves().empty();
            region->Publish(changes,stats_,region.get()==active_||region.use_count()>1);
            if(first&&!region->Leaves().empty())IndexHistory(*region);
        }
        Prune();
        return changes;
    }
    template<class Visit> void VisitGroup(const Leaf& member,Visit visit)const{
        auto it=regions_.find(member.region);
        if(it==regions_.end())return;
        const auto& leaves=it->second->Leaves();
        for(int y=0;y<2;++y)for(int x=0;x<2;++x){
            auto l=leaves.find({member.key.x/2*2+x,member.key.y/2*2+y});
            if(l!=leaves.end())visit(l->second);
        }
    }
    template<class Visit> void VisitLeaves(const std::set<GpuTileKey>& resident,Visit visit)const{
        if(historyPages_.empty())return;
        // A seam can belong to multiple pages. Keep the original Key order.
        std::set<Key> selected;
        for(const auto& page:resident){
            const auto it=historyPages_.find(page);
            if(it!=historyPages_.end())selected.insert(it->second.begin(),it->second.end());
        }
        for(const auto& key:selected)
            for(const auto& [cell,leaf]:regions_.at(key)->Leaves())visit(leaf);
    }
    std::vector<std::shared_ptr<const Leaf>> Snapshot(WorldPoint viewer,double reach){
        std::vector<std::shared_ptr<const Leaf>> out;
        const auto p=surface_.body.Surface(viewer);
        for(auto& [key,region]:regions_){
            if((region->anchor-p).Length()>reach+Side)continue;
            const bool first=region->Leaves().empty();
            region->Tick(0.);region->Snapshot();
            if(first&&!region->Leaves().empty())IndexHistory(*region);
            for(auto& [k,l]:region->Leaves())if((l->Mid()-p).Length()<=reach)out.push_back(l);
        }
        return out;
    }
    void Migration(double seconds,unsigned count){
        traffic_->seconds=std::max(traffic_->seconds,seconds);
        traffic_->count=count;
    }
    // A two-toed contact uses the same pressure, root work and volume transfer
    // law as the vehicle treads. Never relocate the player's active soil chart.
    bool Hoof(WorldPoint point,WorldPoint forward,WorldPoint across,double load,double duration){
        const auto key=Locate(point-surface_.body.center);
        auto* region=Ensure(key);
        working_.insert(key);
        auto& patch=region->patch;
        bool touched=false;
        for(double sign:{-1.,1.})for(double longitudinal:{-.052,.052}){
            const auto p=region->Local(point+across*(sign*.061)+forward*longitudinal);
            if(!region->Owns(p))continue;
            const auto k=patch.Key(p);
            const auto edge=region->Local(point+across*(sign*.182)+forward*longitudinal);
            if(!region->Owns(edge))continue;
            const auto dst=patch.Key(edge);
            if(k==dst)continue;
            Matter::SoilContactState state{};
            const auto contact=patch.Contact(Matter::ReceptionMud,k,state,load*.25,.008,
                {-.24*Dot(forward,region->east),-.24*Dot(forward,region->north)},duration);
            const double depth=std::clamp(contact.sinkageM*.38,0.,.061);
            const double remaining=std::max(0.,.095+patch.SurfaceDelta(k));
            if(depth>0.&&remaining>0.)patch.Transfer({{k,dst,std::min(depth,remaining),true}});
            touched=true;
        }
        return touched;
    }
    // One weight-bearing pad or digit. Split the large pads across the
    // existing ten-centimetre cells and conserve the displaced volume.
    void Paw(WorldPoint point,WorldPoint forward,WorldPoint across,double load,double width){
        const auto key=Locate(point-surface_.body.center);
        auto* region=Ensure(key);working_.insert(key);
        auto& patch=region->patch;
        const int n=width>.31?4:width>.155?2:1;
        double area=std::max(.001,width*width*.785)/(n*n);
        for(int i=0;i<n;++i)for(int j=0;j<n;++j){
            double x=((i+.5)/n-.5)*width,z=((j+.5)/n-.5)*width;
            const auto p=region->Local(point+forward*x+across*z);
            const auto edge=region->Local(point+forward*x+across*((z<0.?-1.:1.)*(width*.5+.115)));
            if(!region->Owns(p)||!region->Owns(edge))continue;
            const auto k=patch.Key(p),dst=patch.Key(edge);if(k==dst)continue;
            Matter::SoilContactState state{};
            auto response=patch.Contact(Matter::ReceptionMud,k,state,load/(n*n),area,
                {-.18*Dot(forward,region->east),-.18*Dot(forward,region->north)},.18);
            const double depth=std::min(std::clamp(response.sinkageM*.45,0.,.079),
                std::max(0.,.135+patch.SurfaceDelta(k)));
            if(depth>0.)patch.Transfer({{k,dst,depth,true}});
        }
    }
    bool Project(WorldPoint point,WorldPoint direction,bool snow){
        auto* region=Admit(point);
        if(!region)return false;
        const auto p=region->Local(point);
        Matter::SoilHistory history{};
        if(snow)history.snowFraction=1.;else history.forgivingMudFraction=1.;
        bool supplied=false;
        for(int i=0;i<4;++i)
            supplied|=region->mobility.Supply(p,surface_.body.Altitude(point),
                {10.*Dot(direction,region->east)+(i&1?.8:-.8),10.*Dot(direction,region->north)},
                10.*Dot(direction,region->up)+(i&2?.55:-.55),.008,history,.25);
        return supplied;
    }
    std::optional<WorldPoint> Floor(WorldPoint world)const{
        const auto rel=world-surface_.body.center;
        if(!EarthMatter::Technical(rel,atlas_))return {};
        const auto it=regions_.find(SupportKey(world));if(it==regions_.end())return {};
        const auto& r=*it->second;const auto p=r.Local(world);
        if(!r.Owns(p))return {};
        return r.Position(p,r.soil.Height(p));
    }
    // Try the river before the ordinary same-biome parking search. That
    // search cannot fit two axles in a narrow band of surveyed water.
    std::optional<EarthArrival> RiverArrival(WorldPoint target){
        const auto& body=surface_.body;
        if(KenoMode==KenoPass::Beach||!Activate(body.Surface(target),0.)||!flowing_)return {};
        const auto& c=*flowing_->river;
        if((surface_.body.Surface(target)-flowing_->Position(c.center,0.)).Length()>Side||
           !c.Touches(flowing_->Local(target),2.))return {};
        if(c.flow.Works()){
            const auto site=Floor(body.center+KenogamiSurvey::Player()),machine=Floor(body.center+KenogamiSurvey::Quad());
            if(!site||!machine)return {};
            return EarthArrival{*site,*machine,KenogamiSurvey::Works().Right(),ArrivalVehicle::FourTrax};
        }
        const auto at=[&](double along){
            return Floor(flowing_->Position(c.Local({along,KenogamiSurvey::Parking}),0.));
        };
        const auto site=at(-KenogamiSurvey::Offset),quad=at(0.);
        if(!site||!quad)return {};
        const auto forward=flowing_->north*c.along.x-flowing_->east*c.along.y;
        return EarthArrival{*site,*quad,KenogamiSurvey::BankRight(body.Up(*quad),forward),ArrivalVehicle::FourTrax};
    }
    std::optional<EarthArrival> DownstreamArrival(WorldPoint head,double metres){
        if(!lastSite_||lastSite_->axis.arc<0)return {};
        const auto p=surface_.body.Surface(head)-surface_.body.center;
        if((p-lastSite_->center).Length()>Side)return {};
        const auto dest=basin_.Downstream(atlas_.Hydrography(),lastSite_->axis,metres);
        if(dest.arc<0)return {};
        return RiverArrival(surface_.body.center+EarthGeo::Direction(dest.lat,dest.lon)*Planet::Radius);
    }
    const RiverBasin& Basin()const{return basin_;}
    const Region* Flowing()const{return flowing_.get();}
    Region* Active()const{return active_;}
    size_t ResidentRegions()const{return regions_.size();}
};
inline EarthSoilAdmission* ActivePlanetSoil=nullptr;
}
