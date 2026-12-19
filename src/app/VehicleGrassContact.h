#pragma once
#include "ForestPopulation.h"
#include "VehicleGrassWheel.h"
#include "../forest/GrassTufts.h"
#include <array>
#include <memory>
#include "GrassTravel.h"
#include <map>

namespace OASIS {
// Independent wheel contact producer. State is published to the canonical MG2 population.
class VehicleGrassContact {
    std::shared_ptr<const Forest::Population> population_;
    // The 9,600 tuft positions and their bins are identical on every stand.
    // Only the sweep history and crushed bits below belong to each vehicle.
    static const Forest::Grass::Roots& SharedRoots(){
        static const Forest::Grass::Roots roots;
        return roots;
    }
    const Forest::Grass::Roots& roots_=SharedRoots();
    std::map<Forest::PlantAddress,Forest::Grass::Crushed> states_;
    using Travel=VehicleLab::GrassTravel<VehicleLab::GrassWheel,5>;
    Travel travel_;
    struct Stroke {uint32_t id{};std::vector<Forest::Grass::Roots::Segment> path;};
    std::vector<Stroke> strokes_;
    size_t used_{};
    std::vector<Forest::Grass::Contact> contacts_;
    auto& Path(uint32_t id){
        for(size_t i=0;i<used_;++i)if(strokes_[i].id==id)return strokes_[i].path;
        if(used_==strokes_.size())strokes_.emplace_back();
        auto& s=strokes_[used_++];s.id=id;s.path.clear();return s.path;
    }
    void Trace(const TerritorialCatalog& territory,std::span<const Travel::Knot> path,
               const VehicleLab::GrassWheel& b){
        const auto domain=territory.Domain();const float r=b.halfWidth;
        const auto& body=territory.Body();
        const auto last=path.back().point-body.center;
        double reach=0.;
        for(const auto& p:path)reach=std::max(reach,(p.point-path.back().point).Length());
        // The tyre footprint can straddle two or three recipe orientations.
        // Query every intersecting chart. Only the canonical owner has a stand.
        const double margin=2.*(reach+r+TerritorialTileMeters);
        for(int face=0;face<6;++face){
            const auto q=Forest::PlantStock::Local(last,face);
            if(q.y+margin<std::max(std::abs(q.x),std::abs(q.z)))continue;
            const auto end=q+body.center;
            double x0=end.x,x1=end.x,z0=end.z,z1=end.z;
            for(const auto& p:path.first(path.size()-1)){
                const auto point=Forest::PlantStock::Local(p.point-body.center,face)+body.center;
                x0=std::min(x0,point.x);x1=std::max(x1,point.x);
                z0=std::min(z0,point.z);z1=std::max(z1,point.z);
            }
            x0-=r;x1+=r;z0-=r;z1+=r;
            const auto axis=[](double p,double origin){return int(std::floor((p-origin)/TerritorialTileMeters));};
            for(int z=axis(z0,domain.front);z<=axis(z1,domain.front);++z)
                for(int x=axis(x0,domain.left);x<=axis(x1,domain.left);++x){
                    const uint32_t id=Forest::ContinentalGrassId(*population_,{x,z,face});
                    const auto* stand=Forest::FindContinentalInstance(*population_,id);
                    if(!stand||stand->species!=14u)continue;
                    const auto pose=population_->OrientationOf(*stand);
                    const auto root=population_->Position(*stand);
                    const auto local=[&](WorldPoint p){
                        return Forest::Grass::OnStand(float(p.x-root.x),float(p.y-root.y),float(p.z-root.z),pose,stand->scale);
                    };
                    const auto heading=Forest::Grass::OnStand(b.heading.x,b.heading.y,b.heading.z,pose,1.f);
                    auto& segments=Path(id);
                    auto from=local(path.front().point);
                    for(const auto& knot:path.subspan(1)){
                        const auto to=local(knot.point);
                        segments.emplace_back(from,to,r/stand->scale,knot.order,heading);from=to;
                    }
                }
        }
    }
public:
    explicit VehicleGrassContact(std::shared_ptr<const Forest::Population> population):population_(std::move(population)){}
    // No timer or per-stand scan. The wheel relocation token closes a
    // stroke at its old site before any contact at the new site.
    template<class Hit> void Tick(const TerritorialCatalog& territory,
                   const std::array<VehicleLab::GrassWheel,5>& wheels,int64_t displayTime,Hit&& hit){
        if(!population_||!territory.Ready()){travel_={};return;}
        used_=0;
        travel_.Advance(wheels,displayTime,[&](const auto& path,const auto& b){Trace(territory,path,b);});
        for(size_t j=0;j<used_;++j){
            auto& stroke=strokes_[j];
            const auto address=population_->handles.Address(stroke.id).value();
            auto& bits=states_[address];
            contacts_.clear();
            roots_.Sweep(stroke.path,bits,[&](unsigned tuft,uint8_t direction){
                contacts_.push_back({uint16_t(tuft),direction});
            });
            // One synchronous mutation per changed stand. Never enqueue an
            // empty stroke. If the owner disappeared, allow a later retry.
            if(!contacts_.empty()&&!hit(stroke.id,std::span<const Forest::Grass::Contact>(contacts_)))
                for(auto contact:contacts_)bits.reset(contact.tuft);
            if(bits.none())states_.erase(address);
        }
    }
};
// RunCouch reserves a contact slot even for vehicles without wheels.
static_assert(sizeof(VehicleGrassContact)<4096, "Keep per-vehicle grass state off the render stack");
}
