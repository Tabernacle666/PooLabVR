#pragma once
#include "EarthMatter.h"
#include "SoilIntervals.h"
#include "EarthGust.h"
#include "EarthApproach.h"
#include "../core/Mg2Error.h"
#include "TraceCadence.h"
#include <bit>
#include "SoilMobility.h"
#include "VehicleBigRedSoil.h"
#include "../core/PlanetSurface.h"
#include <compare>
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
    using Galleries=std::map<Matter::SoilCellKey,Matter::SoilIntervals>;
    struct Leaf {
        std::shared_ptr<const Galleries> cuts;
        const Matter::SoilIntervals* Column(int x,int y)const{
            if(!cuts)return nullptr;
            const auto i=cuts->find({key.x*20+x,key.y*20+y});
            return i==cuts->end()?nullptr:&i->second;
        }
        Key region;
        Matter::SoilCellKey key;
        WorldPoint center,up,east,north;
        std::array<float,441> height{};
        // Positive snow relief only. Keep the unfiltered heights immutable.
        std::array<uint32_t,21> snowBank{};
        void MarkBank(int x,int y,bool raised){
            const auto bit=1u<<x;
            if(raised)snowBank[y]|=bit;else snowBank[y]&=~bit;
        }
        bool Bank(int x,int y)const{return (snowBank[y]&(1u<<x))!=0;}
        double Crest(int x,int y)const{
            const int i=y*21+x;
            const double h=height[i];
            if(!Bank(x,y))return h;
            // Binomial smoothing along the ridge, not across the rut.
            // On shared edges only the common edge samples are used.
            const auto along=[&](int dx,int dy){
                if(!Bank(x-dx,y-dy)||!Bank(x+dx,y+dy))return h;
                const int stride=dy*21+dx;
                return (height[i-stride]+2.*h+height[i+stride])*.25;
            };
            if(!x||x==20)return !y||y==20?h:along(0,1);
            if(!y||y==20)return along(1,0);
            const bool horizontal=Bank(x-1,y)&&Bank(x+1,y);
            const bool vertical=Bank(x,y-1)&&Bank(x,y+1);
            if(!horizontal)return vertical?along(0,1):h;
            if(!vertical)return along(1,0);
            const double u=along(1,0),v=along(0,1);
            return std::abs(u-h)<std::abs(v-h)?u:v;
        }
        std::array<uint8_t,400> cover{};
        Matter::FieldMaterial substrate{};
        uint8_t biome{};
        EarthFacies facies{};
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
        std::shared_ptr<std::vector<GroundTriangle>> ground_=std::make_shared<std::vector<GroundTriangle>>();
        static constexpr size_t RecipeSide=size_t(Side/2.);
        std::array<Matter::FieldMaterial,RecipeSide*RecipeSide> recipes_{};
        using CellKey=Matter::SoilCellKey;
        static constexpr int N=20;
        static_assert(RecipeSide*N==Cells);
        bool timed_{},changing_{},held_{};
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
            if(!timed_)return query();
            if(c.x<0||c.y<0||c.x>=Cells||c.y>=Cells)return false;
            auto& map=ownership_[size_t(c.y/N)*RecipeSide+size_t(c.x/N)];
            if(!map)map=std::make_unique<Ownership>();
            auto& owner=(*map)[size_t(c.y%N)*N+size_t(c.x%N)];
            if(!owner)owner=query()?1:-1;
            return owner>0;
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
                    const double h=VisibleRelief(v);
                    if(!old){
                        // On these planetary recipes the virgin surface is exactly Ground.
                        changed|=std::abs(h)>=.001;
                    }else{
                        const float value=float(Ground({v.x*Cell,v.y*Cell})+h);
                        changed|=std::abs(value-old->height[i])>=.001f;
                        next.height[i]=value;
                        next.MarkBank(x,y,h>0.&&patch.FieldAt(v)==Matter::FieldMaterial::PlanetSnow);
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
                if(next.substrate!=Matter::FieldMaterial::PlanetMarsh){
                    drive.tirePrint.Apply(next,old,&d.covers);
                    if(municipalPrint)municipalPrint->Apply(next,static_cast<const Leaf*>(nullptr),&d.covers);
                    if(trike)trike->tirePrint.Apply(next,static_cast<const Leaf*>(nullptr));
                }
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
        Galleries tunnels;
        std::set<CellKey> excavated;
        // Machine tyre state is absent on ordinary ATV-only charts.
        std::unique_ptr<FourTraxPrint> municipalPrint;
        FourTraxPrint& MachineTracks(){
            if(!municipalPrint)municipalPrint=std::make_unique<FourTraxPrint>();
            return *municipalPrint;
        }
        static bool Cavity(const void* ctx,Matter::Tangent2 p,double z,double& floor,double& roof){
            const auto& r=*static_cast<const Region*>(ctx);
            auto i=r.tunnels.find(r.patch.Key(p));
            if(i==r.tunnels.end())return false;
            const double h=r.soil.Height(p);
            const auto gap=i->second.Space(h,z);
            floor=gap.floor;roof=gap.roof;
            return floor<h;
        }
        void Changed(CellKey k){
            drive.SetCavityQuery(tunnels.empty()?nullptr:&Cavity);
            if(trike)trike->SetCavityQuery(tunnels.empty()?nullptr:&Cavity);
            for(auto y=std::max<int64_t>(0,k.y-1)/N;y<Cells/N&&y<=(k.y+1)/N;++y)
            for(auto x=std::max<int64_t>(0,k.x-1)/N;x<Cells/N&&x<=(k.x+1)/N;++x)
                excavated.insert({x,y});
        }
        double Bore(CellKey k,double lo,double hi,double top,double room){
            if(!(room>0&&lo<top&&hi>lo)||!patch.InMatterDomain(k))return 0.;
            auto& c=tunnels[k];
            const auto amount=c.Cut(lo,hi,top,room);
            if(amount>0)Changed(k);
            else if(c.air.empty())tunnels.erase(k);
            return amount;
        }
        double Backfill(CellKey k,double level,double depth){
            auto i=tunnels.find(k);
            if(i==tunnels.end())return 0.;
            auto& c=i->second;
            const double put=c.Fill(level,depth);
            if(put>0)Changed(k);
            if(c.air.empty()){
                tunnels.erase(i);
                if(tunnels.empty()){
                    drive.SetCavityQuery(nullptr);
                    if(trike)trike->SetCavityQuery(nullptr);
                }
            }
            return put;
        }
        Matter::AirSpan Space(Matter::Tangent2 p,double level)const{
            const double top=soil.Height(p);
            if(!tunnels.empty()){
                const auto i=tunnels.find(patch.Key(p));
                if(i!=tunnels.end())return i->second.Space(top,level);
            }
            return {top,Matter::SoilIntervals::sky};
        }
        bool Lower(Matter::Tangent2 p,double level)const{
            if(tunnels.empty())return false;
            const auto i=tunnels.find(patch.Key(p));
            if(i==tunnels.end())return false;
            const auto top=soil.Height(p);
            return i->second.Space(top,level).floor<top;
        }
        void Capture(CellKey k,Leaf& l)const{
            if(tunnels.empty()){l.cuts.reset();return;}
            auto snap=std::make_shared<Galleries>();
            for(auto x=k.x*N-1;x<=(k.x+1)*N;++x){
                auto i=tunnels.lower_bound({x,k.y*N-1});
                while(i!=tunnels.end()&&i->first.x==x&&i->first.y<=(k.y+1)*N){
                    snap->insert(*i);++i;
                }
            }
            l.cuts=snap->empty()?nullptr:snap;
        }
        void PublishCuts(LeafList& changes){
            for(auto k:excavated){
                auto l=std::make_shared<Leaf>();
                auto& previous=leaves_[k];
                if(previous)*l=*previous;else FillLeaf(k,*l);
                Capture(k,*l);
                previous=l;
                changes.push_back(l);
            }
            excavated.clear();
        }
        const Key key;
        const WorldPoint up,east,north,anchor;
        Matter::SoilPatch patch{Cell,Cells,.01,Cells};
        Matter::SoilSurface soil{patch,20};
        Matter::SoilMobility mobility{patch,Matter::ReceptionMud};
        VehicleLab::AtcSoilDrive drive{patch,Matter::ReceptionMud,0.,0.,0.};
        Region(Key k,const EarthAtlas& atlas,PlanetSurface surface,bool enableTiming=true)
            :atlas_(atlas),surface_(surface),key(k),up(Direction(k)),
             east(Unit(Cross(std::abs(up.y)<.9?WorldPoint{0,1,0}:WorldPoint{0,0,1},up))),
             north(Cross(east,up)),anchor(surface.body.center+up*Planet::Radius){
            patch.LimitTransportToHalo(0);
            patch.SetMatterDomain([this](Matter::SoilCellKey cell)noexcept{
                return OwnsCell(cell);
            });
            for(size_t z=0;z<RecipeSide;++z)for(size_t x=0;x<RecipeSide;++x){
                const auto p=Radial({(double(x)+.5)*2.,(double(z)+.5)*2.});
                const auto material=EarthMatter::RecipeAt(p,atlas_);
                recipes_[z*RecipeSide+x]=material;
            }
            patch.ConfigureProceduralField([this](int64_t x,int64_t z)noexcept{
                return recipes_[size_t(z)*RecipeSide+size_t(x)];
            },true);
            const auto kind=recipes_.front();
            timed_=enableTiming&&(kind==Matter::FieldMaterial::PlanetSnow||kind==Matter::FieldMaterial::PlanetSand)
                &&std::all_of(recipes_.begin(),recipes_.end(),[kind](auto r){return r==kind;});
            // One chart can straddle both muds and the firm shoreline.
            // Wet and dry columns may share the same physical chart.
            using Material=Matter::FieldMaterial;
            const bool island=enableTiming&&!timed_&&
                std::any_of(recipes_.begin(),recipes_.end(),Matter::IslandMud)&&
                std::all_of(recipes_.begin(),recipes_.end(),[](auto r){
                    return Matter::IslandMud(r)||r==Material::Water;
                });
            if(island){
                const bool marsh=std::find(recipes_.begin(),recipes_.end(),Material::PlanetMarsh)!=recipes_.end();
                patch.SetPlanetTrace(marsh?Material::PlanetMarsh:Material::PlanetMud);
                timed_=true;
            }else if(timed_)patch.SetPlanetTrace(kind);
            surface_.LocalTriangles(anchor,Side,[&](WorldPoint a,WorldPoint b,WorldPoint c){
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
        // Each chassis owns its suspension, wheel contacts and tread IDs.
        // The patch and its mobile parcels remain common to both drivers.
        std::unique_ptr<VehicleLab::AtcSoilDrive> trike;
        VehicleLab::AtcSoilDrive& TrikeDrive(){
            if(!trike){
                trike=std::make_unique<VehicleLab::AtcSoilDrive>(patch,Matter::ReceptionMud,0.,0.,0.);
                if(!tunnels.empty())trike->SetCavityQuery(&Cavity);
                trike->BindMobility(mobility);
                trike->SetGroundQuery(this,[](const void* r,double x,double z,double){
                    return static_cast<const Region*>(r)->Ground({x,z});
                },true);
                mobility.SetBackground(this,&Background);
            }
            return *trike;
        }
        void FinishTracks(){
            if(municipalPrint)municipalPrint->Finish();
            drive.tirePrint.Finish();
            if(trike)trike->tirePrint.Finish();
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
            return Locate(r)==key&&EarthMatter::Technical(r,atlas_);
        }
        double Ground(Matter::Tangent2 p)const{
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
        void Tick(double dt){
            // Only marsh levelling uses the publication clock. Contact,
            // ejection and parcel flight still use their real physical step.
            if(dt<=0.)return;
            const bool wasSettling=passiveStep_;
            passiveStep_=patch.IslandTrace()&&patch.WheelSettlement()&&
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
            if(!excavated.empty())PublishCuts(changes);
            const bool leaving=held_&&!held;
            held_=held;
            const bool fresh=seenRevision_!=patch.SurfaceRevision();
            seenRevision_=patch.SurfaceRevision();
            if(fresh)++stats.changedFrames;
            if(!patch.PendingSurface()){changing_=false;FinishTracks();return;}
            // Finalize any unsampled tail on the first quiet frame or departure.
            // Until then the patch retains a union of keys, never old meshes.
            const bool take=!timed_||leaving||!fresh||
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
        void FillLeaf(CellKey k,Leaf& l)const{
            if(!tunnels.empty())Capture(k,l);
            l.substrate=patch.FieldTile(k.x,k.y);
            l.key=k;l.region=key;l.center=surface_.body.center;l.up=up;l.east=east;l.north=north;
            // One geographic lookup per 2 m recipe instead of per triangle.
            const auto sample=atlas_.At(l.Mid()-l.center);
            l.biome=sample.biome;l.facies=sample.facies;
            for(int y=0;y<=N;++y)for(int x=0;x<=N;++x){
                const CellKey v{k.x*N+x,k.y*N+y};
                const double relief=VisibleRelief(v);
                l.height[y*(N+1)+x]=float(Ground({v.x*Cell,v.y*Cell})+relief);
                l.MarkBank(x,y,relief>0.&&patch.FieldAt(v)==Matter::FieldMaterial::PlanetSnow);
            }
            for(int y=0;y<N;++y)for(int x=0;x<N;++x)
                l.cover[y*N+x]=uint8_t(patch.SurfaceKind({k.x*N+x,k.y*N+y}));
        }
        void Snapshot(LeafList* changes=nullptr){
            if(timed_){SnapshotTrace(changes);FinishTracks();return;}
            for(auto k:soil.AffectedPages(patch.TakeSurfaceChanges(),2)){
                if(k.x<0||k.y<0||k.x>=Cells/N||k.y>=Cells/N)continue;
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
                if(l->substrate!=Matter::FieldMaterial::PlanetMarsh)
                {
                    drive.tirePrint.Apply(*l,previous==leaves_.end()?nullptr:previous->second.get());
                    if(municipalPrint)municipalPrint->Apply(*l,static_cast<const Leaf*>(nullptr));
                    if(trike)trike->tirePrint.Apply(*l,static_cast<const Leaf*>(nullptr));
                }
                leaves_[k]=std::move(l);
                if(changes)changes->push_back(leaves_.at(k));
            }
            FinishTracks();
        }
        const auto& Leaves()const{return leaves_;}
        bool Virgin()const{return tunnels.empty()&&excavated.empty()&&patch.Edits().empty()&&mobility.MobileVolume()==0.;}
    };
private:
    std::map<Key,std::shared_ptr<Region>> regions_;
    Region* active_{};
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
    Region* Ensure(Key k){
        auto it=regions_.find(k);
        if(it==regions_.end())it=regions_.emplace(k,std::make_shared<Region>(k,atlas_,surface_,enableTiming_)).first;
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
               !r->mobility.ActiveCells()&&!r->patch.PendingMobility();
    }
    void Prune(){
        for(auto i=working_.begin();i!=working_.end();){
            auto it=regions_.find(*i);
            const auto& r=it->second;
            if(!Idle(r)||r->patch.PendingSurface()){++i;continue;}
            if(r->Virgin()&&!Prepared(*i))regions_.erase(it);
            i=working_.erase(i);
        }
    }
public:
    EarthSoilAdmission(const EarthAtlas& atlas,PlanetSurface surface,bool enableTiming=true)
        :atlas_(atlas),surface_(surface),enableTiming_(enableTiming){}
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
    Region* Activate(WorldPoint point,double height){
        active_=nullptr;
        const auto rel=point-surface_.body.center;
        if(std::isfinite(height)&&EarthMatter::Technical(rel,atlas_)){
            const auto key=Locate(rel);
            if(Prepared(key)&&!working_.contains(key))++reused_;
            active_=Ensure(key);
            working_.insert(key);
        }
        Prune();return active_;
    }
public:
    Region* Admit(WorldPoint point){return Activate(point,Clearance(point));}
    void Update(WorldPoint viewer,const EarthApproach& view={},WorldPoint motion={}){
        // Re-evaluate even when stationary: a head turn moves the ground
        // footprint. Water under the viewer does not exclude land ahead.
        const auto delta=lastProbe_?(viewer-*lastProbe_).Length():0.;
        // A final sub-stride move can cross a chart boundary or a coast.
        // Acquire() can also have selected a different chart for a vehicle.
        const auto rel=viewer-surface_.body.center;
        const bool valid=rel.Length()>0.&&EarthMatter::Technical(rel,atlas_);
        if(!lastProbe_||delta>=2.||valid!=bool(active_)||(valid&&active_&&Locate(rel)!=active_->key)){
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
        if(active_->patch.FieldAt(cell)==Matter::FieldMaterial::Water)return {};
        if(previous&&previous->region==active_->key&&previous->key==key)return previous;
        auto leaf=std::make_shared<Leaf>();
        active_->FillLeaf(key,*leaf);
        return leaf;
    }
    std::shared_ptr<Region> Acquire(WorldPoint point,bool follower=false){
        if(follower){
            // Keep the player's active chart and the projector focus intact.
            const auto rel=point-surface_.body.center;
            if(!EarthMatter::Technical(rel,atlas_)||!std::isfinite(Clearance(point)))return {};
            const auto key=Locate(rel);
            Ensure(key);working_.insert(key);
            return regions_.at(key);
        }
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
    struct Powder {
        WorldPoint origin,up,velocity;
        double age,life,width,grain,gravity;
        uint32_t seed,count;
        WorldPoint Center()const{return origin+velocity*age-up*(gravity*age*age*.5);}
    };
    std::vector<Powder> powder_;
    std::vector<Wake> wakes_;
    uint32_t seed_{};
    void WheelPowder(Region& region,VehicleLab::AtcSoilDrive& drive,WorldPoint eye){
        auto wheels=std::exchange(drive.snowSpray,VehicleLab::SnowWheels{});
        if(std::none_of(wheels.begin(),wheels.end(),[](const auto& w){return w.swept>0.&&w.travel>0.;}))return;
        const auto& rig=drive.setup;
        const auto rear=VehicleLab::RearPowder(wheels);
        const auto source=[&](const VehicleLab::SnowContact& w){
            return region.Position(w.point,region.Ground(w.point)+region.patch.SurfaceDelta(region.patch.Key(w.point)));
        };
        const auto tail=source(rear);
        const auto emit=[&](const VehicleLab::SnowContact& w,WorldPoint at){
            if(w.duration<=0.||w.travel<=0.||w.swept<=0.)return;
            // A full packet samples one tread cavity. Stochastic rounding
            // preserves small emissions; each group is three fines + one clump.
            const double cavity=rig.treadPitchM*w.width*rig.treadShearDepthM;
            if(cavity<=0.)return;
            const auto id=++powderSeed_;
            constexpr unsigned groups=64/4;
            const unsigned count=4*unsigned(groups*std::min(1.,w.swept/cavity)+EarthGust::Random(id));
            if(!count)return;
            const auto up=region.up;
            const auto back=region.east*w.back.x+region.north*w.back.y;
            const double speed=w.travel/w.duration;
            // Ejection height is bounded by the wheel radius. No material
            // leaves the simulated column for this optical representation.
            const double lift=std::min(speed,std::sqrt(2.*rig.gravity*w.radius));
            const double flight=2.*lift/rig.gravity;
            powder_.push_back({at+up*rig.treadShearDepthM,up,(back+up)*lift,
                0.,flight,w.width,rig.treadShearDepthM,rig.gravity,id,count});
        };
        if((eye-tail).Length()>30.)emit(rear,tail);
        else for(const auto& w:wheels)if(w.swept>0.&&w.travel>0.)emit(w,source(w));
    }
    uint32_t powderSeed_{};
    void WheelWater(Region& region,VehicleLab::AtcSoilDrive& drive,double dt){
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
    const auto& Wakes()const{return wakes_;}
    const auto& PowderClouds()const{return powder_;}
    void Tick(double dt,WorldPoint eye={}){
        std::erase_if(powder_,[&](Powder& w){w.age+=dt;return w.age>=w.life;});
        std::erase_if(wakes_,[&](Wake& w){w.age+=dt;return w.age>=w.life;});
        for(const auto& key:working_){
            const auto& region=regions_.at(key);
            if(Idle(region))continue;
            region->Tick(dt);
            WheelPowder(*region,region->drive,eye);
            if(region->trike)WheelPowder(*region,*region->trike,eye);
            WheelWater(*region,region->drive,dt);
            if(region->trike)WheelWater(*region,*region->trike,dt);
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
            region->Publish(changes,stats_,region.get()==active_||region.use_count()>1);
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
            const auto keys=surface_.Request(region->anchor,Side);
            if(std::none_of(keys.begin(),keys.end(),[&](auto k){return resident.contains(k);}))continue;
            for(const auto& [cell,leaf]:region->Leaves())visit(leaf);
        }
    }
    std::vector<std::shared_ptr<const Leaf>> Snapshot(WorldPoint viewer,double reach){
        std::vector<std::shared_ptr<const Leaf>> out;
        const auto p=surface_.body.Surface(viewer);
        for(auto& [key,region]:regions_){
            if((region->anchor-p).Length()>reach+Side)continue;
            region->Tick(0.);region->Snapshot();
            for(auto& [k,l]:region->Leaves())if((l->Mid()-p).Length()<=reach)out.push_back(l);
        }
        return out;
    }
    Region* Resolve(Region& src,Matter::Tangent2& q){
        if(src.patch.InMatterDomain(src.patch.Key(q)))return &src;
        const auto at=src.Position(q,0.);
        const auto id=Locate(at-surface_.body.center);
        if(id==src.key)return nullptr;
        auto target=Acquire(at,true);
        if(!target)return nullptr;
        q=target->Local(at);
        return target->patch.InMatterDomain(target->patch.Key(q))?target.get():nullptr;
    }
    void Mist(WorldPoint at,double life,double radius){
        wakes_.push_back({at,surface_.body.Up(at),0.,life,radius,++seed_,2});
    }
    bool Launch(WorldPoint at,WorldPoint v,double volume,const Matter::SoilHistory& h){
        auto r=Acquire(at,true);
        if(!r)return false;
        auto q=r->Local(at);
        const double level=surface_.body.Altitude(at);
        if(r->Lower(q,level))return false;
        return r->mobility.Supply(q,level,{Dot(v,r->east),Dot(v,r->north)},Dot(v,r->up),volume,h,.21);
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
    bool Blocked(WorldPoint from,WorldPoint to,double eyes)const{
        const auto center=surface_.body.center;
        const double z=surface_.body.Altitude(from);
        const auto at=[&](WorldPoint p){
            const auto it=regions_.find(Locate(p-center));
            if(it==regions_.end())return Matter::AirSpan{-Matter::SoilIntervals::sky,Matter::SoilIntervals::sky};
            const auto& r=*it->second;
            return r.Space(r.Local(p),z);
        };
        if(!active_||active_->tunnels.empty())return false;
        const auto gap=at(to);
        if(gap.roof-gap.floor<eyes)return true;
        return gap.floor>z&&at(from).floor<=z;
    }
    std::optional<WorldPoint> Floor(WorldPoint world)const{
        const auto rel=world-surface_.body.center;
        if(!EarthMatter::Technical(rel,atlas_))return {};
        const auto it=regions_.find(Locate(rel));if(it==regions_.end())return {};
        const auto& r=*it->second;const auto p=r.Local(world);
        if(!r.Owns(p))return {};
        return r.Position(p,r.Space(p,surface_.body.Altitude(world)).floor);
    }
    template<class F> void VisitRegions(F visit)const{for(const auto& entry:regions_)visit(*entry.second);}
    Region* Active()const{return active_;}
    size_t ResidentRegions()const{return regions_.size();}
};
inline EarthSoilAdmission* ActivePlanetSoil=nullptr;
}
