#pragma once
#include "Assets.h"
namespace OASIS {
struct GpuMotion {XMFLOAT4X4 transform{},normalTransform{};XMUINT4 binding{},morph{};};
struct GpuBone {XMFLOAT4X4 transform{},normalTransform{};};
class SceneAnimation {


    std::vector<ResidentRig> rigs_,sleeping_;
    std::vector<SceneNode> baseNodes_,nodes_;
    const std::vector<SceneNode>* liveNodePoses_{};
    const std::vector<float>* liveMorphWeights_{};
    std::vector<uint32_t> nodeOrder_;
    std::vector<BoneBinding> bindings_;
    std::vector<float> baseWeights_,weights_;
    std::vector<AnimationClip> animations_;
    std::vector<MeshMotion> meshMotions_;
    std::vector<XMFLOAT4X4> world_;
    std::vector<GpuMotion> motions_;
    std::vector<GpuBone> bones_;
public:
    void Initialize(const SceneData&);
    // Sorted disjoint skips, shared by evaluation and the frame upload.
    template<class Map> void SelectResidentRigs(const Map* meshes){
        sleeping_.clear();
        if(!meshes)return;
        for(const auto& rig:rigs_){
            auto i=meshes->lower_bound(rig.firstMesh);
            if(i!=meshes->end()&&i->first<rig.endMesh)continue;
            if(!sleeping_.empty()){
                auto& last=sleeping_.back();
                if(last.endMesh==rig.firstMesh&&last.firstNode+last.count==rig.firstNode&&
                   last.firstBone+last.count==rig.firstBone&&last.firstOrder+last.count==rig.firstOrder){
                    last.endMesh=rig.endMesh;last.count+=rig.count;continue;
                }
            }
            sleeping_.push_back(rig);
        }
    }
    const auto& Sleeping()const{return sleeping_;}
    void Evaluate(double time,uint32_t clip=0);
    const auto& Motions()const{return motions_;}
    const auto& Bones()const{return bones_;}
    const auto& Weights()const{return weights_;}
    XMMATRIX NodeMatrix(uint32_t node)const;
};
}
