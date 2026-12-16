#pragma once
#include "BuildingCampus.h"
#include "PlanetReception.h"
#include "Assets.h"
#include "PhysicalMaterials.h"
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
    // Reuse the URBANISME #244 photographic asphalt and PATCH-020 section
    // dimensions: 8 m carriageway, 8 cm crown, 10 cm yellow centre stripe.
    AssetMaterial asphalt{};
    const auto map=[&](const wchar_t* name,TextureUse use){
        auto image=LoadPhotographicTexture(AssetPath(L"forest-materials/")+name,use);
        if(!image.width||!image.height||!image.mips)Fail("Vegetation park: urban asphalt photo absent");
        const auto id=uint32_t(scene.textures.size());scene.textures.push_back(std::move(image));return id;
    };
    asphalt.albedo=map(L"urban-asphalt-color.img",TextureUse::Color);
    asphalt.normal=map(L"urban-asphalt-normal.img",TextureUse::Normal);
    asphalt.roughnessOverride=map(L"urban-asphalt-rough.img",TextureUse::Linear);
    const uint32_t roadMat=uint32_t(scene.materials.size());scene.materials.push_back(asphalt);
    scene.materialNames.emplace_back("Urbanisme Asphalt 01 photographic");
    AssetMaterial yellow{};yellow.colorRoughness={.82f,.54f,.025f,.88f};
    yellow.normal=asphalt.normal;yellow.normalScale=.65f;ApplyPhysicalMaterial(yellow,"coating.paint_matte");
    const uint32_t paintMat=uint32_t(scene.materials.size());scene.materials.push_back(yellow);
    scene.materialNames.emplace_back("Urbanisme road yellow paint");
    // Each short authored section is seated on the native curved surface.
    // All vertices share the physical planet datum, without a flat platform.
    for(unsigned j=0;j<100u;++j){
        const double x0=c.x-500.+10.*j,z0=c.z-500.;
        const auto origin=surface.RadialContact({x0+5.,c.y,z0});if(!origin)continue;
        for(unsigned paint=0;paint<2u;++paint){
            auto& mesh=scene.meshes;MeshRange range{};
            range.firstVertex=uint32_t(mesh.vertices.size());range.firstIndex=uint32_t(mesh.indices.size());
            range.firstMeshlet=uint32_t(mesh.meshlets.size());
            const auto point=[&](double x,double z){
                const auto base=surface.RadialContact({x0+x,c.y,z0+z});
                if(!base)Fail("Vegetation park: native street contact absent");
                const double height=.108-.08*std::abs(z)/4.;
                const auto relative=RelativeTo(*base+body.Up(*base)*height,*origin);
                return XMFLOAT3{relative.x,relative.y,relative.z};
            };
            const auto tri=[&](XMFLOAT3 a,XMFLOAT3 b,XMFLOAT3 d){
                auto n=XMVector3Cross(XMLoadFloat3(&b)-XMLoadFloat3(&a),XMLoadFloat3(&d)-XMLoadFloat3(&a));
                if(XMVectorGetY(n)<0.f){std::swap(b,d);n=XMVectorNegate(n);}
                XMFLOAT3 normal;XMStoreFloat3(&normal,XMVector3Normalize(n));
                for(auto p:{a,b,d}){mesh.indices.push_back(uint32_t(mesh.vertices.size()));mesh.vertices.push_back({p,normal,{p.x*2.f,p.z*2.f}});}
            };
            const auto band=[&](double a,double b){
                const auto p=point(0.,a),q=point(0.,b),r=point(10.,b),s=point(10.,a);
                tri(p,q,r);tri(p,r,s);
            };
            if(paint){band(-.05,0.);band(0.,.05);}else{band(-4.,-.05);band(.05,4.);}
            FinishRange(mesh,range);
            const uint32_t id=uint32_t(mesh.ranges.size()),mat=paint?paintMat:roadMat;
            mesh.ranges.push_back(range);mesh.deformations.emplace_back();mesh.motions.emplace_back();
            mesh.skin.resize(mesh.vertices.size());
            if(!scene.triangleSolids.empty())scene.triangleSolids.resize(mesh.indices.size()/3u,Invalid);
            scene.mg2ForestParts.push_back({id,mat});
            WorldObject o{};o.origin=*origin;o.current=FromMatrix(XMMatrixIdentity());o.previous=o.current;
            o.mesh=id;o.material=mat;o.boundRadius=6.5f;o.tileLayer=TerrainTileLayer;objects.push_back(o);
        }
    }
    // A 960 m straight walk on the inner side of the southern native street.
    // PATCH-008 road side is -Z after glTF conversion; sidewalk points inward.
    for(unsigned j=0;j<800u;++j){
        const double x=c.x-480.+1.2*double(j),z=c.z-500.+4.;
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
