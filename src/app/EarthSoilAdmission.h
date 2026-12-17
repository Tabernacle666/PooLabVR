#pragma once
#include "EarthMatter.h"
#include "SoilMobility.h"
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
    class Region {
        const EarthAtlas& atlas_;
        PlanetSurface surface_;
        static double Background(const void* context,Matter::Tangent2 p){
            return static_cast<const Region*>(context)->Ground(p);
        }
    public:
        const Key key;
        const WorldPoint up,east,north,anchor;
        Matter::SoilPatch patch{Cell,Cells,.01,Cells};
        Matter::SoilSurface soil{patch,20};
        Matter::SoilMobility mobility{patch,Matter::ReceptionMud};
        Region(Key k,const EarthAtlas& atlas,PlanetSurface surface)
            :atlas_(atlas),surface_(surface),key(k),up(Direction(k)),
             east(Unit(Cross(std::abs(up.y)<.9?WorldPoint{0,1,0}:WorldPoint{0,0,1},up))),
             north(Cross(up,east)),anchor(surface.body.center+up*Planet::Radius){
            patch.LimitTransportToHalo(0);
            patch.SetMatterDomain([this](Matter::SoilCellKey cell)noexcept{
                return Owns({(double(cell.x)+.5)*Cell,(double(cell.y)+.5)*Cell});
            });
            patch.ConfigureProceduralField([this](int64_t x,int64_t z)noexcept{
                const auto p=Radial({(double(x)+.5)*2.,(double(z)+.5)*2.});
                if(Locate(p)!=key||!EarthMatter::Technical(p,atlas_))return Matter::FieldMaterial::Asphalt;
                return EarthMatter::RecipeAt(p,atlas_);
            });
            soil.SetBackground(this,&Background);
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
            const auto q=surface_.body.center+Radial(p);
            const auto h=surface_.RadialContact(q);
            return h?surface_.body.Altitude(*h):surface_.body.Altitude(surface_.Warp(q));
        }
        WorldPoint Position(Matter::Tangent2 p,double altitude)const{
            return surface_.body.center+Unit(Radial(p))*(Planet::Radius+altitude);
        }
        bool Virgin()const{return patch.Edits().empty()&&mobility.MobileVolume()==0.;}
    };
private:
    std::map<Key,std::unique_ptr<Region>> regions_;
    Region* active_{};
    std::optional<WorldPoint> lastProbe_;
    void Prune(){
        for(auto it=regions_.begin();it!=regions_.end();)
            if(it->second.get()!=active_&&it->second->Virgin())it=regions_.erase(it);else ++it;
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
                if(it==regions_.end())it=regions_.emplace(key,std::make_unique<Region>(key,atlas_,surface_)).first;
                active_=it->second.get();
            }
        }
        Prune();return active_;
    }
    void Update(WorldPoint viewer){
        if(lastProbe_&&(viewer-*lastProbe_).Length()<2.)return;
        lastProbe_=viewer;Admit(viewer);
    }
    Region* Active()const{return active_;}
    size_t ResidentRegions()const{return regions_.size();}
};
}
