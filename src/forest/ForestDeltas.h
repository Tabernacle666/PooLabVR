#pragma once
#include "ForestData.h"
#include "GrassTufts.h"

namespace OASIS::Forest {
// Botanical IDs refer to the creation cell, family and ordinal of this recipe.
// No sorted index, ray slot or group address is serialized.
inline constexpr uint32_t BotanicalRecipe=1;
struct ForestDeltas {
    mutable std::unordered_map<uint32_t,Orientation> orientations;
    mutable std::unordered_map<uint32_t,Grass::Directions> crushedGrass;

    template<class Writer> bool Save(Writer& out)const{
        if(!out.Pod(BotanicalRecipe)||!out.Pod(uint64_t(orientations.size())))return false;
        for(const auto& [id,pose]:orientations)
            if(!out.Pod(id)||!out.Pod(pose))return false;
        if(!out.Pod(uint64_t(crushedGrass.size())))return false;
        for(const auto& [id,stand]:crushedGrass){
            if(!out.Pod(id)||!out.Pod(uint32_t(stand.size())))return false;
            for(const auto& [tuft,direction]:stand)
                if(!out.Pod(tuft)||!out.Pod(direction))return false;
        }
        return out.Finish();
    }
    template<class Reader> bool Restore(Reader& in)const{
        uint32_t recipe{};
        uint64_t count{};
        ForestDeltas next;
        if(!in.Pod(recipe)||recipe!=BotanicalRecipe||!in.Pod(count))return false;
        for(uint64_t n=0;n<count;++n){
            uint32_t id{};Orientation pose{};
            if(!in.Pod(id)||!id||!in.Pod(pose)||!std::isfinite(pose.yaw)||
                !std::isfinite(pose.pitch)||!std::isfinite(pose.roll)||
                !next.orientations.emplace(id,pose).second)return false;
        }
        if(!in.Pod(count))return false;
        for(uint64_t n=0;n<count;++n){
            uint32_t id{},tufts{};
            if(!in.Pod(id)||!id||!in.Pod(tufts)||tufts>Grass::TuftCount)return false;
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
