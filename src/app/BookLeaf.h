#pragma once
#include "Assets.h"
#include "PaperFracture.h"
#include "BookFormat.h"
#include "BookPhysicalProfile.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace OASIS {
class BookLeaf {
public:
    static constexpr unsigned Columns=128,Rows=4;
    using Contour=Paper::Contour<Columns>;
    Contour Full()const{
        Contour c;c.low.fill(-format_.HalfHeight());c.high.fill(format_.HalfHeight());return c;
    }
private:
    Paper::Format format_{};
    static constexpr Paper::Format Source{};
    static constexpr float SourceCaliper=.00012f;
    Paper::LeafScale scale_{1,1,1};
    std::array<XMFLOAT4X4,Columns+1> tangents_{};
    static constexpr unsigned Samples=Columns+1,ContourValues=2*Samples;
    std::array<uint32_t,2> moving_{},flat_{};
    const std::vector<SceneNode>* upstream_{};
    const std::vector<float>* upstreamWeights_{};
    std::vector<SceneNode> poses_;
    std::vector<float> weights_;
    uint32_t root_{},boneStart_{},weightRoot_{};

    uint32_t Mesh(SceneData& scene,bool verso,bool moving) {
        auto& m=scene.meshes;
        MeshRange range{};
        range.firstVertex=uint32_t(m.vertices.size());
        range.firstIndex=uint32_t(m.indices.size());
        range.firstMeshlet=uint32_t(m.meshlets.size());
        const float normal=verso?1.f:-1.f;
        const unsigned columns=moving?Columns:1u,rows=moving?Rows:1u;
        for(unsigned c=0;c<=columns;++c){
            const float u=float(c)/columns;
            for(unsigned r=0;r<=rows;++r){
                const float y=std::lerp(-Source.HalfHeight(),Source.HalfHeight(),float(r)/rows);
                m.vertices.push_back({{Source.width*u,y,normal*SourceCaliper*.5f},
                    {0.f,0.f,normal},{verso?1.f-u:u,.5f-y/Source.height}});
            }
        }
        auto triangle=[&](uint32_t a,uint32_t b,uint32_t c){
            if(!verso)std::swap(b,c);
            m.indices.insert(m.indices.end(),{a,b,c});
        };
        for(unsigned c=0;c<columns;++c)for(unsigned r=0;r<rows;++r){
            const auto a=range.firstVertex+c*(rows+1)+r,b=a+rows+1;
            triangle(a,b,b+1);triangle(a,b+1,a+1);
        }
        FinishRange(m,range);
        const uint32_t mesh=uint32_t(m.ranges.size());
        m.ranges.push_back(range);m.deformations.emplace_back();m.motions.emplace_back();
        m.skin.resize(m.vertices.size());
        if(moving){
            auto& motion=m.motions.back();motion.node=root_;
            motion.morphStart=MeshMotion::PaperContour;motion.morphCount=ContourValues;
            motion.weightStart=weightRoot_;motion.boneStart=boneStart_;motion.boneCount=Samples;
            for(unsigned c=0;c<=columns;++c)for(unsigned r=0;r<=rows;++r)
                m.skin[range.firstVertex+c*(rows+1)+r].joints.x=c;
        }
        if(!scene.triangleSolids.empty())scene.triangleSolids.resize(m.indices.size()/3u,Invalid);
        return mesh;
    }
public:
    static void Publish(RenderScene& scene,uint32_t mesh,uint32_t material,
                        uint32_t id,FXMMATRIX matrix,bool deformed=false,XMFLOAT3 scale={1,1,1}) {
        RenderObject object{};
        object.mesh=mesh;object.material=material;object.id=id;
        object.current=object.previous=FromMatrix(matrix);
        object.scale=scale;
        object.flags=NoCollision|DynamicObject|(deformed?uint32_t(DeformedObject):0u);
        scene.objects.push_back(object);
    }
    static XMFLOAT3 FlatScale(const Paper::Profile& profile){
        const auto s=Paper::ScaleLeaf(Source,SourceCaliper,profile);return {s.x,s.y,s.z};
    }
    void Configure(const Paper::Profile& profile){
        format_=profile.format;scale_=Paper::ScaleLeaf(Source,SourceCaliper,profile);
    }
    void Install(SceneData& scene){
        upstream_=scene.liveNodePoses;upstreamWeights_=scene.liveMorphWeights;
        root_=uint32_t(scene.nodes.size());weightRoot_=uint32_t(scene.weights.size());
        boneStart_=uint32_t(scene.bones.size());
        scene.nodes.emplace_back();scene.nodeOrder.push_back(root_);
        for(unsigned c=0;c<Samples;++c){
            const uint32_t node=uint32_t(scene.nodes.size());
            SceneNode n{};n.matrixOnly=1;
            XMStoreFloat4x4(&n.matrix,XMMatrixIdentity());
            scene.nodes.push_back(n);scene.nodeOrder.push_back(node);
            BoneBinding bone{};bone.node=node;
            XMStoreFloat4x4(&bone.inverseBind,XMMatrixIdentity());
            scene.bones.push_back(bone);
            scene.weights.push_back(-Source.HalfHeight());scene.weights.push_back(Source.HalfHeight());
        }
        for(unsigned f=0;f<2;++f){
            moving_[f]=Mesh(scene,f!=0,true);flat_[f]=Mesh(scene,f!=0,false);
        }
        poses_=scene.nodes;weights_=scene.weights;
        Sync();scene.liveNodePoses=&poses_;scene.liveMorphWeights=&weights_;
    }
    void Sync(){
        if(upstream_){
            if(upstream_->size()!=root_)Fail("Book animation upstream shape");
            std::copy(upstream_->begin(),upstream_->end(),poses_.begin());
        }
        if(upstreamWeights_){
            if(upstreamWeights_->size()!=weightRoot_)Fail("Book weight upstream shape");
            std::copy(upstreamWeights_->begin(),upstreamWeights_->end(),weights_.begin());
        }
    }
    static XMFLOAT2 Interval(const Contour& contour,float u){
        const float at=std::clamp(u,0.f,1.f)*Columns;
        const auto c=std::min(Columns,unsigned(at)),next=std::min(Columns,c+1u);
        const float t=at-float(c);
        return {std::lerp(contour.low[c],contour.low[next],t),
                std::lerp(contour.high[c],contour.high[next],t)};
    }
    static bool Contains(const Contour& contour,float u,float y,float tolerance=0.f){
        if(u<0.f||u>1.f)return false;
        const auto v=Interval(contour,u);
        return v.y-v.x>.00015f&&y>=v.x-tolerance&&y<=v.y+tolerance;
    }
    XMFLOAT3 ClampGrip(const Contour& contour,float u,float y)const{
        u=std::clamp(u,0.f,1.f);
        const auto v=Interval(contour,u);
        return {format_.width*u,std::clamp(y,v.x,v.y),0.f};
    }
    XMMATRIX GripTangent(XMFLOAT3 anchor)const{
        const unsigned col=std::min(Columns,unsigned(std::lround(
            std::clamp(anchor.x/format_.width,0.f,1.f)*Columns)));
        return XMLoadFloat4x4(&tangents_[col]);
    }
    void Bend(const Contour& contour,float t,float opening,float leftTop,float rightTop,float curl,float lift,float stackDepth,float flexibility=1.f){
        const float closed=(1.f-opening)*XM_PI;
        const auto right=XMMatrixRotationY(closed)*XMMatrixTranslation(0,0,stackDepth*(1.f-opening));
        const auto start=TransformPoint({0,0,rightTop-.00055f},right);
        const float endZ=leftTop-.00055f;
        float x=std::lerp(start.x,0.f,t),z=std::lerp(start.z,endZ,t);
        const float envelope=std::sin(XM_PI*t);
        const auto tangent=[&](float u){
            return std::lerp(closed,XM_PI,t)+envelope*(u-.28f)*(.94f+.55f*curl)*flexibility;
        };
        const auto mirror=XMMatrixScaling(1,1,-1);
        for(unsigned c=0;c<Samples;++c){
            weights_[weightRoot_+2*c]=contour.low[c]/scale_.y;
            weights_[weightRoot_+2*c+1]=contour.high[c]/scale_.y;
            const float u=float(c)/Columns,bend=tangent(u);
            const float twist=lift*envelope*u*u*.48f*flexibility;
            const auto transform=XMMatrixTranslation(-format_.width*u,0,0)*
                XMMatrixRotationX(twist)*XMMatrixRotationY(bend)*XMMatrixTranslation(x,0,z);
            XMStoreFloat4x4(&tangents_[c],transform);
            const auto physical=XMMatrixScaling(scale_.x,scale_.y,scale_.z)*transform;
            XMStoreFloat4x4(&poses_[root_+1u+c].matrix,mirror*physical*mirror);
            const float mid=tangent(u+.5f/Columns);
            x+=format_.width/Columns*std::cos(mid);z-=format_.width/Columns*std::sin(mid);
        }
    }
    void Moving(RenderScene& scene,uint32_t front,uint32_t back,FXMMATRIX world)const{
        Publish(scene,moving_[0],front,0x56800000u,world,true);
        Publish(scene,moving_[1],back,0x56800001u,world,true);
    }
    const std::array<uint32_t,2>& Flat()const{return flat_;}
};
}
