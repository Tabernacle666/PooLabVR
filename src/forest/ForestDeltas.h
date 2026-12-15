#pragma once
#include "PlantAddress.h"
#include "GrassTufts.h"

namespace OASIS::Forest {
// Botanical IDs refer to the creation cell, family and ordinal of this recipe.
// No sorted index, ray slot or group address is serialized.
inline constexpr uint32_t BotanicalRecipe=2;
struct ForestDeltas {
    mutable std::map<PlantAddress,Orientation> orientations;
    mutable std::map<PlantAddress,Grass::Directions> crushedGrass;

    template<class Writer> bool Save(Writer& out)const{
        const auto write=[&](PlantAddress a){
            return out.Pod(a.page.x)&&out.Pod(a.page.y)&&out.Pod(a.page.z)&&out.Pod(a.page.layer)&&out.Pod(a.ordinal);
        };
        if(!out.Pod(BotanicalRecipe)||!out.Pod(uint64_t(orientations.size())))return false;
        for(const auto& [id,pose]:orientations)
            if(!write(id)||!out.Pod(pose))return false;
        if(!out.Pod(uint64_t(crushedGrass.size())))return false;
        for(const auto& [id,stand]:crushedGrass){
            if(!write(id)||!out.Pod(uint32_t(stand.size())))return false;
            for(const auto& [tuft,direction]:stand)
                if(!out.Pod(tuft)||!out.Pod(direction))return false;
        }
        return out.Finish();
    }
    template<class Reader> bool Restore(Reader& in)const{
        uint32_t recipe{};
        uint64_t count{};
        ForestDeltas next;
        if(!in.Pod(recipe)||(recipe!=1&&recipe!=BotanicalRecipe)||!in.Pod(count))return false;
        const auto read=[&](PlantAddress& a){
            if(recipe==1){
                uint32_t old{};
                if(!in.Pod(old))return false;
                auto decoded=CampusAddress(old);
                if(!decoded)return false;
                a=*decoded;return true;
            }
            return in.Pod(a.page.x)&&in.Pod(a.page.y)&&in.Pod(a.page.z)&&in.Pod(a.page.layer)&&
                in.Pod(a.ordinal)&&a.ordinal<PageSlots;
        };
        for(uint64_t n=0;n<count;++n){
            PlantAddress id{};Orientation pose{};
            if(!read(id)||!in.Pod(pose)||!std::isfinite(pose.yaw)||
                !std::isfinite(pose.pitch)||!std::isfinite(pose.roll)||
                !next.orientations.emplace(id,pose).second)return false;
        }
        if(!in.Pod(count))return false;
        for(uint64_t n=0;n<count;++n){
            PlantAddress id{};uint32_t tufts{};
            if(!read(id)||id.ordinal<GrassStart||!in.Pod(tufts)||tufts>Grass::TuftCount)return false;
            auto [row,added]=next.crushedGrass.try_emplace(id);
            if(!added)return false;
            for(uint32_t j=0;j<tufts;++j){
                uint16_t tuft{};uint8_t direction{};
                if(!in.Pod(tuft)||tuft>=Grass::TuftCount||!in.Pod(direction)||
                    !direction||direction>=Grass::States||!row->second.emplace(tuft,direction).second)return false;
            }
        }
        if(!in.Finish())return false;
        orientations.swap(next.orientations);
        crushedGrass.swap(next.crushedGrass);
        return true;
    }
};
}
