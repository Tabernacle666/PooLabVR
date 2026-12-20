#pragma once
#include "Assets.h"
#include "MudCollision.h"
#include <map>

namespace OASIS::VehicleLab {

// Import the actual rigid mesh triangles while the source scene is still
// available. Each animated node owns an immutable mesh-local BVH. The
// relative swept path is evaluated using the same node matrices as rendering.
class VehicleMudCollision {
    using Vec=Matter::MudVec;
    struct Frame {
        XMFLOAT4X4 world{},inverse{};
        double radiusScale{1.};
        bool valid{};
    };
    struct Part {
        uint32_t node{};
        Matter::MudMesh mesh;
        Frame previous{},current{};
    };
    Vec origin_;
    std::vector<uint32_t> order_;
    std::vector<XMFLOAT4X4> worlds_;
    std::vector<Part> parts_;
    std::size_t triangles_{};
    double poseInterval_{};
    static Vec Coord(Vec p,const XMFLOAT4X4& matrix){
        XMFLOAT3 v;XMStoreFloat3(&v,XMVector3TransformCoord(
            XMVectorSet(float(p.x),float(p.y),float(p.z),1.f),XMLoadFloat4x4(&matrix)));
        return {v.x,v.y,v.z};
    }
    static Vec Normal(Vec n,const XMFLOAT4X4& inverse){
        XMFLOAT3 v;XMStoreFloat3(&v,XMVector3TransformNormal(
            XMVectorSet(float(n.x),float(n.y),float(n.z),0.f),XMMatrixTranspose(XMLoadFloat4x4(&inverse))));
        return {v.x,v.y,v.z};
    }
    static Vec Blend(Vec a,Vec b,double t){return a+(b-a)*t;}
public:
    VehicleMudCollision(const SceneData& scene,Vec origin)
        :origin_(origin),order_(scene.nodeOrder),worlds_(scene.nodes.size()){
        std::map<uint32_t,std::vector<Matter::MudTriangle>> byNode;
        const auto& m=scene.meshes;
        const auto point=[&](uint32_t i){const auto& p=m.vertices.at(i).position;return Vec{p.x,p.y,p.z};};
        for(const auto& object:scene.objects){
            if(object.mesh>=m.ranges.size()||object.mesh>=m.motions.size())continue;
            const auto& motion=m.motions[object.mesh];
            if(motion.node==Invalid||motion.node>=scene.nodes.size()||motion.boneCount)continue;
            // Transparent visual surfaces are not admitted as rigid colliders.
            if(object.material<scene.materials.size()&&scene.materials[object.material].alphaMode==2)continue;
            const auto& range=m.ranges[object.mesh];
            auto& triangles=byNode[motion.node];
            for(uint32_t j=0;j+2<range.indexCount;j+=3){
                const auto k=range.firstIndex+j;
                Matter::MudTriangle t{point(m.indices.at(k)),point(m.indices.at(k+1)),point(m.indices.at(k+2))};
                if(Matter::MudLength(Matter::MudCross(t.b-t.a,t.c-t.a))>0.)triangles.push_back(t);
            }
        }
        for(auto& [node,triangles]:byNode)if(!triangles.empty()){
            Part p;p.node=node;triangles_+=triangles.size();p.mesh.Build(std::move(triangles));parts_.push_back(std::move(p));
        }
    }
    std::size_t TriangleCount()const{return triangles_;}
    void Rebase(Vec origin){origin_=origin;}
    void Update(const std::vector<SceneNode>& poses,bool reset=false,double poseInterval=0.){
        poseInterval_=reset?0.:poseInterval;
        const auto mirror=XMMatrixScaling(1.f,1.f,-1.f);
        for(auto index:order_){
            const auto& node=poses.at(index);
            auto world=node.matrixOnly?XMLoadFloat4x4(&node.matrix):
                XMMatrixScaling(node.scale.x,node.scale.y,node.scale.z)*Matrix(node.pose);
            if(node.parent!=Invalid)world=world*XMLoadFloat4x4(&worlds_.at(node.parent));
            XMStoreFloat4x4(&worlds_[index],world);
        }
        for(auto& p:parts_){
            const auto old=p.current;
            auto world=mirror*XMLoadFloat4x4(&worlds_[p.node])*mirror;
            world.r[3]=XMVectorSubtract(world.r[3],XMVectorSet(float(origin_.x),float(origin_.y),float(origin_.z),0.f));
            XMVECTOR scale,rotation,translation;
            Frame next{};
            if(XMMatrixDecompose(&scale,&rotation,&translation,world)){
                XMFLOAT3 s;XMStoreFloat3(&s,scale);
                const double minimum=std::min({std::abs(s.x),std::abs(s.y),std::abs(s.z)});
                if(minimum>1.e-8){
                    XMStoreFloat4x4(&next.world,world);
                    XMStoreFloat4x4(&next.inverse,XMMatrixInverse(nullptr,world));
                    next.radiusScale=1./minimum;next.valid=true;
                }
            }
            p.previous=reset||!old.valid?next:old;p.current=next;
        }
    }
    bool Sweep(Vec a,Vec b,double radius,double /*dt*/,double first,double last,Matter::MudImpact& out)const{
        bool found=false;
        for(const auto& part:parts_){
            const auto& prev=part.previous;const auto& curr=part.current;
            if(!prev.valid||!curr.valid)continue;
            // Linear relative sweep between display poses. The sphere radius
            // is conservative for non-uniform authored scale; morphs use the
            // base mesh. Rotation within a frame is approximated by a chord.
            const auto p=Blend(Coord(a,prev.inverse),Coord(a,curr.inverse),first);
            const auto q=Blend(Coord(b,prev.inverse),Coord(b,curr.inverse),last);
            const double localRadius=radius*std::max(prev.radiusScale,curr.radiusScale);
            Matter::MudHit hit{out.fraction,{}};
            if(!part.mesh.Sweep(p,q,localRadius,hit))continue;
            const double t=std::lerp(first,last,hit.fraction);
            const auto n=Matter::MudUnit(Blend(Normal(hit.normal,prev.inverse),Normal(hit.normal,curr.inverse),t));
            if(Matter::MudDot(n,n)==0.)continue;
            const auto contact=Blend(p,q,hit.fraction)-hit.normal*localRadius;
            const auto velocity=poseInterval_>0.?(Coord(contact,curr.world)-Coord(contact,prev.world))*(1./poseInterval_):Vec{};
            out={hit.fraction,n,velocity,hit.penetration/std::max(prev.radiusScale,curr.radiusScale)};found=true;
        }
        return found;
    }
    static bool Query(const void* context,Vec a,Vec b,double r,double dt,double first,double last,Matter::MudImpact& hit){
        return static_cast<const VehicleMudCollision*>(context)->Sweep(a,b,r,dt,first,last,hit);
    }
};
} // namespace OASIS::VehicleLab
