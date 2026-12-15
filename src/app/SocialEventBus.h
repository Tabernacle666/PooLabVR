#pragma once
#include <cmath>
#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <vector>
#include <utility>

namespace OASIS::Social {
// Thread-owned subscription index; positions are updated on movement, not
// by sweeping all presences for each world object. Metric XZ, not render LOD.
enum class Sense : uint32_t { Vision=1, Sound=2, Encounter=4 };
class EventBus {
    using Cell=std::pair<int64_t,int64_t>;
    struct Subscriber {float x{},z{};uint32_t senses{};};
    static constexpr float CellMeters=16.f;
    std::map<Cell,std::set<uint64_t>> cells_;
    std::map<uint64_t,Subscriber> subscribers_;
    static Cell Key(float x,float z){
        return {int64_t(std::floor(x/CellMeters)),int64_t(std::floor(z/CellMeters))};
    }
    void Unlink(uint64_t id,const Subscriber& s){
        auto it=cells_.find(Key(s.x,s.z));
        if(it==cells_.end())return;
        it->second.erase(id);if(it->second.empty())cells_.erase(it);
    }
public:
    void Subscribe(uint64_t id,float x,float z,uint32_t senses){
        auto it=subscribers_.find(id);
        if(it!=subscribers_.end()){
            if(Key(it->second.x,it->second.z)!=Key(x,z))Unlink(id,it->second);
        }
        subscribers_[id]={x,z,senses};cells_[Key(x,z)].insert(id);
    }
    void Unsubscribe(uint64_t id){
        auto it=subscribers_.find(id);if(it==subscribers_.end())return;
        Unlink(id,it->second);subscribers_.erase(it);
    }
    // Missing radius means no spatial publication. Private or non-spatial
    // events use an explicit recipient/topic subscription, never all PNJs.
    std::vector<uint64_t> Recipients(Sense sense,float x,float z,std::optional<float> radius)const{
        std::vector<uint64_t> out;
        if(!radius||!std::isfinite(*radius)||*radius<=0.f)return out;
        const auto lo=Key(x-*radius,z-*radius),hi=Key(x+*radius,z+*radius);
        const auto rr=double(*radius)*double(*radius);
        // Ordered sparse cells: visit occupied X columns within the bounding
        // rectangle, skip Z ranges without traversing empty world tiles.
        auto it=cells_.lower_bound(lo);
        while(it!=cells_.end()&&it->first.first<=hi.first){
            const auto [cx,cz]=it->first;
            if(cz<lo.second){it=cells_.lower_bound({cx,lo.second});continue;}
            if(cz>hi.second){it=cells_.lower_bound({cx+1,lo.second});continue;}
            for(auto id:it->second){
                const auto& s=subscribers_.at(id);
                if(!(s.senses&uint32_t(sense)))continue;
                const double dx=double(s.x)-x,dz=double(s.z)-z;
                if(dx*dx+dz*dz<=rr)out.push_back(id);
            }
            ++it;
        }
        return out;
    }
};
}
