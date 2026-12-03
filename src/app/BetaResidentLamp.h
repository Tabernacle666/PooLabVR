#pragma once
#include "Assets.h"
#include "BuildingCampus.h"
#include "Graphics.h"
#include "WorldRegistry.h"
#include <DirectXCollision.h>
#include <algorithm>
#include <array>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <future>
#include <memory>
#include <optional>
#include <span>
#include <utility>
#include <vector>

namespace OASIS {
void DiagnosticLine(const char*) noexcept;

// Keep the first delivery's cross sections and authored fall. Prepare only the
// plane that was hit, and keep the resulting bodies in the normal world registry.
class BetaResidentLamp {
    static constexpr int32_t TileLayer=71;
    static constexpr float FirstPlane=.45f, PlaneStep=.20f;
    static constexpr unsigned PlaneCount=13;
    static constexpr size_t PageVertices=4096u*3u;
    static constexpr double FallSeconds=1.15;

    struct Bounds {
        XMFLOAT3 lo{FLT_MAX,FLT_MAX,FLT_MAX},hi{-FLT_MAX,-FLT_MAX,-FLT_MAX};
        void Include(XMFLOAT3 p){
            lo={std::min(lo.x,p.x),std::min(lo.y,p.y),std::min(lo.z,p.z)};
            hi={std::max(hi.x,p.x),std::max(hi.y,p.y),std::max(hi.z,p.z)};
        }
        XMFLOAT3 Center()const{return Scale(Add(lo,hi),.5f);}
        XMFLOAT3 Size()const{return Sub(hi,lo);}
    };

    struct Part {
        std::shared_ptr<const std::vector<Vertex>> triangles;
        Bounds bounds;
        uint32_t mesh{Invalid},material{},flags{};
        float radius{};
        bool runtime{},staged{},matteCap{};
    };

    struct Body {
        Pose pose{};
        Bounds bounds;
        std::vector<Part> parts;
        std::vector<uint64_t> routes;
        bool anchored{};
        uint64_t Id()const{return routes.front();}
        void AddPart(Part p){
            bounds.Include(p.bounds.lo);
            bounds.Include(p.bounds.hi);
            parts.push_back(std::move(p));
        }
    };

    struct Split {
        uint64_t parent{};
        Body lower,upper;
        XMFLOAT3 pivot{};
        double lastProgress{};
    };

    struct Fall {
        uint64_t lower{},upper{};
        Pose root{};
        XMFLOAT3 pivot{};
        double started{};
    };

    WorldRegistry& world_;
    BuildingCampus& campus_;
    RenderContributions base_{};
    std::vector<Body> bodies_;
    std::future<std::optional<Split>> worker_;
    std::optional<Split> pending_;
    std::optional<Fall> fall_;
    uint32_t matrix_{},matte_{},light_{},unlitBulb_{Invalid};
    std::vector<uint32_t> litBulbs_;
    bool cut_{},fired_{};

    static XMFLOAT3 Cross(XMFLOAT3 a,XMFLOAT3 b){
        return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};
    }

    static Vertex Interpolate(const Vertex& a,const Vertex& b,float t,float y){
        Vertex v{};
        v.position=Add(a.position,Scale(Sub(b.position,a.position),t));
        v.position.y=y;
        v.normal=Unit(Add(a.normal,Scale(Sub(b.normal,a.normal),t)));
        v.uv={std::lerp(a.uv.x,b.uv.x,t),std::lerp(a.uv.y,b.uv.y,t)};
        v.uv1={std::lerp(a.uv1.x,b.uv1.x,t),std::lerp(a.uv1.y,b.uv1.y,t)};
        return v;
    }

    static void Emit(std::vector<Vertex>& out,const Vertex& a,const Vertex& b,const Vertex& c){
        if(Length(Cross(Sub(b.position,a.position),Sub(c.position,a.position)))>1.e-10f)
            out.insert(out.end(),{a,b,c});
    }

    static void Clip(std::span<const Vertex,3> triangle,float y,bool upper,std::vector<Vertex>& out){
        std::array<Vertex,6> polygon{};
        size_t count=0;
        for(size_t i=0;i<3;++i){
            const auto& a=triangle[i];
            const auto& b=triangle[(i+1u)%3u];
            const bool inside=upper?a.position.y>=y:a.position.y<=y;
            const bool next=upper?b.position.y>=y:b.position.y<=y;
            if(inside)polygon[count++]=a;
            if(inside!=next)
                polygon[count++]=Interpolate(a,b,(y-a.position.y)/(b.position.y-a.position.y),y);
        }
        for(size_t i=1;i+1<count;++i)Emit(out,polygon[0],polygon[i],polygon[i+1]);
    }

    static float Turn(XMFLOAT2 a,XMFLOAT2 b,XMFLOAT2 c){
        return (b.x-a.x)*(c.y-a.y)-(b.y-a.y)*(c.x-a.x);
    }

    static std::vector<XMFLOAT2> Hull(std::vector<XMFLOAT2> points){
        std::sort(points.begin(),points.end(),[](auto a,auto b){return a.x<b.x||(a.x==b.x&&a.y<b.y);});
        points.erase(std::unique(points.begin(),points.end(),[](auto a,auto b){return a.x==b.x&&a.y==b.y;}),points.end());
        if(points.size()<3)return {};
        std::vector<XMFLOAT2> hull;
        hull.reserve(points.size()*2u);
        for(auto p:points){
            while(hull.size()>=2&&Turn(hull[hull.size()-2],hull.back(),p)<=1.e-10f)hull.pop_back();
            hull.push_back(p);
        }
        const size_t first=hull.size();
        for(size_t i=points.size()-1;i-->0;){
            auto p=points[i];
            while(hull.size()>first&&Turn(hull[hull.size()-2],hull.back(),p)<=1.e-10f)hull.pop_back();
            hull.push_back(p);
        }
        hull.pop_back();
        return hull.size()>=3?std::move(hull):std::vector<XMFLOAT2>{};
    }

    static Part MakePart(std::vector<Vertex> vertices,uint32_t mesh,uint32_t material,uint32_t flags){
        Part part;
        for(const auto& v:vertices)part.bounds.Include(v.position);
        part.radius=std::max(.001f,Length(part.bounds.Size())*.5f);
        part.triangles=std::make_shared<const std::vector<Vertex>>(std::move(vertices));
        part.mesh=mesh;
        part.material=material;
        part.flags=flags;
        part.runtime=mesh==Invalid;
        return part;
    }

    static void AddPages(Body& body,std::vector<Vertex> vertices,uint32_t material,uint32_t flags,bool matteCap=false){
        for(size_t first=0;first<vertices.size();first+=PageVertices){
            const size_t count=std::min(PageVertices,vertices.size()-first);
            auto page=vertices.size()<=PageVertices?std::move(vertices):
                std::vector<Vertex>(vertices.begin()+first,vertices.begin()+first+count);
            auto part=MakePart(std::move(page),Invalid,material,flags);
            part.matteCap=matteCap;
            body.AddPart(std::move(part));
        }
    }

    static std::optional<Split> PrepareSplit(Body source,float y,uint32_t matrix,
                                             const std::vector<uint32_t>& litBulbs,uint32_t unlitBulb){
        Split split;
        split.parent=source.Id();
        split.lower.pose=split.upper.pose=source.pose;
        split.lower.anchored=source.anchored;
        std::vector<XMFLOAT2> points;
        for(auto& part:source.parts){
            const auto& vertices=*part.triangles;
            std::vector<Vertex> lower,upper;
            const bool crosses=part.bounds.lo.y<y&&part.bounds.hi.y>y;
            if(part.bounds.lo.y<=y&&part.bounds.hi.y>=y){
                for(size_t i=0;i<vertices.size();i+=3u){
                    const std::span<const Vertex,3> triangle(vertices.data()+i,3u);
                    const float low=std::min({triangle[0].position.y,triangle[1].position.y,triangle[2].position.y});
                    const float high=std::max({triangle[0].position.y,triangle[1].position.y,triangle[2].position.y});
                    if(high<y||low>y){
                        if(crosses)Emit(high<y?lower:upper,triangle[0],triangle[1],triangle[2]);
                        continue;
                    }
                    if(crosses){
                        Clip(triangle,y,false,lower);
                        Clip(triangle,y,true,upper);
                    }
                    for(unsigned k=0;k<3u;++k){
                        const auto a=triangle[k].position,b=triangle[(k+1u)%3u].position;
                        if((a.y<y&&b.y>y)||(b.y<y&&a.y>y)){
                            const float f=(y-a.y)/(b.y-a.y);
                            points.push_back({std::lerp(a.x,b.x,f),std::lerp(a.z,b.z,f)});
                        }else if(a.y==y)points.push_back({a.x,a.z});
                    }
                }
            }
            if(part.bounds.hi.y<=y){
                split.lower.AddPart(std::move(part));
                continue;
            }
            const auto upperMaterial=std::find(litBulbs.begin(),litBulbs.end(),part.material)!=litBulbs.end()?
                unlitBulb:part.material;
            if(part.bounds.lo.y>=y){
                part.material=upperMaterial;
                split.upper.AddPart(std::move(part));
                continue;
            }

            AddPages(split.lower,std::move(lower),part.material,part.flags,part.matteCap);
            AddPages(split.upper,std::move(upper),upperMaterial,part.flags,part.matteCap);
        }
        if(split.lower.parts.empty()||split.upper.parts.empty())return {};
        const auto contour=Hull(std::move(points));
        if(contour.size()<3)return {};

        for(auto p:contour){
            split.pivot.x+=p.x;
            split.pivot.z+=p.y;
        }
        split.pivot.x/=float(contour.size());
        split.pivot.y=y;
        split.pivot.z/=float(contour.size());

        for(bool upper:{false,true}){
            auto vertex=[&](XMFLOAT2 p){
                Vertex v{};
                v.position={p.x,y,p.y};
                v.normal={0.f,upper?-1.f:1.f,0.f};
                v.uv=v.uv1=p;
                return v;
            };
            std::vector<Vertex> cap;
            for(size_t k=1;k+1<contour.size();++k){
                auto a=vertex(contour[0]),b=vertex(contour[k]),c=vertex(contour[k+1]);
                if(!upper)std::swap(b,c);
                Emit(cap,a,b,c);
            }
            if(cap.empty())return {};
            AddPages(upper?split.upper:split.lower,std::move(cap),matrix,0u,source.anchored);
        }
        return split;
    }

    WorldObject Visual(const Body& body,const Part& part,Pose previous)const{
        WorldObject object{};
        object.current=body.pose;
        object.previous=previous;
        object.mesh=part.mesh;
        object.material=part.matteCap?matte_:part.material;
        object.flags=part.flags;
        object.boundRadius=part.radius;
        object.tileLayer=TileLayer;
        return object;
    }

    void AppendVisuals(const Body& body,std::vector<WorldObject>& out)const{
        for(const auto& part:body.parts)out.push_back(Visual(body,part,body.pose));
    }

    void AppendChanges(const Body& body,Pose previous,std::vector<WorldRegistry::Change>& out)const{
        for(size_t i=0;i<body.parts.size();++i)
            out.push_back({body.routes[i],Visual(body,body.parts[i],previous)});
    }

    auto FindBody(uint64_t id){
        return std::find_if(bodies_.begin(),bodies_.end(),[&](const Body& body){return body.Id()==id;});
    }

    static bool BoxHit(const Bounds& bounds,FXMVECTOR origin,FXMVECTOR dir,float limit){
        const BoundingBox box(bounds.Center(),Scale(bounds.Size(),.5f));
        float distance{};
        return box.Intersects(origin,dir,distance)&&distance<=limit;
    }

    static float Hit(const Body& body,XMFLOAT3 a,XMFLOAT3 b){
        const auto inv=XMMatrixInverse(nullptr,Matrix(body.pose));
        a=TransformPoint(a,inv);
        b=TransformPoint(b,inv);
        const auto dir=Sub(b,a);
        const float length=Length(dir);
        if(length<=1.e-6f)return 2.f;
        const auto origin=XMLoadFloat3(&a);
        const auto direction=XMVectorScale(XMLoadFloat3(&dir),1.f/length);
        if(!BoxHit(body.bounds,origin,direction,length))return 2.f;
        float closest=length;
        bool hit=false;
        for(const auto& part:body.parts){
            if(!BoxHit(part.bounds,origin,direction,closest))continue;
            const auto& vertices=*part.triangles;
            for(size_t i=0;i<vertices.size();i+=3u){
                float distance{};
                if(TriangleTests::Intersects(origin,direction,XMLoadFloat3(&vertices[i].position),
                    XMLoadFloat3(&vertices[i+1].position),XMLoadFloat3(&vertices[i+2].position),distance)&&distance<=closest){
                    closest=distance;
                    hit=true;
                }
            }
        }
        return hit?closest/length:2.f;
    }

    void Abort(Graphics& graphics){
        for(auto* body:{&pending_->lower,&pending_->upper})
            for(auto& part:body->parts)if(part.staged)graphics.ReleaseRuntimeMesh(part.mesh);
        pending_.reset();
    }

    void SettleOnGround(Body& body)const{
        std::optional<float> correction;
        const auto& b=body.bounds;
        for(unsigned i=0;i<8;++i){
            const auto p=Transform({i&1u?b.hi.x:b.lo.x,i&2u?b.hi.y:b.lo.y,i&4u?b.hi.z:b.lo.z},body.pose);
            if(const auto ground=campus_.GroundHeight(p)){
                const float delta=*ground+.005f-p.y;
                if(!correction||delta>*correction)correction=delta;
            }
        }
        if(correction)body.pose.p.y+=*correction;
    }

    void Publish(Graphics& graphics,double time){
        auto& split=*pending_;
        const auto parent=FindBody(split.parent);
        if(parent==bodies_.end()){Abort(graphics);return;}
        const bool drops=parent->anchored;
        if(!drops){
            // A landed piece stays on its support. Open the new seam enough
            // to expose both independently resident sections.
            auto axis=TransformDirection({0.f,1.f,0.f},Matrix(split.upper.pose));
            axis.y=0.f;
            split.upper.pose.p=Add(split.upper.pose.p,Scale(Unit(axis),.012f));
            SettleOnGround(split.lower);
            SettleOnGround(split.upper);
        }

        std::vector<WorldObject> objects;
        objects.reserve(split.lower.parts.size()+split.upper.parts.size());
        AppendVisuals(split.lower,objects);
        AppendVisuals(split.upper,objects);
        const auto ids=world_.ApplyBatch({},parent->routes,objects,{},{},true);
        const auto upperFirst=ids.begin()+split.lower.parts.size();
        split.lower.routes.assign(ids.begin(),upperFirst);
        split.upper.routes.assign(upperFirst,ids.end());
        for(auto& part:split.lower.parts)part.staged=false;
        for(auto& part:split.upper.parts)part.staged=false;
        for(const auto& part:parent->parts){
            if(part.runtime&&std::none_of(objects.begin(),objects.end(),[&](const auto& o){return o.mesh==part.mesh;}))
                graphics.ReleaseRuntimeMesh(part.mesh);
        }
        if(drops)fall_=Fall{split.lower.Id(),split.upper.Id(),parent->pose,split.pivot,time};
        bodies_.erase(parent);
        bodies_.push_back(std::move(split.lower));
        bodies_.push_back(std::move(split.upper));
        pending_.reset();
        cut_=true;

        char line[128];
        std::snprintf(line,sizeof(line),"basalt_resident_split bodies=%zu routes=%zu fall=%u\r\n",
                      bodies_.size(),ids.size(),unsigned(drops));
        DiagnosticLine(line);
    }

    void AdvanceFall(double time){
        if(!fall_||time<=fall_->started)return;
        const auto& f=*fall_;
        auto& lower=*FindBody(f.lower);
        auto& upper=*FindBody(f.upper);
        const float age=float(std::clamp(time-f.started,0.,FallSeconds));
        const float t=age/float(FallSeconds);
        const float eased=t*t*(3.f-2.f*t);
        const float angle=XM_PIDIV2*eased;
        const float support=-(upper.bounds.lo.x-f.pivot.x)*std::sin(angle)-
                            (upper.bounds.lo.y-f.pivot.y)*std::cos(angle);
        const float fallAge=std::max(0.f,age-.23f);
        const float pivotX=f.pivot.x-.26f*eased;
        float pivotY=std::max(f.pivot.y-.5f*9.81f*fallAge*fallAge,support+.005f);
        const auto end=Transform({pivotX-(upper.bounds.hi.y-f.pivot.y)*std::sin(angle),0.f,f.pivot.z},f.root);
        if(const auto g=campus_.GroundHeight(end))
            pivotY=std::max(pivotY,support+*g-f.root.p.y+.005f);
        const auto previous=upper.pose;
        upper.pose=FromMatrix(XMMatrixTranslation(-f.pivot.x,-f.pivot.y,-f.pivot.z)*
            XMMatrixRotationZ(angle)*XMMatrixTranslation(pivotX,pivotY,f.pivot.z)*Matrix(f.root));

        std::vector<WorldRegistry::Change> changes;
        const bool landed=t>=1.f;
        changes.reserve(upper.parts.size()+(landed?lower.parts.size():0u));
        if(landed){
            for(auto& part:lower.parts)part.matteCap=false;
            for(auto& part:upper.parts)part.matteCap=false;
            AppendChanges(lower,lower.pose,changes);
        }
        AppendChanges(upper,landed?upper.pose:previous,changes);
        world_.ApplyBatch(changes,{},{});
        if(landed){
            fall_.reset();
            DiagnosticLine("basalt_resident_landed matrix=1\r\n");
        }
    }

public:
    BetaResidentLamp(SceneData& scene,WorldRegistry& world,BuildingCampus& campus):world_(world),campus_(campus){
        const DWORD count=GetEnvironmentVariableW(L"OASIS_LAMP_GLB",nullptr,0);
        if(!count)Fail("BETA street lamp asset absent from launcher");
        std::wstring path(count,L'\0');
        const DWORD len=GetEnvironmentVariableW(L"OASIS_LAMP_GLB",path.data(),count);
        if(!len||len>=count)Fail("BETA street lamp path");
        path.resize(len);
        auto lamp=LoadSceneGLTF(path,false,false);
        if(lamp.objects.empty())Fail("BETA street lamp has no visible parts");
        for(size_t i=0;i<lamp.materialNames.size();++i)
            if(lamp.materialNames[i]=="ampoule_ambre")lamp.materials[i].emissionMetallic={7.f,2.6f,.38f,0.f};

        auto site=campus.MasterLampSite();
        const auto support=campus.GroundHeight(site);
        if(!support)Fail("BETA street lamp has no ground support");
        site.y=*support;
        Body intact;
        intact.pose=FromMatrix(XMMatrixRotationY(campus.MasterSpawn().PlacementYaw())*
                              XMMatrixTranslation(site.x,site.y,site.z));
        intact.anchored=true;
        const auto registered=scene.mg2ForestParts.size();
        const auto offsets=AppendRigidAsset(scene,static_cast<const SceneData&>(lamp));
        scene.mg2ForestParts.resize(registered);
        for(uint32_t i=0;i<lamp.materialNames.size();++i){
            if(lamp.materialNames[i]!="ampoule_ambre")continue;
            litBulbs_.push_back(offsets.firstMaterial+i);
            if(unlitBulb_!=Invalid)continue;
            auto off=scene.materials[litBulbs_.back()];
            off.emissionMetallic={0.f,0.f,0.f,0.f};
            off.emissive=Invalid;
            unlitBulb_=uint32_t(scene.materials.size());
            scene.materials.push_back(off);
            scene.materialNames.emplace_back("lamp_bulb_disconnected");
        }
        AssetMaterial core{};
        core.colorRoughness={0.f,0.f,0.f,1.f};
        core.unlit=16u;
        core.doubleSided=1u;
        core.opticalPolicy={0.f,.04f,1.f,0.f};
        matrix_=uint32_t(scene.materials.size());
        scene.materials.push_back(core);
        scene.materialNames.emplace_back("MATRIX_CORE");
        core.unlit=0u;
        core.colorRoughness={.035f,.034f,.031f,.95f};
        matte_=uint32_t(scene.materials.size());
        scene.materials.push_back(core);
        scene.materialNames.emplace_back("lamp_cut_matte");

        for(const auto& object:lamp.objects){
            if(object.flags&(DynamicObject|DeformedObject))Fail("Lamp must be rigid");
            const auto& range=lamp.meshes.ranges[object.mesh];
            std::vector<Vertex> triangles;
            triangles.reserve(range.indexCount);
            for(uint32_t i=0;i<range.indexCount;++i)
                triangles.push_back(lamp.meshes.vertices[lamp.meshes.indices[range.firstIndex+i]]);
            if(triangles.empty())continue;
            intact.AddPart(MakePart(std::move(triangles),offsets.firstMesh+object.mesh,
                                   offsets.firstMaterial+object.material,object.flags));
        }
        if(intact.parts.empty())Fail("BETA street lamp has no triangles");
        std::vector<WorldObject> objects;
        AppendVisuals(intact,objects);
        intact.routes=world_.CreateBatch(objects);
        SceneLight light{};
        light.position=Transform({.886f,3.565f,0.f},intact.pose);
        light.direction={0.f,-1.f,0.f};
        light.color={1.f,.58f,.23f};
        light.power=620.f;
        light.radius=30.f;
        light.outerCos=.14f;
        light.innerCos=.42f;
        light_=0x80010000u+uint32_t(scene.lights.size());
        scene.lights.push_back(light);
        bodies_.push_back(std::move(intact));
        scene.residentLampCuts=true;
    }

    RenderContributions Bind(RenderContributions base){
        base_=base;
        base.context=this;
        base.appendContext=[](void* p,RenderScene& r,const FrameInput& f,double time){
            auto& self=*static_cast<BetaResidentLamp*>(p);
            if(self.base_.appendContext)self.base_.appendContext(self.base_.context,r,f,time);
        };
        base.lightContext=[](void* p,SceneLight& light,double time){
            auto& self=*static_cast<BetaResidentLamp*>(p);
            if(self.base_.lightContext)self.base_.lightContext(self.base_.context,light,time);
            if(self.cut_&&light.id==self.light_)light.power=0.f;
        };
        if(base.residentTiles)base.residentTiles=[](void* p)->const GpuSceneCache*{
            auto& self=*static_cast<BetaResidentLamp*>(p);
            return self.base_.residentTiles(self.base_.context);
        };
        return base;
    }

    bool Laser(LaserRay& ray,double solarTime){
        const auto bodyToWorld=solarTime>=0.?SolarBodyToCosmos(0,SolarBody(0,solarTime)):XMMatrixIdentity();
        const auto inv=XMMatrixInverse(nullptr,bodyToWorld);
        const auto a=TransformPoint(ray.origin,inv);
        const auto b=TransformPoint(ray.end,inv);
        const Body* target=nullptr;
        float closest=2.f;
        for(const auto& body:bodies_){
            const float hit=Hit(body,a,b);
            if(hit<closest){closest=hit;target=&body;}
        }
        if(!target||campus_.LaserOccluded(a,b,closest))return false;
        const auto point=Add(a,Scale(Sub(b,a),closest));
        ray.end=TransformPoint(point,bodyToWorld);
        if(fired_||fall_||pending_||worker_.valid())return true;

        float y=TransformPoint(point,XMMatrixInverse(nullptr,Matrix(target->pose))).y;
        if(!cut_){
            const float index=std::clamp(std::round((y-FirstPlane)/PlaneStep),0.f,float(PlaneCount-1u));
            const float plane=FirstPlane+index*PlaneStep;
            if(std::abs(y-plane)>PlaneStep*.5f+.005f)return true;
            y=plane;
        }
        if(y<=target->bounds.lo.y+.012f||y>=target->bounds.hi.y-.012f)return true;
        fired_=true;
        worker_=std::async(std::launch::async,
            [body=*target,y,matrix=matrix_,lit=litBulbs_,unlit=unlitBulb_]() mutable {
                return PrepareSplit(std::move(body),y,matrix,lit,unlit);
            });
        return true;
    }

    void EndLaser(){fired_=false;}

    void Tick(Graphics& graphics,double time){
        if(fall_)AdvanceFall(time);
        if(worker_.valid()&&worker_.wait_for(std::chrono::seconds(0))==std::future_status::ready){
            try{
                pending_=worker_.get();
                if(pending_)pending_->lastProgress=time;
            }catch(const std::exception&){
                DiagnosticLine("basalt_resident_prepare_keep_source\r\n");
            }
        }
        if(!pending_)return;
        for(auto* body:{&pending_->lower,&pending_->upper}){
            for(auto& part:body->parts){
                if(part.mesh!=Invalid)continue;
                const auto mesh=graphics.CreateRuntimeMesh(*part.triangles);
                if(mesh){
                    part.mesh=*mesh;
                    part.staged=true;
                    pending_->lastProgress=time;
                }else if(time-pending_->lastProgress>3.){
                    DiagnosticLine("basalt_resident_capacity_keep_source\r\n");
                    Abort(graphics);
                }
                return;
            }
        }
        for(const auto* body:{&pending_->lower,&pending_->upper})
            for(const auto& part:body->parts)if(part.staged&&!graphics.RuntimeMeshReady(part.mesh))return;
        Publish(graphics,time);
    }
};
}
