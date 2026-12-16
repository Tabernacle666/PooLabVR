#pragma once
#include "BuildingCampus.h"
#include "PlanetReception.h"
#include "Assets.h"
#include "PhysicalMaterials.h"
#include "WorldRegistry.h"
#include "OrganicForest.h"
#include <string_view>
namespace OASIS {
inline std::array<unsigned,7> WillowSignGlyph(char c){
        switch(c){
        case '0':return {14,17,19,21,25,17,14};
        case '1':return {4,12,4,4,4,4,14};
        case '2':return {14,17,1,2,4,8,31};
        case '3':return {30,1,1,14,1,1,30};
        case '4':return {2,6,10,18,31,2,2};
        case '5':return {31,16,16,30,1,1,30};
        case '6':return {14,16,16,30,17,17,14};
        case '7':return {31,1,2,4,8,8,8};
        case '8':return {14,17,17,14,17,17,14};
        case '9':return {14,17,17,15,1,1,14};
        case 'A':return {14,17,17,31,17,17,17};
        case 'B':return {30,17,17,30,17,17,30};
        case 'C':return {14,17,16,16,16,17,14};
        case 'D':return {30,17,17,17,17,17,30};
        case 'E':return {31,16,16,30,16,16,31};
        case 'F':return {31,16,16,30,16,16,16};
        case 'G':return {14,17,16,23,17,17,14};
        case 'H':return {17,17,17,31,17,17,17};
        case 'I':return {14,4,4,4,4,4,14};
        case 'J':return {7,2,2,2,18,18,12};
        case 'K':return {17,18,20,24,20,18,17};
        case 'L':return {16,16,16,16,16,16,31};
        case 'M':return {17,27,21,21,17,17,17};
        case 'N':return {17,25,21,19,17,17,17};
        case 'O':return {14,17,17,17,17,17,14};
        case 'P':return {30,17,17,30,16,16,16};
        case 'Q':return {14,17,17,17,21,18,13};
        case 'R':return {30,17,17,30,20,18,17};
        case 'S':return {15,16,16,14,1,1,30};
        case 'T':return {31,4,4,4,4,4,4};
        case 'U':return {17,17,17,17,17,17,14};
        case 'V':return {17,17,17,17,17,10,4};
        case 'W':return {17,17,17,21,21,21,10};
        case 'X':return {17,17,10,4,10,17,17};
        case 'Y':return {17,17,10,4,4,4,4};
        case 'Z':return {31,1,2,4,8,16,31};
        case ',':return {0,0,0,0,0,4,8};
        case '-':return {0,0,0,31,0,0,0};
        case ':':return {0,4,4,0,4,4,0};
        default:return {};
        }
    }

// Reuse the authored PATCH-008 straight module, never a concrete substitute.
// The existing native planetary street remains the support geometry.
inline void InstallVegetationParkWalk(SceneData& scene,WorldRegistry& world,const BuildingCampus& building){
    wchar_t path[32768]{};
    const auto len=GetEnvironmentVariableW(L"OASIS_SIDEWALK_MODEL",path,DWORD(std::size(path)));
    if(!len||len>=std::size(path))Fail("Vegetation park: PATCH-008 sidewalk absent");
    auto asset=LoadSceneGLTF(path,false,false);
    if(asset.objects.empty()||asset.assetDegraded)Fail("Vegetation park: invalid PATCH-008 sidewalk");
    const auto offsets=AppendRigidAsset(scene,static_cast<const SceneData&>(asset));
    const auto seed=building.ReceptionSpawn();
    const auto c=VegetationParkCenter({seed.x,seed.y,seed.z});
    const auto& body=building.Territory().Body();
    const PlanetSurface surface{body,TerritorialCatalog::Side*.5};
    std::vector<WorldObject> objects;
    // Reuse the URBANISME #244 photographic asphalt and PATCH-020 section
    // dimensions: 8 m carriageway, 8 cm crown, 10 cm yellow centre stripe.
    AssetMaterial asphalt{};
    const auto map=[&](const wchar_t* name,TextureUse use){
        auto image=LoadPhotographicTexture(AssetPath(L"forest-materials/")+name,use);
        if(!image.width||!image.height||!image.mips)Fail("Vegetation park: urban asphalt photo absent");
        const auto id=uint32_t(scene.textures.size());scene.textures.push_back(std::move(image));return id;
    };
    asphalt.albedo=map(L"urban-asphalt-color.img",TextureUse::Color);
    asphalt.normal=map(L"urban-asphalt-normal.img",TextureUse::Normal);
    asphalt.roughnessOverride=map(L"urban-asphalt-rough.img",TextureUse::Linear);
    const uint32_t roadMat=uint32_t(scene.materials.size());scene.materials.push_back(asphalt);
    scene.materialNames.emplace_back("Urbanisme Asphalt 01 photographic");
    AssetMaterial yellow{};yellow.colorRoughness={.82f,.54f,.025f,.88f};
    yellow.normal=asphalt.normal;yellow.normalScale=.65f;ApplyPhysicalMaterial(yellow,"coating.paint_matte");
    const uint32_t paintMat=uint32_t(scene.materials.size());scene.materials.push_back(yellow);
    scene.materialNames.emplace_back("Urbanisme road yellow paint");
    // Each short authored section is seated on the native curved surface.
    // All vertices share the physical planet datum, without a flat platform.
    for(unsigned j=0;j<100u;++j){
        const double x0=c.x-500.+10.*j,z0=c.z-500.;
        const auto origin=surface.RadialContact({x0+5.,c.y,z0});if(!origin)continue;
        for(unsigned paint=0;paint<2u;++paint){
            auto& mesh=scene.meshes;MeshRange range{};
            range.firstVertex=uint32_t(mesh.vertices.size());range.firstIndex=uint32_t(mesh.indices.size());
            range.firstMeshlet=uint32_t(mesh.meshlets.size());
            const auto point=[&](double x,double z){
                const auto base=surface.RadialContact({x0+x,c.y,z0+z});
                if(!base)Fail("Vegetation park: native street contact absent");
                const double height=.108-.08*std::abs(z)/4.;
                const auto relative=RelativeTo(*base+body.Up(*base)*height,*origin);
                return XMFLOAT3{relative.x,relative.y,relative.z};
            };
            const auto tri=[&](XMFLOAT3 a,XMFLOAT3 b,XMFLOAT3 d){
                auto n=XMVector3Cross(XMLoadFloat3(&b)-XMLoadFloat3(&a),XMLoadFloat3(&d)-XMLoadFloat3(&a));
                if(XMVectorGetY(n)<0.f){std::swap(b,d);n=XMVectorNegate(n);}
                XMFLOAT3 normal;XMStoreFloat3(&normal,XMVector3Normalize(n));
                for(auto p:{a,b,d}){mesh.indices.push_back(uint32_t(mesh.vertices.size()));mesh.vertices.push_back({p,normal,{p.x*2.f,p.z*2.f}});}
            };
            const auto band=[&](double a,double b){
                const auto p=point(0.,a),q=point(0.,b),r=point(10.,b),s=point(10.,a);
                tri(p,q,r);tri(p,r,s);
            };
            if(paint){band(-.05,0.);band(0.,.05);}else{band(-4.,-.05);band(.05,4.);}
            FinishRange(mesh,range);
            const uint32_t id=uint32_t(mesh.ranges.size()),mat=paint?paintMat:roadMat;
            mesh.ranges.push_back(range);mesh.deformations.emplace_back();mesh.motions.emplace_back();
            mesh.skin.resize(mesh.vertices.size());
            if(!scene.triangleSolids.empty())scene.triangleSolids.resize(mesh.indices.size()/3u,Invalid);
            scene.mg2ForestParts.push_back({id,mat});
            WorldObject o{};o.origin=*origin;o.current=FromMatrix(XMMatrixIdentity());o.previous=o.current;
            o.mesh=id;o.material=mat;o.boundRadius=6.5f;o.tileLayer=TerrainTileLayer;objects.push_back(o);
        }
    }
    // A 960 m straight walk on the inner side of the southern native street.
    // PATCH-008 road side is -Z after glTF conversion; sidewalk points inward.
    for(unsigned j=0;j<800u;++j){
        const double x=c.x-480.+1.2*double(j),z=c.z-500.+4.;
        const auto contact=surface.RadialContact({x,c.y,z});
        if(!contact)continue;
        const auto up=body.Up(*contact);
        const auto n=XMVectorSet(float(up.x),float(up.y),float(up.z),0.f);
        const auto right=XMVector3Normalize(XMVector3Cross(n,XMVectorSet(0,0,1,0)));
        const auto forward=XMVector3Cross(right,n);
        const XMMATRIX basis(right,n,forward,XMVectorSet(0,0,0,1));
        for(const auto& p:asset.objects){
            WorldObject o{};o.origin=*contact+up*.028;
            o.current=FromMatrix(Matrix(p.current)*basis);o.previous=o.current;
            o.mesh=offsets.firstMesh+p.mesh;o.material=offsets.firstMaterial+p.material;
            o.scale=p.scale;o.flags=p.flags;
            const auto b=scene.meshes.ranges.at(o.mesh).bounds;
            o.boundRadius=Length({b.x,b.y,b.z})+b.w+.01f;
            objects.push_back(o);
        }
    }
    // Native world-space signs, facing the player's southern approach.
    const auto material=[&](XMFLOAT4 color,const char* name){
        AssetMaterial m{};m.colorRoughness=color;m.doubleSided=1u;
        ApplyPhysicalMaterial(m,"coating.paint_matte");
        const auto id=uint32_t(scene.materials.size());
        scene.materials.push_back(m);scene.materialNames.emplace_back(name);return id;
    };
    const auto boardMat=material({.105f,.135f,.12f,.9f},"Willow sign board");
    const auto inkMat=material({.83f,.84f,.73f,.9f},"Willow sign lettering");
    auto& mesh=scene.meshes;
    const auto begin=[&](){MeshRange r{};r.firstVertex=uint32_t(mesh.vertices.size());
        r.firstIndex=uint32_t(mesh.indices.size());r.firstMeshlet=uint32_t(mesh.meshlets.size());return r;};
    const auto quad=[&](float x0,float y0,float x1,float y1,float z){
        const auto i=uint32_t(mesh.vertices.size());
        mesh.vertices.insert(mesh.vertices.end(),{Vertex{{x0,y0,z},{0,0,-1},{0,0}},
            Vertex{{x0,y1,z},{0,0,-1},{0,1}},Vertex{{x1,y1,z},{0,0,-1},{1,1}},
            Vertex{{x1,y0,z},{0,0,-1},{1,0}}});
        mesh.indices.insert(mesh.indices.end(),{i,i+1,i+2,i,i+2,i+3});
    };
    const auto finish=[&](MeshRange r){FinishRange(mesh,r);const auto id=uint32_t(mesh.ranges.size());
        mesh.ranges.push_back(r);mesh.deformations.emplace_back();mesh.motions.emplace_back();return id;};
    auto backing=begin();quad(-1.48f,1.02f,1.48f,1.94f,0.f);
    quad(-1.12f,0.f,-1.00f,1.02f,0.f);quad(1.00f,0.f,1.12f,1.02f,0.f);
    const auto boardMesh=finish(backing);
    for(unsigned i=0;i<WillowReviewCount;++i){
        const std::string_view name=WillowNames.at(i+WillowReviewFirst);
        auto letters=begin();
        const float cell=std::min(.085f,2.65f/(6.f*float(name.size())-1.f));
        const float left=-.5f*(6.f*float(name.size())-1.f)*cell;
        const float top=1.48f+3.5f*cell;
        for(size_t ch=0;ch<name.size();++ch){
            const auto rows=WillowSignGlyph(name[ch]);
            for(unsigned row=0;row<7;++row)for(unsigned col=0;col<5;){
                if(!(rows[row]&(16u>>col))){++col;continue;}
                const auto start=col++;while(col<5&&(rows[row]&(16u>>col)))++col;
                quad(left+(float(ch)*6.f+float(start))*cell,top-float(row+1)*cell,
                     left+(float(ch)*6.f+float(col))*cell,top-float(row)*cell,-.012f);
            }
        }
        const auto lettersMesh=finish(letters);
        const auto contact=surface.RadialContact({c.x+WillowReviewOffset(i),c.y,c.z-15.});
        if(!contact)Fail("Willow sign ground support");
        const auto up=body.Up(*contact);
        const auto n=XMVectorSet(float(up.x),float(up.y),float(up.z),0.f);
        const auto right=XMVector3Normalize(XMVector3Cross(n,XMVectorSet(0,0,1,0)));
        const auto forward=XMVector3Cross(right,n);
        const XMMATRIX basis(right,n,forward,XMVectorSet(0,0,0,1));
        for(auto [id,mat]:{std::pair{boardMesh,boardMat},std::pair{lettersMesh,inkMat}}){
            WorldObject obj{};obj.origin=*contact;obj.current=obj.previous=FromMatrix(basis);
            obj.mesh=id;obj.material=mat;obj.flags=NoCollision;obj.boundRadius=3.f;
            objects.push_back(obj);
        }
    }
    mesh.skin.resize(mesh.vertices.size());
    if(!scene.triangleSolids.empty())scene.triangleSolids.resize(mesh.indices.size()/3u,Invalid);
    world.ApplyBatch({}, {}, objects, {}, {}, true);
}
}
