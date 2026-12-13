#pragma once

#include "StreetProfile.h"
#include "Assets.h"
#include "WorldRegistry.h"
#include <array>
#include <cstdio>

namespace OASIS::VehicleLab {

enum class StreetSurface : std::size_t { Asphalt, Repair, Concrete, Lawn, Paint, Joint, Seam, Count };

class StreetGeometry {
    static constexpr auto SurfaceCount=std::size_t(StreetSurface::Count);
    struct SurfaceMesh {
        std::vector<Vertex> vertices;
        std::vector<uint32_t> indices;

        void Quad(float origin,XMFLOAT3 a,XMFLOAT3 b,XMFLOAT3 c,XMFLOAT3 d,float uvMeters) {
            // X follows the street; positive Z crosses to the forest.
            const auto triangle=[&](XMFLOAT3 p,XMFLOAT3 q,XMFLOAT3 r){
                XMFLOAT3 normal;
                XMStoreFloat3(&normal,XMVector3Normalize(XMVector3Cross(
                    XMLoadFloat3(&q)-XMLoadFloat3(&p),XMLoadFloat3(&r)-XMLoadFloat3(&p))));
                for(const auto v:{p,q,r}){
                    indices.push_back(uint32_t(vertices.size()));
                    vertices.push_back({{v.x-origin,v.y,v.z},normal,{v.x/uvMeters,v.z/uvMeters}});
                }
            };
            triangle(a,b,c);
            triangle(a,c,d);
        }
    };
    using Meshes=std::array<SurfaceMesh,SurfaceCount>;

    static SurfaceMesh& Surface(Meshes& meshes,StreetSurface type) {return meshes[std::size_t(type)];}

    static void Deck(Meshes& meshes,float a,float b,float origin,bool driveway){
        constexpr std::array surfaces{
            StreetSurface::Lawn,StreetSurface::Lawn,StreetSurface::Concrete,
            StreetSurface::Concrete,StreetSurface::Asphalt,StreetSurface::Asphalt,
            StreetSurface::Concrete,StreetSurface::Concrete,StreetSurface::Lawn
        };
        for(std::size_t row=0;row<surfaces.size();++row){
            const auto surface=driveway&&row<2?StreetSurface::Asphalt:surfaces[row];
            const float uv=surface==StreetSurface::Concrete?.5f:surface==StreetSurface::Lawn?1.f:.5f;
            const auto corner=[](float x,std::size_t edge){
                return XMFLOAT3{x,StreetProfile::NodeHeight(x,edge),StreetProfile::Across[edge]};
            };
            Surface(meshes,surface).Quad(origin,corner(a,row),corner(a,row+1),
                                         corner(b,row+1),corner(b,row),uv);
        }
    }

    static uint32_t Hash(uint32_t id) {
        id^=id>>16;
        id*=0x7feb352du;
        id^=id>>15;
        id*=0x846ca68bu;
        return id^(id>>16);
    }

    static void Finish(SceneData& scene,Meshes& meshes,std::array<uint32_t,SurfaceCount>& routes,
                       const std::array<uint32_t,SurfaceCount>& materials,bool deck) {
        auto& mesh=scene.meshes;
        routes.fill(Invalid);
        for(std::size_t i=0;i<meshes.size();++i){
            const auto& source=meshes[i];
            if(source.indices.empty())continue;
            MeshRange range{};
            range.firstVertex=uint32_t(mesh.vertices.size());
            range.firstIndex=uint32_t(mesh.indices.size());
            range.firstMeshlet=uint32_t(mesh.meshlets.size());
            mesh.vertices.insert(mesh.vertices.end(),source.vertices.begin(),source.vertices.end());
            for(const auto index:source.indices)mesh.indices.push_back(range.firstVertex+index);
            FinishRange(mesh,range);
            routes[i]=uint32_t(mesh.ranges.size());
            mesh.ranges.push_back(range);
            mesh.deformations.emplace_back();
            mesh.motions.emplace_back();
            if(deck)scene.mg2ForestParts.push_back({routes[i],materials[i]});
        }
        mesh.skin.resize(mesh.vertices.size());
    }

    static void Details(Meshes& meshes,float start,float end,float origin,int tile) {
        const auto strip=[&](StreetSurface surface,float a,float b,float za,float zb,float zc,float zd,float lift,float uv){
            const float first=std::max(start,a),last=std::min(end,b);
            if(first>=last)return;
            const float p=(first-a)/(b-a),q=(last-a)/(b-a);
            const auto corner=[&](float x,float t){
                return XMFLOAT3{x,StreetProfile::LocalHeight(x,t)+lift,t};
            };
            Surface(meshes,surface).Quad(origin,corner(first,std::lerp(za,zc,p)),corner(first,std::lerp(zb,zd,p)),
                                         corner(last,std::lerp(zb,zd,q)),corner(last,std::lerp(za,zc,q)),uv);
        };
        const auto rectangle=[&](StreetSurface surface,float a,float b,float left,float right,float lift,float uv){
            strip(surface,a,b,left,right,left,right,lift,uv);
        };
        rectangle(StreetSurface::Concrete,-17.2f,-12.8f,-7.82f,-5.96f,.0018f,.5f);
        // Paint wears away in small bites. Split at the crown so the stripe
        // hugs both slopes, with a fixed global dash phase across tile boundaries.
        for(int dash=0;dash<33;++dash){
            const float at=-97.f+6.f*float(dash);
            const float length=2.85f;
            if(at>=end||at+length<=start)continue;
            std::array<float,2> previous{.038f,.042f};
            constexpr int segments=14;
            for(int n=0;n<segments;++n){
                const float a=at+length*float(n)/segments,b=at+length*float(n+1)/segments;
                for(int side=0;side<2;++side){
                    const uint32_t grain=Hash(uint32_t(dash*137+n*3+side));
                    const float next=(.022f+.029f*float(grain&255u)/255.f)*(n==segments-1?.55f:1.f);
                    if((grain&31u)>1u){
                        if(!side)strip(StreetSurface::Paint,a,b,-previous[side],0.f,-next,0.f,.0025f,.23f);
                        else strip(StreetSurface::Paint,a,b,0.f,previous[side],0.f,next,.0025f,.23f);
                    }
                    previous[side]=next;
                }
            }
        }
        // Nominal 4.4 mm joints keep their 1.20 m spacing from end to end.
        for(int joint=int(std::floor((start+100.f)/1.2f));-100.f+1.2f*float(joint)<end+.003f;++joint){
            const float s=-100.f+1.2f*float(joint);
            if(s<=-98.f||s>=98.f)continue;
            rectangle(StreetSurface::Joint,s-.0022f,s+.0022f,-5.96f,-4.16f,.0012f,.5f);
            rectangle(StreetSurface::Joint,s-.0022f,s+.0022f,4.16f,5.65f,.0012f,.5f);
        }
        // A few localized repairs plus darker seams at the previously cut edges.
        if(tile>0&&tile<StreetProfile::TileCount-1&&tile%3!=0){
            const uint32_t age=Hash(uint32_t(tile+1994));
            const float x=start+1.1f+float(age&31u)*.11f;
            const float width=.44f+float((age>>6)&15u)*.062f;
            const float length=.85f+float((age>>10)&15u)*.131f;
            const float curb=(age&32u)?1.5f:-3.38f;
            strip(StreetSurface::Seam,x-.035f,x+length+.044f,curb-.033f,curb+width+.038f,
                  curb+.035f,curb+width+.097f,.0018f,.5f);
            strip(StreetSurface::Repair,x,x+length,curb,curb+width,curb+.067f,curb+width+.06f,.0026f,.5f);
        }
    }

public:
    static void Install(SceneData& scene,WorldRegistry& world,const StreetProfile& profile,
                        float ground,SceneData& palette) {
        constexpr std::array names{"Street asphalt","Asphalt repair","Concrete sidewalk",
            "Mown verge","Faded road yellow","Concrete joints","Patched asphalt edge"};
        std::array<uint32_t,SurfaceCount> materials{};
        const uint32_t offset=AppendAssetMaterials(scene,palette);
        for(std::size_t i=0;i<names.size();++i){
            const auto found=std::find(palette.materialNames.begin(),palette.materialNames.end(),names[i]);
            if(found==palette.materialNames.end())Fail("PATCH-020 street material missing");
            materials[i]=offset+uint32_t(found-palette.materialNames.begin());
        }

        std::vector<WorldObject> placements;
        std::array<uint32_t,SurfaceCount> regular{};
        regular.fill(Invalid);
        unsigned deckCount=0;
        for(int tile=0;tile<StreetProfile::TileCount;++tile){
            const float start=StreetProfile::Start(tile),end=StreetProfile::Start(tile+1),origin=(start+end)*.5f;
            auto breaks=StreetProfile::Breaks();
            const auto piece=[&](const auto& meshes){
                for(std::size_t i=0;i<meshes.size();++i){
                    if(meshes[i]==Invalid)continue;
                    WorldObject part{};
                    part.mesh=meshes[i];
                    part.material=materials[i];
                    part.current.p={profile.x+origin,ground,profile.z};
                    part.previous=part.current;
                    const auto bounds=scene.meshes.ranges[part.mesh].bounds;
                    part.boundRadius=std::hypot(bounds.x,bounds.z)+bounds.w+.25f;
                    part.tileLayer=TerrainTileLayer;
                    placements.push_back(part);
                }
            };
            const bool special=std::ranges::any_of(breaks,[&](float s){return s>start&&s<end;});
            if(special||regular[0]==Invalid){
                Meshes meshes;
                float previous=start;
                for(float split:breaks){
                    if(split<=start||split>=end)continue;
                    Deck(meshes,previous,split,origin,StreetProfile::Entry((previous+split)*.5f)>0.f);
                    previous=split;
                }
                Deck(meshes,previous,end,origin,StreetProfile::Entry((previous+end)*.5f)>0.f);
                std::array<uint32_t,SurfaceCount> ranges;
                Finish(scene,meshes,ranges,materials,true);
                if(!special)regular=ranges;
                piece(ranges);
                ++deckCount;
            }else piece(regular);
            Meshes details;
            Details(details,start,end,origin,tile);
            std::array<uint32_t,SurfaceCount> ranges;
            Finish(scene,details,ranges,materials,false);
            piece(ranges);
        }
        if(!scene.triangleSolids.empty())scene.triangleSolids.resize(scene.meshes.indices.size()/3u,Invalid);
        world.CreateBatch(placements);
        char line[180];
        std::snprintf(line,sizeof(line),"vehicle_street length_m=200 width_m=8 sections=%d shared_decks=%u routes=%zu\r\n",
                      StreetProfile::TileCount,deckCount,placements.size());
        DiagnosticLine(line);
    }
};

}
