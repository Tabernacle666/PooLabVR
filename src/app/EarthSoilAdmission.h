#pragma once
#include "EarthMatter.h"
#include "HandlingYard.h"
#include "SweniSupport.h"
#include <bitset>
#include "RiverChart.h"
#include "RiverBasin.h"
#include "../core/UrbanServices.h"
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
        auto operator<=>(const Key&)const=default;
    };
    static Key YardKey(){
        static const Key yard=[]{
            const auto p=Yard::Centre();
            const auto first=[&](double v){return int64_t(std::llround((v*Planet::Radius/p.y+Planet::Radius)/ChartStep))-2;};
            return Key{2,first(p.z),first(p.x)};
        }();
        return yard;
    }
    static double Width(Key k){return k==YardKey()?Yard::Span:Side;}
private:
    const EarthAtlas& atlas_;
    PlanetSurface surface_;
    static double Coord(WorldPoint p,int i){return i==0?p.x:i==1?p.y:p.z;}
    static void Set(WorldPoint& p,int i,double x){if(i==0)p.x=x;else if(i==1)p.y=x;else p.z=x;}
    static WorldPoint Cross(WorldPoint a,WorldPoint b){return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};}
    static WorldPoint Unit(WorldPoint p){return p*(1./p.Length());}
    static double Dot(WorldPoint a,WorldPoint b){return EarthGeo::Dot(a,b);}
    static WorldPoint Direction(Key k){
        if(k==YardKey())return Yard::Up();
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
        const Key tile{2*a+int(n<0.),index(Coord(relative,(a+1)%3)*s),index(Coord(relative,(a+2)%3)*s)};
        if(tile.face==2){
            const auto y=YardKey();
            if(tile.u>=y.u&&tile.u<y.u+4&&tile.v>=y.v&&tile.v<y.v+4)return y;
        }
        return tile;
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
        // A 10 cm cell may straddle a bevel. Only touched columns can
        // replace the analytic bed of sub-triangles inside that cell.
        std::array<uint32_t,20> touched{};
        Matter::FieldMaterial substrate{};
        uint8_t biome{};
        EarthFacies facies{};
        EarthCover land{};
        bool mixedBank{},riverBed{};
        FourTraxPrint::Image print;
        Matter::Tangent2 Local(WorldPoint p)const{
            const auto q=p-center;const double scale=Planet::Radius/Dot(q,up);
            return {Dot(q,east)*scale+Width(region)*.5,Dot(q,north)*scale+Width(region)*.5};
        }
        WorldPoint Radial(Matter::Tangent2 p)const{
            return Unit(up*Planet::Radius+east*(p.x-Width(region)*.5)+north*(p.y-Width(region)*.5));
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
        const double extent_;
        const int64_t cells_;
        const size_t tiles_;
        std::bitset<size_t(Yard::Span/2)*size_t(Yard::Span/2)> bankCells_;
        std::vector<Matter::FieldMaterial> recipes_;
        std::vector<float> depths_;
        bool inferredLake_{};
        std::vector<float> lakeNodes_;
        using CellKey=Matter::SoilCellKey;
        static constexpr int N=20;

        std::map<size_t,std::array<float,N*N>> bankDepth_;
        // Only mixed recipes need per-cell material. Resolve these before
        // publication so contact queries never allocate or touch the atlas.
        using Bank=std::array<Matter::FieldMaterial,N*N>;
        std::vector<std::unique_ptr<Bank>> banks_;
        void ResolveBank(size_t index,int x,int y){
            if(banks_.empty())banks_.resize(recipes_.size());
            auto& bank=banks_[index];
            bank=std::make_unique<Bank>();
            auto& depths=bankDepth_[index];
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
                    depths[(j+v)*N+i+u]=geo.Depth();
                }
            }
        }
        bool timed_{},changing_{},held_{},beforeRiverTiming_{};
        uint64_t seenRevision_{};
        TraceCadence cadence_;
        bool passiveStep_{};
        double settleElapsed_{};
        // Ownership is immutable. Remember the result of the geographic
        // query only in the 2 m squares visited by physical operations.
        using Ownership=std::array<int8_t,N*N>;
        std::vector<std::unique_ptr<Ownership>> ownership_;
        bool OwnsCell(CellKey c){
            const auto query=[&]{return Owns({(double(c.x)+.5)*Cell,(double(c.y)+.5)*Cell});};
            if(!timed_&&!patch.HasNeighbour())return query();
            if(c.x<0||c.y<0||c.x>=cells_||c.y>=cells_)return false;
            auto& map=ownership_[size_t(c.y/N)*tiles_+size_t(c.x/N)];
            if(!map)map=std::make_unique<Ownership>();
            auto& owner=(*map)[size_t(c.y%N)*N+size_t(c.x%N)];
            if(!owner)owner=query()?1:-1;
            return owner>0;
        }
        // A column controls its material and four grid vertices. A vertex
        // on an edge belongs to both leaves, a corner to all four.
        struct Dirty {
            bool contact{};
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
        void SnapshotTrace(LeafList* changes){
            std::map<CellKey,Dirty> dirty;
            for(auto cell:patch.TakeSurfaceChanges()){
                for(auto y=std::max<int64_t>(0,cell.y-1)/N;y<cells_/N&&y<=(cell.y+1)/N;++y)
                    for(auto x=std::max<int64_t>(0,cell.x-1)/N;x<cells_/N&&x<=(cell.x+1)/N;++x)
                        dirty[{x,y}].Mark(int(cell.x-x*N),int(cell.y-y*N));
            }
            const auto touch=[&](int x,int y){
                if(x<0||y<0||x>=cells_/N||y>=cells_/N)return;
                if(patch.IsAsphalt({x*N+N/2,y*N+N/2})||patch.IsAsphalt({x*N,y*N})||
                   patch.IsAsphalt({x*N+N-1,y*N+N-1})||patch.IsAsphalt({x*N+N-1,y*N})||
                   patch.IsAsphalt({x*N,y*N+N-1}))dirty[{x,y}].contact=true;
            };
            drive.tirePrint.ContactPages(touch);
            if(trike)trike->tirePrint.ContactPages(touch);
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
                    const double h=VisibleRelief(v);
                    if(!old){
                        // On these planetary recipes the virgin surface is exactly Ground.
                        changed|=std::abs(h)>=.001||(patch.HandlingYard()&&Matter::YardTrench::Apron(v.x*Cell,v.y*Cell)<1.5);
                    }else{
                        const float value=float(Ground({v.x*Cell,v.y*Cell})+h);
                        changed|=std::abs(value-old->height[i])>=.001f;
                        next.height[i]=value;
                    }
                }
                for(int y=0;y<N;++y)for(auto mask=d.covers[y];mask;mask&=mask-1){
                    const int x=std::countr_zero(mask);
                    const CellKey cell{k.x*N+x,k.y*N+y};
                    const uint8_t kind=VisibleCover(cell);
                    changed|=kind!=(old?old->cover[y*N+x]:patch.InitialKind(cell));
                    next.cover[y*N+x]=kind;
                    next.touched[y]|=1u<<x;
                }
                if(!changed&&!d.contact)continue;
                if(!old)FillLeaf(k,next);
                if(next.substrate!=Matter::FieldMaterial::PlanetMarsh){
                    drive.tirePrint.Apply(next,old,&d.covers);
                    if(trike)trike->tirePrint.Apply(next,static_cast<const Leaf*>(nullptr),&d.covers);
                }
                municipalPrint.Apply(next,next.substrate==Matter::FieldMaterial::PlanetMarsh?old:nullptr,&d.covers);
                if(!changed&&(!next.print||(old&&next.print==old->print)))continue;
                auto leaf=std::make_shared<const Leaf>(std::move(next));
                leaves_[k]=leaf;
                if(changes)changes->push_back(std::move(leaf));
            }
        }
        std::map<Matter::SoilCellKey,std::shared_ptr<const Leaf>> leaves_;

        static double Background(const void* context,Matter::Tangent2 p){
            return static_cast<const Region*>(context)->Support(p);
        }
    public:
        std::vector<uint8_t> marine_;
        std::unique_ptr<RiverChart> river;
        std::set<CellKey> riverLeaves;
        const Key key;
        const WorldPoint up,east,north,anchor;
        Matter::SoilPatch patch{Cell,cells_,.01,cells_};
        Matter::SoilSurface soil{patch,20};
        Matter::SoilMobility mobility{patch,Matter::ReceptionMud};
        // Each chassis owns its suspension, wheel contacts and tread IDs.
        // The patch and its mobile parcels remain common to both drivers.
        std::unique_ptr<VehicleLab::AtcSoilDrive> trike;
        VehicleLab::AtcSoilDrive& TrikeDrive(){
            if(!trike){
                trike=std::make_unique<VehicleLab::AtcSoilDrive>(patch,Matter::ReceptionMud,0.,0.,0.);
                trike->BindMobility(mobility);
                trike->SetGroundQuery(this,[](const void* r,double x,double z,double){
                    return static_cast<const Region*>(r)->Support({x,z});
                },true);
                mobility.SetBackground(this,&Background);
            }
            return *trike;
        }
        void FinishPrints(){
            drive.tirePrint.Finish();municipalPrint.Finish();
            if(trike)trike->tirePrint.Finish();
        }
        double trenchDatum{};
        FourTraxPrint municipalPrint{true};
        VehicleLab::AtcSoilDrive drive{patch,Matter::ReceptionMud,0.,0.,0.};
        Region(Key k,const EarthAtlas& atlas,PlanetSurface surface,bool enableTiming=true,
               std::shared_ptr<const Sweni::Support> support={})
            :atlas_(atlas),surface_(surface),extent_(Width(k)),cells_(int64_t(extent_/Cell)),tiles_(size_t(extent_/2.)),
             recipes_(tiles_*tiles_),ownership_(tiles_*tiles_),key(k),up(Direction(k)),
             east(k==YardKey()?Yard::East():Unit(Cross(std::abs(up.y)<.9?WorldPoint{0,1,0}:WorldPoint{0,0,1},up))),
             north(Cross(east,up)),anchor(surface.body.center+up*Planet::Radius){
            if(support&&SweniFrame().contains(anchor-surface.body.center))support_=std::move(support);
            patch.LimitTransportToHalo(0);
            patch.SetMatterDomain([this](Matter::SoilCellKey cell)noexcept{
                return OwnsCell(cell);
            });
            // The gravel belongs to this location, even while another reach
            // is simulated. Only boundary recipes need 10 cm classification.
            const auto* works=KenogamiHasWorks()?&KenogamiSurvey::Works():nullptr;
            if(works&&(anchor-surface.body.center-works->center).Length()>100.)works=nullptr;
            const auto margin=[&](WorldPoint r){
                const auto v=r-works->center;
                return RiverChart::Lot({Dot(v,works->along),Dot(v,works->across)});
            };
            for(size_t z=0;z<tiles_;++z)for(size_t x=0;x<tiles_;++x){
                const auto p=Radial({(double(x)+.5)*2.,(double(z)+.5)*2.});
                const auto sample=atlas_.At(p);
                const auto index=z*tiles_+x;
                if(k==YardKey()&&Yard::Paved(2.*x+1.,2.*z+1.)){
                    recipes_[index]=Matter::FieldMaterial::Asphalt;continue;
                }
                recipes_[index]=EarthMatter::RecipeAt(p,sample);
                const double d=works?margin(p):INFINITY;
                if(d< -1.42){recipes_[index]=Matter::FieldMaterial::Gravel;continue;}
                if(sample.inferredLake)inferredLake_=true;
                if(sample.Depth()>0.f){
                    if(depths_.empty())depths_.resize(recipes_.size());
                    depths_[index]=sample.Depth();
                    if(sample.NativeWater()){
                        if(marine_.empty())marine_.resize(recipes_.size());
                        marine_[index]=1;
                    }
                    if(sample.Regional()&&lakeNodes_.empty()){
                        // Interpolate the metric profile between adjoining recipes.
                        // Mixed banks below still resolve individual 10 cm columns.
                        const size_t W=tiles_+1;
                        lakeNodes_.resize(W*W);
                        for(size_t j=0;j<W;++j)for(size_t i=0;i<W;++i)
                            lakeNodes_[j*W+i]=atlas_.At(Radial({2.*i,2.*j})).Depth();
                    }
                }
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
                const auto i=size_t(k.y/N)*tiles_+size_t(k.x/N);
                if(bankCells_[i])return EarthMatter::RecipeAt(Radial({(k.x+.5)*Cell,(k.y+.5)*Cell}),atlas_);
                return !banks_.empty()&&banks_[i]?(*banks_[i])[size_t(k.y%N)*N+size_t(k.x%N)]:recipes_[i];
            };
            patch.ConfigureProceduralField([this](int64_t x,int64_t z)noexcept{
                return recipes_[size_t(z)*tiles_+size_t(x)];
            },true,std::move(detail));
            // Ocean support triangles are already at the bed. Preserve
            // the water column for all contact queries without subtracting twice.
            if(!marine_.empty())patch.BindNativeBed([this](CellKey k){
                if(k.x<0||k.y<0||k.x>=cells_||k.y>=cells_)
                    return atlas_.At(Radial({(k.x+.5)*Cell,(k.y+.5)*Cell})).NativeWater();
                return marine_[size_t(k.y/N)*tiles_+size_t(k.x/N)]!=0;
            });
            if(inferredLake_||!depths_.empty()||!bankDepth_.empty())patch.BindDepth([this](CellKey k){
                if(inferredLake_||k.x<0||k.y<0||k.x>=cells_||k.y>=cells_)
                    return atlas_.At(Radial({(k.x+.5)*Cell,(k.y+.5)*Cell})).Depth();
                const auto i=size_t(k.y/N)*tiles_+size_t(k.x/N);
                if(!bankDepth_.empty())if(auto it=bankDepth_.find(i);it!=bankDepth_.end())
                    return it->second[(k.y%N)*N+k.x%N];
                if(depths_.empty()||depths_[i]==0.f)return 0.f;
                if(lakeNodes_.empty())return depths_[i];
                const size_t W=tiles_+1;
                const auto n=size_t(k.y/N)*W+size_t(k.x/N);
                const auto u=float((k.x%N+.5)/N),v=float((k.y%N+.5)/N);
                const float h=std::lerp(std::lerp(lakeNodes_[n],lakeNodes_[n+1],u),
                    std::lerp(lakeNodes_[n+W],lakeNodes_[n+W+1],u),v);
                return h>0.f?h:depths_[i];
            });
            if(SweniFrame().contains(anchor-surface.body.center)){
                patch.SetMarshDepth([this](CellKey k){
                    const auto p=SweniFrame().local(Radial({(k.x+.5)*Cell,(k.y+.5)*Cell}));
                    return p.norm()<80.?Sweni::mud(p):.60;
                });
            }
            if((anchor-surface.body.center-MacMac::Lip()).Length()<410.)
                patch.SetFieldDepth([this](Matter::SoilCellKey k,Matter::FieldMaterial m,double h){
                    return EarthMatter::Depth(Radial({(k.x+.5)*Cell,(k.y+.5)*Cell}),m,h);
                });
            if(Pavement::Near(surface.body,anchor,extent_*.71)){
                patch.SetCellField([this](Matter::SoilCellKey k,Matter::FieldMaterial base)noexcept{
                    const auto p=Radial({(k.x+.5)*Cell,(k.y+.5)*Cell});
                    return EarthMatter::Street(surface_.body.center+p,surface_.body,base);
                });
            }
            const auto kind=recipes_.front();
            const bool uniformTrace=(kind==Matter::FieldMaterial::PlanetSnow||kind==Matter::FieldMaterial::PlanetSand)
                &&std::all_of(recipes_.begin(),recipes_.end(),[kind](auto r){return r==kind;});
            // One chart can straddle both muds and the firm shoreline.
            // Wet and dry columns may share the same physical chart.
            using Material=Matter::FieldMaterial;
            const bool island=depths_.empty()&&bankDepth_.empty()&&enableTiming&&!uniformTrace&&
                std::any_of(recipes_.begin(),recipes_.end(),Matter::IslandMud)&&
                std::all_of(recipes_.begin(),recipes_.end(),[](auto r){
                    return Matter::IslandMud(r)||r==Material::Water;
                });
            if(k==YardKey()){
                patch.SetPlanetTrace(Material::PlanetMarsh);
                Yard::Install(patch);
            }else if(island){
                const bool marsh=std::find(recipes_.begin(),recipes_.end(),Material::PlanetMarsh)!=recipes_.end();
                patch.SetPlanetTrace(marsh?Material::PlanetMarsh:Material::PlanetMud);
            }else if(uniformTrace)patch.SetPlanetTrace(kind);
            // Cadence belongs to the changing surface, independently of
            // biome, road overlays and the native settlement model.
            timed_=enableTiming;
            if(!support_)surface_.LocalTriangles(anchor,extent_,[&](WorldPoint a,WorldPoint b,WorldPoint c){
                const auto x=Local(a),y=Local(b),z=Local(c);
                if(std::max({x.x,y.x,z.x})< -4.||std::min({x.x,y.x,z.x})>extent_+4.||
                   std::max({x.y,y.y,z.y})< -4.||std::min({x.y,y.y,z.y})>extent_+4.)return;
                const auto n=Cross(b-a,c-a);
                if(n.Length()<1.e-8)return;
                ground_->push_back({x,y,z,n,Dot(n,a-surface_.body.center)});
            });
            if(k==YardKey())trenchDatum=NativeGround({Matter::YardTrench::X,Matter::YardTrench::Z});
            soil.SetBackground(this,&Background);
            drive.BindMobility(mobility);
            drive.SetGroundQuery(this,[](const void* r,double x,double z,double){
                return static_cast<const Region*>(r)->Support({x,z});
            },true);
            mobility.SetBackground(this,&Background);
        }
        Region(const Region&)=delete;
        Region& operator=(const Region&)=delete;
        // Gnomonic tangent chart, locally metric independently of face or
        // latitude. The chart origin is its lower corner, not sea level.
        WorldPoint Radial(Matter::Tangent2 p)const{
            return Unit(up*Planet::Radius+east*(p.x-extent_*.5)+north*(p.y-extent_*.5))*Planet::Radius;
        }
        Matter::Tangent2 Local(WorldPoint world)const{
            const auto p=world-surface_.body.center;
            const double scale=Planet::Radius/Dot(p,up);
            return {Dot(p,east)*scale+extent_*.5,Dot(p,north)*scale+extent_*.5};
        }
        bool Owns(Matter::Tangent2 p)const{
            if(p.x<0.||p.x>=extent_||p.y<0.||p.y>=extent_)return false;
            const auto r=Radial(p);
            return Locate(r)==key&&EarthMatter::Technical(r,atlas_);
        }
        double Ground(Matter::Tangent2 p)const{
            if(key==YardKey()){
                const double d=Matter::YardTrench::Apron(p.x,p.y);
                if(d<=0.)return trenchDatum;
                if(d<1.5)return std::lerp(trenchDatum,NativeGround(p),d/1.5);
            }
            if(river&&river->flow.Works()&&river->Margin(river->Coordinates(p))<=-6.)
                return river->Ground(p,0.);
            const double h=NativeGround(p);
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
        // Mesh publication carries only native height + deformation.
        // Partition adds the bevel exactly once, after the soil cut.
        double Support(Matter::Tangent2 p)const{
            return Ground(p)+ReceptionGrid::UrbanWalkLift(surface_.body.center+Radial(p),surface_.body);
        }
        WorldPoint Position(Matter::Tangent2 p,double altitude)const{
            return surface_.body.center+Unit(Radial(p))*(Planet::Radius+altitude);
        }
        // Queue the old footprint too when another reach takes over the
        // same page. Native terrain and any moved earth are then restored.
        void QueueBanks(){
            for(int y=0;y<cells_/N;++y)for(int x=0;x<cells_/N;++x){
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
            patch.BindRiver({});patch.BindWater({});
            patch.BindNeighbour({});
            river.reset();
            timed_=beforeRiverTiming_;
        }
        void BindRiver(const RiverSite& site){
            const auto location=Local(surface_.body.center+site.center);
            const double a=Dot(site.along,east),b=Dot(site.along,north),len=std::hypot(a,b);
            river=std::make_unique<RiverChart>(location,Matter::Tangent2{a/len,b/len},site);
            patch.BindWater([this](CellKey k,double volume)->std::optional<double>{
                const auto p=river->Coordinates({(k.x+.5)*Cell,(k.y+.5)*Cell});
                if(!river->flow.Contains(p))return {};
                return river->flow.ExchangeWater(p,volume);
            });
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
            // Passive relaxation uses the publication clock. Contact,
            // ejection and parcel flight still use their real physical step.
            if(dt<=0.)return;
            patch.SettleWater(dt,[this](CellKey k){
                return Ground({(k.x+.5)*Cell,(k.y+.5)*Cell})+patch.SurfaceDelta(k);
            });
            const bool wasSettling=passiveStep_;
            passiveStep_=(river||timed_||(patch.IslandTrace()&&patch.WheelSettlement()))&&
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
            const bool printing=timed_&&(drive.tirePrint.Moving()||(trike&&trike->tirePrint.Moving()));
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
        uint8_t VisibleCover(CellKey k)const{
            if(key==YardKey()&&patch.WashBay(k)&&patch.NativeDepth(k)>.001)return 12u;
            return uint8_t(patch.SurfaceKind(k));
        }
        double VisibleRelief(CellKey v)const{
            const double h=soil.GridHeight(v);
            if(key==YardKey()&&patch.WashBay(v))return std::max(h,patch.WashLevel);
            // The native mesh is the air/water interface. Keep the lowered
            // hard floor in the contact solver only, including at tile seams.
            if(!marine_.empty()&&v.x>=0&&v.y>=0&&v.x<cells_&&v.y<cells_&&
               marine_[size_t(v.y/N)*tiles_+size_t(v.x/N)])return h;
            if(patch.WaterSurface(v))return std::max(0.,h);
            // The opaque slurry masks the submerged rut. Keep the displaced
            // banks and the true bed under the wheels. Test the four touching
            // columns so adjacent meshes agree even at a material boundary.
            if(h>=0.||!patch.IslandTrace())return h;
            for(int y=-1;y<=0;++y)for(int x=-1;x<=0;++x)
                if(patch.FieldAt({v.x+x,v.y+y})!=Matter::FieldMaterial::PlanetMarsh)return h;
            return std::max(-.02,h);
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
                l.height[y*(N+1)+x]=float(Ground({v.x*Cell,v.y*Cell})+VisibleRelief(v));
            }
            for(int y=0;y<N;++y)for(int x=0;x<N;++x){
                const CellKey cell{k.x*N+x,k.y*N+y};
                l.cover[y*N+x]=VisibleCover(cell);
                if(patch.HasEditedColumn(cell))l.touched[y]|=1u<<x;
            }
        }
        void Snapshot(LeafList* changes=nullptr){
            if(timed_){SnapshotTrace(changes);FinishPrints();return;}
            for(auto k:soil.AffectedPages(patch.TakeSurfaceChanges(),2)){
                if(k.x<0||k.y<0||k.x>=cells_/N||k.y>=cells_/N)continue;
                auto l=std::make_shared<Leaf>();
                FillLeaf(k,*l);
                // Same one-millimetre publication tolerance as CAPACITES.
                // Physical columns retain their full precision.
                if(auto it=leaves_.find(k);it!=leaves_.end()&&it->second->cover==l->cover){
                    float error=0.f;
                    for(size_t i=0;i<l->height.size();++i)error=std::max(error,std::abs(l->height[i]-it->second->height[i]));
                    if(error<.001f)continue;
                }
                const auto previous=leaves_.find(k);
                if(l->substrate!=Matter::FieldMaterial::PlanetMarsh){
                    drive.tirePrint.Apply(*l,previous==leaves_.end()?nullptr:previous->second.get());
                    if(trike)trike->tirePrint.Apply(*l,static_cast<const Leaf*>(nullptr));
                }
                municipalPrint.Apply(*l,l->substrate==Matter::FieldMaterial::PlanetMarsh&&previous!=leaves_.end()?
                    previous->second.get():nullptr);
                leaves_[k]=std::move(l);
                if(changes)changes->push_back(leaves_.at(k));
            }
            FinishPrints();
        }
        void ExposeBasin(LeafList& changes){
            auto& b=*patch.Basin();
            for(auto y=int(std::floor((b.z-b.Radius)/2.));y<int(std::ceil((b.z+b.Radius)/2.));++y)
                for(auto x=int(std::floor((b.x-b.Radius)/2.));x<int(std::ceil((b.x+b.Radius)/2.));++x){
                    CellKey k{x,y};
                    if(leaves_.contains(k))continue;
                    auto leaf=std::make_shared<Leaf>();
                    FillLeaf(k,*leaf);leaves_[k]=leaf;changes.push_back(leaf);
                }
        }
        const auto& Leaves()const{return leaves_;}
        bool Virgin()const{return patch.Edits().empty()&&mobility.MobileVolume()==0.;}
    };
private:
    std::map<Key,std::shared_ptr<Region>> regions_;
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
    Region* Ensure(Key k){
        auto it=regions_.find(k);
        if(it==regions_.end()){
            it=regions_.emplace(k,std::make_shared<Region>(k,atlas_,surface_,enableTiming_,support_)).first;
            auto* region=it->second.get();
            if(Lamar::population&&(region->anchor-surface_.body.center-traffic_->valley.up*Planet::Radius).Length()<30000.)
                region->patch.SetTraffic([region,traffic=traffic_](Matter::SoilCellKey cell){
                    return traffic->Work(region->Radial({(cell.x+.5)*Cell,(cell.y+.5)*Cell}));
                });
            auto* src=it->second.get();
            src->mobility.ConnectCharts([this,src](Matter::Tangent2 p){
                const auto at=src->Position(p,0.);
                Matter::Tangent2 q;
                if(auto* dst=Receiver(at,q))
                    return dst->Support(q)+dst->patch.SurfaceDelta(dst->patch.Key(q));
                return std::numeric_limits<double>::infinity();
            });
        }
        return it->second.get();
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
            if(it!=regions_.end()&&Idle(it->second)&&it->second->Virgin())regions_.erase(it);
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
        return r.get()!=active_&&r.use_count()==1&&r->mobility.Parcels().empty()&&
               !r->mobility.ActiveCells()&&!r->patch.PendingMobility()&&!r->patch.FlowingFilm();
    }
    void Prune(){
        for(auto i=working_.begin();i!=working_.end();){
            auto it=regions_.find(*i);
            const auto& r=it->second;
            if(!Idle(r)||r->patch.PendingSurface()||!r->riverLeaves.empty()){++i;continue;}
            if(r->Virgin()&&!Prepared(*i))regions_.erase(it);
            i=working_.erase(i);
        }
    }
public:
    EarthSoilAdmission(const EarthAtlas& atlas,PlanetSurface surface,bool enableTiming=true)
        :atlas_(atlas),surface_(surface),enableTiming_(enableTiming){
        if(Sweni::visit)support_=std::make_shared<Sweni::Support>(surface_);
    }
    const Sweni::Support* SweniGround()const{return support_.get();}
    void OpenYard(){Ensure(YardKey())->Snapshot();}
    struct Ripple {double x{},z{},age{},amplitude{};};
    std::array<Ripple,8> ripples{};
    unsigned nextRipple{};
    void DepositAsh(Matter::Tangent2 center,double volume){
        auto it=regions_.find(YardKey());
        if(it==regions_.end()||volume<=0.)return;
        auto& patch=it->second->patch;
        const double radius=std::cbrt(3.*volume/(.5*std::numbers::pi));
        const auto lo=patch.Key({center.x-radius,center.y-radius});
        const auto hi=patch.Key({center.x+radius,center.y+radius});
        const auto weight=[&](int64_t x,int64_t y){
            const double d=std::hypot((x+.5)*Cell-center.x,(y+.5)*Cell-center.y);
            return std::max(0.,1.-d/radius)*(.75+.5*Matter::FieldNoise(x,y,2.,71));
        };
        double sum=0.;
        for(auto y=lo.y;y<=hi.y;++y)for(auto x=lo.x;x<=hi.x;++x)sum+=weight(x,y);
        if(sum<=0.)return;
        Matter::SoilHistory ash{};ash.ashFraction=1.;
        for(auto y=lo.y;y<=hi.y;++y)for(auto x=lo.x;x<=hi.x;++x)
            patch.Deposit({x,y},{volume*weight(x,y)/(sum*Cell*Cell),ash});
        working_.insert(YardKey());
    }
    const Region* YardRegion()const{
        const auto it=regions_.find(YardKey());
        return it==regions_.end()?nullptr:it->second.get();
    }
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
        if(KenogamiHasWorks()){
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
        // The beach reception owns the surveyed work site. The generic
        // pilot (with its own stockpile) belongs to the river tests.
        if(KenoMode==KenoPass::Beach){
            if(flowing_)ReleaseRiver();
            return;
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
    Region* Activate(WorldPoint point,double height){
        active_=nullptr;
        const auto rel=point-surface_.body.center;
        if(std::isfinite(height)&&EarthMatter::Technical(rel,atlas_)){
            const auto key=Locate(rel);
            if(Prepared(key)&&!working_.contains(key))++reused_;
            active_=Ensure(key);
            working_.insert(key);
        }
        if(!landing_)SelectRiver(point,height);
        Prune();return active_;
    }
public:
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
        if(opticsChanged||!lastProbe_||delta>=2.||valid!=bool(active_)||(valid&&active_&&Locate(rel)!=active_->key)){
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
        const double depth=surface_.body.Altitude(eye)-active_->Support(p);
        if(!Mg2Refine(Cell,std::max(0.,depth),projection,1.))return {};
        const auto cell=active_->patch.Key(p);
        const Matter::SoilCellKey key{cell.x/20,cell.y/20};
        const auto& edits=active_->Leaves();
        if(auto i=edits.find(key);i!=edits.end())return i->second;
        // The water interface is already drawn by the native terrain.
        // Its submerged support never needs a moving 2 m cut.
        if(active_->patch.WaterSurface(cell))return {};
        if(previous&&previous->region==active_->key&&previous->key==key)return previous;
        auto leaf=std::make_shared<Leaf>();
        active_->FillLeaf(key,*leaf);
        return leaf;
    }
    std::shared_ptr<Region> Acquire(WorldPoint point){
        auto* region=Admit(point);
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
                if(region.key==YardKey())Ring(region,wet.point,.38+std::min(.85,wet.speed*.14));
                const auto k=region.patch.Key(wet.point);
                const double level=region.Support(wet.point)+region.patch.SurfaceDelta(k)+wet.depth;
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
    void JetWake(WorldPoint stern,WorldPoint across,double speed,double throttle){
        const auto up=surface_.body.Up(stern);
        const double force=std::clamp(speed/15.,0.,1.);
        for(double side:{-.43,.43})
            wakes_.push_back({stern+across*side,up,0.,.72, .35+force*.96,++seed_,3});
        wakes_.push_back({stern,up,0.,.26+.18*force,.12+force*(.4+.6*throttle),++seed_,2});
    }
    double dryingRate{1.};
    struct Cloud {
        WorldPoint position,velocity;
        Matter::SoilHistory history;
        double age,life,radius;
        uint32_t seed;
        unsigned effect{1}; // 1 wisps, 2 impact crown, 3 free-surface ring
    };
private:
    std::vector<Cloud> clouds_;
    std::shared_ptr<Region> poolSite_;
    double basinTime_{};
    bool bedPublished_{};
    void PoolStep(double dt){
        if(!poolSite_)return;
        auto& r=*poolSite_;
        auto& b=*r.patch.Basin();
        if(!b.Moving()){basinTime_=0.;return;}
        basinTime_+=dt;
        if(basinTime_<1./24.-1.e-9)return;
        const double elapsed=std::exchange(basinTime_,0.);
        b.Step(elapsed);
        Matter::SoilHistory water{};water.waterFraction=1.;
        int i=0;
        for(auto& o:b.outlets){
            const double angle=i++*b.Pitch;
            if(o.flow<.0001)continue;
            o.splashTime-=elapsed;
            if(o.splashTime>0.)continue;
            o.splashTime=o.torn?.055:.19;
            const double dx=std::sin(angle),dz=std::cos(angle);
            const double h=o.torn?.45*std::max(.0,b.Level()):b.Rim;
            const double speed=o.torn?std::sqrt(9.81*std::max(.0,b.Level())):1.;
            const auto lip=r.Position({b.x+4.07*dx,b.z+4.07*dz},b.base+h);
            const auto stream=r.east*dx+r.north*dz;
            clouds_.push_back({lip,stream*speed,water,0.,std::max(.12,std::sqrt(2.*h/9.81)),o.torn?.34:.18,++cloudSeed_,0});
            const double range=4.07+speed*std::sqrt(2.*h/9.81);
            const auto hit=r.Position({b.x+range*dx,b.z+range*dz},b.base+.035);
            clouds_.push_back({hit,r.up,water,0.,.32,o.torn?.75:.34,++cloudSeed_,2});
        }
    }
    uint32_t cloudSeed_{};
    Region* Receiver(WorldPoint at,Matter::Tangent2& local,WorldPoint probeOffset={}){
        const auto rel=at-surface_.body.center;
        if(!EarthMatter::Technical(rel,atlas_))return nullptr;
        const auto key=Locate(rel+probeOffset);
        auto& r=*Ensure(key);
        local=r.Local(at);
        // Metric chart cells and ownership seams can differ by half a cell.
        if(!r.patch.InMatterDomain(r.patch.Key(local))){
            bool found=false;
            for(int j=-1;j<=1&&!found;++j)for(int i=-1;i<=1;++i){
                Matter::Tangent2 q{local.x+i*Cell,local.y+j*Cell};
                if(r.patch.InMatterDomain(r.patch.Key(q))){local=q;found=true;break;}
            }
            if(!found)return nullptr;
        }
        working_.insert(key);
        return &r;
    }
    void Deliver(Region& src,const Matter::SoilMobility::Delivery& d){
        using Type=Matter::SoilMobility::Delivery::Type;
        auto p=d.parcel;
        const auto at=src.Position(p.p,p.height);
        const auto v=src.east*p.velocity.x+src.north*p.velocity.y+src.up*p.vertical;
        if(d.type==Type::Impact){
            const double force=std::clamp(v.Length()/11.,.45,1.5);
            const double radius=std::clamp(p.Radius()*10.*std::sqrt(force),.34,1.75);
            clouds_.push_back({at,src.up,p.history,0.,.48+.20*force,radius,++cloudSeed_,2});
            if(p.history.waterFraction>.01||src.patch.WaterDepth(src.patch.Key(p.p))>.01)
                Ring(src,p.p,radius);
            return;
        }
        Matter::Tangent2 q;
        // A cell centre may have crossed before the continuous position
        // reaches the seam. Probe ownership just beyond it, then localize
        // the actual position, preserving velocity, altitude and age.
        WorldPoint probe{};
        if(d.type==Type::Crossing&&Locate(at-surface_.body.center)==src.key){
            const auto horizontal=src.east*p.velocity.x+src.north*p.velocity.y;
            if(horizontal.Length()>1.e-9)probe=horizontal*(1.5*Cell/horizontal.Length());
        }
        if(auto* dst=Receiver(at,q,probe)){
            if(d.type==Type::Overlap){
                dst->patch.Deposit(dst->patch.Key(q),{p.volumeM3/(Cell*Cell),p.history});
                return;
            }
            if(dst!=&src){
                p.p=q;p.velocity={Dot(v,dst->east),Dot(v,dst->north)};
                p.vertical=Dot(v,dst->up);
                if(dst->mobility.ReceiveParcel(p))return;
            }
        }
        // Water or no owned column beyond the coast. Return to the last
        // valid column instead of silently deleting transported matter.
        src.patch.Deposit(src.patch.Key(d.fallback),{p.volumeM3/(Cell*Cell),p.history});
    }
public:
    const Region* PoolSite()const{return poolSite_.get();}
    // Walking collides with the cylinder. The ladder has a continuous
    // support ramp so the eye does not jump by a metre in one VR frame.
    WorldPoint PoolWalk(WorldPoint previous,WorldPoint proposed,double eyeHeight)const{
        if(!poolSite_||!NearBasin(proposed))return proposed;
        const auto& r=*poolSite_;const auto& b=*r.patch.Basin();
        const auto q=r.Local(proposed);
        const double a=q.x-b.x,c=q.y-b.z,d=std::hypot(a,c);
        if(d<1.e-6||d>4.8||d<3.2||b.outlets[b.Panel(q.x,q.y)].torn||
           (a<0.&&std::abs(c)<.30)||surface_.body.Altitude(previous)-eyeHeight>b.base+.98)return proposed;
        const auto old=r.Local(previous);
        const bool inside=b.Contains(old.x,old.y);
        const double limit=b.Radius+(inside?-.16:.16);
        if(inside?d<=limit:d>=limit)return proposed;
        return r.Position({b.x+a*limit/d,b.z+c*limit/d},surface_.body.Altitude(proposed));
    }
    bool NearBasin(WorldPoint p)const{
        return poolSite_&&std::abs(p.x-poolSite_->anchor.x)<48.&&std::abs(p.z-poolSite_->anchor.z)<48.&&
               std::abs(p.y-poolSite_->anchor.y)<150.;
    }
    bool InstallPool(){
        if(poolSite_)return true;
        if(!UrbanReception())return false;
        const auto o=Pavement::Origin(surface_.body);
        const auto center=surface_.RadialContact({o.x+UrbanServices::PoolX,surface_.body.center.y+Planet::Radius,o.z+UrbanServices::PoolZ});
        if(!center)return false;
        const auto key=Locate(*center-surface_.body.center);
        auto& r=*Ensure(key);
        auto q=r.Local(*center);
        q={std::round(q.x/Cell)*Cell,std::round(q.y/Cell)*Cell};
        for(double dx:{-4.2,4.2})for(double dz:{-4.2,4.2})
            if(!r.Owns({q.x+dx,q.y+dz}))return false;
        poolSite_=regions_.at(key);
        r.patch.SetBasin(q.x,q.y,r.Support(q));return true;
    }
    Region* Resolve(Region& src,Matter::Tangent2& q){
        if(src.patch.InMatterDomain(src.patch.Key(q)))return &src;
        return Receiver(src.Position(q,0.),q);
    }
    void Ring(const Region& region,Matter::Tangent2 point,double radius){
        const auto k=region.patch.Key(point);
        if(region.patch.InTrench(k)){
            if(region.patch.WaterDepth(k)<.001)return;
            const double x=point.x-Matter::YardTrench::X,z=point.y-Matter::YardTrench::Z;
            const double amp=std::clamp(radius*.032,.005,.046);
            for(auto& w:ripples)if(w.amplitude>0.&&w.age<.10&&std::hypot(w.x-x,w.z-z)<.62){
                w.amplitude=std::max(w.amplitude,amp);return;
            }
            ripples[nextRipple++%ripples.size()]={x,z,0.,amp};
            return;
        }
        const double level=region.Support(point)+region.patch.SurfaceDelta(k)+region.patch.WaterDepth(k);
        const auto at=region.Position(point,level+.013);
        Matter::SoilHistory h{};h.waterFraction=1.;
        clouds_.push_back({at,region.up,h,0.,.84,radius,++cloudSeed_,3});
    }
    void Mist(WorldPoint at,WorldPoint v,const Matter::SoilHistory& h,double duration,double radius){
        clouds_.push_back({at,v,h,0.,duration,radius,++cloudSeed_});
    }
    bool Launch(WorldPoint at,WorldPoint v,double volume,const Matter::SoilHistory& h){
        Matter::Tangent2 q;
        auto* r=Receiver(at,q);
        return r&&r->mobility.Supply(q,surface_.body.Altitude(at),{Dot(v,r->east),Dot(v,r->north)},
            Dot(v,r->up),volume,h,.21+.18*h.waterFraction,true);
    }
    template<class F> void VisitSpray(F&& emit)const{
        for(const auto& k:working_){
            const auto& r=*regions_.at(k);
            for(const auto& p:r.mobility.Parcels())if(p.crossChart){
                const auto v=r.east*p.velocity.x+r.north*p.velocity.y+r.up*p.vertical;
                emit(r.Position(p.p,p.height),v,p.history,p.flightAge,p.Radius(),uint32_t(p.id),0u);
            }
        }
        for(const auto& c:clouds_){
            const auto up=surface_.body.Up(c.position);
            const double a=c.age;
            if(c.effect>=2){emit(c.position,c.velocity,c.history,a/c.life,c.radius,c.seed,c.effect);continue;}
            const auto v=c.velocity-up*(a*(4.-2.8*c.history.snowFraction));
            emit(c.position+(v+c.velocity)*(.5*a),v,c.history,a/c.life,c.radius,c.seed,c.effect);
        }
    }
    const auto& Wakes()const{return wakes_;}
    void Tick(double dt,double elapsed=-1.){
        for(auto& wave:ripples)if(wave.amplitude>0.&&(wave.age+=dt)>=1.6)wave={};
        StepRiver(dt,elapsed<0.?dt:elapsed);
        std::erase_if(clouds_,[&](Cloud& c){c.age+=dt;return c.age>=c.life;});
        std::erase_if(wakes_,[&](Wake& w){w.age+=dt;return w.age>=w.life;});
        for(const auto& key:working_){
            const auto& region=regions_.at(key);
            if(Idle(region))continue;
            region->Tick(dt);
            WheelWater(*region,dt);
            stats_.passiveCells+=region->mobility.LastWork();
            stats_.snowTransfers+=region->mobility.LastSnowTransfers();
        }
        // Handoffs happen after every owner has advanced exactly once.
        for(const auto& key:working_){
            auto& src=*regions_.at(key);
            src.mobility.DrainDeliveries([&](const auto& transfer){Deliver(src,transfer);});
        }
        PoolStep(dt);
    }
    // Keep the persistent regions for revisits. Only current interactions,
    // material in motion and unsent changes are in the frame's working set.
    std::vector<std::shared_ptr<const Leaf>> SnapshotChanges(){
        std::vector<std::shared_ptr<const Leaf>> changes;
        for(const auto& key:working_){
            const auto& region=regions_.at(key);
            region->Publish(changes,stats_,region.get()==active_||region.use_count()>1);
        }
        if(poolSite_&&!bedPublished_&&poolSite_->patch.Basin()->Level()<=.002){
            poolSite_->ExposeBasin(changes);
            bedPublished_=true;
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
        for(const auto& [key,region]:regions_){
            const auto keys=surface_.Request(region->anchor,Width(key));
            if(std::none_of(keys.begin(),keys.end(),[&](auto k){return resident.contains(k);}))continue;
            for(const auto& [cell,leaf]:region->Leaves())visit(leaf);
        }
    }
    std::vector<std::shared_ptr<const Leaf>> Snapshot(WorldPoint viewer,double reach){
        std::vector<std::shared_ptr<const Leaf>> out;
        const auto p=surface_.body.Surface(viewer);
        for(auto& [key,region]:regions_){
            if((region->anchor-p).Length()>reach+Width(key))continue;
            region->Tick(0.);region->Snapshot();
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
    enum class PoolTool { Water, Sand, Wall };
    bool UsePoolTool(WorldPoint point,WorldPoint direction,PoolTool tool){
        if(!poolSite_||direction.Length()<1.e-6)return false;
        auto& r=*poolSite_;auto& b=*r.patch.Basin();
        const auto center=r.Position({b.x,b.z},b.base);
        if((center-point).Length()>27.)return false;
        const auto p=r.Local(point);
        direction=Unit(direction);
        const double dx=Dot(direction,r.east),dz=Dot(direction,r.north),dy=Dot(direction,r.up);
        const double h=surface_.body.Altitude(point)-b.base;
        if(tool==PoolTool::Wall){
            const int i=b.Wall(p.x,p.y,h,dx,dz,dy,22.);
            if(i<0)return false;
            b.Tear(i,!b.outlets[i].torn);
            working_.insert(r.key);
            return true;
        }
        if(dy>=-.001)return false;
        // Trace to the first free surface or raised sand bank. The stream
        // must clear the rim, even when aimed through the side of the pool.
        const bool water=tool==PoolTool::Water;
        for(double t=.0;t<=22.;t+=.05){
            const Matter::Tangent2 q{p.x+t*dx,p.y+t*dz};
            if(!b.Contains(q.x,q.y))continue;
            const auto k=r.patch.Key(q);
            const double ground=r.patch.SurfaceDelta(k);
            const double top=std::max(ground,b.Level());
            if(h+dy*t>top)continue;
            if(b.Wall(p.x,p.y,h,dx,dz,dy,t,true)>=0)return false;
            working_.insert(r.key);
            Matter::SoilHistory mix{};
            if(water){
                if(ground>=b.Rim)return false;
                b.Fill(.45);mix.waterFraction=1.;
            }else{
                mix.sandFraction=1.;
                // Compact kernel with zero slope at its edge. Renormalize at
                // the lining so the full shot is deposited on the hit side.
                std::vector<std::pair<Matter::SoilCellKey,double>> footprint;
                double sum=0.;
                for(int j=-12;j<=12;++j)for(int i=-12;i<=12;++i){
                    const Matter::SoilCellKey n{k.x+i,k.y+j};
                    const double u=1.-(i*i+j*j)/144.;
                    if(u<=0.||!r.patch.InsideBasin(n))continue;
                    footprint.emplace_back(n,u*u);sum+=u*u;
                }
                if(sum<=0.)return false;
                for(auto [n,w]:footprint)r.patch.Deposit(n,{.25*w/(sum*Cell*Cell),mix});
            }
            const auto hit=r.Position(q,b.base+top+.025);
            clouds_.push_back({hit,r.up,mix,0.,.37,.75,++cloudSeed_,2});
            // Visual droplets follow the very same ray as the metered dose.
            const auto span=hit-point;
            for(int i=0;i<8;++i)
                clouds_.push_back({point+span*(i/8.),span*5.,mix,0.,.19,.095,++cloudSeed_,0});
            return true;
        }
        return false;
    }
    bool StrikePool(const Region& src,Matter::Tangent2 a,double ha,Matter::Tangent2 c,double hc){
        if(!poolSite_||(poolSite_->anchor-src.anchor).Length()>80.)return false;
        auto& r=*poolSite_;auto& b=*r.patch.Basin();
        if(&src!=&r){a=r.Local(src.Position(a,ha));c=r.Local(src.Position(c,hc));}
        const int n=b.Wall(a.x,a.y,ha-b.base,c.x-a.x,c.y-a.y,hc-ha,1.,true);
        if(n<0)return false;
        b.Tear(n);working_.insert(r.key);return true;
    }
    bool Project(WorldPoint point,WorldPoint direction,bool snow){
        Matter::SoilHistory history{};
        if(snow)history.snowFraction=1.;else history.forgivingMudFraction=1.;
        return Project(point,direction,history);
    }
    bool Project(WorldPoint point,WorldPoint direction,const Matter::SoilHistory& history){
        auto* region=Admit(point);
        if(!region)return false;
        const auto p=region->Local(point);
        bool supplied=false;
        for(int i=0;i<4;++i)
            supplied|=region->mobility.Supply(p,surface_.body.Altitude(point),
                {10.*Dot(direction,region->east)+(i&1?.8:-.8),10.*Dot(direction,region->north)},
                10.*Dot(direction,region->up)+(i&2?.55:-.55),.008,history,.25,true);
        return supplied;
    }
    std::optional<WorldPoint> Floor(WorldPoint world)const{
        const auto rel=world-surface_.body.center;
        if(!EarthMatter::Technical(rel,atlas_))return {};
        const auto it=regions_.find(Locate(rel));if(it==regions_.end())return {};
        const auto& r=*it->second;const auto p=r.Local(world);
        if(!r.Owns(p))return {};
        double floor=r.soil.Height(p);
        if(auto* b=r.patch.Basin();b&&p.x<b->x&&std::abs(p.y-b->z)<.30){
            const double d=std::abs((b->x-p.x)-4.03);
            if(d<1.10)floor=std::max(floor,b->base+1.06*std::min(1.,(1.10-d)/.85));
        }
        return r.Position(p,floor);
    }
    // Read an existing column without admitting a patch or advancing time.
    std::optional<std::pair<double,double>> LakeColumn(WorldPoint point)const{
        const auto it=regions_.find(Locate(point-surface_.body.center));
        if(it==regions_.end())return {};
        const auto& r=*it->second;
        const auto p=r.Local(point);
        if(!r.Owns(p))return {};
        const auto k=r.patch.Key(p);
        return std::pair{r.Ground(p)+r.patch.SurfaceDelta(k),r.patch.WaterDepth(k)};
    }
    // The atlas cannot see a flood, a spill or a newly impounded channel.
    bool LocallyDry(WorldPoint point)const{
        const auto it=regions_.find(Locate(point-surface_.body.center));
        if(it==regions_.end())return true;
        const auto& r=*it->second;
        const auto k=r.patch.Key(r.Local(point));
        return r.patch.WaterDepth(k)<=0.;
    }
    // Prefer the surveyed river bank when a live reach owns the target.
    std::optional<EarthArrival> RiverArrival(WorldPoint target){
        const auto& body=surface_.body;
        if(!Activate(body.Surface(target),0.)||!flowing_)return {};
        const auto& c=*flowing_->river;
        if((body.Surface(target)-flowing_->Position(c.center,0.)).Length()>Side)return {};
        if(c.flow.Works()){
            const auto& w=KenogamiSurvey::Works();
            const auto at=c.Coordinates(flowing_->Local(target));
            if(!c.Touches(flowing_->Local(target),2.)&&RiverChart::Lot(at)>0.)return {};
            const auto site=Floor(body.center+w.Driver()),machine=Floor(body.center+w.Machine());
            if(!site||!machine||!LocallyDry(*site)||!LocallyDry(*machine))return {};
            return EarthArrival{*site,*machine,w.Right(),ArrivalVehicle::Municipal};
        }
        if(!c.Touches(flowing_->Local(target),2.))return {};
        const auto at=[&](double along){
            return Floor(flowing_->Position(c.Local({along,KenogamiSurvey::Parking}),0.));
        };
        const auto site=at(-KenogamiSurvey::Offset),quad=at(0.);
        if(!site||!quad||!LocallyDry(*site)||!LocallyDry(*quad))return {};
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
