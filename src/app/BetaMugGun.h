#pragma once
#include "Assets.h"
#include "PlanetSurface.h"
#include "Graphics.h"
#include "BuildingCampus.h"
#include "WorldRegistry.h"
#include <cmath>
#include <optional>
#include <vector>

namespace OASIS {
// Reserve disjoint native pages; empty ranges have no world routes and no
// camera/meshlet bounds. Used only by BETA, after all static assets are loaded.
inline void ReserveRuntimeMeshPages(SceneData& scene,uint32_t terrainPages=0,uint32_t wideExtra=0,uint32_t openingGroups=0){
    if(!scene.runtimeMeshPages.empty())return;
    // Shared by mugs and successive lamp fragments. Old pages are recycled
    // after route retirement and GPU fences; live geometry is never evicted.

    // Keep the existing horizon headroom, but reserve for the requested
    // detailed stock when it exceeds the historical default.
    const double reach=FirstPlanetReception?std::max(PlanetSurface::Stock,ReceptionResidentRadius):PlanetSurface::Stock;
    const uint32_t span=uint32_t(std::ceil(2.*reach/PlanetSurface::Page))+1u;
    // A diagonal shell cuts all three families of slabs. The 7 km stock
    // at (1,1,1) alone uses 129 native ranges at 4096 triangles per range.
    const uint32_t basePages=64u+3*span*span+wideExtra;
    // The ordinary detail budget is a quarter of the pool. Reserve just the
    // additional groups required for the opening and their replacements.
    const uint32_t pageCount=basePages+2u*(std::max(basePages/4u,openingGroups)-basePages/4u);
    auto& m=scene.meshes;
    for(uint32_t i=0;i<pageCount+terrainPages;++i){
        const uint32_t capacity=i<pageCount?4096u:800u;
        MeshRange r{};r.firstVertex=uint32_t(m.vertices.size());
        r.firstIndex=uint32_t(m.indices.size());r.firstMeshlet=uint32_t(m.meshlets.size());
        scene.runtimeMeshPages.push_back({uint32_t(m.ranges.size()),uint32_t(m.remap.size()),
            uint32_t(m.triangles.size()),capacity});
        m.vertices.resize(m.vertices.size()+3u*capacity);
        m.indices.resize(m.indices.size()+3u*capacity);
        m.remap.resize(m.remap.size()+3u*capacity);
        m.triangles.resize(m.triangles.size()+capacity);
        m.meshlets.resize(m.meshlets.size()+(capacity+20u)/21u);
        m.ranges.push_back(r);m.deformations.emplace_back();m.motions.emplace_back();
    }
    m.skin.resize(m.vertices.size());
    if(!scene.triangleSolids.empty())scene.triangleSolids.resize(m.indices.size()/3u,Invalid);
}

// One native rigid body; no graphics projectile, impact crater or hot debris.
// The body data is deliberately separate from the mug recipe and rendering.
class RuntimeRigidBodies {
    struct Body {
        uint64_t identity{};
        WorldObject visual;
        XMFLOAT3 velocity{},angularVelocity{},centerOfMass{},inertiaKgM2{};
        float massKg{},supportRadius{};
        bool sleeping{};
    };
    WorldRegistry* world_{};
    std::vector<Body> bodies_;
    double lastTime_{};
public:
    explicit RuntimeRigidBodies(WorldRegistry& world):world_(&world){}
    void Launch(uint32_t mesh,uint32_t material,Pose pose,XMFLOAT3 impulse,float mass,float radius,XMFLOAT3 spin){
        Body b{};b.visual.current=b.visual.previous=pose;
        b.visual.mesh=mesh;b.visual.material=material;b.visual.boundRadius=radius;b.visual.tileLayer=73;
        b.massKg=mass;b.supportRadius=radius;b.velocity=Scale(impulse,1.f/mass);
        b.angularVelocity=spin;const float inertia=.4f*mass*radius*radius;
        b.inertiaKgM2={inertia,inertia,inertia};
        b.identity=world_->Create(b.visual);bodies_.push_back(b);
    }
    void Tick(double time,BuildingCampus& campus){
        const float dt=lastTime_?float(std::clamp(time-lastTime_,0.,.10)):0.f;
        lastTime_=time;if(dt<=0.f)return;
        std::vector<WorldRegistry::Change> changes;
        for(auto& b:bodies_){
            if(b.sleeping)continue;
            auto& o=b.visual;o.previous=o.current;
            const unsigned steps=std::max(1u,unsigned(std::ceil(dt*120.f)));const float h=dt/float(steps);
            for(unsigned i=0;i<steps&&!b.sleeping;++i){
                const auto old=o.current.p;
                b.velocity.y-=9.81f*h;auto next=Add(old,Scale(b.velocity,h));
                if(campus.LaserOccluded(old,next,1.f)){next=old;b.velocity=Scale(b.velocity,-.20f);}
                const auto ground=campus.GroundHeight(next);
                if(ground&&next.y-b.supportRadius<=*ground){
                    next.y=*ground+b.supportRadius;
                    if(b.velocity.y<0.f)b.velocity.y=-.18f*b.velocity.y;
                    const float drag=std::exp(-8.f*h);
                    b.velocity.x*=drag;b.velocity.z*=drag;b.angularVelocity=Scale(b.angularVelocity,drag);
                    if(Length(b.velocity)<.17f){b.sleeping=true;b.velocity={};b.angularVelocity={};}
                }
                o.current.p=next;
                const float spin=Length(b.angularVelocity);
                if(spin>1.e-5f){
                    const auto axis=Unit(b.angularVelocity);
                    const auto delta=XMQuaternionRotationAxis(XMLoadFloat3(&axis),spin*h);
                    XMStoreFloat4(&o.current.q,XMQuaternionNormalize(XMQuaternionMultiply(XMLoadFloat4(&o.current.q),delta)));
                }
            }
            if(b.sleeping)o.previous=o.current;
            changes.push_back({b.identity,o});
        }
        if(!changes.empty())world_->ApplyBatch(changes,{},{});
    }
};

class BetaMugGun {
    RuntimeRigidBodies bodies_;
    uint32_t material_{};
    std::optional<uint32_t> mesh_;
    std::vector<Pose> queued_;
    bool ready_{};
    static constexpr float MassKg=.32f,Radius=.095f,ImpulseNs=5.92f;
    static std::vector<Vertex> Geometry(){
        // Metres, centered around the mug COM. Outer and inner ceramic,
        // solid floor and rolled rim; an empty cavity, not a textured disk.
        std::vector<Vertex> v;
        constexpr unsigned sides=40;
        constexpr float outer=.047f,inner=.041f,bottom=-.052f,top=.052f,floor=-.043f;
        auto point=[](float r,float y,float a){return XMFLOAT3{r*std::cos(a),y,r*std::sin(a)};};
        auto tri=[&](XMFLOAT3 a,XMFLOAT3 b,XMFLOAT3 c,XMFLOAT3 na,XMFLOAT3 nb,XMFLOAT3 nc){
            v.push_back({a,na,{}});v.push_back({b,nb,{}});v.push_back({c,nc,{}});
        };
        auto quad=[&](XMFLOAT3 a,XMFLOAT3 b,XMFLOAT3 c,XMFLOAT3 d,XMFLOAT3 na,XMFLOAT3 nb,XMFLOAT3 nc,XMFLOAT3 nd){
            tri(a,b,c,na,nb,nc);tri(a,c,d,na,nc,nd);
        };
        for(unsigned i=0;i<sides;++i){
            const float a=XM_2PI*i/sides,b=XM_2PI*(i+1u)/sides;
            const auto n=point(1.f,0.f,a),m=point(1.f,0.f,b);
            quad(point(outer,bottom,a),point(outer,top,a),point(outer,top,b),point(outer,bottom,b),n,n,m,m);
            const auto ni=Scale(n,-1.f),mi=Scale(m,-1.f);
            quad(point(inner,floor,b),point(inner,top,b),point(inner,top,a),point(inner,floor,a),mi,mi,ni,ni);
            const XMFLOAT3 up{0,1,0},down{0,-1,0};
            quad(point(outer,top,b),point(outer,top,a),point(inner,top,a),point(inner,top,b),up,up,up,up);
            tri({0,bottom,0},point(outer,bottom,a),point(outer,bottom,b),down,down,down);
            tri({0,floor,0},point(inner,floor,b),point(inner,floor,a),up,up,up);
        }
        // Curved solid ceramic handle, attached to the outside wall.
        constexpr unsigned rings=24,tube=12;
        auto handle=[](float a,float b){
            const XMFLOAT3 n{std::cos(a)*std::cos(b),std::sin(a)*std::cos(b),std::sin(b)};
            const XMFLOAT3 center{.040f+.035f*std::cos(a),.034f*std::sin(a),0};
            return Vertex{Add(center,Scale(n,.007f)),n,{}};
        };
        for(unsigned i=0;i<rings;++i)for(unsigned j=0;j<tube;++j){
            const float a=-XM_PIDIV2+XM_PI*i/rings,b=-XM_PIDIV2+XM_PI*(i+1u)/rings;
            const float c=XM_2PI*j/tube,d=XM_2PI*(j+1u)/tube;
            const auto p=handle(a,c),q=handle(b,c),r=handle(b,d),s=handle(a,d);
            quad(p.position,q.position,r.position,s.position,p.normal,q.normal,r.normal,s.normal);
        }
        return v;
    }
    void Fire(Pose p){
        const auto direction=Unit(TransformDirection({0.f,0.f,1.f},Matrix(p)));
        p.p=Add(p.p,Scale(direction,.11f));
        bodies_.Launch(*mesh_,material_,p,Scale(direction,ImpulseNs),MassKg,Radius,{3.f,1.f,0.f});
    }
public:
    BetaMugGun(SceneData& scene,WorldRegistry& world,uint32_t terrainPages=0):bodies_(world){
        ReserveRuntimeMeshPages(scene,terrainPages);
        AssetMaterial ceramic{};ceramic.colorRoughness={.90f,.88f,.80f,.28f};
        ceramic.opticalPolicy={1.f,.04f,.08f,0.f};
        material_=uint32_t(scene.materials.size());scene.materials.push_back(ceramic);
        scene.materialNames.emplace_back("runtime_empty_coffee_mug");
    }
    void Tick(Graphics& graphics,BuildingCampus& campus,double time){
        if(mesh_&&!ready_&&graphics.RuntimeMeshReady(*mesh_)){
            ready_=true;for(const auto& p:queued_)Fire(p);queued_.clear();
        }
        bodies_.Tick(time,campus);
    }
    void Shoot(Graphics& graphics,Pose worldAim,double solarTime){
        if(solarTime>=0.){
            const auto inv=XMMatrixInverse(nullptr,SolarBodyToCosmos(0,SolarBody(0,solarTime)));
            worldAim=FromMatrix(Matrix(worldAim)*inv);
        }
        if(ready_){Fire(worldAim);return;}
        if(!mesh_){const auto triangles=Geometry();mesh_=graphics.CreateRuntimeMesh(triangles);}
        if(mesh_)queued_.push_back(worldAim);
    }
};
}
