#pragma once
#include "EarthMatter.h"
#include "EarthApproach.h"
#include "../core/Mg2Error.h"
#include "HandlingYard.h"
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
        Matter::FieldMaterial substrate{};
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
    // One physical Bercomac in the shared yard. A captured packet leaves
    // ballistic flight exactly once and waits for the belt's available flow.
    struct Auger {
        struct Frame {WorldPoint root,side,ahead,up;};
        Frame pose{};
        bool active{};
        double volume{};
        Matter::SoilHistory mix{};
        bool Catch(WorldPoint a,WorldPoint b,const Matter::MudParcel& p){
            if(!active||volume+p.volumeM3>.035)return false;
            // BRC_ROOT is 212 mm above the scraper. Test only the exposed
            // half of the rotating drum, between the two steel cheeks.
            const auto origin=pose.root+pose.ahead*.60+pose.up*.037;
            const auto start=a-origin,travel=b-a;
            const double radius=p.Radius();
            double enter=0.,leave=1.;
            const auto slab=[&](WorldPoint axis,double low,double high){
                const double x=Dot(start,axis),dx=Dot(travel,axis);
                if(std::abs(dx)<1.e-10)return x>=low&&x<=high;
                double u=(low-x)/dx,v=(high-x)/dx;
                if(u>v)std::swap(u,v);
                enter=std::max(enter,u);leave=std::min(leave,v);
                return enter<=leave;
            };
            if(!slab(pose.side,-.6096,.6096)||!slab(pose.ahead,0.,.242+radius))return false;
            const double y=Dot(start,pose.up),z=Dot(start,pose.ahead);
            const double dy=Dot(travel,pose.up),dz=Dot(travel,pose.ahead);
            const double t=std::clamp(-(y*dy+z*dz)/std::max(1.e-16,dy*dy+dz*dz),enter,leave);
            if(std::hypot(y+t*dy,z+t*dz)>.242+radius)return false;
            mix=Matter::MixSoilHistory(mix,volume,p.history,p.volumeM3);
            volume+=p.volumeM3;
            return true;
        }
    } auger;
    class Region {
        const EarthAtlas& atlas_;
        PlanetSurface surface_;
        // Index local support triangles so a wheel does not scan the entire track.
        std::vector<std::vector<size_t>> groundBins_;
        int Bin(double x)const{return std::clamp(int(x/4.),0,int(extent_/4.)-1);}
        std::shared_ptr<std::vector<GroundTriangle>> ground_=std::make_shared<std::vector<GroundTriangle>>();
        const double extent_;
        const int64_t cells_;
        const size_t tiles_;
        std::vector<Matter::FieldMaterial> recipes_;
        using CellKey=Matter::SoilCellKey;
        static constexpr int N=20;

        bool timed_{},changing_{},held_{};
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
            if(!timed_)return query();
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
                    const uint8_t kind=Cover(cell);
                    changed|=kind!=(old?old->cover[y*N+x]:patch.InitialKind(cell));
                    next.cover[y*N+x]=kind;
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
            return static_cast<const Region*>(context)->Ground(p);
        }
    public:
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
                    return static_cast<const Region*>(r)->Ground({x,z});
                },true);
                mobility.SetBackground(this,&Background);
            }
            return *trike;
        }
        FourTraxPrint municipalPrint{true};
        VehicleLab::AtcSoilDrive drive{patch,Matter::ReceptionMud,0.,0.,0.};
        Region(Key k,const EarthAtlas& atlas,PlanetSurface surface,bool enableTiming=true)
            :atlas_(atlas),surface_(surface),extent_(Width(k)),cells_(int64_t(extent_/Cell)),
             tiles_(size_t(extent_/2.)),recipes_(tiles_*tiles_),ownership_(tiles_*tiles_),key(k),up(Direction(k)),
             east(k==YardKey()?Yard::East():Unit(Cross(std::abs(up.y)<.9?WorldPoint{0,1,0}:WorldPoint{0,0,1},up))),
             north(Cross(east,up)),anchor(surface.body.center+up*Planet::Radius){
            patch.LimitTransportToHalo(0);
            patch.SetMatterDomain([this](Matter::SoilCellKey cell)noexcept{
                return OwnsCell(cell);
            });
            for(size_t z=0;z<tiles_;++z)for(size_t x=0;x<tiles_;++x){
                const auto p=Radial({(double(x)+.5)*2.,(double(z)+.5)*2.});
                const auto material=EarthMatter::RecipeAt(p,atlas_);
                recipes_[z*tiles_+x]=(!Playfield::enabled&&k==YardKey()&&Yard::Paved(x*2.+1.,z*2.+1.))||material==Matter::FieldMaterial::Water?
                    Matter::FieldMaterial::Asphalt:material;
            }
            patch.ConfigureProceduralField([this](int64_t x,int64_t z)noexcept{
                return recipes_[size_t(z)*tiles_+size_t(x)];
            },true);
            const auto kind=recipes_.front();
            timed_=enableTiming&&(kind==Matter::FieldMaterial::PlanetSnow||kind==Matter::FieldMaterial::PlanetSand)
                &&std::all_of(recipes_.begin(),recipes_.end(),[kind](auto r){return r==kind;});
            // One chart can straddle both muds and the firm shoreline.
            // Asphalt here is the existing off-domain placeholder.
            using Material=Matter::FieldMaterial;
            const bool island=enableTiming&&!timed_&&
                std::any_of(recipes_.begin(),recipes_.end(),Matter::IslandMud)&&
                std::all_of(recipes_.begin(),recipes_.end(),[](auto r){
                    return Matter::IslandMud(r)||r==Material::Asphalt;
                });
            if(k==YardKey()){
                patch.SetPlanetTrace(Material::PlanetMarsh);
                timed_=true;
                Yard::Install(patch);
            }else if(Playfield::enabled&&Playfield::Near(anchor-surface_.body.center,65.)){
                patch.SetPlanetTrace(Material::PlanetMarsh);timed_=enableTiming;
            }else if(island){
                const bool marsh=std::find(recipes_.begin(),recipes_.end(),Material::PlanetMarsh)!=recipes_.end();
                patch.SetPlanetTrace(marsh?Material::PlanetMarsh:Material::PlanetMud);
                timed_=true;
            }else if(timed_)patch.SetPlanetTrace(kind);
            if(Playfield::enabled&&Playfield::Near(anchor-surface_.body.center,100.))
                groundBins_.resize(size_t(extent_/4.)*size_t(extent_/4.));
            surface_.LocalTriangles(anchor,extent_,[&](WorldPoint a,WorldPoint b,WorldPoint c){
                const auto x=Local(a),y=Local(b),z=Local(c);
                if(std::max({x.x,y.x,z.x})< -4.||std::min({x.x,y.x,z.x})>extent_+4.||
                   std::max({x.y,y.y,z.y})< -4.||std::min({x.y,y.y,z.y})>extent_+4.)return;
                const auto n=Cross(b-a,c-a);
                if(n.Length()<1.e-8)return;
                if(!groundBins_.empty()){
                    for(int j=Bin(std::min({x.y,y.y,z.y}));j<=Bin(std::max({x.y,y.y,z.y}));++j)
                        for(int i=Bin(std::min({x.x,y.x,z.x}));i<=Bin(std::max({x.x,y.x,z.x}));++i)
                            groundBins_[size_t(j)*size_t(extent_/4.)+size_t(i)].push_back(ground_->size());
                }
                ground_->push_back({x,y,z,n,Dot(n,a-surface_.body.center)});
            });
            patch.SetWaterGround([this](Matter::Tangent2 p){return Ground(p);});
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
            const auto d=Radial(p)*(1./Planet::Radius);
            const auto* bin=groundBins_.empty()?nullptr:&groundBins_[size_t(Bin(p.y))*size_t(extent_/4.)+size_t(Bin(p.x))];
            for(size_t i=0;i<(bin?bin->size():ground_->size());++i){
                const auto& tri=(*ground_)[bin?(*bin)[i]:i];
                if(!tri.Contains(p))continue;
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
        void Tick(double dt,Auger* intake=nullptr){
            // Marsh and yard pile levelling share the publication clock.
            // Contact, ejection and flight keep their physical step.
            if(dt<=0.)return;
            const bool wasSettling=passiveStep_;
            passiveStep_=patch.IslandTrace()&&patch.WheelSettlement()&&
                (mobility.ActiveCells()||patch.WaterMoving()||patch.PendingMobility()||!mobility.Parcels().empty());
            Matter::SoilMobility::Intercept intercept;
            if(intake&&intake->active)intercept=[this,intake](const Matter::MudParcel& p,Matter::Tangent2 to,double h){
                return intake->Catch(Position(p.p,p.height),Position(to,h),p);
            };
            mobility.SampleContactImpacts(intake?4u:0u);
            if(passiveStep_){
                settleElapsed_+=dt;
                const bool due=cadence_.Due(std::llround((patch.TimeS()+dt)*1.e9),!wasSettling);
                mobility.Step(dt,due?std::exchange(settleElapsed_,0.):0.,intercept);
            }else{
                settleElapsed_=0.;
                mobility.Step(dt,dt,intercept);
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
        uint8_t Cover(CellKey c)const{
            if((patch.HasWaterEdits()||patch.HandlingYard())&&patch.WaterDepth(c)>.0005)return 10;
            return uint8_t(patch.SurfaceKind(c));
        }
        double VisibleRelief(CellKey v)const{
            const double h=soil.GridHeight(v);
            if(patch.HasWaterEdits()){
                double depth=0.;
                for(int y=-1;y<=0;++y)for(int x=-1;x<=0;++x)
                    depth+=patch.WaterDepth({v.x+x,v.y+y});
                return h+.25*depth;
            }
            // The opaque slurry masks the submerged rut. Keep the displaced
            // banks and the true bed under the wheels. Test the four touching
            // columns so adjacent meshes agree even at a material boundary.
            if(Playfield::enabled||h>=0.||!patch.IslandTrace())return h;
            if(patch.HandlingYard()&&v.x>=590&&v.x<=690&&v.y>=590&&v.y<=690)
                return std::max(-.025,h);
            for(int y=-1;y<=0;++y)for(int x=-1;x<=0;++x)
                if(patch.FieldAt({v.x+x,v.y+y})!=Matter::FieldMaterial::PlanetMarsh)return h;
            return std::max(-.02,h);
        }
        void FillLeaf(CellKey k,Leaf& l)const{
            l.substrate=patch.FieldTile(k.x,k.y);
            l.key=k;l.region=key;l.center=surface_.body.center;l.up=up;l.east=east;l.north=north;
            for(int y=0;y<=N;++y)for(int x=0;x<=N;++x){
                const CellKey v{k.x*N+x,k.y*N+y};
                l.height[y*(N+1)+x]=float(Ground({v.x*Cell,v.y*Cell})+VisibleRelief(v));
            }
            for(int y=0;y<N;++y)for(int x=0;x<N;++x)
                l.cover[y*N+x]=Cover({k.x*N+x,k.y*N+y});
        }
        void Snapshot(LeafList* changes=nullptr){
            if(timed_){SnapshotTrace(changes);drive.tirePrint.Finish();municipalPrint.Finish();return;}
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
                if(l->substrate!=Matter::FieldMaterial::PlanetMarsh)
                    drive.tirePrint.Apply(*l,previous==leaves_.end()?nullptr:previous->second.get());
                municipalPrint.Apply(*l,l->substrate==Matter::FieldMaterial::PlanetMarsh&&previous!=leaves_.end()?
                    previous->second.get():nullptr);
                leaves_[k]=std::move(l);
                if(changes)changes->push_back(leaves_.at(k));
            }
            drive.tirePrint.Finish();municipalPrint.Finish();
        }
        const auto& Leaves()const{return leaves_;}
        bool Virgin()const{return !patch.HasWaterEdits()&&patch.Edits().empty()&&mobility.MobileVolume()==0.;}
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
               !r->mobility.ActiveCells()&&!r->patch.PendingMobility()&&!r->patch.WaterMoving();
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
    // Sample the resident basin without taking the active vehicle chart.
    const Region& YardRegion()const{return *regions_.at(YardKey());}
    void OpenYard(){
        const auto k=YardKey();
        if(regions_.contains(k))return;
        auto region=std::make_shared<Region>(k,atlas_,surface_,true);
        region->Snapshot();
        regions_.emplace(k,std::move(region));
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
        const bool land=rel.Length()>0.&&EarthMatter::Technical(rel,atlas_);
        if(!lastProbe_||delta>=2.||land!=bool(active_)||(land&&active_&&Locate(rel)!=active_->key)){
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
                                           const std::shared_ptr<const Leaf>& previous={},Region* region=nullptr)const{
        if(!region)region=active_;
        if(!region||!(projection>0.))return {};
        const auto p=region->Local(eye);
        if(!region->Owns(p))return {};
        const double depth=surface_.body.Altitude(eye)-region->Ground(p);
        if(!Mg2Refine(Cell,std::max(0.,depth),projection,1.))return {};
        const auto cell=region->patch.Key(p);
        const Matter::SoilCellKey key{cell.x/20,cell.y/20};
        const auto& edits=region->Leaves();
        if(auto i=edits.find(key);i!=edits.end())return i->second;
        if(previous&&previous->region==region->key&&previous->key==key)return previous;
        auto leaf=std::make_shared<Leaf>();
        region->FillLeaf(key,*leaf);
        return leaf;
    }
    std::shared_ptr<Region> Acquire(WorldPoint point){
        auto* region=Admit(point);
        return region?regions_.at(region->key):nullptr;
    }
    // Visual carriers are short lived and hold no physical volume. One cloud
    // per packet/event, independent of the number of grains in the shader.
    struct Cloud {
        WorldPoint position,velocity;
        Matter::SoilHistory history;
        double age,life,radius;
        uint32_t seed;
        unsigned effect{Matter::Wisp};
    };
private:
    std::vector<Cloud> clouds_;
    uint32_t cloudSeed_{};
    // Strictly visual budget shared by both views. Reserve room for the
    // primary emissions even during simultaneous shovel / blower impacts.
    static constexpr size_t SecondaryLimit=288,CloudLimit=448;
    void AddCloud(const Cloud& c){
        if(clouds_.size()<CloudLimit)clouds_.push_back(c);
    }
    void Tyres(Region& region,VehicleLab::AtcSoilDrive& drive){
        for(auto& contact:drive.spray){
            if(!std::exchange(contact.pending,false))continue;
            const auto p=contact.point;
            const auto up=region.up;
            const auto top=region.Position(p,region.soil.Height(p)+contact.depth+.025);
            const auto motion=region.east*contact.direction.x+region.north*contact.direction.y;
            const double wet=contact.depth>.001?std::clamp(std::sqrt(contact.depth/.06),.24,1.):1.;
            Scatter(top,up,motion*(-1.),contact.material,contact.speed*wet);
            if(std::exchange(contact.wake,false))
                Ring(region,p,std::clamp(.34+contact.speed*.105,.38,1.85)*wet);
        }
    }
    Region* Receiver(WorldPoint at,Matter::Tangent2& local,WorldPoint probeOffset={}){
        const auto rel=at-surface_.body.center;
        if(!EarthMatter::Technical(rel,atlas_))return nullptr;
        const auto key=Locate(rel+probeOffset);
        auto it=regions_.find(key);
        if(it==regions_.end())it=regions_.emplace(key,std::make_shared<Region>(key,atlas_,surface_,enableTiming_)).first;
        auto& r=*it->second;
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
            if(p.fromGun){
                // Let the spray cover the first MT2 redistribution. The
                // same weighted colour drives mist, flakes and droplets.
                const double w=p.supplyFootprintM;
                const auto drift=(v-src.up*Dot(v,src.up))*.035+src.up*(1.05+w*.55);
                AddCloud({at,drift,p.history,0.,.34+.14*w,w*.83,++cloudSeed_});
            }
            const double speed=v.Length();
            const double force=std::clamp(speed/11.,.2,1.5);
            const double radius=std::clamp(p.Radius()*5.*std::sqrt(force),.06,.78);
            if(p.fromBlower)
                AddCloud({at,src.up,p.history,0.,.20+.28*std::sqrt(radius),radius,++cloudSeed_,Matter::Crown});
            // Before deposition the exposed layer may be entirely different
            // from the incoming packet. It supplies the secondary splash.
            if(d.receiver||!p.fromBlower){
                const auto tangent=v-src.up*Dot(v,src.up);
                Scatter(at,src.up,tangent*(1./std::max(1.,tangent.Length())),d.receiver?*d.receiver:p.history,
                        std::clamp(speed*std::sqrt(radius)*.55,.6,5.));
            }
            if(p.history.waterFraction>.01||(d.receiver&&d.receiver->waterFraction>.01))
                Ring(src,p.p,std::clamp(radius*2.,.21,1.65));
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
                dst->patch.Deposit(dst->patch.Key(q),{p.volumeM3/(Cell*Cell),p.history},p.fromGun);
                return;
            }
            if(dst!=&src){
                p.p=q;p.velocity={Dot(v,dst->east),Dot(v,dst->north)};
                p.vertical=Dot(v,dst->up);
                if(dst->mobility.ReceiveBlower(p))return;
            }
        }
        // Water or no owned column beyond the coast. Return to the last
        // valid column instead of silently deleting transported matter.
        src.patch.Deposit(src.patch.Key(d.fallback),{p.volumeM3/(Cell*Cell),p.history},p.fromGun);
    }
public:
    // Visual energy follows tread speed (including spin) or tool / impact
    // speed. Gravity sets the sheet lifetime. r is seconds for effects 4..7.
    void Scatter(WorldPoint at,WorldPoint up,WorldPoint direction,const Matter::SoilHistory& h,double speed){
        if(speed<.18||clouds_.size()>=SecondaryLimit)return;
        const double u=std::min(speed,32.);
        const auto burst=[&](unsigned kind,double horizontal,double lift,double life=0.){
            const double seconds=life>0.?life:2.*lift/9.81;
            AddCloud({at,direction*horizontal+up*lift,h,0.,seconds,seconds,++cloudSeed_,kind});
        };
        if(h.waterFraction+h.snowFraction>=.5||
           h.sandFraction+h.gravelFraction+h.dryEarthFraction+h.grassFraction+h.mossFraction<.5){
            const double flow=h.waterFraction>=.5?1.:h.snowFraction>=.5?.90:.81;
            // At speed more of the spray rises vertically. The horizontal
            // component saturates as the tread sheds the sheet.
            burst(Matter::Sheet,(.25+9.*std::tanh(u/14.))*flow,(.48+.50*u)*flow);
        }else if(h.grassFraction+h.mossFraction>=.5){
            burst(Matter::Chips,.16+.145*u,.42+.118*u);
        }else{
            burst(Matter::Dust,.18+.072*u,.24+.055*u,.54+.035*std::min(17.,u));
            if(h.gravelFraction>=.5){
                // Hash instead of modulo: seven simultaneous tyres should
                // not lock into the same stone cadence.
                if(((cloudSeed_*2654435761u)>>28)<2u)
                    burst(Matter::Pebble,.31*u,.68+.21*u);
            }else if(h.dryEarthFraction>=.5)
                burst(Matter::Chips,.22*u,.45+.18*u);
        }
    }
    void Footstep(WorldPoint ground,WorldPoint back,double speed){
        const auto it=regions_.find(Locate(ground-surface_.body.center));
        if(it==regions_.end())return;
        const auto& r=*it->second;
        const auto p=r.Local(ground);
        const auto k=r.patch.Key(p);
        const auto water=r.patch.WaterDepth(k);
        const auto c=r.patch.Read(k);
        if(water<=.001&&c.thicknessM<=0.)return;
        const auto at=r.Position(p,r.soil.Height(p)+water+.018);
        Scatter(at,r.up,back,Matter::ExposedMatter(r.patch,c,water),std::clamp(speed*.36,.4,1.6));
        if(water>.001)Ring(r,p,std::clamp(.24+.12*speed,.28,.72));
    }
    void Ring(const Region& region,Matter::Tangent2 point,double radius){
        if(clouds_.size()>=SecondaryLimit)return;
        const auto depth=region.patch.WaterDepth(region.patch.Key(point));
        if(depth<=.0005)return;
        const double level=region.soil.Height(point)+depth;
        const auto at=region.Position(point,level+.006);
        Matter::SoilHistory h{};h.waterFraction=1.;
        // Sixteen two-bit shore distances, sampled once at birth in the
        // same tangent basis as the shader. No waves across dry pavement.
        const auto up=region.up;
        const auto east=Unit(Cross(up,std::abs(up.y)<.9?WorldPoint{0,1,0}:WorldPoint{1,0,0}));
        const auto north=Cross(east,up);
        uint32_t mask=0;
        for(unsigned i=0;i<16;++i){
            const double a=(i+.5)*std::numbers::pi/8.;
            const auto dir=east*std::cos(a)+north*std::sin(a);
            const double dx=Dot(dir,region.east),dy=Dot(dir,region.north);
            unsigned extent=0;
            for(unsigned j=1;j<=3;++j){
                const double d=radius*(j-.65)/3.;
                if(region.patch.WaterDepth(region.patch.Key({point.x+dx*d,point.y+dy*d}))<=.0005)break;
                extent=j;
            }
            mask|=extent<<(i*2);
        }
        if(mask)AddCloud({at,up,h,0.,.44+radius*.58,radius,mask,Matter::Ripple});
    }
    void Mist(WorldPoint at,WorldPoint v,const Matter::SoilHistory& h,double duration,double radius){
        if(h.grassFraction+h.mossFraction>=.5){
            const auto up=surface_.body.Up(at);
            const auto drift=v-up*Dot(v,up);
            Scatter(at,up,drift*(1./std::max(1.,drift.Length())),h,std::max(.8,v.Length()));
        }else AddCloud({at,v,h,0.,duration,radius,++cloudSeed_});
    }
    bool Launch(WorldPoint at,WorldPoint v,double volume,const Matter::SoilHistory& h,bool shovel=false){
        Matter::Tangent2 q;
        auto* r=Receiver(at,q);
        return r&&r->mobility.Supply(q,surface_.body.Altitude(at),{Dot(v,r->east),Dot(v,r->north)},
            Dot(v,r->up),volume,h,.21+.18*h.waterFraction,true,shovel);
    }
    template<class F> void VisitSpray(F&& emit)const{
        unsigned clods=0;
        for(const auto& k:working_){
            const auto& r=*regions_.at(k);
            for(const auto& p:r.mobility.Parcels()){
                if(!p.fromBlower){
                    if(p.wheel||p.volumeM3<1.e-7||clods>=96)continue;
                    ++clods;
                }
                const auto v=r.east*p.velocity.x+r.north*p.velocity.y+r.up*p.vertical;
                emit(r.Position(p.p,p.height),v,p.history,p.flightAge,p.Radius(),uint32_t(p.id),p.fromBlower?Matter::Flight:Matter::Clod);
            }
        }
        for(const auto& c:clouds_){
            const double a=c.age;
            if(c.effect!=Matter::Wisp){emit(c.position,c.velocity,c.history,a/c.life,c.radius,c.seed,c.effect);continue;}
            const auto up=surface_.body.Up(c.position);
            const auto v=c.velocity-up*(a*(4.-2.8*c.history.snowFraction));
            emit(c.position+(v+c.velocity)*(.5*a),v,c.history,a/c.life,c.radius,c.seed,c.effect);
        }
    }
    void Tick(double dt){
        std::erase_if(clouds_,[&](Cloud& c){c.age+=dt;return c.age>=c.life;});
        for(const auto& key:working_){
            const auto& region=regions_.at(key);
            if(Idle(region))continue;
            const double before=auger.volume;
            region->Tick(dt,&auger);
            if(auger.volume>before){
                const auto& pose=auger.pose;
                Scatter(pose.root+pose.ahead*.78,pose.up,pose.ahead*.45,auger.mix,2.2);
            }
            Tyres(*region,region->drive);
            if(region->trike)Tyres(*region,*region->trike);
            stats_.passiveCells+=region->mobility.LastWork();
            stats_.snowTransfers+=region->mobility.LastSnowTransfers();
        }
        // Finish all advances before ownership changes, never tick twice.
        for(const auto& key:working_){
            auto& src=*regions_.at(key);
            src.mobility.DrainDeliveries([&](const auto& d){Deliver(src,d);});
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
    bool Project(WorldPoint point,WorldPoint direction,bool snow){
        Matter::SoilHistory h{};
        if(snow)h.snowFraction=1.;else h.forgivingMudFraction=1.;
        return Project(point,direction,h);
    }
    bool Project(WorldPoint point,WorldPoint direction,Matter::SoilHistory history,unsigned rate=1){
        auto region=Acquire(point);
        if(!region)return false;
        const auto p=region->Local(point);
        return region->mobility.SprayGun(p,surface_.body.Altitude(point),
            {10.*Dot(direction,region->east),10.*Dot(direction,region->north)},
            10.*Dot(direction,region->up),history,rate);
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
