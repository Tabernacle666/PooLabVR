#pragma once
#include "Assets.h"
#include "Mg2Territory.h"
#include "RuntimeConfig.h"
#include <array>
#include <functional>
#include <cstddef>

namespace OASIS {
struct Mg2LodEye {
    XMFLOAT3 position;
    float focalPixels,nearPlane;
    // Predicted displacement over one publication interval, in mesh space.
    XMFLOAT3 motion{};
};

// xyz identify a persistent instance; w is the selected variant ordinal.
using Mg2InstanceRoute=std::array<uint32_t,4>;
inline constexpr uint32_t Mg2ResidentKeyBit=0x80000000u;
inline constexpr uint32_t Mg2TerritoryKeyBit=0x40000000u;
inline constexpr uint32_t Mg2MeshKeyMask=~(Mg2ResidentKeyBit|Mg2TerritoryKeyBit);
struct Mg2LodInstance {
    Mg2InstanceRoute key{};
    uint32_t mesh{},eyeCount{};
    std::array<Mg2LodEye,RuntimeConfig::MaxViews> eyes{};
    float distanceWorld{};
    bool visible{};
};
struct Mg2LodCluster {
    uint32_t id,firstVertex,vertexCount,firstIndex,indexCount,material,mesh,part;
    bool opaque;
    uint32_t sourceFirstVertex{},sourceFirstIndex{};
};

struct Mg2LodCut {
    std::vector<Mg2LodCluster> clusters;
    std::vector<Vertex> vertices;
    std::vector<uint32_t> indices;
    size_t pages{};
    std::vector<uint32_t> selection;
    std::vector<Mg2InstanceRoute> routes;
    Mg2TerritoryCut territory;
    bool unchanged{},territoryExcluded{};
    uint32_t variants{},candidates{},eligible{},selectedRoutes{};
};

// Selection-only GPU ABI. The source geometry and downstream cut ABI are unchanged.
struct Mg2GpuPage {
    XMFLOAT3 center; float radius;
    float error; uint32_t isRoot,clusterCount,triangles;
    uint32_t opaque,firstId,firstCluster{},pad1{};
};
struct Mg2GpuCluster { uint32_t page,refined,triangles,local; };
// Preorder spatial tree over the DAG's groups; escape skips a whole subtree.
struct Mg2GpuNode {
    XMFLOAT3 center; float radius;
    float error; uint32_t force,page,escape;
};
struct Mg2GpuInstance {
    uint32_t first,count,structuralFirst,structuralCount;
    uint32_t outputOffset,eyeCount,visible,previousCluster;
    uint32_t nodeRoot,nodeEnd;
    float demandScale{},errorPixels{};
    struct Eye { XMFLOAT4 positionFocal,motionNear; };
    std::array<Eye,RuntimeConfig::MaxViews> eyes{};
};
static_assert(RuntimeConfig::MaxViews==4);
static_assert(sizeof(Mg2GpuPage)==48&&sizeof(Mg2GpuCluster)==16&&sizeof(Mg2GpuNode)==32&&sizeof(Mg2GpuInstance)==176);
// Camera-independent records, resident on the GPU between selections.
struct Mg2GpuRegistryEntry {
    Mg2InstanceRoute key{};
    uint32_t first{},count{},structuralFirst{},structuralCount{};
    uint32_t nodeRoot{},nodeEnd{};
    uint32_t padding[2]{};
    XMFLOAT4 rootRadius{},rotation{},scale{};
};
static_assert(sizeof(Mg2GpuRegistryEntry)==96);
inline constexpr uint64_t Mg2SelectionScratchWords(const Mg2GpuRegistryEntry& entry){
    return 3u+(uint64_t(entry.count)+31u)/32u;
}
struct Mg2TerritoryGpuCatalog {
    const Mg2Territory* territory{};
    std::vector<Mg2GpuRegistryEntry> sources;
    std::vector<Mg2GpuTerritoryTree> trees;
    uint64_t maxRoutes{},maxScratchWords{};
};
struct Mg2SelectionCapacity {
    static constexpr uint32_t HeaderWords=10u, RouteWords=4u, TerritoryExcludedWord=9u;
    static constexpr uint32_t RouteCountWord=4u,FailureWord=5u,VisitedHighWord=7u,PrunedHighWord=8u;
    uint32_t routes{},scratchWords{},outputWords{};
};
// Exclusively owned by the serial selection worker, never by a publication.
struct Mg2SelectionScratch {
    struct Resolved {const Mg2GpuRegistryEntry* entry;Mg2InstanceRoute key;};
    std::unique_ptr<uint32_t[]> words;
    uint32_t wordCapacity{};
    std::vector<uint32_t> coverage,representatives;
    std::vector<Resolved> resolved;
};
using Mg2GpuDispatch=std::function<void(std::span<uint32_t>,float)>;

class Mg2Pages {
    struct Cluster {
        uint32_t id,vertexCount;
        int refined;
        // Immutable scene-local source geometry; no decode on selection.
        std::vector<Vertex> vertices;
        std::vector<unsigned char> indices;
        uint32_t sourceFirstVertex{},sourceFirstIndex{};
    };
    struct Page {
        XMFLOAT3 center;
        float radius,error;
        uint32_t material,mesh;
        bool opaque;
        std::vector<Cluster> clusters;
        bool structural{};
        uint64_t structuralTriangles{};
    };
    std::vector<Page> pages_;
    std::unordered_map<uint32_t,std::vector<size_t>> structuralPages_;
    std::unordered_map<uint32_t,std::vector<size_t>> pagesByMesh_;
    std::vector<uint8_t> hasParent_;
    struct GpuMesh { uint32_t first,count,structuralFirst,structuralCount,nodeRoot,nodeEnd; };
    std::unordered_map<uint32_t,GpuMesh> gpuMeshes_;
    std::vector<Mg2GpuPage> gpuPages_;
    std::vector<Mg2GpuNode> gpuNodes_;
    std::vector<Mg2GpuCluster> gpuClusters_;
    std::vector<uint32_t> gpuStructural_;
    void BuildGpuCatalog();
    uint64_t sourceBytes_{};
    uint32_t vertexCount_{},indexCount_{};
    // Bake-order catalog index, independent of residency and instance cuts.
    std::vector<std::pair<size_t,size_t>> sourceClusters_;
public:
    uint32_t VertexCount()const{return vertexCount_;}
    uint32_t IndexCount()const{return indexCount_;}
    static constexpr uint64_t SourceTileBytes=65536u;
    uint64_t SourceIndexOffset()const{
        return (uint64_t(vertexCount_)*sizeof(Vertex)+SourceTileBytes-1u)&~(SourceTileBytes-1u);
    }
    uint64_t SourceVirtualBytes()const{
        return (SourceIndexOffset()+uint64_t(indexCount_)*sizeof(uint32_t)+SourceTileBytes-1u)&~(SourceTileBytes-1u);
    }
    void PackSourceTile(uint64_t byteOffset,std::span<std::byte> destination)const;
    explicit Mg2Pages(const SceneData&);
    Mg2Pages(const SceneData&,std::span<const Mg2ForestPart>);
    size_t PageCount()const{return pages_.size();}
    uint64_t SourceBytes()const{return sourceBytes_;}
    void AppendOpacityTriangles(uint32_t mesh,std::vector<std::array<XMFLOAT2,3>>& out)const;
    const auto& GpuPages()const{return gpuPages_;}
    const auto& GpuNodes()const{return gpuNodes_;}
    const auto& GpuClusters()const{return gpuClusters_;}
    const auto& GpuStructural()const{return gpuStructural_;}
    bool RegistryMesh(uint32_t mesh,Mg2GpuRegistryEntry&)const;
    Mg2TerritoryGpuCatalog TerritoryCatalog(const Mg2Territory&,std::span<const XMFLOAT4> meshBounds)const;
    static Mg2SelectionCapacity SelectionCapacity(uint64_t ordinaryRoutes,uint64_t ordinaryScratch,
        const Mg2TerritoryGpuCatalog*);
    Mg2LodCut Select(std::span<const Mg2GpuRegistryEntry>,const Mg2TerritoryGpuCatalog*,
        Mg2SelectionCapacity,float errorPixels,bool territoryExcluded,Mg2SelectionScratch&,
        const Mg2GpuDispatch&,std::span<const uint32_t> previous,
        std::span<const Mg2InstanceRoute> previousRoutes,std::span<const uint32_t> previousLevels,
        bool previousExcluded)const;
private:
    void Bake(const SceneData&,std::span<const Mg2ForestPart>);
};
}
