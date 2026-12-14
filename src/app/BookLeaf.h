#pragma once
#include "Assets.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace OASIS {

// One continuous leaf, not a chain of independently rendered plates.
// The native skinning pass updates both vertices and normals, and the same
// deformed vertex buffer feeds raster, dynamic bounds and the ray geometry.
class BookLeaf {
public:
    static constexpr float Width=.171f,HalfHeight=.1178f;
    static constexpr unsigned Columns=128,Rows=12;
    enum Shape: unsigned {Whole,Remaining,Corner};
private:
    std::array<std::array<uint32_t,2>,2> moving_{};
    std::array<uint32_t,2> remainingFlat_{},cornerFlat_{};
    const std::vector<SceneNode>* upstream_{};
    std::vector<SceneNode> poses_;
    uint32_t root_{},boneStart_{};
    // One initial fracture path for this paper specimen. Both pieces share
    // exactly the same boundary in leaf coordinates, including the fibres.
    static float Seam(unsigned col) {
        const float u=float(col)/Columns;
        const float q=std::max(0.f,2.f*u-1.f);
        return -HalfHeight+q*(.103f+.0021f*std::sin(93.f*u)+.0013f*std::sin(217.f*u));
    }
    uint32_t Mesh(SceneData& scene,Shape shape,bool verso,bool moving,bool left=false) {
        auto& m=scene.meshes;
        MeshRange range{};
        range.firstVertex=uint32_t(m.vertices.size());
        range.firstIndex=uint32_t(m.indices.size());
        range.firstMeshlet=uint32_t(m.meshlets.size());
        const unsigned start=shape==Corner?Columns/2:0;
        const float normal=verso?1.f:-1.f;
        for(unsigned c=start;c<=Columns;++c) {
            const float u=float(c)/Columns;
            const float lo=shape==Remaining?Seam(c):-HalfHeight;
            const float hi=shape==Corner?Seam(c):HalfHeight;
            for(unsigned r=0;r<=Rows;++r){
                const float y=std::lerp(lo,hi,float(r)/Rows);
                m.vertices.push_back({{(left?-1.f:1.f)*Width*u,y,normal*.00006f},
                    {0.f,0.f,normal},{(verso||left)?1.f-u:u,.5f-y/(2.f*HalfHeight)}});
            }
        }
        const bool reverse=(normal<0.f)!=left;
        auto triangle=[&](uint32_t a,uint32_t b,uint32_t c){
            const auto& x=m.vertices[a].position;
            const auto& y=m.vertices[b].position;
            const auto& z=m.vertices[c].position;
            if(std::abs((y.x-x.x)*(z.y-x.y)-(y.y-x.y)*(z.x-x.x))<1.e-12f)return;
            if(reverse)std::swap(b,c);
            m.indices.insert(m.indices.end(),{a,b,c});
        };
        for(unsigned c=start;c<Columns;++c)for(unsigned r=0;r<Rows;++r){
            const auto a=range.firstVertex+(c-start)*(Rows+1)+r;
            const auto b=a+Rows+1;
            triangle(a,b,b+1);triangle(a,b+1,a+1);
        }
        FinishRange(m,range);
        const uint32_t mesh=uint32_t(m.ranges.size());
        m.ranges.push_back(range);m.deformations.emplace_back();m.motions.emplace_back();
        m.skin.resize(m.vertices.size());
        if(moving){
            auto& motion=m.motions.back();motion.node=root_;motion.boneStart=boneStart_;
            motion.boneCount=Columns+1;
            for(unsigned c=start;c<=Columns;++c)for(unsigned r=0;r<=Rows;++r)
                m.skin[range.firstVertex+(c-start)*(Rows+1)+r].joints.x=c;
        }
        if(!scene.triangleSolids.empty())scene.triangleSolids.resize(m.indices.size()/3u,Invalid);
        return mesh;
    }
    static void Publish(RenderScene& scene,uint32_t mesh,uint32_t material,
                        uint32_t id,FXMMATRIX matrix,bool moving) {
        RenderObject object{};
        object.mesh=mesh;object.material=material;object.id=id;
        object.current=object.previous=FromMatrix(matrix);
        object.scale={1.f,1.f,1.f};
        object.flags=NoCollision|DynamicObject|(moving?uint32_t(DeformedObject):0u);
        scene.objects.push_back(object);
    }
public:
    void Install(SceneData& scene){
        upstream_=scene.liveNodePoses;
        root_=uint32_t(scene.nodes.size());boneStart_=uint32_t(scene.bones.size());
        scene.nodes.emplace_back();scene.nodeOrder.push_back(root_);
        for(unsigned c=0;c<=Columns;++c){
            const uint32_t node=uint32_t(scene.nodes.size());
            SceneNode n{};n.matrixOnly=1;
            XMStoreFloat4x4(&n.matrix,XMMatrixIdentity());
            scene.nodes.push_back(n);scene.nodeOrder.push_back(node);
            BoneBinding bone{};bone.node=node;
            XMStoreFloat4x4(&bone.inverseBind,XMMatrixIdentity());
            scene.bones.push_back(bone);
        }
        poses_=scene.nodes;
        Sync();
        scene.liveNodePoses=&poses_;
        for(unsigned f=0;f<2;++f){
            moving_[0][f]=Mesh(scene,Whole,f!=0,true);
            moving_[1][f]=Mesh(scene,Remaining,f!=0,true);
            cornerFlat_[f]=Mesh(scene,Corner,f!=0,false);
        }
        remainingFlat_[0]=Mesh(scene,Remaining,false,false);
        remainingFlat_[1]=Mesh(scene,Remaining,false,false,true);
    }
    void Sync(){
        if(upstream_){
            if(upstream_->size()!=root_)Fail("Book animation upstream shape");
            std::copy(upstream_->begin(),upstream_->end(),poses_.begin());
        }
    }
    void Bend(float t,float opening,float leftTop,float rightTop,float curl,float lift){
        const float closed=(1.f-opening)*XM_PI;
        const auto right=XMMatrixRotationY(closed)*XMMatrixTranslation(0,0,.019f*(1.f-opening));
        const auto start=TransformPoint({0,0,rightTop-.00055f},right);
        const float endZ=leftTop-.00055f;
        float x=std::lerp(start.x,0.f,t),z=std::lerp(start.z,endZ,t);
        const float envelope=std::sin(XM_PI*t);
        const auto tangent=[&](float u){
            return std::lerp(closed,XM_PI,t)+envelope*(u-.28f)*(.94f+.55f*curl);
        };
        const auto mirror=XMMatrixScaling(1,1,-1);
        for(unsigned c=0;c<=Columns;++c){
            const float u=float(c)/Columns;
            const float bend=tangent(u);
            // The free corner can lift while the spine stays fixed.
            const float twist=lift*envelope*u*u*.48f;
            const auto transform=XMMatrixTranslation(-Width*u,0,0)*
                XMMatrixRotationX(twist)*XMMatrixRotationY(bend)*XMMatrixTranslation(x,0,z);
            XMStoreFloat4x4(&poses_[root_+1+c].matrix,mirror*transform*mirror);
            const float mid=tangent(u+.5f/Columns);
            x+=Width/Columns*std::cos(mid);z-=Width/Columns*std::sin(mid);
        }
    }
    void Moving(RenderScene& scene,bool torn,uint32_t front,uint32_t back,FXMMATRIX world)const{
        Publish(scene,moving_[torn?1:0][0],front,0x56800000u,world,true);
        Publish(scene,moving_[torn?1:0][1],back,0x56800001u,world,true);
    }
    void RemainingFlat(RenderScene& scene,bool left,uint32_t material,uint32_t page,FXMMATRIX world)const{
        Publish(scene,remainingFlat_[left?1:0],material,0x56810000u+page,world,false);
    }
    void CornerFlat(RenderScene& scene,uint32_t front,uint32_t back,uint32_t leaf,FXMMATRIX world)const{
        Publish(scene,cornerFlat_[0],front,0x56820000u+2u*leaf,world,false);
        Publish(scene,cornerFlat_[1],back,0x56820001u+2u*leaf,world,false);
    }
};
}
