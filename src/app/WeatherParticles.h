#pragma once
#include "ForestFloor.h"
namespace OASIS {
// One immutable source per weather type, no per-particle registry objects.
inline WorldObject BuildWeatherSource(SceneData& scene,unsigned kind){
    constexpr uint32_t GroupSize=21u;
    const uint32_t count=kind==0?3072u:kind==1?1536u:kind==2?192u:512u;
    auto& mesh=scene.meshes;
    const uint32_t firstVertex=uint32_t(mesh.vertices.size()),firstIndex=uint32_t(mesh.indices.size());
    const uint32_t firstMeshlet=uint32_t(mesh.meshlets.size());
    constexpr std::array<XMFLOAT2,3> corners{{{-.8f,-1.f},{.8f,-1.f},{0.f,1.f}}};
    auto random=[](uint32_t x){x^=x>>16;x*=0x7feb352du;x^=x>>15;x*=0x846ca68bu;x^=x>>16;return float(x&0xffffffu)/16777216.f;};
    for(uint32_t start=0;start<count;start+=GroupSize){
        const uint32_t n=std::min(GroupSize,count-start);
        mesh.meshlets.push_back({uint32_t(mesh.remap.size()),uint32_t(mesh.triangles.size()),n*3u,n});
        for(uint32_t j=0;j<n;++j){
            const uint32_t seed=(start+j+1u)*0x9e3779b9u;
            const XMFLOAT3 point{random(seed),random(seed^0x37u),random(seed^0x71u)};
            const float shell=float((start+j)%4u);
            for(const auto& corner:corners){
                const uint32_t index=uint32_t(mesh.vertices.size());
                mesh.vertices.push_back({point,{0,1,0},corner,{shell,random(seed^0x89u)}});
                mesh.indices.push_back(index);mesh.remap.push_back(index);
            }
            mesh.triangles.push_back({j*3u,j*3u+1u,j*3u+2u});
        }
    }
    WorldObject source{};
    source.mesh=uint32_t(mesh.ranges.size());source.material=uint32_t(scene.materials.size());
    source.flags=BuildingObject|NoCollision|NoRayTracing|NoShadow|AlphaBlendObject;
    source.boundRadius=114.f;
    mesh.ranges.push_back({firstMeshlet,uint32_t(mesh.meshlets.size())-firstMeshlet,
        firstVertex,count*3u,firstIndex,count*3u,{0,0,0,114.f}});
    mesh.deformations.emplace_back();mesh.motions.emplace_back();mesh.skin.resize(mesh.vertices.size());
    if(!scene.triangleSolids.empty())scene.triangleSolids.resize(mesh.indices.size()/3u,Invalid);
    AssetMaterial material{};
    material.colorRoughness=kind==0?XMFLOAT4{.55f,.64f,.72f,1.f}:kind==1?XMFLOAT4{.9f,.93f,.96f,1.f}:kind==2?XMFLOAT4{.42f,.19f,.045f,1.f}:kind==3?XMFLOAT4{.53f,.34f,.17f,1.f}:XMFLOAT4{.77f,.85f,.94f,1.f};
    material.alphaMode=2u;material.alpha=kind==0?.38f:kind==1?.78f:kind==2?.9f:kind==3?.18f:.35f;material.doubleSided=1u;material.unlit=1u;
    scene.materials.push_back(material);scene.materialNames.emplace_back(kind==0?"Weather rain":kind==1?"Weather snow":kind==2?"Weather leaves":kind==3?"Weather sand gust":"Weather snow drift");
    return source;
}
}
