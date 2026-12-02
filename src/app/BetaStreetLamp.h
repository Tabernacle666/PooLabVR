#pragma once
#include "Assets.h"
#include "BuildingCampus.h"
#include "WorldRegistry.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cfloat>
#include <limits>
#include <optional>
#include <vector>

namespace OASIS {
// One resettable BETA specimen. Geometry is immutable after Configure; a
// cut changes ownership/poses only. No GPU mesh reallocations or hot debris.
// The plane grid is deliberately bounded for the first visual experiment.
class BetaStreetLamp {
    static constexpr int32_t TileLayer=71;
    static constexpr float FirstPlane=.45f, PlaneStep=.20f;
    static constexpr unsigned PlaneCount=13;
    static constexpr float NominalMassKg=35.f; // authoring estimate, not measured
    struct Bounds {
        XMFLOAT3 lo{FLT_MAX,FLT_MAX,FLT_MAX},hi{-FLT_MAX,-FLT_MAX,-FLT_MAX};
        void Include(XMFLOAT3 p){
            lo={std::min(lo.x,p.x),std::min(lo.y,p.y),std::min(lo.z,p.z)};
            hi={std::max(hi.x,p.x),std::max(hi.y,p.y),std::max(hi.z,p.z)};
        }
        XMFLOAT3 Center()const{return Scale(Add(lo,hi),.5f);}
        XMFLOAT3 Size()const{return Sub(hi,lo);}
    };
    struct Part {uint32_t mesh{},material{},flags{};float radius{};};
    struct Body {
        uint64_t identity{}; // one gameplay body, independent of material render routes
        std::vector<Part> parts;
        std::vector<uint64_t> routes;
        Bounds bounds;
        Pose pose{};
        XMFLOAT3 centerOfMass{},inertiaKgM2{},linearVelocity{},angularVelocity{};
        float massKg{};
        // Rigid local proxy bounds and source mesh IDs survive the cut.
        // PhysX can later replace the authored fall without changing geometry.
        void Mass(float mass){
            massKg=mass;centerOfMass=bounds.Center();
            const auto d=bounds.Size();
            inertiaKgM2={mass*(d.y*d.y+d.z*d.z)/12.f,
                         mass*(d.x*d.x+d.z*d.z)/12.f,
                         mass*(d.x*d.x+d.y*d.y)/12.f};
        }
    };
    struct Slice {
        float y{};
        XMFLOAT3 pivot{};
        std::vector<XMFLOAT2> contour;
        Body lower,upper;
    };
    struct Triangle {std::array<Vertex,3> v;};
    WorldRegistry* world_{};
    const BuildingCampus* campus_{};
    RenderContributions base_{};
    Pose root_{};
    Body intact_;
    std::vector<Triangle> triangles_;
    std::vector<Slice> slices_;
    std::optional<size_t> selected_;
    double cutTime_{},lastTick_{};
    float lastAngle_{};
    bool settled_{};
    uint32_t lightId_{},bulbOff_{Invalid};
    std::vector<uint32_t> bulbMaterials_;

    static XMFLOAT3 Cross(XMFLOAT3 a,XMFLOAT3 b){
        return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};
    }
    static Vertex Interpolate(const Vertex& a,const Vertex& b,float t,float y){
        Vertex v{};
        v.position=Add(a.position,Scale(Sub(b.position,a.position),t));v.position.y=y;
        v.normal=Unit(Add(a.normal,Scale(Sub(b.normal,a.normal),t)));
        v.uv={std::lerp(a.uv.x,b.uv.x,t),std::lerp(a.uv.y,b.uv.y,t)};
        v.uv1={std::lerp(a.uv1.x,b.uv1.x,t),std::lerp(a.uv1.y,b.uv1.y,t)};
        return v;
    }
    static void Emit(std::vector<Vertex>& out,const Vertex& a,const Vertex& b,const Vertex& c){
        if(Length(Cross(Sub(b.position,a.position),Sub(c.position,a.position)))>1.e-10f)
            out.insert(out.end(),{a,b,c});
    }
    // Generic half-space clipping of actual indexed source triangles. UVs
    // and surface normals survive; only new caps use the matrix material.
    static void Clip(const Triangle& tri,float y,bool upper,std::vector<Vertex>& out){
        std::array<Vertex,6> poly{};size_t n=0;
        for(size_t i=0;i<3;++i){
            const auto& a=tri.v[i];const auto& b=tri.v[(i+1)%3];
            const bool inside=upper?a.position.y>=y:a.position.y<=y;
            const bool next=upper?b.position.y>=y:b.position.y<=y;
            if(inside)poly[n++]=a;
            if(inside!=next)poly[n++]=Interpolate(a,b,(y-a.position.y)/(b.position.y-a.position.y),y);
        }
        for(size_t i=1;i+1<n;++i)Emit(out,poly[0],poly[i],poly[i+1]);
    }
    static float Turn(XMFLOAT2 a,XMFLOAT2 b,XMFLOAT2 c){
        return (b.x-a.x)*(c.y-a.y)-(b.y-a.y)*(c.x-a.x);
    }
    // The shaft has a single outer contour. Its hollow interior is
    // intentionally filled by the black digital material, not metal.
    static std::vector<XMFLOAT2> Hull(std::vector<XMFLOAT2> p){
        std::sort(p.begin(),p.end(),[](auto a,auto b){return a.x<b.x||(a.x==b.x&&a.y<b.y);});
        p.erase(std::unique(p.begin(),p.end(),[](auto a,auto b){return a.x==b.x&&a.y==b.y;}),p.end());
        if(p.size()<3)return {};
        std::vector<XMFLOAT2> h;h.reserve(p.size()*2);
        for(auto v:p){while(h.size()>=2&&Turn(h[h.size()-2],h.back(),v)<=1.e-10f)h.pop_back();h.push_back(v);}
        const size_t first=h.size();
        for(size_t i=p.size()-1;i-->0;){auto v=p[i];while(h.size()>first&&Turn(h[h.size()-2],h.back(),v)<=1.e-10f)h.pop_back();h.push_back(v);}
        h.pop_back();
        return h.size()>=3?h:std::vector<XMFLOAT2>{};
    }
    static Part Append(SceneData& scene,const std::vector<Vertex>& vertices,uint32_t material,uint32_t flags){
        auto& m=scene.meshes;MeshRange r{};
        r.firstVertex=uint32_t(m.vertices.size());r.firstIndex=uint32_t(m.indices.size());
        r.firstMeshlet=uint32_t(m.meshlets.size());
        for(auto v:vertices){m.indices.push_back(uint32_t(m.vertices.size()));m.vertices.push_back(v);}
        FinishRange(m,r);const uint32_t id=uint32_t(m.ranges.size());
        m.ranges.push_back(r);m.deformations.emplace_back();m.motions.emplace_back();
        return {id,material,flags,std::max(.001f,r.bounds.w)};
    }
    static void AddPart(Body& body,const Part& p,const MeshData& m){
        body.parts.push_back(p);const auto& r=m.ranges[p.mesh];
        for(uint32_t i=0;i<r.vertexCount;++i)body.bounds.Include(m.vertices[r.firstVertex+i].position);
    }
    static std::vector<WorldObject> Visuals(const Body& body){
        std::vector<WorldObject> out;out.reserve(body.parts.size());
        for(const auto& p:body.parts){
            WorldObject o{};o.current=o.previous=body.pose;o.mesh=p.mesh;o.material=p.material;
            o.flags=p.flags;o.boundRadius=p.radius;o.tileLayer=TileLayer;out.push_back(o);
        }
        return out;
    }
    static void Publish(Body& body,std::vector<uint64_t> routes){
        body.routes=std::move(routes);body.identity=body.routes.front();
    }
    static std::optional<float> BoxHit(XMFLOAT3 a,XMFLOAT3 b,const Bounds& box){
        const auto d=Sub(b,a);float lo=0.f,hi=1.f;
        const float av[]={a.x,a.y,a.z},dv[]={d.x,d.y,d.z},mn[]={box.lo.x,box.lo.y,box.lo.z},mx[]={box.hi.x,box.hi.y,box.hi.z};
        for(unsigned i=0;i<3;++i){
            if(std::abs(dv[i])<1.e-7f){if(av[i]<mn[i]||av[i]>mx[i])return {};continue;}
            float x=(mn[i]-av[i])/dv[i],y=(mx[i]-av[i])/dv[i];if(x>y)std::swap(x,y);
            lo=std::max(lo,x);hi=std::min(hi,y);if(lo>hi)return {};
        }
        return lo;
    }
    // Exact original surface hit; after the cut, retain the appropriate
    // half-space and add the new cap. Broad-phase rejects distant rays.
    std::optional<float> Hit(const Body& body,XMFLOAT3 a,XMFLOAT3 b,const Slice* slice,bool upper)const{
        const auto inv=XMMatrixInverse(nullptr,Matrix(body.pose));
        a=TransformPoint(a,inv);b=TransformPoint(b,inv);
        if(!BoxHit(a,b,body.bounds))return {};
        const auto d=Sub(b,a);float best=2.f;
        for(const auto& tri:triangles_){
            const auto p=tri.v[0].position,e1=Sub(tri.v[1].position,p),e2=Sub(tri.v[2].position,p);
            const auto h=Cross(d,e2);const float det=Dot(e1,h);
            if(std::abs(det)<1.e-9f)continue;
            const auto s=Sub(a,p);const float u=Dot(s,h)/det;if(u<0.f||u>1.f)continue;
            const auto q=Cross(s,e1);const float v=Dot(d,q)/det;if(v<0.f||u+v>1.f)continue;
            const float f=Dot(e2,q)/det;if(f<0.f||f>1.f||f>=best)continue;
            const float y=a.y+d.y*f;
            if(slice&&(upper?y<slice->y-1.e-5f:y>slice->y+1.e-5f))continue;
            best=f;
        }
        if(slice&&std::abs(d.y)>1.e-7f){
            const float f=(slice->y-a.y)/d.y;
            if(f>=0.f&&f<=1.f&&f<best){
                const XMFLOAT2 p{a.x+d.x*f,a.z+d.z*f};bool inside=true;
                for(size_t i=0;i<slice->contour.size();++i)
                    if(Turn(slice->contour[i],slice->contour[(i+1)%slice->contour.size()],p)<-1.e-6f){inside=false;break;}
                if(inside)best=f;
            }
        }
        return best<=1.f?std::optional<float>(best):std::nullopt;
    }
    void Split(size_t index,double time){
        auto& s=slices_[index];s.lower.pose=s.upper.pose=root_;
        auto lower=Visuals(s.lower),upper=Visuals(s.upper);
        const size_t n=lower.size();lower.insert(lower.end(),upper.begin(),upper.end());
        // One publication: retire every intact route, create the two bodies.
        const auto ids=world_->ApplyBatch({},intact_.routes,lower,{},{},true);
        Publish(s.lower,std::vector<uint64_t>(ids.begin(),ids.begin()+n));
        Publish(s.upper,std::vector<uint64_t>(ids.begin()+n,ids.end()));
        intact_.routes.clear();selected_=index;cutTime_=lastTick_=time;lastAngle_=0.f;settled_=false;
    }
public:
    BetaStreetLamp(SceneData& scene,WorldRegistry& world,const BuildingCampus& campus):world_(&world),campus_(&campus){
        const DWORD count=GetEnvironmentVariableW(L"OASIS_LAMP_GLB",nullptr,0);
        if(!count)Fail("BETA street lamp asset absent from launcher");
        std::wstring path(count,L'\0');const DWORD len=GetEnvironmentVariableW(L"OASIS_LAMP_GLB",path.data(),count);
        if(!len||len>=count)Fail("BETA street lamp path");path.resize(len);
        auto lamp=LoadSceneGLTF(path,false,false);
        if(lamp.objects.empty())Fail("BETA street lamp has no visible parts");
        for(size_t i=0;i<lamp.materialNames.size();++i)
            if(lamp.materialNames[i]=="ampoule_ambre")lamp.materials[i].emissionMetallic={7.f,2.6f,.38f,0.f};
        auto site=campus.MasterLampSite();const auto support=campus.GroundHeight(site);
        if(!support)Fail("BETA street lamp has no ground support");site.y=*support;
        root_=FromMatrix(XMMatrixRotationY(campus.MasterSpawn().PlacementYaw())*XMMatrixTranslation(site.x,site.y,site.z));
        const auto registered=scene.mg2ForestParts.size();
        // Const import keeps original source triangle indices available.
        const auto offsets=AppendRigidAsset(scene,static_cast<const SceneData&>(lamp));
        scene.mg2ForestParts.resize(registered);
        for(uint32_t i=0;i<lamp.materialNames.size();++i)if(lamp.materialNames[i]=="ampoule_ambre"){
            bulbMaterials_.push_back(offsets.firstMaterial+i);
            if(bulbOff_==Invalid){
                auto off=scene.materials[offsets.firstMaterial+i];off.emissionMetallic={0.f,0.f,0.f,0.f};
                off.emissive=Invalid;bulbOff_=uint32_t(scene.materials.size());
                scene.materials.push_back(off);scene.materialNames.emplace_back("lamp_bulb_disconnected");
            }
        }
        AssetMaterial core{};core.colorRoughness={0.f,0.f,0.f,1.f};core.unlit=16u;
        core.doubleSided=1u;core.opticalPolicy={0.f,.04f,1.f,0.f};
        const uint32_t matrixMaterial=uint32_t(scene.materials.size());
        scene.materials.push_back(core);scene.materialNames.emplace_back("MATRIX_CORE");
        struct Source {Part part;Bounds bounds;size_t first{},count{};};
        std::vector<Source> sources;
        for(const auto& object:lamp.objects){
            if(object.flags&(DynamicObject|DeformedObject))Fail("Lamp must be rigid");
            const auto& r=lamp.meshes.ranges[object.mesh];Source src{};
            src.part={offsets.firstMesh+object.mesh,offsets.firstMaterial+object.material,object.flags,std::max(.001f,r.bounds.w)};
            src.first=triangles_.size();
            for(uint32_t i=0;i<r.indexCount;i+=3){
                Triangle tri{};
                for(unsigned j=0;j<3;++j){tri.v[j]=lamp.meshes.vertices[lamp.meshes.indices[r.firstIndex+i+j]];src.bounds.Include(tri.v[j].position);}
                triangles_.push_back(tri);
            }
            src.count=triangles_.size()-src.first;sources.push_back(src);
            AddPart(intact_,src.part,scene.meshes);
        }
        intact_.pose=root_;intact_.Mass(NominalMassKg);
        for(unsigned i=0;i<PlaneCount;++i){
            const float y=FirstPlane+PlaneStep*float(i);std::vector<XMFLOAT2> points;
            for(const auto& tri:triangles_)for(unsigned k=0;k<3;++k){
                const auto a=tri.v[k].position,b=tri.v[(k+1)%3].position;
                if((a.y<y&&b.y>y)||(b.y<y&&a.y>y)){
                    const float f=(y-a.y)/(b.y-a.y);points.push_back({std::lerp(a.x,b.x,f),std::lerp(a.z,b.z,f)});
                }else if(a.y==y)points.push_back({a.x,a.z});
            }
            auto hull=Hull(std::move(points));if(hull.size()<3)continue;
            Slice s{};s.y=y;s.contour=std::move(hull);
            XMFLOAT2 center{};for(auto p:s.contour){center.x+=p.x;center.y+=p.y;}
            center.x/=float(s.contour.size());center.y/=float(s.contour.size());s.pivot={center.x,y,center.y};
            // Parts entirely on one side share the original native geometry.
            // Only triangles crossing the plane are clipped into new buffers.
            for(const auto& src:sources){
                auto part=src.part;
                if(src.bounds.hi.y<=y){AddPart(s.lower,part,scene.meshes);continue;}
                if(bulbOff_!=Invalid&&std::find(bulbMaterials_.begin(),bulbMaterials_.end(),part.material)!=bulbMaterials_.end())part.material=bulbOff_;
                if(src.bounds.lo.y>=y){AddPart(s.upper,part,scene.meshes);continue;}
                std::vector<Vertex> lower,upper;
                for(size_t t=src.first;t<src.first+src.count;++t){Clip(triangles_[t],y,false,lower);Clip(triangles_[t],y,true,upper);}
                if(!lower.empty())AddPart(s.lower,Append(scene,lower,src.part.material,src.part.flags),scene.meshes);
                if(!upper.empty())AddPart(s.upper,Append(scene,upper,part.material,part.flags),scene.meshes);
            }
            if(s.lower.parts.empty()||s.upper.parts.empty())continue;
            for(bool upper:{false,true}){
                auto vertex=[&](XMFLOAT2 p){Vertex v{};v.position={p.x,y,p.y};v.normal={0.f,upper?-1.f:1.f,0.f};v.uv=p;return v;};
                std::vector<Vertex> cap;
                for(size_t k=1;k+1<s.contour.size();++k){
                    auto a=vertex(s.contour[0]),b=vertex(s.contour[k]),c=vertex(s.contour[k+1]);
                    if(!upper)std::swap(b,c); // XZ counter-clockwise faces -Y
                    Emit(cap,a,b,c);
                }
                if(cap.empty())Fail("Lamp cap degenerate");
                AddPart(upper?s.upper:s.lower,Append(scene,cap,matrixMaterial,0u),scene.meshes);
            }
            const float ratio=std::clamp((y-intact_.bounds.lo.y)/std::max(.01f,intact_.bounds.Size().y),.05f,.95f);
            s.lower.Mass(NominalMassKg*ratio);s.upper.Mass(NominalMassKg*(1.f-ratio));
            slices_.push_back(std::move(s));
        }
        if(slices_.empty())Fail("Lamp shaft has no valid cut planes");
        scene.meshes.skin.resize(scene.meshes.vertices.size());
        if(!scene.triangleSolids.empty())scene.triangleSolids.resize(scene.meshes.indices.size()/3u,Invalid);
        Publish(intact_,world.CreateBatch(Visuals(intact_)));
        SceneLight light{};light.position=Transform({.886f,3.565f,0.f},root_);
        light.direction={0.f,-1.f,0.f};light.color={1.f,.58f,.23f};light.power=620.f;light.radius=30.f;
        light.outerCos=.14f;light.innerCos=.42f;light.flags=0u;
        lightId_=0x80010000u+uint32_t(scene.lights.size());scene.lights.push_back(light);
    }
    RenderContributions Bind(RenderContributions base){
        base_=base;base.context=this;
        base.appendContext=[](void* p,RenderScene& r,const FrameInput& f,double time){
            auto& self=*static_cast<BetaStreetLamp*>(p);
            if(self.base_.appendContext)self.base_.appendContext(self.base_.context,r,f,time);
        };
        base.lightContext=[](void* p,SceneLight& light,double time){
            auto& self=*static_cast<BetaStreetLamp*>(p);
            if(self.base_.lightContext)self.base_.lightContext(self.base_.context,light,time);
            if(self.selected_&&light.id==self.lightId_)light.power=0.f;
        };
        if(base.residentTiles)base.residentTiles=[](void* p)->const GpuSceneCache*{
            auto& self=*static_cast<BetaStreetLamp*>(p);return self.base_.residentTiles(self.base_.context);
        };
        return base;
    }
    bool Laser(LaserRay& ray,BuildingCampus& campus,double solarTime,double time){
        const auto body=solarTime>=0.?SolarBodyToCosmos(0,SolarBody(0,solarTime)):XMMatrixIdentity();
        const auto inv=XMMatrixInverse(nullptr,body);
        const auto a=TransformPoint(ray.origin,inv),b=TransformPoint(ray.end,inv);
        std::optional<float> hit;
        if(selected_){
            const auto& s=slices_[*selected_];
            hit=Hit(s.lower,a,b,&s,false);const auto top=Hit(s.upper,a,b,&s,true);
            if(top&&(!hit||*top<*hit))hit=top;
        }else hit=Hit(intact_,a,b,nullptr,false);
        if(!hit||campus.LaserOccluded(a,b,*hit))return false;
        const auto p=Add(a,Scale(Sub(b,a),*hit));ray.end=TransformPoint(p,body);
        if(!selected_){
            const auto local=TransformPoint(p,XMMatrixInverse(nullptr,Matrix(root_)));
            auto best=std::min_element(slices_.begin(),slices_.end(),[&](const Slice& x,const Slice& y){
                return std::abs(local.y-x.y)<std::abs(local.y-y.y);
            });
            if(best!=slices_.end()&&std::abs(local.y-best->y)<=PlaneStep*.5f+.005f)
                Split(size_t(best-slices_.begin()),time);
        }
        return true;
    }
    void Tick(double time){
        if(!selected_||settled_||time<=lastTick_)return;
        auto& s=slices_[*selected_];auto& top=s.upper;
        const float age=float(std::clamp(time-cutTime_,0.,1.15));
        const float t=age/1.15f;
        const float eased=t*t*(3.f-2.f*t);
        const float angle=XM_PIDIV2*eased;
        // Rigid authored fall away from the spawn (-local X), with gravity
        // and conservative support against the ground. No rigid-body solver.
        const float support=-(top.bounds.lo.x-s.pivot.x)*std::sin(angle)-
                            (top.bounds.lo.y-s.pivot.y)*std::cos(angle);
        // Tip clear of the lower stump before the gravity drop.
        const float fallAge=std::max(0.f,age-.23f);
        const float drop=.5f*9.81f*fallAge*fallAge;
        const float pivotX=s.pivot.x-.26f*eased;
        float pivotY=std::max(s.y-drop,support+.005f);
        const auto end=Transform({pivotX-(top.bounds.hi.y-s.y)*std::sin(angle),0.f,s.pivot.z},root_);
        if(const auto g=campus_->GroundHeight(end))pivotY=std::max(pivotY,support+*g-root_.p.y+.005f);
        const auto m=XMMatrixTranslation(-s.pivot.x,-s.pivot.y,-s.pivot.z)*XMMatrixRotationZ(angle)*
                     XMMatrixTranslation(pivotX,pivotY,s.pivot.z)*Matrix(root_);
        const auto previous=top.pose;top.pose=FromMatrix(m);
        const float dt=float(time-lastTick_);
        if(dt>1.e-5f){
            top.linearVelocity=Scale(Sub(Transform(top.centerOfMass,top.pose),Transform(top.centerOfMass,previous)),1.f/dt);
            top.angularVelocity=Scale(TransformDirection({0.f,0.f,1.f},Matrix(root_)),(angle-lastAngle_)/dt);
        }
        lastTick_=time;lastAngle_=angle;
        const auto objects=Visuals(top);std::vector<WorldRegistry::Change> changes;changes.reserve(objects.size());
        for(size_t i=0;i<objects.size();++i){auto o=objects[i];o.previous=previous;changes.push_back({top.routes[i],o});}
        world_->ApplyBatch(changes,{},{});
        if(age>=1.15f){settled_=true;top.linearVelocity={};top.angularVelocity={};
            // Clear interpolation history once; then no further scene writes.
            changes.clear();for(size_t i=0;i<objects.size();++i)changes.push_back({top.routes[i],objects[i]});
            world_->ApplyBatch(changes,{},{});
        }
    }
};
}
