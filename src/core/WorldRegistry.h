#pragma once
#include "GpuSceneCache.h"
#include "RenderContributions.h"
#include <array>
#include <cstdint>
#include <span>
#include <unordered_map>
#include <vector>

namespace OASIS {


// Identity is independent of the resident tile, publication order and GPU slot.
// High-half namespace: producer (3 bits), signed lattice X/Z (29 bits each),
// and up to four subroutes. Adjacent bark/foliage routes remain consecutive.
enum class TerritorialProducer : uint32_t { Tree=1, Floor=2, Understory=3, Insect=4, PermanentGround=5, Fern=6, Fruit=7 };
inline uint64_t TerritorialIdentity(TerritorialProducer producer,int32_t x,int32_t z,uint32_t sub=0){
    constexpr int32_t limit=1<<28;
    if(x<-limit||x>=limit||z<-limit||z>=limit||sub>=4u)Fail("Territorial identity range exhausted");
    const auto encode=[](int32_t v){return uint64_t(int64_t(v)+(1ll<<28));};
    return (1ull<<63)|(uint64_t(producer)<<60)|(encode(x)<<31)|(encode(z)<<2)|sub;
}
struct WorldObject {
    Pose current{},previous{};
    XMFLOAT3 scale{1.f,1.f,1.f};
    uint32_t mesh{},material{},flags{};
    float boundRadius{1.f};
    bool enabled{true};
    int32_t tileLayer{};
    bool woodLodHidden{}; // render-only, never a canonical disable
    float ghostEffect{}; // 0 intact; 1 + normalized local fragment progression
    // A producer supplies one world origin and the existing local poses.
    // Legacy absolute float poses remain valid with the zero origin.
    WorldPoint origin{};
    WorldPoint Position(const Pose& pose)const noexcept{
        return origin+WorldPoint{pose.p.x,pose.p.y,pose.p.z};
    }
};

// Logical plant identity is the first of its two existing resident routes.
// This is an ownership relation, not another population or GPU instance table.
struct CanopyPlant {
    uint64_t identity{};
    std::array<uint64_t,2> routes{};
    uint32_t assembly{};
    uint64_t morphologyRevision{1},transformRevision{1},stateRevision{1};
    bool woodLodProtected{}; // explicit gameplay edits bypass distance LOD
};
class WorldRegistry {
public:
    struct ArchitecturalRoute {
        GpuTileKey tile{};
        std::vector<GpuResidentTileObject> children;
        GpuResidentTileObject aggregate{};
    };
private:
    GpuSceneCache cache_;
    // The canonical owner map remains the sole gameplay truth. This is a
    // derived render cut, shared by raster, shadows and DXR.
    GpuSceneCache architecturalRenderCut_;
    std::map<GpuTileKey,std::vector<ArchitecturalRoute>> architecturalRoutes_;
    bool architecturalCutEnabled_{},architecturalCutReported_{};
    std::unordered_map<uint32_t,std::pair<GpuTileKey,size_t>> architecturalImpactOwners_;
    const GpuSceneCache& ArchitecturalRenderCut();
    std::vector<GpuResidentTile> benchCampus_; // detached CPU archive
    bool benchCampusEnabled_{true};
    std::unordered_map<uint64_t,CanopyPlant> canopyPlants_;
    void ForgetCanopyRoute(uint64_t);
    uint64_t EraseBatchImpl(std::span<const uint64_t>,bool forgetCanopy);
    std::unordered_map<uint64_t,GpuTileKey> owners_;
    uint64_t nextIdentity_{1};
    uint32_t nextRenderId_{1};
    static GpuTileKey TileOf(const WorldObject&);
    static GpuResidentTileObject Record(const WorldObject&,uint64_t,uint32_t);
    GpuResidentTile CopyTile(GpuTileKey) const;
public:
    void InstallArchitecturalRoutes(std::vector<ArchitecturalRoute>);
    std::span<const GpuResidentTileObject> ArchitecturalChildren(uint32_t renderId)const;
    uint64_t Create(const WorldObject&);


    struct Change {uint64_t identity;WorldObject object;};
    // Dormant building routes keep their original identities, not GPU slots.
    struct RouteIdentity {uint64_t identity{};uint32_t renderId{};};
    RouteIdentity IdentityForDormancy(uint64_t identity)const{
        return {identity,RenderId(identity)};
    }
    std::vector<uint64_t> CreateBatch(std::span<const WorldObject>,std::span<const uint64_t> stableIdentities={});
    // Pairs are opaque bark and cutout foliage, in that order.
    void CreateCanopyBatch(std::span<const WorldObject>,std::span<const uint32_t> assemblies,
                           std::span<const uint64_t> stableIdentities={});
    const CanopyPlant* FindCanopyPlant(uint64_t identity) const noexcept;
    const GpuResidentTileObject* CanopyWoodRecord(uint64_t identity)const noexcept;
    bool UpdateCanopyPlant(uint64_t identity,uint32_t assembly,
                           const std::array<WorldObject,2>&,bool morphology,bool transform,bool state);
    bool EraseCanopyPlant(uint64_t identity);
    std::vector<uint64_t> ApplyBatch(std::span<const Change>,std::span<const uint64_t> removed,
                                     std::span<const WorldObject> added,
                                     std::span<const uint64_t> stableIdentities={},
                                     std::span<const RouteIdentity> revived={},
                                     bool compactRemoved=false);
    uint32_t RenderId(uint64_t identity)const;
    bool Matches(uint64_t identity,const WorldObject&)const;
    void ApplyCanopyReconcile(std::span<const Change>,std::span<const uint64_t>,std::span<const WorldObject>,std::span<const uint64_t>,std::span<const std::pair<uint64_t,uint32_t>>);
    void SetFloraRevision(uint64_t revision){cache_.SetFloraRevision(revision);}
    bool Update(uint64_t identity,const WorldObject&);
    bool Erase(uint64_t identity);
    uint64_t EraseBatch(std::span<const uint64_t> identities);
    void SetBenchmarkCampus(bool enabled);
    uint64_t Count()const noexcept{return owners_.size();}
    uint64_t TileCount()const noexcept{return cache_.ResidentTiles().size();}
    const GpuSceneCache& Resident()const noexcept{return cache_;}
    void SetViewer(double x,double z)noexcept{cache_.SetTileViewer(x,z);}
    RenderContributions Contributions()noexcept;
};
}
