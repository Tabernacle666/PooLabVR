#pragma once
#include "Assets.h"
#include "PaperFracture.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace OASIS {

// Continuous printed paper. The native compute deformation path remaps the
// contour in sheet space, then skins it, then uses the resulting vertices for
// raster, bounds and ray tracing. No material cutout or replacement texture.
class BookLeaf {
public:
    static constexpr float Width=.171f,HalfHeight=.1178f;
    static constexpr unsigned Columns=128,Rows=4;
private:
    static constexpr unsigned Samples=Columns+1,ContourValues=2*Samples;
    struct Sheet {
        std::array<uint32_t,2> attached{},fragment{};
        uint32_t node{},bone{},attachedWeights{},fragmentWeights{};
    };
    std::vector<Sheet> sheets_;
    const std::vector<SceneNode>* upstream_{};
    const std::vector<float>* upstreamWeights_{};
    std::vector<SceneNode> poses_;
    std::vector<float> weights_;
    uint32_t root_{},weightRoot_{};
    int bent_{-1};

    uint32_t Mesh(SceneData& scene,const Sheet& sheet,bool verso,bool fragment) {
        auto& m=scene.meshes;
        MeshRange range{};
        range.firstVertex=uint32_t(m.vertices.size());
        range.firstIndex=uint32_t(m.indices.size());
        range.firstMeshlet=uint32_t(m.meshlets.size());
        const float normal=verso?1.f:-1.f;
        const unsigned rows=fragment?1u:Rows;
        for(unsigned c=0;c<=Columns;++c){
            const float u=float(c)/Columns;
            for(unsigned r=0;r<=rows;++r){
                const float y=std::lerp(-HalfHeight,HalfHeight,float(r)/rows);
                m.vertices.push_back({{Width*u,y,normal*.00006f},
                    {0.f,0.f,normal},{verso?1.f-u:u,.5f-y/(2.f*HalfHeight)}});
            }
        }
        auto triangle=[&](uint32_t a,uint32_t b,uint32_t c){
            if(!verso)std::swap(b,c);
            m.indices.insert(m.indices.end(),{a,b,c});
        };
        for(unsigned c=0;c<Columns;++c)for(unsigned r=0;r<rows;++r){
            const auto a=range.firstVertex+c*(rows+1)+r,b=a+rows+1;
            triangle(a,b,b+1);triangle(a,b+1,a+1);
        }
        FinishRange(m,range);
        const uint32_t mesh=uint32_t(m.ranges.size());
        m.ranges.push_back(range);m.deformations.emplace_back();m.motions.emplace_back();
        m.skin.resize(m.vertices.size());
        auto& motion=m.motions.back();
        motion.node=root_;
        // The contour uses the existing live-weight stream, not a dense
        // morph-target matrix. Its revision and visibility are tracked by
        // the same mechanism as any other live deformation.
        motion.morphStart=MeshMotion::PaperContour;
        motion.morphCount=ContourValues;
        motion.weightStart=fragment?sheet.fragmentWeights:sheet.attachedWeights;
        if(!fragment){
            motion.boneStart=sheet.bone;
            motion.boneCount=Samples;
            for(unsigned c=0;c<=Columns;++c)for(unsigned r=0;r<=rows;++r)
                m.skin[range.firstVertex+c*(rows+1)+r].joints.x=c;
        }
        if(!scene.triangleSolids.empty())scene.triangleSolids.resize(m.indices.size()/3u,Invalid);
        return mesh;
    }
    static void Publish(RenderScene& scene,uint32_t mesh,uint32_t material,
                        uint32_t id,FXMMATRIX matrix) {
        RenderObject object{};
        object.mesh=mesh;object.material=material;object.id=id;
        object.current=object.previous=FromMatrix(matrix);
        object.scale={1.f,1.f,1.f};
        object.flags=NoCollision|DynamicObject|DeformedObject;
        scene.objects.push_back(object);
    }
    static void AppendContour(SceneData& scene){
        for(unsigned c=0;c<Samples;++c){
            scene.weights.push_back(-HalfHeight);scene.weights.push_back(HalfHeight);
        }
    }
    void WriteContour(uint32_t first,const Paper::Contour<Columns>& contour){
        for(unsigned c=0;c<Samples;++c){
            weights_[first+2*c]=contour.low[c];
            weights_[first+2*c+1]=contour.high[c];
        }
    }
    void Reset(unsigned index){
        const auto first=sheets_[index].node;
        for(unsigned c=0;c<Samples;++c)
            XMStoreFloat4x4(&poses_[first+c].matrix,XMMatrixIdentity());
    }
public:
    void Install(SceneData& scene,size_t leafCount){
        upstream_=scene.liveNodePoses;upstreamWeights_=scene.liveMorphWeights;
        root_=uint32_t(scene.nodes.size());weightRoot_=uint32_t(scene.weights.size());
        scene.nodes.emplace_back();scene.nodeOrder.push_back(root_);
        sheets_.resize(leafCount);
        for(auto& sheet:sheets_){
            sheet.node=uint32_t(scene.nodes.size());
            sheet.bone=uint32_t(scene.bones.size());
            for(unsigned c=0;c<Samples;++c){
                const uint32_t node=uint32_t(scene.nodes.size());
                SceneNode n{};n.matrixOnly=1;
                XMStoreFloat4x4(&n.matrix,XMMatrixIdentity());
                scene.nodes.push_back(n);scene.nodeOrder.push_back(node);
                BoneBinding bone{};bone.node=node;
                XMStoreFloat4x4(&bone.inverseBind,XMMatrixIdentity());
                scene.bones.push_back(bone);
            }
            sheet.attachedWeights=uint32_t(scene.weights.size());AppendContour(scene);
            sheet.fragmentWeights=uint32_t(scene.weights.size());AppendContour(scene);
            for(unsigned f=0;f<2;++f){
                sheet.attached[f]=Mesh(scene,sheet,f!=0,false);
                sheet.fragment[f]=Mesh(scene,sheet,f!=0,true);
            }
        }
        poses_=scene.nodes;weights_=scene.weights;
        Sync();
        scene.liveNodePoses=&poses_;scene.liveMorphWeights=&weights_;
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
    // Sample the actual surviving paper, not its original rectangle.
    // Both the attached surface and the removed corner are graspable.
    XMFLOAT2 Interval(unsigned index,bool fragment,float u)const{
        const auto& sheet=sheets_[index];
        const auto first=fragment?sheet.fragmentWeights:sheet.attachedWeights;
        const float at=std::clamp(u,0.f,1.f)*Columns;
        const auto c=std::min(Columns,unsigned(at)),next=std::min(Columns,c+1u);
        const float t=at-float(c);
        return {std::lerp(weights_[first+2*c],weights_[first+2*next],t),
                std::lerp(weights_[first+2*c+1],weights_[first+2*next+1],t)};
    }
    bool Contains(unsigned index,bool fragment,float u,float y,float tolerance=0.f)const{
        if(u<0.f||u>1.f)return false;
        const auto v=Interval(index,fragment,u);
        return v.y-v.x>.00015f&&y>=v.x-tolerance&&y<=v.y+tolerance;
    }
    XMFLOAT3 ClampGrip(unsigned index,bool fragment,float u,float y)const{
        u=std::clamp(u,0.f,1.f);
        const auto v=Interval(index,fragment,u);
        return {Width*u,std::clamp(y,v.x,v.y),0.f};
    }
    XMFLOAT3 Tear(unsigned index,const Paper::Pull& pull){
        auto split=Paper::Corner<Columns>(Width,HalfHeight,pull);
        WriteContour(sheets_[index].attachedWeights,split.remaining);
        WriteContour(sheets_[index].fragmentWeights,split.fragment);
        return {Width*split.gripU,split.gripY,0.f};
    }
    // The detached piece inherits the tangent of its actual deformed grip
    // point, not a generic rotation of the whole book.
    XMMATRIX GripTangent(unsigned index,XMFLOAT3 anchor)const{
        const unsigned col=std::min(Columns,unsigned(std::lround(
            std::clamp(anchor.x/Width,0.f,1.f)*Columns)));
        const auto mirror=XMMatrixScaling(1,1,-1);
        return mirror*XMLoadFloat4x4(&poses_[sheets_[index].node+col].matrix)*mirror;
    }
    void Bend(int index,float t,float opening,float leftTop,float rightTop,float curl,float lift){
        if(bent_>=0&&bent_!=index)Reset(unsigned(bent_));
        bent_=index;
        if(index<0)return;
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
        for(unsigned c=0;c<Samples;++c){
            const float u=float(c)/Columns,bend=tangent(u);
            const float twist=lift*envelope*u*u*.48f;
            const auto transform=XMMatrixTranslation(-Width*u,0,0)*
                XMMatrixRotationX(twist)*XMMatrixRotationY(bend)*XMMatrixTranslation(x,0,z);
            XMStoreFloat4x4(&poses_[sheets_[size_t(index)].node+c].matrix,mirror*transform*mirror);
            const float mid=tangent(u+.5f/Columns);
            x+=Width/Columns*std::cos(mid);z-=Width/Columns*std::sin(mid);
        }
    }
    void Moving(RenderScene& scene,unsigned index,uint32_t front,uint32_t back,FXMMATRIX world)const{
        Publish(scene,sheets_[index].attached[0],front,0x56800000u+2u*index,world);
        Publish(scene,sheets_[index].attached[1],back,0x56800001u+2u*index,world);
    }
    void RemainingFlat(RenderScene& scene,bool left,uint32_t material,uint32_t page,FXMMATRIX world)const{
        const unsigned index=(page-1u)/2u;
        const auto face=left?1u:0u;
        Publish(scene,sheets_[index].attached[face],material,0x56810000u+page,
                (left?XMMatrixRotationY(XM_PI):XMMatrixIdentity())*world);
    }
    void LooseFlat(RenderScene& scene,uint32_t front,uint32_t back,uint32_t leaf,FXMMATRIX world)const{
        // Once unbound, this is the actual remaining shape. It can coexist
        // with the independently moving corner removed earlier.
        Publish(scene,sheets_[leaf].attached[0],front,0x56830000u+2u*leaf,world);
        Publish(scene,sheets_[leaf].attached[1],back,0x56830001u+2u*leaf,world);
    }
    void CornerFlat(RenderScene& scene,uint32_t front,uint32_t back,uint32_t leaf,FXMMATRIX world)const{
        Publish(scene,sheets_[leaf].fragment[0],front,0x56820000u+2u*leaf,world);
        Publish(scene,sheets_[leaf].fragment[1],back,0x56820001u+2u*leaf,world);
    }
};
}
