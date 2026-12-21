#pragma once
#include "Surface.h"
#include "Assets.h"
namespace OASIS::Pelagic {
inline TextureData texture(Finish m){
    TextureData out{};
    out.width=out.height=m==Finish::Hide?1024:256;
    out.format=DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
    auto& b=out.bytes;const unsigned w=out.width;
    b.reserve(w*w*6);
    for(unsigned y=0;y<w;y++)for(unsigned x=0;x<w;x++){
        const auto c=pigment(m,(x+.5)/w,(y+.5)/w);
        for(double h:{c.x,c.y,c.z,255.})b.push_back(std::byte(uint8_t(std::clamp(h,0.,255.))));
    }
    out.offsets.push_back(0);
    for(unsigned n=w/2;n;n/=2){
        size_t from=out.offsets.back();
        out.offsets.push_back(b.size());
        for(unsigned y=0;y<n;y++)for(unsigned x=0;x<n;x++)for(unsigned i=0;i<4;i++){
            auto k=from+8*(y*n*2+x)+i;
            b.push_back(std::byte((unsigned(b[k])+unsigned(b[k+4])+unsigned(b[k+8*n])+unsigned(b[k+8*n+4])+2)/4));
        }
    }
    out.mips=uint32_t(out.offsets.size());return out;
}
struct Upload {
    SceneData& scene;
    std::map<Finish,uint32_t> paints;
    explicit Upload(SceneData& s):scene(s){}
    uint32_t paint(Finish m){
        auto it=paints.find(m);if(it!=paints.end())return it->second;
        auto c=palette[size_t(m)];
        AssetMaterial a{};a.doubleSided=1;
        a.colorRoughness={1,1,1,c.rough};
        a.albedo=uint32_t(scene.textures.size());
        scene.textures.push_back(texture(m));
        if(c.light>0)a.emissive=a.albedo;
        a.emissionMetallic={c.light,c.light,c.light,c.metal};
        auto id=uint32_t(scene.materials.size());
        scene.materials.push_back(a);scene.materialNames.push_back("Marine / "+std::to_string(unsigned(m)));
        paints.emplace(m,id);return id;
    }
    // Animation.cpp mirrors glTF bind space in Z. Mirror translations here,
    // and keep the actual vertex stream in OASIS local space.
    MeshMotion skin(const Form& f){
        MeshMotion motion{};
        if(f.skeleton.size()<2)return motion;
        motion.node=uint32_t(scene.nodes.size());
        motion.boneStart=uint32_t(scene.bones.size());
        motion.boneCount=uint32_t(f.skeleton.size());
        for(auto& j:f.skeleton){
            V delta=j.pivot;
            SceneNode node{};
            if(j.parent>=0){
                node.parent=motion.node+uint32_t(j.parent);
                delta=delta-f.skeleton[size_t(j.parent)].pivot;
            }
            node.pose.p={float(delta.x),float(delta.y),float(-delta.z)};
            auto index=uint32_t(scene.nodes.size());
            scene.nodes.push_back(node);scene.nodeOrder.push_back(index);
            if(!scene.nodeNames.empty())scene.nodeNames.emplace_back("Marine");
            BoneBinding bone{};bone.node=index;
            XMStoreFloat4x4(&bone.inverseBind,XMMatrixTranslation(float(-j.pivot.x),float(-j.pivot.y),float(j.pivot.z)));
            scene.bones.push_back(bone);
        }
        return motion;
    }
    uint32_t mesh(const Surface& src,const MeshMotion& motion){
        auto& dst=scene.meshes;
        MeshRange r{};r.firstVertex=uint32_t(dst.vertices.size());
        r.firstIndex=uint32_t(dst.indices.size());r.firstMeshlet=uint32_t(dst.meshlets.size());
        dst.skin.resize(dst.vertices.size()+src.v.size());
        for(auto& v:src.v){
            if(motion.boneCount){
                auto& skin=dst.skin[dst.vertices.size()];
                skin.joints={uint32_t(v.w.a),uint32_t(v.w.b),0,0};
                skin.weights={1.f-float(v.w.t),float(v.w.t),0,0};
            }
            dst.vertices.push_back({{float(v.p.x),float(v.p.y),float(v.p.z)},
                {float(v.n.x),float(v.n.y),float(v.n.z)},{v.u,v.v}});
        }
        for(auto i:src.i)dst.indices.push_back(r.firstVertex+i);
        FinishRange(dst,r);
        const auto id=uint32_t(dst.ranges.size());
        dst.ranges.push_back(r);dst.motions.push_back(motion);dst.deformations.emplace_back();
        if(!scene.meshNodeNames.empty())scene.meshNodeNames.emplace_back("Marine");
        return id;
    }
};
}
