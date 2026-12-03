#pragma once
#include "Graphics.h"
#include "WorldRegistry.h"
#include "BuildingCampus.h"
#include "LampFragmentConnectivity.h"
#include <memory>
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
    std::shared_ptr<const std::vector<oasis::lamp::Face>> original_;
    uint32_t lightId_{Invalid};
    bool handedOff_{};
    double lastTime_{};
    std::future<std::optional<Candidate>> worker_;
    std::optional<Candidate> pending_;
    std::vector<Body> bodies_;

    static oasis::lamp::Point P(XMFLOAT3 p){return {p.x,p.y,p.z};}
    static std::optional<Candidate> Group(NativeLampCutSnapshot snapshot,std::array<uint32_t,2> caps,float baseY,
                                          const std::vector<oasis::lamp::Face>& original){
        std::vector<oasis::lamp::Face> faces;faces.reserve(snapshot.triangles.size());
        for(const auto& t:snapshot.triangles){
            const auto n=Add(Add(t.a.normal,t.b.normal),t.c.normal);
            faces.push_back({{P(t.a.position),P(t.b.position),P(t.c.position)},P(n),
                t.material==caps[0]||t.material==caps[1],t.instanceId});
        }
        auto groups=oasis::lamp::partitionConnected(faces,original);
        const auto capCount=std::count_if(faces.begin(),faces.end(),[](const auto& f){return f.cap;});
        char topology[256];std::snprintf(topology,sizeof(topology),
            "basalt_gpu_topology revision=%llu source=%zu faces=%zu caps=%zu groups=%zu\r\n",
            static_cast<unsigned long long>(snapshot.strokeRevision),original.size(),faces.size(),size_t(capCount),groups.size());
        DiagnosticLine(topology);
        if(groups.empty())return {};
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
        if(!unsupported){DiagnosticLine("basalt_gpu_handoff no_unsupported_body\r\n");return {};}
        // A complete cut through the lowest support may leave no grounded
        // stump. The original base is measured from its actual vertices.
        if(groups.size()==1&&anchored)return {};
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
        auto original=std::make_shared<std::vector<oasis::lamp::Face>>();
        float minimum=std::numeric_limits<float>::infinity();
        if(scene.nativeLampCutFirst<scene.objects.size()){
            const auto end=std::min<uint64_t>(scene.objects.size(),uint64_t(scene.nativeLampCutFirst)+scene.nativeLampCutCount);
            for(uint32_t i=scene.nativeLampCutFirst;i<end;++i){
                const auto& object=scene.objects[i];
                if(object.flags&(DynamicObject|DeformedObject|AlphaBlendObject))continue;
                if(object.mesh>=scene.meshes.ranges.size())continue;
                const auto& range=scene.meshes.ranges[object.mesh];
                if(uint64_t(range.firstIndex)+range.indexCount>scene.meshes.indices.size())continue;
                for(uint32_t j=0;j+2<range.indexCount;j+=3){
                    oasis::lamp::Face face{};face.sourceId=i;
                    bool valid=true;
                    for(uint32_t k=0;k<3;++k){
                        const auto index=scene.meshes.indices[range.firstIndex+j+k];
                        if(index>=scene.meshes.vertices.size()){valid=false;break;}
                        const auto v=scene.meshes.vertices[index].position;
                        const auto p=Transform({v.x*object.scale.x,v.y*object.scale.y,v.z*object.scale.z},object.current);
                        if(!std::isfinite(p.x)||!std::isfinite(p.y)||!std::isfinite(p.z)){valid=false;break;}
                        face.p[k]=P(p);
                    }
                    if(!valid)continue;
                    for(const auto& p:face.p)minimum=std::min(minimum,float(p.y));
                    original->push_back(face);
                }
            }
            baseY_=std::isfinite(minimum)?minimum:scene.objects[scene.nativeLampCutFirst].current.p.y;
        }
        original_=std::move(original);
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
                }else if(candidate)DiagnosticLine("basalt_gpu_handoff stale_topology\r\n");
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
        if(auto snapshot=graphics.TakeNativeLampCutSnapshot()){
            if(!graphics.NativeLampSnapshotCurrent(snapshot->strokeRevision)){
                DiagnosticLine("basalt_gpu_handoff stale_snapshot\r\n");return;
            }
            worker_=std::async(std::launch::async,[s=std::move(*snapshot),caps=caps_,y=baseY_,original=original_]() mutable {
                return Group(std::move(s),caps,y,*original);
            });
        }
    }
};
}
