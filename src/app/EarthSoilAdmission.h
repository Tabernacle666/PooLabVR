#pragma once
#include "EarthMatter.h"
#include "../core/UrbanServices.h"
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
                    }
                }
                for(int y=0;y<N;++y)for(auto mask=d.covers[y];mask;mask&=mask-1){
                    const int x=std::countr_zero(mask);
                    const CellKey cell{k.x*N+x,k.y*N+y};
                    const uint8_t kind=uint8_t(patch.SurfaceKind(cell));
                    changed|=kind!=(old?old->cover[y*N+x]:patch.InitialKind(cell));
                    next.cover[y*N+x]=kind;
                    next.touched[y]|=1u<<x;
                }
                if(!changed)continue;
                if(!old)FillLeaf(k,next);
                if(next.substrate!=Matter::FieldMaterial::PlanetMarsh)drive.tirePrint.Apply(next,old,&d.covers);
                municipalPrint.Apply(next,next.substrate==Matter::FieldMaterial::PlanetMarsh?old:nullptr,&d.covers);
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
        const Key key;
        const WorldPoint up,east,north,anchor;
        Matter::SoilPatch patch{Cell,Cells,.01,Cells};
        Matter::SoilSurface soil{patch,20};
        Matter::SoilMobility mobility{patch,Matter::ReceptionMud};
        FourTraxPrint municipalPrint{true};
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
            if(Pavement::Near(surface.body,anchor,Side*.71)){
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
            const bool island=!uniformTrace&&
                std::any_of(recipes_.begin(),recipes_.end(),Matter::IslandMud)&&
                std::all_of(recipes_.begin(),recipes_.end(),[](auto r){
                    return Matter::IslandMud(r)||r==Material::Water;
                });
            if(island){
                const bool marsh=std::find(recipes_.begin(),recipes_.end(),Material::PlanetMarsh)!=recipes_.end();
                patch.SetPlanetTrace(marsh?Material::PlanetMarsh:Material::PlanetMud);
            }else if(uniformTrace)patch.SetPlanetTrace(kind);
            // Cadence belongs to the changing surface, independently of
            // biome, road overlays and the native settlement model.
            timed_=enableTiming;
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
                return static_cast<const Region*>(r)->Support({x,z});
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
        // Mesh publication carries only native height + deformation.
        // Partition adds the bevel exactly once, after the soil cut.
        double Support(Matter::Tangent2 p)const{
            return Ground(p)+ReceptionGrid::UrbanWalkLift(surface_.body.center+Radial(p),surface_.body);
        }
        WorldPoint Position(Matter::Tangent2 p,double altitude)const{
            return surface_.body.center+Unit(Radial(p))*(Planet::Radius+altitude);
        }
        void Tick(double dt){
            // Passive relaxation uses the publication clock. Contact,
            // ejection and parcel flight still use their real physical step.
            if(dt<=0.)return;
            const bool wasSettling=passiveStep_;
            passiveStep_=timed_&&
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
            const bool leaving=held_&&!held;
            held_=held;
            const bool fresh=seenRevision_!=patch.SurfaceRevision();
            seenRevision_=patch.SurfaceRevision();
            if(fresh)++stats.changedFrames;
            if(!patch.PendingSurface()){changing_=false;drive.tirePrint.Finish();municipalPrint.Finish();return;}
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
            l.substrate=patch.FieldTile(k.x,k.y);
            l.key=k;l.region=key;l.center=surface_.body.center;l.up=up;l.east=east;l.north=north;
            // One geographic lookup per 2 m recipe instead of per triangle.
            const auto sample=atlas_.At(l.Mid()-l.center);
            l.biome=sample.biome;l.facies=sample.facies;
            for(int y=0;y<=N;++y)for(int x=0;x<=N;++x){
                const CellKey v{k.x*N+x,k.y*N+y};
                l.height[y*(N+1)+x]=float(Ground({v.x*Cell,v.y*Cell})+VisibleRelief(v));
            }
            for(int y=0;y<N;++y)for(int x=0;x<N;++x){
                const CellKey cell{k.x*N+x,k.y*N+y};
                l.cover[y*N+x]=uint8_t(patch.SurfaceKind(cell));
                if(patch.HasEditedColumn(cell))l.touched[y]|=1u<<x;
            }
        }
        void Snapshot(LeafList* changes=nullptr){
            if(timed_){SnapshotTrace(changes);drive.tirePrint.Finish();municipalPrint.Finish();return;}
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
                    drive.tirePrint.Apply(*l,previous==leaves_.end()?nullptr:previous->second.get());
                municipalPrint.Apply(*l,l->substrate==Matter::FieldMaterial::PlanetMarsh&&previous!=leaves_.end()?
                    previous->second.get():nullptr);
                leaves_[k]=std::move(l);
                if(changes)changes->push_back(leaves_.at(k));
            }
            drive.tirePrint.Finish();municipalPrint.Finish();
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
        if(it==regions_.end()){
            it=regions_.emplace(k,std::make_shared<Region>(k,atlas_,surface_,enableTiming_)).first;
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
        const double depth=surface_.body.Altitude(eye)-active_->Support(p);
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
    void Tick(double dt){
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
        auto* region=Admit(point);
        if(!region)return false;
        const auto p=region->Local(point);
        Matter::SoilHistory history{};
        if(snow)history.snowFraction=1.;else history.forgivingMudFraction=1.;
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
    Region* Active()const{return active_;}
    size_t ResidentRegions()const{return regions_.size();}
};
inline EarthSoilAdmission* ActivePlanetSoil=nullptr;
}
