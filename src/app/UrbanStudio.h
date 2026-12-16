#pragma once
#include "BuildingSession.h"
namespace OASIS {
inline void InstallUrbanStudio(SceneData& scene,WorldRegistry& world,const BuildingSession& office){
    const auto* floor=office.Plan().At(0);
    if(!floor){DiagnosticLine("urban_studio_missing reason=no_ground_floor\r\n");return;}
    const auto room=std::find_if(floor->rooms.begin(),floor->rooms.end(),[](const auto& r){
        return r.use==Buildings::Use::Lounge;
    });
    if(room==floor->rooms.end()){DiagnosticLine("urban_studio_missing reason=no_music_room\r\n");return;}
    const DWORD count=GetEnvironmentVariableW(L"OASIS_ROCKSTAR_GLB",nullptr,0);
    std::wstring drums(count,L'\0');
    if(count){
        const DWORD n=GetEnvironmentVariableW(L"OASIS_ROCKSTAR_GLB",drums.data(),count);
        if(n&&n<count)drums.resize(n);else drums.clear();
    }
    const auto& b=room->bounds;
    const auto place=[&](const char* name,const std::wstring& path,Buildings::Point p,float yaw){
        try{
        if(path.empty())throw std::runtime_error("missing staged asset path");
        auto source=LoadSceneGLTF(path,false,false);
        if(source.objects.empty())throw std::runtime_error("no instrument geometry");
        // Preserve authored geometry and PBR during physical material migration.
        const bool warnings=source.assetDegraded;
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
        char line[256];std::snprintf(line,sizeof(line),"urban_instrument=%s status=installed parts=%zu asset_warnings=%u\r\n",name,objects.size(),unsigned(warnings));DiagnosticLine(line);
        }catch(const std::bad_alloc&){throw;}
        catch(const std::exception& error){
            const auto line=std::string("asset_unavailable source=urban_studio asset=")+name+" reason="+error.what()+"\r\n";
            DiagnosticLine(line.c_str());
        }
    };
    place("rockstar-1994",drums,{(b.left+b.right)*.5f,.020f,b.back-1.20f},0.f);
    place("urban-guitar",AssetPath(L"buildings/oasis/urban-guitar.gltf"),{b.right-.80f,.020f,b.back-.55f},XM_PI);
}
}
