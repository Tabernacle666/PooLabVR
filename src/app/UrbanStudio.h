#pragma once
#include "BuildingSession.h"
namespace OASIS {
inline void InstallUrbanStudio(SceneData& scene,WorldRegistry& world,const BuildingSession& office){
    const auto* floor=office.Plan().At(0);
    if(!floor)Fail("Urban studio ground floor absent");
    const auto room=std::find_if(floor->rooms.begin(),floor->rooms.end(),[](const auto& r){
        return r.use==Buildings::Use::Lounge;
    });
    if(room==floor->rooms.end())Fail("Urban studio room absent");
    const DWORD count=GetEnvironmentVariableW(L"OASIS_ROCKSTAR_GLB",nullptr,0);
    if(!count)Fail("Urban studio drum asset absent");
    std::wstring drums(count,L'\0');
    const DWORD n=GetEnvironmentVariableW(L"OASIS_ROCKSTAR_GLB",drums.data(),count);
    if(!n||n>=count)Fail("Urban studio drum asset path");
    drums.resize(n);
    const auto& b=room->bounds;
    const auto place=[&](const std::wstring& path,Buildings::Point p,float yaw){
        auto source=LoadSceneGLTF(path,false,false);
        if(source.objects.empty()||source.assetDegraded)Fail("Urban studio instrument import");
        const auto offset=AppendRigidAsset(scene,static_cast<const SceneData&>(source));
        const auto at=office.Scene(p);
        const auto root=XMMatrixRotationY(office.PlacementYaw()+yaw)*XMMatrixTranslation(at.x,at.y,at.z);
        std::vector<WorldObject> objects;
        for(const auto& part:source.objects){
            WorldObject o{};o.current=FromMatrix(Matrix(part.current)*root);o.previous=o.current;
            o.scale=part.scale;o.mesh=offset.firstMesh+part.mesh;o.material=offset.firstMaterial+part.material;
            o.flags=part.flags|BuildingObject;
            o.tileLayer=int32_t(office.Definition().id%16384u)*64+2;
            const auto bounds=scene.meshes.ranges[o.mesh].bounds;
            o.boundRadius=std::max(.001f,bounds.w+Length({bounds.x,bounds.y,bounds.z}));
            objects.push_back(o);
        }
        world.CreateBatch(objects);
    };
    place(drums,{(b.left+b.right)*.5f,.020f,b.back-1.20f},0.f);
    place(AssetPath(L"buildings/oasis/urban-guitar.gltf"),{b.right-.80f,.020f,b.back-.55f},XM_PI);
    DiagnosticLine("urban_studio floor=0 drum=PATCH022 guitar=urban-guitar room=dedicated\r\n");
}
}
