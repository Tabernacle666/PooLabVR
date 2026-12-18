#pragma once
#include "EarthMatter.h"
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
    struct Leaf {
        Key region;
        Matter::SoilCellKey key;
        WorldPoint center,up,east,north;
        std::array<float,441> height{};
        std::array<uint8_t,400> cover{};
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
        std::set<Matter::SoilCellKey> touched_;
        std::map<Matter::SoilCellKey,std::shared_ptr<const Leaf>> leaves_;

        static double Background(const void* context,Matter::Tangent2 p){
            return static_cast<const Region*>(context)->Ground(p);
        }
    public:
        const Key key;
        const WorldPoint up,east,north,anchor;
        Matter::SoilPatch patch{Cell,Cells,.01,Cells};
        Matter::SoilSurface soil{patch,20};
        Matter::SoilMobility mobility{patch,Matter::ReceptionMud};
        VehicleLab::AtcSoilDrive drive{patch,Matter::ReceptionMud,0.,0.,0.};
        Region(Key k,const EarthAtlas& atlas,PlanetSurface surface)
            :atlas_(atlas),surface_(surface),key(k),up(Direction(k)),
             east(Unit(Cross(std::abs(up.y)<.9?WorldPoint{0,1,0}:WorldPoint{0,0,1},up))),
             north(Cross(east,up)),anchor(surface.body.center+up*Planet::Radius){
            patch.LimitTransportToHalo(0);
            patch.SetMatterDomain([this](Matter::SoilCellKey cell)noexcept{
                return Owns({(double(cell.x)+.5)*Cell,(double(cell.y)+.5)*Cell});
            });
            for(size_t z=0;z<RecipeSide;++z)for(size_t x=0;x<RecipeSide;++x){
                const auto p=Radial({(double(x)+.5)*2.,(double(z)+.5)*2.});
                recipes_[z*RecipeSide+x]=EarthMatter::Technical(p,atlas_)?
                    EarthMatter::RecipeAt(p,atlas_):Matter::FieldMaterial::Asphalt;
            }
            patch.ConfigureProceduralField([this](int64_t x,int64_t z)noexcept{
                return recipes_[size_t(z)*RecipeSide+size_t(x)];
            });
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
            mobility.Step(dt);
            CollectChanges();
        }
        void CollectChanges(){
            const auto changed=soil.AffectedPages(patch.TakeSurfaceChanges(),2);
            for(auto k:changed)if(k.x>=0&&k.y>=0&&k.x<Cells/20&&k.y<Cells/20)touched_.insert(k);
        }
        void Snapshot(std::vector<std::shared_ptr<const Leaf>>* changes=nullptr){
            for(auto k:touched_){
                auto l=std::make_shared<Leaf>();
                l->key=k;l->region=key;l->center=surface_.body.center;l->up=up;l->east=east;l->north=north;
                // The contact query is the single altitude authority, including
                // at the radial native triangle boundary. Never fall to sea level.
                for(int y=0;y<=20;++y)for(int x=0;x<=20;++x){
                    const Matter::SoilCellKey v{k.x*20+x,k.y*20+y};
                    l->height[y*21+x]=float(Ground({v.x*Cell,v.y*Cell})+soil.GridHeight(v));
                }
                for(int y=0;y<20;++y)for(int x=0;x<20;++x)
                    l->cover[y*20+x]=uint8_t(patch.SurfaceKind({k.x*20+x,k.y*20+y}));
                // Same one-millimetre publication tolerance as CAPACITES.
                // Physical columns retain their full precision.
                if(auto it=leaves_.find(k);it!=leaves_.end()&&it->second->cover==l->cover){
                    float error=0.f;
                    for(size_t i=0;i<l->height.size();++i)error=std::max(error,std::abs(l->height[i]-it->second->height[i]));
                    if(error<.001f)continue;
                }
                leaves_[k]=std::move(l);
                if(changes)changes->push_back(leaves_.at(k));
            }
            touched_.clear();
        }
        const auto& Leaves()const{return leaves_;}
        bool Virgin()const{return patch.Edits().empty()&&mobility.MobileVolume()==0.;}
    };
private:
    std::map<Key,std::shared_ptr<Region>> regions_;
    Region* active_{};
    std::optional<WorldPoint> lastProbe_;
    void Prune(){
        for(auto it=regions_.begin();it!=regions_.end();)
            if(it->second.get()!=active_&&it->second.use_count()==1&&it->second->Virgin())it=regions_.erase(it);else ++it;
    }
public:
    EarthSoilAdmission(const EarthAtlas& atlas,PlanetSurface surface):atlas_(atlas),surface_(surface){}
    // Admission is demand-driven. Altitude is relative to the native relief
    // (not sea level), so the same check works on Everest and at either pole.
    Region* Admit(WorldPoint point){
        active_=nullptr;
        const auto rel=point-surface_.body.center;
        if(rel.Length()>0.&&EarthMatter::Technical(rel,atlas_)){
            const auto floor=surface_.RadialContact(point);
            if(floor&&std::abs(surface_.body.Altitude(point)-surface_.body.Altitude(*floor))<=15.){
                const auto key=Locate(rel);
                auto it=regions_.find(key);
                if(it==regions_.end())it=regions_.emplace(key,std::make_shared<Region>(key,atlas_,surface_)).first;
                active_=it->second.get();
            }
        }
        Prune();return active_;
    }
    void Update(WorldPoint viewer){
        if(lastProbe_&&(viewer-*lastProbe_).Length()<2.)return;
        lastProbe_=viewer;
        active_=nullptr;Prune();
    }
    std::shared_ptr<Region> Acquire(WorldPoint point){
        auto* region=Admit(point);
        return region?regions_.at(region->key):nullptr;
    }
    void Tick(double dt){
        for(auto& [key,region]:regions_)
            if(region.get()==active_||region.use_count()>1||region->mobility.MobileVolume()>0.||region->mobility.ActiveCells())
                region->Tick(dt);
    }
    // A vehicle may leave a chart between the last wheel contact and this
    // frame. Drain it too, even when it no longer needs a mobility step.
    std::vector<std::shared_ptr<const Leaf>> SnapshotChanges(){
        std::vector<std::shared_ptr<const Leaf>> changes;
        for(auto& [key,region]:regions_){
            region->CollectChanges();
            region->Snapshot(&changes);
        }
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
    bool Project(WorldPoint point,WorldPoint direction,bool snow){
        auto region=Acquire(point);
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
        const auto it=regions_.find(Locate(rel));if(it==regions_.end())return {};
        const auto& r=*it->second;const auto p=r.Local(world);
        if(!r.Owns(p))return {};
        return r.Position(p,r.soil.Height(p));
    }
    Region* Active()const{return active_;}
    size_t ResidentRegions()const{return regions_.size();}
};
inline EarthSoilAdmission* ActivePlanetSoil=nullptr;
}
