#pragma once
#include "Core.h"
#include "ForestData.h"
#include "OasisCampus.h"
#include <optional>

namespace OASIS::Forest {
inline constexpr uint32_t SpeciesCount=4;
inline constexpr int CellsPerSide=1000, CellMeters=10;
inline constexpr float TerritoryHalf=Campus::TerritoryHalf;
static_assert(CellsPerSide*CellMeters==2*TerritoryHalf);

enum class CanopyPartKind : uint8_t {Trunk,Root,Branch,Twig,Needles,Leaves};
struct CanopyPart {
    CanopyPartKind kind{};
    uint32_t sides{};
    std::vector<XMFLOAT2> ring;
};
struct CanopyPartPlacement {
    uint32_t part{};
    XMFLOAT3 root{},tip{},transverse{};
    float radius0{},radius1{};
    uint32_t parent{Invalid};
};
struct ClimbWoodSection {
    uint32_t placement{},sides{};
    XMFLOAT3 axis0{},axis1{},side0{},side1{};
    float distance0{},distance1{};
};
struct CanopyAssembly {
    std::vector<CanopyPartPlacement> placements;
    std::vector<ClimbWoodSection> wood;
    std::vector<XMFLOAT3> fireflyContacts;
    float bound{};
};
struct CanopyLibrary {
    std::vector<CanopyPart> parts;
    std::array<CanopyAssembly,SpeciesCount> assemblies;
};
struct Triangles {
    std::vector<Vertex> vertices;
    std::vector<uint32_t> indices;
};
struct TreeGeometry {Triangles bark,foliage;};

CanopyLibrary BuildCanopy();
TreeGeometry CookAssembly(const CanopyLibrary&,const CanopyAssembly&);
std::vector<uint8_t> FoliageAtlas(uint32_t species);
std::vector<uint8_t> GroundAtlas(uint32_t size);

// Static catalogue shared by the baker, climbing and the resident-flora
// queries. The render partition order is independent of logical tree IDs.
struct Cell {int x{},z{};bool operator==(const Cell&)const=default;};
std::optional<Cell> Locate(float x,float z);
std::optional<Instance> TreeAt(Cell);
inline std::optional<Instance> TreeById(uint64_t id){
    if(id==0||id>uint64_t(CellsPerSide)*CellsPerSide)return {};
    const auto index=int(id-1);
    return TreeAt({index%CellsPerSide,index/CellsPerSide});
}
template<class Fn> void VisitTrees(Cell cell,int reach,Fn&& visit){
    for(int z=cell.z-reach;z<=cell.z+reach;++z)
        for(int x=cell.x-reach;x<=cell.x+reach;++x)
            if(const auto tree=TreeAt({x,z}))visit(*tree);
}
inline Pose TreePose(const Instance& i,bool curved=false){
    const float half=i.yaw*.5f;
    return {{i.x,Campus::GroundY(i.x,i.z,curved),i.z},{0.f,std::sin(half),0.f,std::cos(half)}};
}
}
