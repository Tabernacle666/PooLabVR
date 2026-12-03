#pragma once
#include "Graphics.h"
#include "WorldRegistry.h"
#include "BuildingCampus.h"
#include "LampFragmentPartition.h"
#include <chrono>
#include <future>
#include <map>
#include <limits>
#include <cstdio>

namespace OASIS {
void DiagnosticLine(const char*) noexcept;

// The lamp stays on the native GPU cut route until an actual separation is
// certified. This worker groups authoritative GPU triangles; it never clips,
// repairs or generates mesh geometry. The mug runtime page API is reused.
class BetaGpuLampBodies {
    static constexpr size_t PageTriangles=4096u;
    struct Part {uint32_t mesh{Invalid},material{},flags{};std::vector<Vertex> vertices;};
    struct Body {
        Pose pose{};XMFLOAT3 half{},velocity{},angular{};
        float radius{};
        bool anchored{},sleeping{};
        std::vector<Part> parts;
        std::vector<uint64_t> routes;
    };
    struct Candidate {uint64_t revision{};std::vector<Body> bodies;double progress{};};
    WorldRegistry* world_{};
    const BuildingCampus* campus_{};
    RenderContributions base_{};
    std::array<uint32_t,2> caps_{};
    float baseY_{};
    uint32_t lightId_{Invalid};
    bool handedOff_{};
    double lastTime_{};
    std::future<std::optional<Candidate>> worker_;
    std::optional<Candidate> pending_;
    std::vector<Body> bodies_;

    static oasis::lamp::Point P(XMFLOAT3 p){return {p.x,p.y,p.z};}
    static std::optional<Candidate> Group(NativeLampCutSnapshot snapshot,std::array<uint32_t,2> caps,float baseY){
        std::vector<oasis::lamp::Face> faces;faces.reserve(snapshot.triangles.size());
        for(const auto& t:snapshot.triangles){
            const auto n=Add(Add(t.a.normal,t.b.normal),t.c.normal);
            faces.push_back({{P(t.a.position),P(t.b.position),P(t.c.position)},P(n),
                t.material==caps[0]||t.material==caps[1]});
        }
        auto groups=oasis::lamp::partition(faces);
        if(groups.size()<2)return {};
        Candidate candidate;candidate.revision=snapshot.strokeRevision;
        bool anchored=false,unsupported=false;
        for(const auto& group:groups){
            const float inf=std::numeric_limits<float>::infinity();
            XMFLOAT3 lo{inf,inf,inf},hi{-inf,-inf,-inf};
            for(auto i:group)for(const auto& p:faces[i].p){
                lo={std::min(lo.x,float(p.x)),std::min(lo.y,float(p.y)),std::min(lo.z,float(p.z))};
                hi={std::max(hi.x,float(p.x)),std::max(hi.y,float(p.y)),std::max(hi.z,float(p.z))};
            }
            Body body;
            body.pose.p=Scale(Add(lo,hi),.5f);body.half=Scale(Sub(hi,lo),.5f);
            body.radius=std::max(.001f,Length(body.half));
            body.anchored=lo.y<=baseY+.015f;body.sleeping=body.anchored;
            anchored|=body.anchored;unsupported|=!body.anchored;
            std::map<std::pair<uint32_t,uint32_t>,size_t> active;
            for(auto i:group){
                const auto& tri=snapshot.triangles[i];
                const auto key=std::pair{tri.material,tri.padding0&0xffffu};
                auto it=active.find(key);
                if(it==active.end()||body.parts[it->second].vertices.size()>=3u*PageTriangles){
                    Part part;part.material=key.first;part.flags=key.second;
                    body.parts.push_back(std::move(part));
                    it=active.insert_or_assign(key,body.parts.size()-1).first;
                }
                auto& dst=body.parts[it->second].vertices;
                for(auto v:{tri.a,tri.b,tri.c}){v.position=Sub(v.position,body.pose.p);dst.push_back(v);}
            }
            candidate.bodies.push_back(std::move(body));
        }
        if(!anchored||!unsupported)return {};
        return candidate;
    }
    static WorldObject Visual(const Body& b,const Part& p,Pose previous){
        WorldObject o{};o.current=b.pose;o.previous=previous;o.mesh=p.mesh;
        o.material=p.material;o.flags=p.flags;o.boundRadius=b.radius;o.tileLayer=71;return o;
    }
    void Abort(Graphics& graphics){
        if(!pending_)return;
        for(auto& b:pending_->bodies)for(auto& p:b.parts)if(p.mesh!=Invalid)graphics.ReleaseRuntimeMesh(p.mesh);
        pending_.reset();
    }
    void Publish(Graphics& graphics){
        auto& c=*pending_;
        std::vector<WorldObject> routes;
        for(auto& b:c.bodies)for(auto& p:b.parts)routes.push_back(Visual(b,p,b.pose));
        const auto ids=world_->CreateBatch(routes);
        if(!graphics.CommitNativeLampHandoff(c.revision)){
            world_->EraseBatch(ids);Abort(graphics);return;
        }
        size_t first=0;
        for(auto& b:c.bodies){
            b.routes.assign(ids.begin()+first,ids.begin()+first+b.parts.size());first+=b.parts.size();
            if(!b.anchored){b.angular={0.f,0.f,.5f};b.velocity={-.03f,0.f,0.f};}
        }
        bodies_=std::move(c.bodies);pending_.reset();handedOff_=true;
        char line[160];std::snprintf(line,sizeof(line),"basalt_gpu_handoff bodies=%zu pages=%zu\r\n",bodies_.size(),ids.size());
        DiagnosticLine(line);
    }
    void Physics(double time){
        const float dt=lastTime_?float(std::clamp(time-lastTime_,0.,.10)):0.f;
        lastTime_=time;if(dt<=0.f)return;
        std::vector<WorldRegistry::Change> changes;
        for(auto& b:bodies_){
            if(b.sleeping||b.anchored)continue;
            const Pose previous=b.pose;
            const unsigned steps=std::max(1u,unsigned(std::ceil(dt*120.f)));
            const float h=dt/float(steps);
            for(unsigned i=0;i<steps&&!b.sleeping;++i){
                b.velocity.y-=9.81f*h;b.pose.p=Add(b.pose.p,Scale(b.velocity,h));
                const float spin=Length(b.angular);
                if(spin>1.e-5f){
                    const auto axis=Unit(b.angular);
                    const auto delta=XMQuaternionRotationAxis(XMLoadFloat3(&axis),spin*h);
                    XMStoreFloat4(&b.pose.q,XMQuaternionNormalize(XMQuaternionMultiply(XMLoadFloat4(&b.pose.q),delta)));
                }
                float penetration=-1.e6f;
                for(unsigned k=0;k<8;++k){
                    const auto p=Transform({k&1?b.half.x:-b.half.x,k&2?b.half.y:-b.half.y,k&4?b.half.z:-b.half.z},b.pose);
                    if(const auto g=campus_->GroundHeight(p))penetration=std::max(penetration,*g+.002f-p.y);
                }
                if(penetration>=0.f){
                    b.pose.p.y+=penetration;if(b.velocity.y<0.f)b.velocity.y=-.12f*b.velocity.y;
                    const float drag=std::exp(-6.f*h);
                    b.velocity.x*=drag;b.velocity.z*=drag;b.angular=Scale(b.angular,std::exp(-3.f*h));
                    if(Length(b.velocity)<.12f&&Length(b.angular)<.12f){b.sleeping=true;b.velocity={};b.angular={};}
                }
            }
            for(size_t i=0;i<b.parts.size();++i)changes.push_back({b.routes[i],Visual(b,b.parts[i],b.sleeping?b.pose:previous)});
        }
        if(!changes.empty())world_->ApplyBatch(changes,{},{});
    }
public:
    BetaGpuLampBodies(SceneData& scene,WorldRegistry& world,const BuildingCampus& campus)
        :world_(&world),campus_(&campus),caps_(scene.laserWallMaterials){
        if(scene.nativeLampCutFirst<scene.objects.size())baseY_=scene.objects[scene.nativeLampCutFirst].current.p.y;
        if(scene.nativeLampLight!=Invalid)lightId_=0x80010000u+scene.nativeLampLight;
    }
    RenderContributions Bind(RenderContributions base){
        base_=base;base.context=this;
        base.appendContext=[](void* p,RenderScene& r,const FrameInput& f,double time){
            auto& self=*static_cast<BetaGpuLampBodies*>(p);
            if(self.base_.appendContext)self.base_.appendContext(self.base_.context,r,f,time);
        };
        base.lightContext=[](void* p,SceneLight& light,double time){
            auto& self=*static_cast<BetaGpuLampBodies*>(p);
            if(self.base_.lightContext)self.base_.lightContext(self.base_.context,light,time);
            if(self.handedOff_&&light.id==self.lightId_)light.power=0.f;
        };
        if(base.residentTiles)base.residentTiles=[](void* p)->const GpuSceneCache*{
            auto& self=*static_cast<BetaGpuLampBodies*>(p);return self.base_.residentTiles(self.base_.context);
        };
        return base;
    }
    void Tick(Graphics& graphics,double time,bool laserHeld){
        Physics(time);
        if(handedOff_)return;
        if(worker_.valid()&&worker_.wait_for(std::chrono::seconds(0))==std::future_status::ready){
            try{
                auto candidate=worker_.get();
                if(candidate&&!laserHeld&&graphics.NativeLampSnapshotCurrent(candidate->revision)){
                    candidate->progress=time;pending_=std::move(candidate);
                }
            }catch(const std::exception&){DiagnosticLine("basalt_gpu_handoff topology_rejected\r\n");}
        }
        if(pending_&&(laserHeld||!graphics.NativeLampSnapshotCurrent(pending_->revision)))Abort(graphics);
        if(laserHeld)return;
        if(pending_){
            for(auto& b:pending_->bodies)for(auto& p:b.parts){
                if(p.mesh!=Invalid)continue;
                const auto mesh=graphics.CreateRuntimeMesh(p.vertices);
                if(!mesh){
                    if(time-pending_->progress>3.){
                        DiagnosticLine("basalt_gpu_handoff runtime_capacity_preserved_source\r\n");Abort(graphics);
                    }
                    return;
                }
                p.mesh=*mesh;p.vertices.clear();pending_->progress=time;return;
            }
            for(auto& b:pending_->bodies)for(auto& p:b.parts)if(!graphics.RuntimeMeshReady(p.mesh))return;
            Publish(graphics);return;
        }
        if(worker_.valid())return;
        if(auto snapshot=graphics.TakeNativeLampCutSnapshot();snapshot&&graphics.NativeLampSnapshotCurrent(snapshot->strokeRevision)){
            worker_=std::async(std::launch::async,[s=std::move(*snapshot),caps=caps_,y=baseY_]() mutable {
                return Group(std::move(s),caps,y);
            });
        }
    }
};
}
