#pragma once
#include "BuildingCampus.h"
#include "PlanetReception.h"
#include "Assets.h"
#include "WorldRegistry.h"
namespace OASIS {
// Reuse the authored PATCH-008 straight module, never a concrete substitute.
// The existing native planetary street remains the support geometry.
inline void InstallVegetationParkWalk(SceneData& scene,WorldRegistry& world,const BuildingCampus& building){
    wchar_t path[32768]{};
    const auto len=GetEnvironmentVariableW(L"OASIS_SIDEWALK_MODEL",path,DWORD(std::size(path)));
    if(!len||len>=std::size(path))Fail("Vegetation park: PATCH-008 sidewalk absent");
    auto asset=LoadSceneGLTF(path,false,false);
    if(asset.objects.empty()||asset.assetDegraded)Fail("Vegetation park: invalid PATCH-008 sidewalk");
    const auto offsets=AppendRigidAsset(scene,static_cast<const SceneData&>(asset));
    const auto seed=building.ReceptionSpawn();
    const auto c=VegetationParkCenter({seed.x,seed.y,seed.z});
    const auto& body=building.Territory().Body();
    const PlanetSurface surface{body,TerritorialCatalog::Side*.5};
    std::vector<WorldObject> objects;
    // A 960 m straight walk on the inner side of the southern native street.
    // PATCH-008 road side is -Z after glTF conversion; sidewalk points inward.
    for(unsigned j=0;j<800u;++j){
        const double x=c.x-480.+1.2*double(j),z=c.z-500.+ReceptionGrid::RoadHalf;
        const auto contact=surface.RadialContact({x,c.y,z});
        if(!contact)continue;
        const auto up=body.Up(*contact);
        const auto n=XMVectorSet(float(up.x),float(up.y),float(up.z),0.f);
        const auto right=XMVector3Normalize(XMVector3Cross(n,XMVectorSet(0,0,1,0)));
        const auto forward=XMVector3Cross(right,n);
        const XMMATRIX basis(right,n,forward,XMVectorSet(0,0,0,1));
        for(const auto& p:asset.objects){
            WorldObject o{};o.origin=*contact+up*.028;
            o.current=FromMatrix(Matrix(p.current)*basis);o.previous=o.current;
            o.mesh=offsets.firstMesh+p.mesh;o.material=offsets.firstMaterial+p.material;
            o.scale=p.scale;o.flags=p.flags;
            const auto b=scene.meshes.ranges.at(o.mesh).bounds;
            o.boundRadius=Length({b.x,b.y,b.z})+b.w+.01f;
            objects.push_back(o);
        }
    }
    world.ApplyBatch({}, {}, objects, {}, {}, true);
}
}
