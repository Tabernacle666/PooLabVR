#pragma once
#include "BuildingSession.h"
#include <cfloat>

namespace OASIS {
// The ground-floor authored rooms are permanent content. Use the same rigid
// registration as the original beta Rockstar installation (not a forest cut).
inline void InstallUrbanStudio(SceneData& scene,WorldRegistry& world,const BuildingSession& office){
    const auto* floor=office.Plan().At(0);
    if(!floor){DiagnosticLine("urban_studio_missing reason=no_ground_floor\r\n");return;}
    const auto room=[&](unsigned slot)->const Buildings::Room*{
        for(const auto& r:floor->rooms)if((r.id&0xffffu)==slot&&r.use==Buildings::Use::Lounge)return &r;
        return nullptr;
    };
    const auto staged=[](const wchar_t* key){
        const DWORD count=GetEnvironmentVariableW(key,nullptr,0);
        if(!count)return std::wstring{};
        std::wstring path(count,L'\0');
        const DWORD n=GetEnvironmentVariableW(key,path.data(),count);
        if(!n||n>=count)return std::wstring{};
        path.resize(n);return path;
    };
    const auto place=[&](const char* name,const std::wstring& path,std::span<const Buildings::Point> positions,float yaw){
        try{
            if(path.empty())throw std::runtime_error("missing staged asset path");
            auto source=LoadSceneGLTF(path,false,false);
            if(source.objects.empty())throw std::runtime_error("no geometry");
            // Use authored vertex bounds; the asset origins are not floor anchors.
            XMFLOAT3 lo{FLT_MAX,FLT_MAX,FLT_MAX},hi{-FLT_MAX,-FLT_MAX,-FLT_MAX};
            for(const auto& part:source.objects){
                const auto& range=source.meshes.ranges.at(part.mesh);
                for(uint32_t i=range.firstVertex;i<range.firstVertex+range.vertexCount;++i){
                    auto v=source.meshes.vertices[i].position;
                    v=TransformPoint({v.x*part.scale.x,v.y*part.scale.y,v.z*part.scale.z},Matrix(part.current));
                    lo={std::min(lo.x,v.x),std::min(lo.y,v.y),std::min(lo.z,v.z)};
                    hi={std::max(hi.x,v.x),std::max(hi.y,v.y),std::max(hi.z,v.z)};
                }
            }
            const auto registered=scene.mg2ForestParts.size();
            const auto offset=AppendRigidAsset(scene,static_cast<const SceneData&>(source));
            scene.mg2ForestParts.resize(registered);
            std::vector<WorldObject> objects;
            objects.reserve(source.objects.size()*positions.size());
            for(const auto p:positions){
            const auto at=office.Scene(p);
            const auto root=XMMatrixTranslation(-(lo.x+hi.x)*.5f,-lo.y,-(lo.z+hi.z)*.5f)*
                XMMatrixRotationY(office.PlacementYaw()+yaw)*XMMatrixTranslation(at.x,at.y,at.z);
            for(const auto& part:source.objects){
                WorldObject o{};o.current=FromMatrix(Matrix(part.current)*root);o.previous=o.current;
                o.scale=part.scale;o.mesh=offset.firstMesh+part.mesh;o.material=offset.firstMaterial+part.material;
                o.flags=part.flags;
                if(scene.materials[o.material].alphaMode==2u)o.flags|=AlphaBlendObject;
                const auto b=scene.meshes.ranges[o.mesh].bounds;
                o.boundRadius=std::max(.001f,b.w+Length({b.x,b.y,b.z}));
                objects.push_back(o);
            }
            }
            world.CreateBatch(objects);
            const auto at=office.Scene(positions.front());
            char line[384];std::snprintf(line,sizeof(line),
                "urban_room_asset=%s status=published parts=%zu instances=%zu xyz=%.3f,%.3f,%.3f size=%.3f,%.3f,%.3f warnings=%u\r\n",
                name,objects.size(),positions.size(),at.x,at.y,at.z,hi.x-lo.x,hi.y-lo.y,hi.z-lo.z,unsigned(source.assetDegraded));
            DiagnosticLine(line);
        }catch(const std::bad_alloc&){throw;}
        catch(const std::exception& error){
            const auto line=std::string("asset_unavailable source=urban_room asset=")+name+" reason="+error.what()+"\r\n";
            DiagnosticLine(line.c_str());
        }
    };
    if(const auto* music=room(7)){
        const auto& b=music->bounds;
        const std::array<Buildings::Point,1> drums{{{b.left+2.9f,.022f,b.back-1.15f}}};
        const std::array<Buildings::Point,1> guitar{{{b.left+5.0f,.022f,b.back-.50f}}};
        place("rockstar-1994",staged(L"OASIS_ROCKSTAR_GLB"),drums,XM_PI);
        place("urban-guitar",AssetPath(L"buildings/oasis/urban-guitar.gltf"),guitar,XM_PI);
    }else DiagnosticLine("urban_room_missing slot=7 music\r\n");
    if(const auto* library=room(9)){
        const auto& b=library->bounds;
        const auto path=staged(L"OASIS_LIBRARY_MODEL");
        // Each original module carries its 23 authored books and walnut shelves.
        std::array<Buildings::Point,4> shelves{};
        for(unsigned i=0;i<shelves.size();++i)shelves[i]={b.left+1.f+1.08f*i,.022f,b.back-.38f};
        place("PATCH011-library",path,shelves,0.f);
    }else DiagnosticLine("urban_room_missing slot=9 library\r\n");
}
}
