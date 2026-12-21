#pragma once
#include "G27Controls.h"
#include "VehicleLampOptics.h"

namespace OASIS::VehicleLab::G27 {
// Local additions to the live copy only. Never rewrite the source GLB.
inline unsigned Material(SceneData& scene,bool amber){
    AssetMaterial m{};
    m.colorRoughness=amber?XMFLOAT4{.92f,.38f,.04f,.3f}:XMFLOAT4{.014f,.016f,.018f,.51f};
    if(amber)m.emissionMetallic={2.4f,.69f,.05f,0.f};
    scene.materialNames.emplace_back(amber?"Cab selection":"Wiper rubber");
    scene.materials.push_back(m);
    return unsigned(scene.materials.size()-1);
}
inline unsigned Part(SceneData& scene,unsigned root,unsigned material,XMFLOAT3 size,bool pane=false,unsigned mesh=Invalid){
    const auto id=unsigned(scene.nodes.size());
    SceneNode node{};node.parent=root;node.scale=size;
    scene.nodes.push_back(node);
    scene.nodeNames.push_back("CabPart"+std::to_string(id));
    scene.nodeOrder.push_back(id);
    RenderObject object{};
    object.mesh=mesh==Invalid?AppendBuildingBox(scene,pane):mesh;
    scene.meshes.motions[object.mesh].node=id;
    object.id=unsigned(scene.objects.size());
    object.material=material;object.flags=DynamicObject|NoCollision;
    scene.objects.push_back(object);
    return id;
}
inline void Signal(RenderScene& scene,XMFLOAT3 p,XMFLOAT3 direction){
    auto lamp=RoadTailEmitter(p,direction,1.f);
    lamp.color={1.f,.32f,.008f};
    scene.microLights.push_back(lamp);
}
// One seven-segment position in the gap below KM/H, plus a mode
// indicator. No overlay and no extra text pass in either eye.
struct GearDisplay {
    unsigned segments[8]{},automatic[7]{};
    void Add(SceneData& scene,unsigned root){
        const auto amber=Material(scene,true);
        constexpr int offsets[][2]={{0,2},{1,1},{1,-1},{0,-2},{-1,-1},{-1,1},{0,0},{2,-2}};
        for(int i=0;i<8;++i){
            const bool across=i==0||i==3||i==6;
            segments[i]=Part(scene,root,amber,{across?.015f:.0035f,i!=7&&!across?.014f:.0035f,.0015f});
            scene.nodes[segments[i]].pose.p={-.453f+.008f*offsets[i][0],.659f+.008f*offsets[i][1],-.294f};
            if(i<7){
                const auto size=scene.nodes[segments[i]].scale;
                automatic[i]=Part(scene,root,amber,size);
                scene.nodes[automatic[i]].pose.p=scene.nodes[segments[i]].pose.p;
                scene.nodes[automatic[i]].pose.p.x-=.024f;
            }
        }
    }
    void Show(std::vector<bool>& visible,const Controls& c,int gear,bool enabled)const{
        constexpr unsigned masks[]{80,6,91,79,102,109,125}; // r, 1 ... 6
        const unsigned bits=c.Neutral()?84u:masks[std::clamp(gear,0,6)];
        for(unsigned i=0;i<7;++i)visible[segments[i]]=enabled&&(bits&Bit(i));
        for(unsigned i=0;i<7;++i)visible[automatic[i]]=enabled&&!c.manual&&(119u&Bit(i)); // A
        visible[segments[7]]=enabled&&(c.manual||(c.hold>0.&&c.blink<.36));
    }
};
struct Blades {
    unsigned parts[2][2]{};
    void Add(SceneData& scene,unsigned root){
        const auto rubber=Material(scene,false);
        for(auto& side:parts){
            side[0]=Part(scene,root,rubber,{.31f,.009f,.011f});
            side[1]=Part(scene,root,rubber,{.44f,.015f,.016f});
        }
    }
    void Sweep(std::vector<SceneNode>& nodes,double phase)const{
        // The GT glass rises towards the cabin, along glTF +Z.
        for(int i=0;i<2;++i){
            const float side=i?1.f:-1.f;
            const float a=float(.12+.695*(1.-std::cos(phase)));
            const float dx=-side*std::cos(a),dy=.54f*std::sin(a),dz=.841665f*std::sin(a);
            for(int j=0;j<2;++j){
                auto& p=nodes[parts[i][j]].pose;
                const float t=j?.31f:.155f;
                p.p={side*.54f+t*dx,.784f+t*dy+(j?0.f:.012f),-.715f+t*dz};
                XMStoreFloat4(&p.q,XMQuaternionNormalize(XMVectorSet(0,-dz,dy,1.f+dx)));
            }
        }
    }
};
}
