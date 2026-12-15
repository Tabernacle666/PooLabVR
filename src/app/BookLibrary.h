#pragma once
#include "Assets.h"
#include "BookLibraryLayout.h"

namespace OASIS {
struct LibrarySupport {
    Pose frame;
    std::map<int,Paper::ShelfBounds> planes;
    // Derive the same physical support surfaces that the player sees.
    // The rigid import may already have baked the node transformations.
    void Read(const SceneData& asset,const Pose& placement){
        frame=placement;planes.clear();
        for(const auto& part:asset.objects){
            const auto transform=XMMatrixScaling(part.scale.x,part.scale.y,part.scale.z)*Matrix(part.current);
            const auto& range=asset.meshes.ranges.at(part.mesh);
            for(uint32_t i=range.firstIndex;i+2<range.firstIndex+range.indexCount;i+=3){
                const auto a=TransformPoint(asset.meshes.vertices[asset.meshes.indices[i]].position,transform);
                const auto b=TransformPoint(asset.meshes.vertices[asset.meshes.indices[i+1]].position,transform);
                const auto c=TransformPoint(asset.meshes.vertices[asset.meshes.indices[i+2]].position,transform);
                if(std::max({a.y,b.y,c.y})-std::min({a.y,b.y,c.y})>.0015f)continue;
                const float area=.5f*std::abs((b.x-a.x)*(c.z-a.z)-(b.z-a.z)*(c.x-a.x));
                if(area<1.e-9f)continue;
                const int key=int(std::lround((a.y+b.y+c.y)*1000.f/3.f));
                auto& plane=planes[key];plane.y=float(key)*.001f;
                plane.Add(area,a.x,a.z,b.x,b.z,c.x,c.z);
            }
        }
    }
    Pose WorldSlot(const Paper::SlotPoint& slot)const{
        // glTF cabinet front +Z becomes -Z in the engine. The closed
        // book extends along -X from its spine, hence +Z after rotation.
        return FromMatrix(XMMatrixRotationY(XM_PIDIV2)*
            XMMatrixTranslation(slot.x,slot.y,slot.z)*Matrix(frame));
    }
};
}
