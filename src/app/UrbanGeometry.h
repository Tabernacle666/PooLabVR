#pragma once
#include "UrbanLayout.h"
#include "Assets.h"
#include "PhysicalMaterials.h"
#include "WorldRegistry.h"
#include <map>

namespace OASIS {
// Native meshlets and resident routes, just as PATCH-020. The source material
// palette is not imported: its procedural asphalt remains historical only.
class UrbanGeometry {
    using Plan=UrbanLayout;
    static constexpr float PaintHalf=.05f; // 10 cm solid yellow centre marking
    struct Mesh {
        std::vector<Vertex> vertices;
        void Triangle(XMFLOAT3 a,XMFLOAT3 b,XMFLOAT3 c,float uv){
            auto n=XMVector3Cross(XMLoadFloat3(&b)-XMLoadFloat3(&a),XMLoadFloat3(&c)-XMLoadFloat3(&a));
            if(std::abs(XMVectorGetY(n))<1.e-8f)return;
            if(XMVectorGetY(n)<0.f){std::swap(b,c);n=XMVectorNegate(n);}
            XMFLOAT3 normal;XMStoreFloat3(&normal,XMVector3Normalize(n));
            for(auto p:{a,b,c})vertices.push_back({p,normal,{p.x/uv,p.z/uv}});
        }
        void Quad(XMFLOAT3 a,XMFLOAT3 b,XMFLOAT3 c,XMFLOAT3 d,float uv){
            Triangle(a,b,c,uv);Triangle(a,c,d,uv);
        }
        uint32_t Finish(SceneData& scene,uint32_t material){
            auto& m=scene.meshes;MeshRange r{};
            r.firstVertex=uint32_t(m.vertices.size());r.firstIndex=uint32_t(m.indices.size());
            r.firstMeshlet=uint32_t(m.meshlets.size());
            for(const auto& v:vertices){m.indices.push_back(uint32_t(m.vertices.size()));m.vertices.push_back(v);}
            FinishRange(m,r);
            const uint32_t id=uint32_t(m.ranges.size());
            m.ranges.push_back(r);m.deformations.emplace_back();m.motions.emplace_back();
            m.skin.resize(m.vertices.size());
            if(!scene.triangleSolids.empty())scene.triangleSolids.resize(m.indices.size()/3u,Invalid);
            scene.mg2ForestParts.push_back({id,material});
            return id;
        }
    };
    struct Model {
        AppendedRigidAsset offsets{};
        std::vector<RenderObject> parts;
        XMFLOAT3 center{};
    };
    static uint32_t Photo(SceneData& scene,const wchar_t* stem,const char* name){
        const std::wstring base=AssetPath(L"forest-materials/")+stem;
        AssetMaterial m{};
        const auto add=[&](const wchar_t* suffix,TextureUse use){
            auto image=LoadPhotographicTexture(base+suffix,use);
            if(!image.width||!image.height||!image.mips)Fail("Urbanisme photographic map missing");
            const auto id=uint32_t(scene.textures.size());scene.textures.push_back(std::move(image));return id;
        };
        m.albedo=add(L"-color.img",TextureUse::Color);
        m.normal=add(L"-normal.img",TextureUse::Normal);
        m.roughnessOverride=add(L"-rough.img",TextureUse::Linear);
        const auto id=uint32_t(scene.materials.size());
        scene.materials.push_back(m);scene.materialNames.emplace_back(name);
        return id;
    }
    static uint32_t YellowPaint(SceneData& scene,uint32_t asphalt){
        // Pigmented matte coating follows the existing photographic asphalt relief.
        // No synthetic texture, emissive colour or second rendering path.
        AssetMaterial m{};
        m.colorRoughness={.82f,.54f,.025f,.88f};
        m.normal=scene.materials.at(asphalt).normal;
        m.normalScale=.65f;
        ApplyPhysicalMaterial(m,"coating.paint_matte");
        const auto id=uint32_t(scene.materials.size());
        scene.materials.push_back(m);scene.materialNames.emplace_back("Urbanisme road yellow paint");
        return id;
    }
    static Model Load(SceneData& scene,const wchar_t* key,const char* failure){
        const DWORD count=GetEnvironmentVariableW(key,nullptr,0);
        if(!count)Fail("Urbanisme asset absent from launcher");
        std::wstring path(count,L'\0');const DWORD len=GetEnvironmentVariableW(key,path.data(),count);
        if(!len||len>=count)Fail("Urbanisme asset path");path.resize(len);
        auto source=LoadSceneGLTF(path,false,false);
        if(source.objects.empty()||source.assetDegraded){
            char line[256];std::snprintf(line,sizeof(line),
                "urbanisme_asset_invalid key=%ls objects=%zu degraded=%u\r\n",
                key,source.objects.size(),unsigned(source.assetDegraded));
            DiagnosticLine(line);
            Fail(failure);
        }
        XMFLOAT3 lo{FLT_MAX,FLT_MAX,FLT_MAX},hi{-FLT_MAX,-FLT_MAX,-FLT_MAX};
        for(const auto& o:source.objects){
            if(o.flags&(DynamicObject|DeformedObject))Fail("Urbanisme expects rigid assets");
            const auto& range=source.meshes.ranges.at(o.mesh);
            for(uint32_t i=range.firstVertex;i<range.firstVertex+range.vertexCount;++i){
                auto v=source.meshes.vertices[i].position;
                v=TransformPoint({v.x*o.scale.x,v.y*o.scale.y,v.z*o.scale.z},Matrix(o.current));
                lo={std::min(lo.x,v.x),std::min(lo.y,v.y),std::min(lo.z,v.z)};
                hi={std::max(hi.x,v.x),std::max(hi.y,v.y),std::max(hi.z,v.z)};
            }
        }
        Model m;m.center=Scale(Add(lo,hi),.5f);
        m.offsets=AppendRigidAsset(scene,static_cast<const SceneData&>(source));
        m.parts=std::move(source.objects);return m;
    }
    static void AddRoute(const SceneData& scene,std::vector<WorldObject>& out,uint32_t mesh,uint32_t mat,
                    XMFLOAT3 p,float yaw=0.f){
        WorldObject o{};o.mesh=mesh;o.material=mat;
        o.current=FromMatrix(XMMatrixRotationY(yaw)*XMMatrixTranslation(p.x,p.y,p.z));o.previous=o.current;
        const auto b=scene.meshes.ranges.at(mesh).bounds;
        o.boundRadius=Length({b.x,b.y,b.z})+b.w+.01f;o.tileLayer=TerrainTileLayer;
        out.push_back(o);
    }
    static void Place(const SceneData& scene,std::vector<WorldObject>& out,const Model& model,
                      XMFLOAT3 p,float yaw,float stretch=1.f){
        const auto root=XMMatrixRotationY(yaw)*XMMatrixTranslation(p.x,p.y,p.z);
        for(const auto& part:model.parts){
            WorldObject o{};o.mesh=model.offsets.firstMesh+part.mesh;o.material=model.offsets.firstMaterial+part.material;
            auto pose=part.current;pose.p.x*=stretch;
            o.current=FromMatrix(Matrix(pose)*root);o.previous=o.current;
            o.scale={part.scale.x*stretch,part.scale.y,part.scale.z};o.flags=part.flags;
            const auto b=scene.meshes.ranges.at(o.mesh).bounds;
            o.boundRadius=Length({b.x,b.y,b.z})+b.w+.01f;o.tileLayer=TerrainTileLayer;
            out.push_back(o);
        }
    }
    static uint32_t Section(SceneData& scene,uint32_t mat,float length,bool paint){
        Mesh m;const float h=length*.5f,w=Plan::HalfRoad;
        const auto y=[&](float z){return std::lerp(Plan::CrownY,Plan::EdgeY,std::abs(z)/w);};
        const auto band=[&](float a,float b){
            m.Quad({-h,y(a),a},{-h,y(b),b},{h,y(b),b},{h,y(a),a},.5f);
        };
        // Split the original road at the stripe boundaries. No overlapping
        // polygons, raised strip, duplicate collision surface or z-fighting.
        if(paint){band(-PaintHalf,0.f);band(0.f,PaintHalf);}
        else{band(-w,-PaintHalf);band(PaintHalf,w);}
        return m.Finish(scene,mat);
    }
    static uint32_t Intersection(SceneData& scene,uint32_t mat){
        const float w=Plan::HalfRoad,e=Plan::EdgeY,c=Plan::CrownY;
        const std::array<XMFLOAT3,8> rim{{{-w,e,-w},{0,c,-w},{w,e,-w},{w,c,0},
                                          {w,e,w},{0,c,w},{-w,e,w},{-w,c,0}}};
        Mesh m;for(unsigned i=0;i<rim.size();++i)m.Triangle({0,c,0},rim[i],rim[(i+1)%rim.size()],.5f);
        return m.Finish(scene,mat);
    }
    static std::vector<XMFLOAT3> Loop(float hx,float hz,float radius,float y){
        constexpr unsigned samples=64;
        std::vector<XMFLOAT3> p;
        // Positive angles go clockwise in X/Z; Triangle fixes winding.
        for(unsigned corner=0;corner<4;++corner){
            const float cx=(corner==0||corner==3?1.f:-1.f)*(hx-radius);
            const float cz=(corner<2?1.f:-1.f)*(hz-radius);
            for(unsigned j=0;j<=samples;++j){
                const float a=XM_PIDIV2*(float(corner)+float(j)/samples);
                p.push_back({cx+radius*std::cos(a),y,cz+radius*std::sin(a)});
            }
        }
        return p;
    }
    static uint32_t Ring(SceneData& scene,uint32_t mat,float ix,float iz,float ir,
                         float ox,float oz,float oradius,float y,float uv){
        const auto inner=Loop(ix,iz,ir,y),outer=Loop(ox,oz,oradius,y);
        Mesh m;for(size_t i=0;i<inner.size();++i){
            const size_t j=(i+1)%inner.size();m.Quad(inner[i],outer[i],outer[j],inner[j],uv);
        }
        return m.Finish(scene,mat);
    }
    static void Sidewalk(SceneData& scene,std::vector<WorldObject>& out,const Plan::Parvis& site,
                         const Model& straight,const Model& corner){
        const float x=site.CurbX(),z=site.CurbZ(),r=Plan::Corner;
        struct Side{float x,z,yaw,length;};
        // PATCH-008 is authored with road at +Z. LoadSceneGLTF reflects Z
        // for the rigid mesh: road is now -Z, slab +Z and the exterior
        // exit is (+2.15,0,+2.15), yaw -pi/2. Traverse in reverse order.
        const std::array<Side,4> sides{{{x-r,z,XM_PI,2*(x-r)},
            {-x,z-r,XM_PIDIV2,2*(z-r)},{-x+r,-z,0.f,2*(x-r)},
            {x,-z+r,-XM_PIDIV2,2*(z-r)}}};
        for(const auto& side:sides){
            const auto count=std::max(1u,unsigned(std::lround(side.length/Plan::Module)));
            const float step=side.length/count,dx=std::cos(side.yaw),dz=-std::sin(side.yaw);
            for(unsigned i=0;i<count;++i)
                Place(scene,out,straight,site.World(side.x+dx*step*i,side.z+dz*step*i,Plan::EdgeY),
                      site.yaw+side.yaw,step/Plan::Module);
            Place(scene,out,corner,site.World(side.x+dx*side.length,side.z+dz*side.length,Plan::EdgeY),
                  site.yaw+side.yaw);
        }
    }
public:
    static void Install(SceneData& scene,WorldRegistry& world,const Plan& plan){
        const auto asphalt=Photo(scene,L"urban-asphalt","Urbanisme Asphalt 01 photographic");
        const auto yellow=YellowPaint(scene,asphalt);
        const auto straight=Load(scene,L"OASIS_SIDEWALK_MODEL","Urbanisme invalid asset: straight sidewalk (check material/texture log)");
        const auto corner=Load(scene,L"OASIS_SIDEWALK_CORNER","Urbanisme invalid asset: sidewalk corner (check material/texture log)");
        const auto shelter=Load(scene,L"OASIS_SHELTER_MODEL","Urbanisme invalid asset: shelter (check material/texture log)");
        std::vector<WorldObject> out;
        std::map<float,std::array<uint32_t,2>> sections;
        const auto span=[&](float start,float end,float cross,bool x){
            while(end-start>.001f){
                const float stop=std::min(end,start+100.f),length=stop-start;
                auto [it,created]=sections.try_emplace(length);
                if(created)it->second={Section(scene,asphalt,length,false),Section(scene,yellow,length,true)};
                const float mid=(start+stop)*.5f;
                const auto p=x?XMFLOAT3{mid,plan.ground,cross}:XMFLOAT3{cross,plan.ground,mid};
                AddRoute(scene,out,it->second[0],asphalt,p,x?0.f:XM_PIDIV2);
                AddRoute(scene,out,it->second[1],yellow,p,x?0.f:XM_PIDIV2);
                start=stop;
            }
        };
        const auto grid=[&](bool x){
            const auto& along=x?plan.xs:plan.zs;const auto& across=x?plan.zs:plan.xs;
            for(float cross:across){
                float at=float(x?plan.domain.left:plan.domain.front);
                for(float center:along){span(at,center-Plan::HalfRoad,cross,x);at=center+Plan::HalfRoad;}
                span(at,float(x?plan.domain.right:plan.domain.back),cross,x);
            }
        };
        grid(true);grid(false);
        const auto intersection=Intersection(scene,asphalt);
        for(float z:plan.zs)for(float x:plan.xs)AddRoute(scene,out,intersection,asphalt,{x,plan.ground,z});
        for(const auto& site:plan.parvis){
            // Concentric bands share exactly the same sampled corner centres.
            const auto band=[&](float lo,float hi,uint32_t mat){
                const auto mesh=Ring(scene,mat,site.CurbX()+lo,site.CurbZ()+lo,Plan::Corner+lo,
                    site.CurbX()+hi,site.CurbZ()+hi,Plan::Corner+hi,Plan::EdgeY,.5f);
                AddRoute(scene,out,mesh,mat,site.center,site.yaw);
            };
            band(0.f,Plan::HalfRoad-PaintHalf,asphalt);
            band(Plan::HalfRoad-PaintHalf,Plan::HalfRoad+PaintHalf,yellow);
            band(Plan::HalfRoad+PaintHalf,2*Plan::HalfRoad,asphalt);
            Sidewalk(scene,out,site,straight,corner);
            // Preserve the 1.65 m through sidewalk. The shelter is on the
            // adjacent grassy verge, front toward the road.
            const float sx=std::min(site.hx*.5f,10.f),sz=-site.CurbZ()+Plan::Walk+.9f;
            auto root=site.World(sx,sz,0.f);
            const float yaw=site.yaw+XM_PI;
            root=Sub(root,TransformDirection({shelter.center.x,0.f,shelter.center.z},XMMatrixRotationY(yaw)));
            Place(scene,out,shelter,root,yaw);
        }
        for(const auto& stop:plan.stops){
            auto root=Sub(stop.center,TransformDirection({shelter.center.x,0.f,shelter.center.z},XMMatrixRotationY(stop.yaw)));
            Place(scene,out,shelter,root,stop.yaw);
        }
        for(const auto& a:plan.accesses){
            const auto p=a.Point(a.start[Plan::AccessSamples/2],a.cross,plan.ground);
            Mesh road,paint;
            for(unsigned i=0;i<Plan::AccessSamples;++i){
                const float lo=a.CrossAt(i),hi=a.CrossAt(i+1);
                const auto point=[&](float cross,bool end){
                    const float along=end?a.end:std::lerp(a.start[i],a.start[i+1],(cross-lo)/(hi-lo));
                    return Sub(a.Point(along,cross,plan.ground+Plan::EdgeY),p);
                };
                const auto strip=[&](Mesh& m,float l,float h){
                    if(h>l)m.Quad(point(l,false),point(l,true),point(h,true),point(h,false),.5f);
                };
                const float left=a.cross-PaintHalf,right=a.cross+PaintHalf;
                strip(road,lo,std::min(hi,left));
                strip(paint,std::max(lo,left),std::min(hi,right));
                strip(road,std::max(lo,right),hi);
            }
            AddRoute(scene,out,road.Finish(scene,asphalt),asphalt,p);
            AddRoute(scene,out,paint.Finish(scene,yellow),yellow,p);
        }
        world.CreateBatch(out);
        char line[200];std::snprintf(line,sizeof(line),
            "urbanisme244 spacing_m=1000 intersections=%zu parvis=%zu connections=%zu resident_routes=%zu photo_asphalt=1\r\n",
            plan.lamps.size(),plan.parvis.size(),plan.accesses.size(),out.size());DiagnosticLine(line);
    }
};
}
