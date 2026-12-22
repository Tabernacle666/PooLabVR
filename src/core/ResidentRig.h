#pragma once
#include <algorithm>
#include <cstdint>
#include <vector>

namespace OASIS {
// A self-contained, live-pose skeleton submitted directly or by a resident tile.
// Its nodes are appended in parent order and have no external children.
struct ResidentRig {
    uint32_t firstMesh,endMesh,firstNode,firstOrder,firstBone,count;
    bool direct{}; // Submitted in the frame snapshot instead of a resident tile.
};

// Sorted disjoint skips shared by pose evaluation and GPU uploads. Collect
// the submitted cuts once per frame, including shadow-only submissions.
template<class Map,class Snapshot>
void SleepingRigs(const std::vector<ResidentRig>& rigs,const Map* meshes,const Snapshot& frame,
                  std::vector<uint32_t>& direct,std::vector<ResidentRig>& sleeping){
    sleeping.clear();
    direct.clear();
    const auto first=std::find_if(rigs.begin(),rigs.end(),[](const auto& r){return r.direct;});
    if(first!=rigs.end()){
        const auto last=std::find_if(rigs.rbegin(),rigs.rend(),[](const auto& r){return r.direct;});
        for(uint32_t i=0;i<frame.count;++i){
            const auto m=frame.objects[i].mesh;
            if(m>=first->firstMesh&&m<last->endMesh)direct.push_back(m);
        }
        std::sort(direct.begin(),direct.end());
    }
    auto cut=direct.begin();
    for(const auto& rig:rigs){
        if(rig.direct){
            while(cut!=direct.end()&&*cut<rig.firstMesh)++cut;
            if(cut!=direct.end()&&*cut<rig.endMesh)continue;
        }else{
            if(!meshes)continue;
            auto i=meshes->lower_bound(rig.firstMesh);
            if(i!=meshes->end()&&i->first<rig.endMesh)continue;
        }
        if(!sleeping.empty()){
            auto& last=sleeping.back();
            if(last.endMesh==rig.firstMesh&&last.firstNode+last.count==rig.firstNode&&
               last.firstBone+last.count==rig.firstBone&&last.firstOrder+last.count==rig.firstOrder){
                last.endMesh=rig.endMesh;last.count+=rig.count;continue;
            }
        }
        sleeping.push_back(rig);
    }
}
}
