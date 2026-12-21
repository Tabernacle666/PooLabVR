#pragma once
#include "Assets.h"
#include "Graphics.h"
#include "WorldRegistry.h"
#include "TerritorialCatalog.h"
#include "SoilSurface.h"
#include "../core/EarthRoadMask.h"
#include "VehicleBigRedSoil.h"
#include <cstdio>
#include <bit>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace OASIS {
void DiagnosticLine(const char*) noexcept;

// Local test site owned by PermanentTerrain. WorldRegistry remains the only
// route registry and Graphics owns all GPU mesh allocations. The published
// height snapshot changes with the route, not before its mesh is ready.
class NativeMudTerrain {
    using Key=Matter::SoilCellKey;
    static constexpr int Cells=20, ShortPages=5, LongPages=80, Halo=2;
    static constexpr double Cell=.1, PageM=Cells*Cell;
    static constexpr int Grid=Cells+1;
    static constexpr int FieldPages=500,BlockPages=10,FieldEnter=10,FieldExit=12;
    static constexpr double FieldDepthM=.01;
    static_assert(FieldPages*PageM==1000.&&FieldPages%BlockPages==0);
    static_assert((2*FieldExit+1)*(2*FieldExit+1)<(ShortPages+2*Halo)*(LongPages+2*Halo));
    // Illustrative wet organic soil; physical calibration remains open.
    static constexpr Matter::SoilMaterial Recipe=Matter::ReceptionMud;
    int xPages_,zPages_;
    bool longX_,reverse_,field_;
    Matter::SoilPatch patch_;
    Matter::SoilSurface surface_{patch_,Cells};
    Matter::SoilMobility mobility_{patch_,Recipe};
    float x_,z_,y_;
    VehicleLab::AtcSoilDrive drive_;
    // Four flat variants share the same topology and atlas as mutated pages.
    // Atlas order: exposed earth, rooted grass, rooted moss, firm surround.
    std::array<uint32_t,10> flatMeshes_{};
    std::array<uint32_t,4> extraClodMaterials_{Invalid,Invalid,Invalid,Invalid};
    uint32_t forgivingClodMaterial_{Invalid};
    uint32_t mudMaterial_{Invalid},stripMaterial_{Invalid},firmMaterial_{Invalid},clodMesh_{Invalid};
    std::vector<SoilSprayBlock> sprayBlocks_;
    struct MatterPulse {Pose aim;Matter::SoilHistory history;};
    std::optional<MatterPulse> matterPulse_;
    std::array<uint32_t,2> organicClodMaterials_{Invalid,Invalid};
    // Frame-local instance stream. A flying clod is not a territorial tile.
    std::vector<RenderObject> clodVisuals_;
    struct Page {
        uint64_t route{};
        WorldObject object{};
        std::vector<float> published;
        std::vector<uint8_t> cover;
        bool resolved{};
        uint64_t revision{};
    };
    struct Pending {
        Key key;
        uint32_t mesh;
        float radius;
        std::vector<float> heights;
        std::vector<uint8_t> cover;
        uint64_t revision{};
    };
    std::map<Key,Page> pages_;
    std::set<Key> dirty_;
    // Accumulate tiny changes against the last published geometry, not
    // against the previous physics step. Flush once exactly on settling.
    std::set<Key> deferred_;
    static constexpr float PublicationErrorM=.001f;
    std::set<uint32_t> initialMeshes_;
    std::vector<Pending> pending_;
    bool reportedPressure_{};
    std::map<Key,uint32_t> fieldBlockMeshes_;
    struct SeedPage {uint32_t mesh;std::vector<float> heights;std::vector<uint8_t> cover;};
    std::map<Key,SeedPage> fieldSeeds_;
    std::array<std::array<uint32_t,16>,10> fieldLeafMeshes_{};
    std::map<Key,uint64_t> fieldCoarse_;
    std::set<Key> fieldActive_;
    std::map<Key,std::set<Key>> fieldTouched_;
    // A stable block has a small number of ordinary static routes, not 100
    // live leaf routes. Store only the published snapshots that differ from
    // the original/seed geometry; SoilPatch remains the canonical physics.
    struct FrozenPage {std::vector<float> heights;std::vector<uint8_t> cover;};
    struct FrozenBlock {
        std::vector<uint64_t> routes;
        std::vector<uint32_t> meshes;
        std::map<Key,FrozenPage> detail;
        std::set<Key> stale;
    };
    struct BlockPayload {
        Key key;
        std::vector<Vertex> vertices;
        float radius{};
        uint32_t mesh{Invalid};
    };
    struct BlockJob {
        Key block;
        bool thaw{};
        std::vector<BlockPayload> payloads;
        std::map<Key,FrozenPage> detail;
        std::set<Key> stale;
        size_t submitted{};
    };
    std::map<Key,FrozenBlock> fieldFrozen_;
    std::map<Key,uint64_t> fieldLastChange_;
    std::set<Key> freezeBlocked_; // Retry failed optional admission only after new edits.
    std::optional<BlockJob> fieldJob_;
    uint64_t nextFreezeCheck_{},nextThawCheck_{},trimDue_{};
    static constexpr uint64_t SettleMs=750,TrimDelayMs=1200;
    // Existing runtime slots are 800 or 4096 triangles. Reuse the larger
    // slots without increasing the reserved geometry/BLAS budget.
    static constexpr size_t FrozenTriangles=4096;
    std::optional<Key> fieldView_;
    uint64_t lastFieldReport_{};
    size_t peakWork_{},peakSnowWork_{},peakSnowTransfers_{},peakSprayBlocks_{};
    uint64_t peakMobilityMs_{},peakPublicationMs_{},meshWaitFrames_{},submittedPages_{};

    // Shared solid clod mesh. Its nominal radius is one; each
    // instance scale follows the volume of the actual moving parcel.
    void InstallClods(SceneData& scene){
        auto& m=scene.meshes;MeshRange r{};
        r.firstVertex=uint32_t(m.vertices.size());r.firstIndex=uint32_t(m.indices.size());
        r.firstMeshlet=uint32_t(m.meshlets.size());
        const std::array<XMFLOAT3,6> points{{{1,0,0},{-1,0,0},{0,1,0},{0,-1,0},{0,0,1},{0,0,-1}}};
        const std::array<std::array<unsigned,3>,8> faces{{{2,4,0},{2,1,4},{2,5,1},{2,0,5},
            {3,0,4},{3,4,1},{3,1,5},{3,5,0}}};
        const auto unit=[](XMFLOAT3 p){return Unit(p);};
        const auto mid=[&](XMFLOAT3 a,XMFLOAT3 b){return unit(Add(a,b));};
        const auto emit=[&](XMFLOAT3 a,XMFLOAT3 b,XMFLOAT3 c){
            for(auto v:{a,b,c}){
                const uint32_t i=uint32_t(m.vertices.size());
                m.vertices.push_back(Vertex{v,unit(v),{v.x*.5f+.5f,v.z*.5f+.5f}});
                m.indices.push_back(i);
            }
        };
        for(const auto f:faces){
            const auto a=points[f[0]],b=points[f[1]],c=points[f[2]];
            const auto ab=mid(a,b),bc=mid(b,c),ca=mid(c,a);
            emit(a,ab,ca);emit(ab,b,bc);emit(ca,bc,c);emit(ab,bc,ca);
        }
        FinishRange(m,r);clodMesh_=uint32_t(m.ranges.size());m.ranges.push_back(r);
        m.deformations.emplace_back();m.motions.emplace_back();
        m.skin.resize(m.vertices.size());
        if(!scene.triangleSolids.empty())scene.triangleSolids.resize(m.indices.size()/3u,Invalid);
    }
    void PublishClods(Graphics& graphics){
        // Once the last packet has disappeared, leave the empty contribution
        // untouched rather than publishing an empty buffer every frame.
        if(mobility_.Parcels().empty()&&sprayBlocks_.empty()&&clodVisuals_.empty())return;
        sprayBlocks_.clear();
        clodVisuals_.clear();
        clodVisuals_.reserve(mobility_.Parcels().size());
        for(const auto& p:mobility_.Parcels()){
            const bool gravel=p.history.gravelFraction>=.5;
            if(!p.wheel&&!gravel){
                const uint32_t kind=p.history.sandFraction>=.5?1u:p.history.snowFraction>=.5?2u:p.history.dryEarthFraction>=.5?3u:0u;
                const float nominal=kind==1u?.0025f:kind==2u?.003f:kind==3u?.0035f:.004f;
                const double grainVolume=4.*std::numbers::pi*nominal*nominal*nominal/3.;
                // Wheel spray retains its original density by emitted volume;
                // a gravel stone is still one real object. Only the projector
                // uses aggregate visual samples that stand for many grains.
                // Actual volume is in SoilMobility/SoilPatch, not this count.
                // Four packets per pulse -> four bounded 64-sample blocks.
                const bool supplied=p.supplyFootprintM>0.;
                const double samples=supplied?64.:std::max(1.,std::ceil(p.volumeM3/grainVolume));
                if(samples>double(UINT32_MAX))Fail("Soil spray sample address space");
                const uint32_t total=uint32_t(samples);
                const float radius=float(p.Radius());
                const float grain=supplied?std::min(.022f,radius/std::cbrt(float(total))):radius/std::cbrt(float(total));
                const XMFLOAT3 tint=p.history.waterFraction>.5?XMFLOAT3{.33f,.69f,.93f}:
                    p.history.mossFraction>.5?XMFLOAT3{.12f,.46f,.04f}:kind==1u?XMFLOAT3{.55f,.40f,.23f}:kind==2u?XMFLOAT3{.87f,.91f,.94f}:
                    kind==3u?XMFLOAT3{.27f,.17f,.085f}:p.history.forgivingMudFraction>=.5?
                        XMFLOAT3{.205f,.137f,.078f}:XMFLOAT3{.145f,.085f,.045f};
                const float floor=float(y_+surface_.Height(p.p));
                uint32_t seed=uint32_t(p.id)^uint32_t(p.id>>32);
                for(uint32_t remaining=total;remaining;){
                    const uint32_t count=std::min(64u,remaining);
                    sprayBlocks_.push_back({
                        {float(x_+p.p.x),float(y_+p.height),float(z_+p.p.y),radius},
                        {float(p.velocity.x),float(p.vertical),float(p.velocity.y),float(p.flightAge)},
                        {tint.x,tint.y,tint.z,floor},
                        {seed,count,kind|(supplied?4u:0u),std::bit_cast<uint32_t>(grain)}});
                    seed+=0x9e3779b9u;remaining-=count;
                }
                continue;
            }
            RenderObject o{};o.mesh=clodMesh_;o.material=p.history.forgivingMudFraction>=.5?forgivingClodMaterial_:mudMaterial_;
            // The same mesh is instanced through the transient contribution
            // path, as are vehicle parts. Keep large cohesive clods ray-visible;
            // granular spray is raster geometry, not PTLAS topology.
            o.flags=DynamicObject|NoCollision;
            // No airborne packet owns a ray instance or casts a costly
            // individual ray-traced shadow. Ground matter keeps full shading.
            o.flags|=NoRayTracing;
            o.id=0x68000000u|uint32_t(p.id&0x07ffffffu);
            if(p.history.grassFraction+p.history.mossFraction>.5)
                o.material=organicClodMaterials_[p.history.mossFraction>p.history.grassFraction?1:0];
            if(p.history.sandFraction>.5)o.material=extraClodMaterials_[0];
            if(p.history.gravelFraction>.5)o.material=extraClodMaterials_[1];
            if(p.history.dryEarthFraction>.5)o.material=extraClodMaterials_[2];
            if(p.history.snowFraction>.5)o.material=extraClodMaterials_[3];
            o.current.p={float(x_+p.p.x),float(y_+p.height),float(z_+p.p.y)};
            // The visual radius follows the parcel volume.
            const float radius=float(p.Radius());
            o.scale={radius,radius,radius};o.previous=o.current;
            clodVisuals_.push_back(o);
        }
        graphics.SetSoilSpray(sprayBlocks_);
    }

    // Static native geometry: readable in the headset, no live text draw pass.
    static std::array<unsigned,7> SignGlyph(char c){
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
    void InstallSigns(SceneData& scene,WorldRegistry& world){
        auto material=[&](XMFLOAT4 color,const char* name){
            AssetMaterial m{};m.colorRoughness=color;
            const auto id=uint32_t(scene.materials.size());
            scene.materials.push_back(m);scene.materialNames.emplace_back(name);return id;
        };
        const auto board=material({.105f,.135f,.12f,.9f},"CAPACITES sign matte board");
        const auto ink=material({.83f,.84f,.73f,.9f},"CAPACITES sign lettering");
        auto& m=scene.meshes;
        auto begin=[&](){MeshRange r{};r.firstVertex=uint32_t(m.vertices.size());
            r.firstIndex=uint32_t(m.indices.size());r.firstMeshlet=uint32_t(m.meshlets.size());return r;};
        auto quad=[&](float x0,float y0,float x1,float y1,float z){
            const auto i=uint32_t(m.vertices.size());
            m.vertices.insert(m.vertices.end(),{Vertex{{x0,y0,z},{0,0,-1},{0,0}},
                Vertex{{x0,y1,z},{0,0,-1},{0,1}},Vertex{{x1,y1,z},{0,0,-1},{1,1}},
                Vertex{{x1,y0,z},{0,0,-1},{1,0}}});
            m.indices.insert(m.indices.end(),{i,i+1,i+2,i,i+2,i+3});
        };
        auto finish=[&](MeshRange r){FinishRange(m,r);const auto id=uint32_t(m.ranges.size());
            m.ranges.push_back(r);m.deformations.emplace_back();m.motions.emplace_back();return id;};
        auto backing=begin();quad(-1.48f,.72f,1.48f,2.36f,0.f);
        quad(-1.15f,0.f,-1.03f,.72f,0.f);quad(1.03f,0.f,1.15f,.72f,0.f);
        const auto boardMesh=finish(backing);
        std::vector<WorldObject> objects;
        for(unsigned band=0;band<Matter::ExpandedReception.size();++band){
            const auto& section=Matter::ExpandedReception[band];
            auto letters=begin();
            auto line=[&](std::string_view str,float y,float maxCell){
                const float cell=std::min(maxCell,2.68f/(6.f*float(str.size())-1.f));
                const float left=-.5f*(6.f*float(str.size())-1.f)*cell;
                for(size_t i=0;i<str.size();++i){
                    const auto rows=SignGlyph(str[i]);
                    for(unsigned row=0;row<7;++row)for(unsigned col=0;col<5;){
                        if(!(rows[row]&(16u>>col))){++col;continue;}
                        const auto start=col++;
                        while(col<5&&(rows[row]&(16u>>col)))++col;
                        quad(left+(float(i)*6.f+float(start))*cell,y-float(row+1)*cell,
                             left+(float(i)*6.f+float(col))*cell,y-float(row)*cell,-.012f);
                    }
                }
            };
            line(section.name,2.22f,.047f);
            line(section.detail,1.76f,.030f);
            line(section.depth,1.23f,.029f);
            const auto lettersMesh=finish(letters);
            const auto p=TrackPoint(float(band)*10.f-.75f,6.6f);
            for(auto [mesh,mat]:{std::pair{boardMesh,board},std::pair{lettersMesh,ink}}){
                WorldObject o{};o.mesh=mesh;o.material=mat;
                o.current=o.previous=FromMatrix(XMMatrixRotationY(ParkingYaw())*XMMatrixTranslation(p.x,p.y,p.z));
                o.boundRadius=3.f;objects.push_back(o);
            }
        }
        m.skin.resize(m.vertices.size());
        if(!scene.triangleSolids.empty())scene.triangleSolids.resize(m.indices.size()/3u,Invalid);
        world.CreateBatch(objects);
    }

    bool IsFlat(uint32_t mesh)const{
        return (field_&&initialMeshes_.contains(mesh))||std::find(flatMeshes_.begin(),flatMeshes_.end(),mesh)!=flatMeshes_.end();
    }
    unsigned SurfaceKind(Key key)const{return patch_.SurfaceKind(key);}
    static XMFLOAT2 AtlasUv(unsigned kind,float x,float z){
        // Keep a gutter between swatches at all normal viewing distances.
        return {float(kind%4)*.25f+.03125f+.1875f*x,
                float(kind/4)*.25f+.03125f+.1875f*z};
    }
    void InstallSurfaceMaterial(SceneData& scene,uint32_t firm){
        firmMaterial_=firm;
        // Small test atlas, no new polygons: per-cell UVs expose earth when
        // the same physical root mat is severed or covered by loose soil.
        // This is a functional material discriminator, not final vegetation art.
        constexpr unsigned tile=64,side=4*tile;
        const std::array<XMFLOAT3,10> colours{{{.145f,.085f,.045f},{.085f,.19f,.045f},
            {.15f,.24f,.065f},{scene.materials[firm].colorRoughness.x,scene.materials[firm].colorRoughness.y,
                               scene.materials[firm].colorRoughness.z},{.205f,.137f,.078f},
            {.55f,.40f,.23f},{.31f,.30f,.28f},{.27f,.17f,.085f},{.87f,.91f,.94f},{.075f,.076f,.078f}}};
        TextureData texture{};texture.width=texture.height=side;texture.format=DXGI_FORMAT_R8G8B8A8_UNORM;
        std::vector<std::array<uint8_t,4>> pixels(side*side);
        for(unsigned y=0;y<side;++y)for(unsigned x=0;x<side;++x){
            const unsigned kind=std::min(9u,x/tile+4*(y/tile));
            const unsigned lx=x%tile,ly=y%tile;
            uint32_t h=lx*0x9e3779b9u+ly*0x85ebca6bu+kind*0xc2b2ae35u;
            h^=h>>16;h*=0x7feb352du;h^=h>>15;h*=0x846ca68bu;h^=h>>16;
            const float noise=float(h&255u)/255.f;
            const float broad=.88f+.20f*std::sin(float(lx)*.31f+float(ly)*.23f);
            const float variation=broad*(.85f+.30f*noise);
            const auto color=colours[kind];
            const auto channel=[&](float v){return uint8_t(std::lround(255.f*std::clamp(v*variation,0.f,1.f)));};
            pixels[y*side+x]={channel(color.x),channel(color.y),channel(color.z),255};
        }
        // Mips stop at one texel per material, preserving the test palette.
        for(unsigned dim=side;dim>=4;dim/=2){
            texture.offsets.push_back(texture.bytes.size());++texture.mips;
            for(const auto px:pixels)for(auto ch:px)texture.bytes.push_back(std::byte(ch));
            if(dim==4)break;
            std::vector<std::array<uint8_t,4>> next((dim/2)*(dim/2));
            for(unsigned y=0;y<dim/2;++y)for(unsigned x=0;x<dim/2;++x)for(unsigned k=0;k<4;++k){
                const unsigned i=(2*y)*dim+2*x;
                next[y*(dim/2)+x][k]=uint8_t((unsigned(pixels[i][k])+pixels[i+1][k]+pixels[i+dim][k]+pixels[i+dim+1][k]+2)/4);
            }
            pixels=std::move(next);
        }
        AssetMaterial material{};material.colorRoughness={1.f,1.f,1.f,.74f};
        material.albedo=uint32_t(scene.textures.size());scene.textures.push_back(std::move(texture));
        material.samplers[0]=uint32_t(scene.samplers.size());scene.samplers.push_back({9987,9729,33071,33071});
        stripMaterial_=uint32_t(scene.materials.size());scene.materials.push_back(material);
        scene.materialNames.emplace_back("CAPACITES layered surface test atlas");
        for(unsigned i=0;i<2;++i){
            AssetMaterial clod{};const auto col=colours[i+1];clod.colorRoughness={col.x*.65f,col.y*.65f,col.z*.65f,.82f};
            organicClodMaterials_[i]=uint32_t(scene.materials.size());scene.materials.push_back(clod);
            scene.materialNames.emplace_back(i==0?"CAPACITES detached grass mat":"CAPACITES detached moss mat");
        }
        for(unsigned i=0;i<4;++i){
            AssetMaterial clod{};const auto col=colours[5+i];
            clod.colorRoughness={col.x,col.y,col.z,.85f};
            extraClodMaterials_[i]=uint32_t(scene.materials.size());scene.materials.push_back(clod);
            scene.materialNames.emplace_back("CAPACITES transported dry material");
        }
    }
    bool Core(Key k)const{return k.x>=0&&k.y>=0&&k.x<xPages_&&k.y<zPages_;}
    static size_t Index(int x,int z){return size_t(z)*Grid+size_t(x);}
    static size_t HeightIndex(int x,int z){return size_t(z+1)*(Grid+2)+size_t(x+1);}
    Key PageAt(double x,double z)const{
        return {int64_t(std::floor((x-x_)/PageM)),int64_t(std::floor((z-z_)/PageM))};
    }
    static Key FieldBlock(Key k){return {k.x/BlockPages,k.y/BlockPages};}
    static bool FieldNear(Key k,Key v,int reach){
        return std::abs(k.x-v.x)<=reach&&std::abs(k.y-v.y)<=reach;
    }
    static bool BlockNear(Key b,Key v,int reach){
        const auto x=std::clamp(v.x,b.x*BlockPages,b.x*BlockPages+BlockPages-1);
        const auto z=std::clamp(v.y,b.y*BlockPages,b.y*BlockPages+BlockPages-1);
        return FieldNear({x,z},v,reach);
    }
    WorldObject FieldObject(Key page,bool block=false)const{
        WorldObject o{};o.mesh=block?fieldBlockMeshes_.at(FieldBlock(page)):
            fieldLeafMeshes_[Matter::FieldKind(patch_.FieldTile(page.x,page.y))][patch_.FieldMask(page.x,page.y)];o.material=stripMaterial_;
        if(!block)if(auto seed=fieldSeeds_.find(page);seed!=fieldSeeds_.end())o.mesh=seed->second.mesh;
        o.current.p={x_+float(page.x*PageM),y_,z_+float(page.y*PageM)};o.previous=o.current;
        o.boundRadius=float(PageM*(block?BlockPages:1)*std::sqrt(2.)+(!block&&fieldSeeds_.contains(page)?1.2:0.));o.tileLayer=TerrainTileLayer;
        return o;
    }
    void InstallField(SceneData& scene,WorldRegistry& world){
        auto& m=scene.meshes;
        const auto begin=[&](){MeshRange range{};range.firstVertex=uint32_t(m.vertices.size());
            range.firstIndex=uint32_t(m.indices.size());range.firstMeshlet=uint32_t(m.meshlets.size());return range;};
        const auto finish=[&](MeshRange range){FinishRange(m,range);const auto mesh=uint32_t(m.ranges.size());
            m.ranges.push_back(range);m.deformations.emplace_back();m.motions.emplace_back();return mesh;};
        const auto quad=[&](int x,int z,unsigned kind,unsigned mask,bool water){
            const float a=float(x*PageM),b=float(z*PageM),d=float(PageM);
            const auto h=[&](unsigned bit){return water?.002f:((mask&bit)?-.18f:0.f);};
            const auto uv=[&](float u,float v){return water?XMFLOAT2{u,v}:AtlasUv(kind,u,v);};
            const auto i=uint32_t(m.vertices.size());
            m.vertices.insert(m.vertices.end(),{Vertex{{a,h(1),b},{0,1,0},uv(0,0)},
                Vertex{{a,h(2),b+d},{0,1,0},uv(0,1)},Vertex{{a+d,h(4),b+d},{0,1,0},uv(1,1)},
                Vertex{{a+d,h(8),b},{0,1,0},uv(1,0)}});
            m.indices.insert(m.indices.end(),{i,i+1,i+2,i,i+2,i+3});
        };
        for(unsigned kind=0;kind<10;++kind)for(unsigned mask=0;mask<16;++mask){
            auto range=begin();quad(0,0,kind,mask,false);const auto mesh=finish(range);
            fieldLeafMeshes_[kind][mask]=mesh;initialMeshes_.insert(mesh);
        }
        // Seeded relief is visible (and collidable) from the first frame,
        // including before a block is split into its editable pages.
        const auto emitSeed=[&](Key k,const SeedPage& seed,float ox,float oz){
            float radius{};auto vertices=Geometry(k,seed.heights,seed.cover,radius);
            for(auto v:vertices){v.position.x+=ox;v.position.z+=oz;m.indices.push_back(uint32_t(m.vertices.size()));m.vertices.push_back(v);}
        };
        for(auto k:surface_.AffectedPages(patch_.TakeSurfaceChanges(),2)){
            if(!Core(k))continue;
            SeedPage seed{0,Snapshot(k),CoverSnapshot(k)};
            auto range=begin();emitSeed(k,seed,0.f,0.f);seed.mesh=finish(range);
            initialMeshes_.insert(seed.mesh);fieldSeeds_.emplace(k,std::move(seed));
        }
        AssetMaterial water{};water.colorRoughness={.045f,.13f,.17f,.085f};
        water.alphaMode=2;water.alpha=.52f;water.doubleSided=1;
        water.opticalPolicy={1.f,.02037f,.04f,1.f};water.opticalTransmission={1.333f,.8f};
        const auto waterMat=uint32_t(scene.materials.size());scene.materials.push_back(water);
        scene.materialNames.emplace_back("CAPACITES mosaic water");
        std::map<std::string,uint32_t> groundCache,waterCache;
        std::vector<WorldObject> objects,waters;std::vector<Key> blocks;
        std::array<unsigned,13> counts{};
        for(int z=0;z<FieldPages/BlockPages;++z)for(int x=0;x<FieldPages/BlockPages;++x){
            const Key b{x,z};std::string pattern,wet;bool seeded=false;
            for(int j=0;j<BlockPages;++j)for(int i=0;i<BlockPages;++i){
                const int px=x*BlockPages+i,pz=z*BlockPages+j;
                seeded|=fieldSeeds_.contains({px,pz});
                const auto recipe=patch_.FieldTile(px,pz);
                const auto kind=Matter::FieldKind(recipe),mask=patch_.FieldMask(px,pz);
                ++counts[unsigned(recipe)];pattern.push_back(char(kind*16+mask));
                wet.push_back(char(Matter::FieldWet(recipe)&&mask!=0));
            }
            if(seeded){
                // The seed meshes are unique to this block; do not alias
                // them with another block having the same flat recipe.
                auto range=begin();
                for(int j=0;j<BlockPages;++j)for(int i=0;i<BlockPages;++i){
                    const Key k{x*BlockPages+i,z*BlockPages+j};
                    const auto seed=fieldSeeds_.find(k);
                    if(seed!=fieldSeeds_.end())emitSeed(k,seed->second,float(i*PageM),float(j*PageM));
                    else {const unsigned code=static_cast<unsigned char>(pattern[size_t(j*BlockPages+i)]);quad(i,j,code/16,code%16,false);}
                }
                fieldBlockMeshes_.emplace(b,finish(range));
            }else{
            auto g=groundCache.find(pattern);
            if(g==groundCache.end()){
                auto range=begin();
                for(int j=0;j<BlockPages;++j)for(int i=0;i<BlockPages;++i){
                    const unsigned code=static_cast<unsigned char>(pattern[size_t(j*BlockPages+i)]);
                    quad(i,j,code/16,code%16,false);
                }
                g=groundCache.emplace(pattern,finish(range)).first;
            }
            fieldBlockMeshes_.emplace(b,g->second);
            }
            blocks.push_back(b);objects.push_back(FieldObject({x*BlockPages,z*BlockPages},true));
            if(std::find(wet.begin(),wet.end(),char(1))!=wet.end()){
                auto w=waterCache.find(wet);
                if(w==waterCache.end()){
                    auto range=begin();
                    for(int j=0;j<BlockPages;++j)for(int i=0;i<BlockPages;++i)
                        if(wet[size_t(j*BlockPages+i)])quad(i,j,0,0,true);
                    w=waterCache.emplace(wet,finish(range)).first;
                }
                auto o=objects.back();o.mesh=w->second;o.material=waterMat;o.flags=NoCollision;waters.push_back(o);
            }
        }
        m.skin.resize(m.vertices.size());
        if(!scene.triangleSolids.empty())scene.triangleSolids.resize(m.indices.size()/3u,Invalid);
        InstallClods(scene);
        const auto ids=world.CreateBatch(objects);
        for(size_t i=0;i<ids.size();++i)fieldCoarse_.emplace(blocks[i],ids[i]);
        if(!waters.empty())world.CreateBatch(waters);
        char line[384];std::snprintf(line,sizeof(line),"capacites_mosaic tiles_2m grass=%u snow=%u mud=%u asphalt=%u sand=%u gravel=%u dry=%u marsh=%u water=%u moss=%u coarse_meshes=%zu water_meshes=%zu initial_columns=%zu\r\n",
            counts[0]+counts[10]+counts[11]+counts[12],counts[1],counts[2],counts[3],counts[4],counts[5],counts[6],counts[7],counts[8],counts[9],groundCache.size(),waterCache.size(),patch_.Edits().size());DiagnosticLine(line);
    }
    void EnsureFieldBlock(WorldRegistry& world,Key b){
        if(fieldActive_.contains(b))return;
        const std::array<uint64_t,1> removed{fieldCoarse_.at(b)};
        std::vector<WorldObject> objects;std::vector<Key> keys;
        for(int z=0;z<BlockPages;++z)for(int x=0;x<BlockPages;++x){
            const Key k{b.x*BlockPages+x,b.y*BlockPages+z};
            keys.push_back(k);objects.push_back(FieldObject(k));
        }
        const auto ids=world.ApplyBatch({},removed,objects,{},{},true);
        for(size_t i=0;i<ids.size();++i){
            Page page{ids[i],objects[i],{},{},false};
            if(auto seed=fieldSeeds_.find(keys[i]);seed!=fieldSeeds_.end()){
                page.published=seed->second.heights;page.cover=seed->second.cover;
            }
            pages_.emplace(keys[i],std::move(page));
        }
        fieldCoarse_.erase(b);fieldActive_.insert(b);
        fieldLastChange_[b]=GetTickCount64();
    }
    // Same triangles, atlas and orientation as the authored leaf. Only
    // deformed/seeded pages need the full 10 cm mesh.
    std::vector<Vertex> BasePageGeometry(Key k)const{
        if(auto seed=fieldSeeds_.find(k);seed!=fieldSeeds_.end()){
            float radius{};return Geometry(k,seed->second.heights,seed->second.cover,radius);
        }
        const auto kind=Matter::FieldKind(patch_.FieldTile(k.x,k.y));
        const auto mask=patch_.FieldMask(k.x,k.y);
        const auto h=[&](unsigned bit){return (mask&bit)?-.18f:0.f;};
        const float d=float(PageM);
        const Vertex a{{0,h(1),0},{0,1,0},AtlasUv(kind,0,0)};
        const Vertex c{{0,h(2),d},{0,1,0},AtlasUv(kind,0,1)};
        const Vertex e{{d,h(4),d},{0,1,0},AtlasUv(kind,1,1)};
        const Vertex f{{d,h(8),0},{0,1,0},AtlasUv(kind,1,0)};
        return {a,c,e,a,e,f};
    }
    void StartFreeze(Key b){
        BlockJob job{};job.block=b;
        const Key origin{b.x*BlockPages,b.y*BlockPages};
        // Use exactly the geometry that is currently published, not a newer
        // physical state that has not yet passed its producer fence.
        bool hasDetail=false;
        for(int z=0;z<BlockPages;++z)for(int x=0;x<BlockPages;++x){
            const Key k{origin.x+x,origin.y+z};const auto& p=pages_.at(k);
            if(!IsFlat(p.object.mesh)){
                job.detail.emplace(k,FrozenPage{p.published,p.cover});hasDetail=true;
            }
        }
        if(auto touched=fieldTouched_.find(b);touched!=fieldTouched_.end())
            for(auto k:touched->second)if(!pages_.at(k).resolved)job.stale.insert(k);
        if(hasDetail){
            for(int z=0;z<BlockPages;++z)for(int x=0;x<BlockPages;++x){
                const Key k{origin.x+x,origin.y+z};
                float radius{};auto detail=job.detail.find(k);
                auto v=detail==job.detail.end()?BasePageGeometry(k):
                    Geometry(k,detail->second.heights,detail->second.cover,radius);
                if(job.payloads.empty()||
                   (job.payloads.back().vertices.size()+v.size())/3u>FrozenTriangles)
                    job.payloads.push_back(BlockPayload{origin});
                auto& chunk=job.payloads.back();
                for(auto vertex:v){
                    vertex.position.x+=float(x*PageM);vertex.position.z+=float(z*PageM);
                    const auto p=vertex.position;
                    chunk.radius=std::max(chunk.radius,std::sqrt(p.x*p.x+p.y*p.y+p.z*p.z));
                    chunk.vertices.push_back(vertex);
                }
            }
        }
        // No detail: original coarse mesh is already the exact geometry.
        fieldJob_=std::move(job);
    }
    void StartThaw(Key b){
        BlockJob job{};job.block=b;job.thaw=true;
        const auto& frozen=fieldFrozen_.at(b);
        for(const auto& [k,p]:frozen.detail){
            float radius{};auto v=Geometry(k,p.heights,p.cover,radius);
            job.payloads.push_back({k,std::move(v),radius,Invalid});
        }
        fieldJob_=std::move(job);
    }
    void CancelBlockJob(Graphics& graphics,uint64_t now){
        for(const auto& p:fieldJob_->payloads)if(p.mesh!=Invalid)graphics.ReleaseRuntimeMesh(p.mesh);
        if(fieldJob_->thaw)nextThawCheck_=now+SettleMs;
        fieldJob_.reset();nextFreezeCheck_=now+SettleMs;trimDue_=now+TrimDelayMs;
    }
    // Keep every old route until every replacement is ready. On renewed
    // contact, cancel a stale freeze, or thaw its exact published leaf
    // snapshots first, including material and border normals.
    bool AdvanceBlockJob(Graphics& graphics,WorldRegistry& world,Key viewer,
                         const std::set<Key>& changed,uint64_t now){
        if(!fieldJob_)return false;
        auto& job=*fieldJob_;const Key b=job.block,origin{b.x*BlockPages,b.y*BlockPages};
        if(!BlockNear(b,viewer,FieldExit)||
           (!job.thaw&&std::any_of(changed.begin(),changed.end(),[&](Key k){return FieldBlock(k)==b;}))){
            CancelBlockJob(graphics,now);return false;
        }
        for(size_t i=0;i<job.submitted;++i)
            if(!graphics.RuntimeMeshReady(job.payloads[i].mesh))return true;
        if(job.submitted<job.payloads.size()){
            graphics.BeginRuntimeMeshBatch();
            bool admitted=true;
            for(unsigned budget=0;budget<4&&job.submitted<job.payloads.size();++budget){
                auto& p=job.payloads[job.submitted];
                const auto mesh=graphics.CreateRuntimeMesh(p.vertices);
                if(!mesh){admitted=false;break;}
                p.mesh=*mesh;++job.submitted;
                // CPU build payload no longer needed after recording.
                std::vector<Vertex>().swap(p.vertices);
            }
            graphics.EndRuntimeMeshBatch();
            // Freeze is optional; never block ordinary terrain admission
            // behind a large slot request. A thaw retry keeps the old block.
            if(!admitted){
                if(!job.thaw)freezeBlocked_.insert(b);
                CancelBlockJob(graphics,now);return true;
            }
            return true;
        }
        if(job.thaw){
            auto& frozen=fieldFrozen_.at(b);
            std::vector<WorldObject> added;std::vector<Key> keys;
            std::map<Key,const BlockPayload*> replacement;
            for(const auto& p:job.payloads)replacement.emplace(p.key,&p);
            for(int z=0;z<BlockPages;++z)for(int x=0;x<BlockPages;++x){
                const Key k{origin.x+x,origin.y+z};auto o=FieldObject(k);
                if(auto it=replacement.find(k);it!=replacement.end()){
                    o.mesh=it->second->mesh;o.boundRadius=it->second->radius;
                }
                keys.push_back(k);added.push_back(o);
            }
            const auto ids=world.ApplyBatch({},frozen.routes,added,{},{},true);
            for(size_t i=0;i<keys.size();++i){
                const auto k=keys[i];Page page{ids[i],added[i],{},{},!frozen.stale.contains(k)};
                if(auto it=frozen.detail.find(k);it!=frozen.detail.end()){
                    page.published=std::move(it->second.heights);page.cover=std::move(it->second.cover);
                }else if(auto seed=fieldSeeds_.find(k);seed!=fieldSeeds_.end()){
                    page.published=seed->second.heights;page.cover=seed->second.cover;
                }
                if(!page.resolved&&FieldNear(k,viewer,FieldEnter))dirty_.insert(k);
                pages_.emplace(k,std::move(page));
            }
            for(auto mesh:frozen.meshes)graphics.ReleaseRuntimeMesh(mesh);
            fieldFrozen_.erase(b);fieldActive_.insert(b);fieldLastChange_[b]=now;
            DiagnosticLine("capacites_block_thaw\r\n");
        }else{
            std::vector<uint64_t> removed;std::vector<uint32_t> retired;
            for(int z=0;z<BlockPages;++z)for(int x=0;x<BlockPages;++x){
                const Key k{origin.x+x,origin.y+z};const auto& p=pages_.at(k);
                removed.push_back(p.route);if(!IsFlat(p.object.mesh))retired.push_back(p.object.mesh);
            }
            std::vector<WorldObject> added;FrozenBlock frozen;
            if(job.payloads.empty())added.push_back(FieldObject(origin,true));
            for(const auto& p:job.payloads){
                auto o=FieldObject(origin,true);o.mesh=p.mesh;o.boundRadius=p.radius;
                added.push_back(o);frozen.meshes.push_back(p.mesh);
            }
            frozen.routes=world.ApplyBatch({},removed,added,{},{},true);
            frozen.detail=std::move(job.detail);frozen.stale=std::move(job.stale);
            for(auto mesh:retired)graphics.ReleaseRuntimeMesh(mesh);
            for(int z=0;z<BlockPages;++z)for(int x=0;x<BlockPages;++x){
                const Key k{origin.x+x,origin.y+z};
                pages_.erase(k);dirty_.erase(k);deferred_.erase(k);
            }
            fieldActive_.erase(b);fieldLastChange_.erase(b);freezeBlocked_.erase(b);
            fieldFrozen_.emplace(b,std::move(frozen));
            char line[128];std::snprintf(line,sizeof(line),
                "capacites_block_frozen old_routes=%zu new_routes=%zu retired_meshes=%zu\r\n",
                removed.size(),added.size(),retired.size());DiagnosticLine(line);
        }
        fieldJob_.reset();trimDue_=now+TrimDelayMs;
        return true;
    }
    void FieldResidency(Graphics& graphics,WorldRegistry& world,Key viewer){
        if(fieldView_&&*fieldView_==viewer)return;
        fieldView_=viewer;
        // Only after pending publication; no live upload may be retired.
        // The canonical edits and spatial history survive eviction.
        std::vector<WorldRegistry::Change> reset;std::vector<uint32_t> retired;
        for(auto it=fieldFrozen_.begin();it!=fieldFrozen_.end();){
            const Key b=it->first;
            if(BlockNear(b,viewer,FieldExit)){++it;continue;}
            const std::array<WorldObject,1> added{FieldObject({b.x*BlockPages,b.y*BlockPages},true)};
            const auto ids=world.ApplyBatch({},it->second.routes,added,{},{},true);
            for(auto mesh:it->second.meshes)graphics.ReleaseRuntimeMesh(mesh);
            fieldCoarse_.emplace(b,ids.front());it=fieldFrozen_.erase(it);
            trimDue_=GetTickCount64()+TrimDelayMs;
        }
        for(auto it=fieldActive_.begin();it!=fieldActive_.end();){
            const auto b=*it;
            if(!BlockNear(b,viewer,FieldExit)){
                std::vector<uint64_t> removed;std::vector<uint32_t> meshes;
                for(int z=0;z<BlockPages;++z)for(int x=0;x<BlockPages;++x){
                    const Key k{b.x*BlockPages+x,b.y*BlockPages+z};
                    const auto& p=pages_.at(k);removed.push_back(p.route);
                    if(!IsFlat(p.object.mesh))meshes.push_back(p.object.mesh);
                }
                const std::array<WorldObject,1> added{FieldObject({b.x*BlockPages,b.y*BlockPages},true)};
                const auto ids=world.ApplyBatch({},removed,added,{},{},true);
                for(auto mesh:meshes)graphics.ReleaseRuntimeMesh(mesh);
                for(int z=0;z<BlockPages;++z)for(int x=0;x<BlockPages;++x){
                    const Key k{b.x*BlockPages+x,b.y*BlockPages+z};
                    pages_.erase(k);dirty_.erase(k);deferred_.erase(k);
                }
                fieldCoarse_.emplace(b,ids.front());fieldLastChange_.erase(b);freezeBlocked_.erase(b);
                it=fieldActive_.erase(it);trimDue_=GetTickCount64()+TrimDelayMs;continue;
            }
            for(int z=0;z<BlockPages;++z)for(int x=0;x<BlockPages;++x){
                const Key k{b.x*BlockPages+x,b.y*BlockPages+z};
                if(FieldNear(k,viewer,FieldExit))continue;
                auto& p=pages_.at(k);
                if(!IsFlat(p.object.mesh)){
                    retired.push_back(p.object.mesh);p.object=FieldObject(k);reset.push_back({p.route,p.object});
                }
                p.published.clear();p.cover.clear();p.resolved=false;
                if(auto seed=fieldSeeds_.find(k);seed!=fieldSeeds_.end()){
                    p.published=seed->second.heights;p.cover=seed->second.cover;
                }
                dirty_.erase(k);deferred_.erase(k);
            }
            ++it;
        }
        if(!reset.empty())world.ApplyBatch(reset,{},{});
        for(auto mesh:retired)graphics.ReleaseRuntimeMesh(mesh);
        if(!retired.empty())trimDue_=GetTickCount64()+TrimDelayMs;
        // No scan of the route already travelled: only nearby history buckets.
        const auto low=FieldBlock({std::clamp(viewer.x-FieldEnter,int64_t(0),int64_t(FieldPages-1)),
                                   std::clamp(viewer.y-FieldEnter,int64_t(0),int64_t(FieldPages-1))});
        const auto high=FieldBlock({std::clamp(viewer.x+FieldEnter,int64_t(0),int64_t(FieldPages-1)),
                                    std::clamp(viewer.y+FieldEnter,int64_t(0),int64_t(FieldPages-1))});
        for(auto z=low.y;z<=high.y;++z)for(auto x=low.x;x<=high.x;++x){
            const auto found=fieldTouched_.find({x,z});if(found==fieldTouched_.end())continue;
            for(const auto k:found->second){
                if(!FieldNear(k,viewer,FieldEnter))continue;
                if(auto f=fieldFrozen_.find(FieldBlock(k));f!=fieldFrozen_.end()){
                    if(f->second.stale.contains(k))dirty_.insert(k);
                    continue;
                }
                const auto p=pages_.find(k);
                if((p==pages_.end()||!p->second.resolved)&&!deferred_.contains(k))dirty_.insert(k);
            }
        }
    }
    std::vector<float> Snapshot(Key k)const{
        // Include the one-vertex normal halo, so the comparison describes
        // the entire rendered payload including normals at page seams.
        std::vector<float> h((Grid+2)*(Grid+2));
        if(field_){for(int z=-1;z<=Grid;++z)for(int x=-1;x<=Grid;++x)
            h[HeightIndex(x,z)]=float(surface_.GridHeight({k.x*Cells+x,k.y*Cells+z}));return h;}
        // Each lattice vertex averages four columns. Gather the complete
        // halo once, rather than doing four sparse-map lookups per vertex.
        // Keep the same double addition order as SoilSurface::VertexHeight.
        constexpr int Side=Grid+3;
        std::array<double,Side*Side> delta{};
        const auto at=[](int x,int z){return size_t(z+2)*Side+size_t(x+2);};
        for(int z=-2;z<=Grid;++z)for(int x=-2;x<=Grid;++x)
            delta[at(x,z)]=patch_.SurfaceDelta({k.x*Cells+x,k.y*Cells+z});
        for(int z=-1;z<=Grid;++z)for(int x=-1;x<=Grid;++x)
            h[HeightIndex(x,z)]=float(.25*(delta[at(x,z)]+delta[at(x-1,z)]
                +delta[at(x,z-1)]+delta[at(x-1,z-1)]));
        return h;
    }
    std::vector<uint8_t> CoverSnapshot(Key k)const{
        std::vector<uint8_t> cover;cover.reserve(Cells*Cells);
        for(int z=0;z<Cells;++z)for(int x=0;x<Cells;++x)
            cover.push_back(uint8_t(SurfaceKind({k.x*Cells+x,k.y*Cells+z})));
        return cover;
    }
    static float Sample(const std::vector<float>& h,double x,double z){
        if(h.empty())return 0.f;
        x=std::clamp(x/Cell,0.,double(Cells));
        z=std::clamp(z/Cell,0.,double(Cells));
        const int ix=std::min(Cells-1,int(x)),iz=std::min(Cells-1,int(z));
        const double u=x-ix,v=z-iz;
        const double a=h[HeightIndex(ix,iz)],d=h[HeightIndex(ix+1,iz+1)];
        if(u<=v)return float((1.-v)*a+(v-u)*h[HeightIndex(ix,iz+1)]+u*d);
        return float((1.-u)*a+(u-v)*h[HeightIndex(ix+1,iz)]+v*d);
    }
    std::vector<Vertex> Geometry(Key k,const std::vector<float>& h,const std::vector<uint8_t>& cover,float& radius)const{
        std::vector<Vertex> vertices;vertices.reserve(24u*Cells*Cells);
        radius=0.f;
        std::vector<Vertex> grid;grid.reserve(Grid*Grid);
        const auto vertex=[&](int x,int z){
            const Key v{k.x*Cells+x,k.y*Cells+z};
            const float height=h[HeightIndex(x,z)];
            // Centred differences use the same neighbouring soil lattice,
            // including across the page border.
            const float dx=float((h[HeightIndex(x+1,z)]-h[HeightIndex(x-1,z)])/(2.*Cell));
            const float dz=float((h[HeightIndex(x,z+1)]-h[HeightIndex(x,z-1)])/(2.*Cell));
            const float inv=1.f/std::sqrt(1.f+dx*dx+dz*dz);
            const float px=float(x*Cell),pz=float(z*Cell);
            radius=std::max(radius,std::sqrt(px*px+pz*pz+height*height));
            return Vertex{{px,height,pz},{-dx*inv,inv,-dz*inv},
                          {float((v.x*Cell+x_)/2.1),float((v.y*Cell+z_)/2.1)}};
        };
        for(int z=0;z<Grid;++z)for(int x=0;x<Grid;++x)grid.push_back(vertex(x,z));
        for(int z=0;z<Cells;++z)for(int x=0;x<Cells;++x){
            auto a=grid[Index(x,z)],b=grid[Index(x+1,z)];
            auto c=grid[Index(x,z+1)],d=grid[Index(x+1,z+1)];
            const unsigned kind=cover[size_t(z)*Cells+x];
            const auto uv=[&](int i,int j){return AtlasUv(kind,float(i)/Cells,float(j)/Cells);};
            a.uv=uv(x,z);b.uv=uv(x+1,z);c.uv=uv(x,z+1);d.uv=uv(x+1,z+1);
            // Experimental render-only subdivision: preserve the original planar triangles.
            const auto midpoint=[](const Vertex& p,const Vertex& q){
                Vertex m=p;
                m.position={(p.position.x+q.position.x)*.5f,(p.position.y+q.position.y)*.5f,(p.position.z+q.position.z)*.5f};
                m.normal={(p.normal.x+q.normal.x)*.5f,(p.normal.y+q.normal.y)*.5f,(p.normal.z+q.normal.z)*.5f};
                m.uv={(p.uv.x+q.uv.x)*.5f,(p.uv.y+q.uv.y)*.5f};
                return m;
            };
            const auto emit=[&](const Vertex& p,const Vertex& q,const Vertex& r){
                const auto pq=midpoint(p,q),qr=midpoint(q,r),rp=midpoint(r,p);
                vertices.insert(vertices.end(),{p,pq,rp,pq,q,qr,rp,qr,r,pq,qr,rp});
            };
            emit(a,c,d);emit(a,d,b);
        }
        return vertices;
    }
public:
    // Explicit test coverage plus one ordinary-ground page around its edges.
    // During this reception, the outer edge is also the absorbing matter boundary.
    static constexpr uint32_t GeometryPages=(ShortPages+2*Halo)*(LongPages+2*Halo);
    NativeMudTerrain(float centerX,float centerZ,float datum,bool longX,bool reverse=false,bool field=true,int earthSite=-1,double earthOriginX=0.,double earthOriginZ=0.)
        :xPages_(field?FieldPages:(longX?LongPages:ShortPages)),zPages_(field?FieldPages:(longX?ShortPages:LongPages)),
         longX_(longX),reverse_(reverse),field_(field),
         patch_(Cell,xPages_*Cells,field?FieldDepthM:Matter::ReceptionDepthM,zPages_*Cells),
         x_(centerX-float(xPages_*PageM*.5)),z_(centerZ-float(zPages_*PageM*.5)),y_(datum),
         drive_(patch_,Recipe,x_,z_,y_){
            if(field_&&earthSite>=0){
                const double ox=x_-earthOriginX,oz=z_-earthOriginZ;
                patch_.ConfigureProceduralField([ox,oz,earthSite](int64_t x,int64_t z)noexcept{
                    using F=Matter::FieldMaterial;
                    const auto wx=ox+(x+.5)*PageM,wz=oz+(z+.5)*PageM;
                    const auto n=Matter::FieldNoise(wx,wz,65.,666u);
                    if(ActiveEarthRoadMask&&ActiveEarthRoadMask->At(wx,wz))
                        return n<.35?F::Sand:n<.6?F::Mud:F::Asphalt;
                    if(n>.78)return F::Sand;
                    if(n<.31)return F::Mud;
                    if(earthSite==0)return F::GrassMud;
                    return F::Grass;
                });
            }else if(field_)patch_.ConfigureMosaicField(true,longX,reverse);
            else patch_.ConfigureExpandedReception(longX,reverse);
            patch_.LimitTransportToHalo(0);
            drive_.BindMobility(mobility_);
         }
    NativeMudTerrain(const NativeMudTerrain&)=delete;
    NativeMudTerrain& operator=(const NativeMudTerrain&)=delete;
    BuildingFootprint Bounds()const{
        const int halo=field_?0:Halo;
        return {{x_-float(halo*PageM),y_,z_-float(halo*PageM)},
                float((xPages_+2*halo)*PageM),float((zPages_+2*halo)*PageM),0.f};
    }
    bool Intersects(XMFLOAT3 p,float radius)const noexcept{
        const auto b=Bounds();
        const float x=std::clamp(p.x,b.origin.x,b.origin.x+b.width);
        const float z=std::clamp(p.z,b.origin.z,b.origin.z+b.depth);
        return std::hypot(p.x-x,p.z-z)<=radius;
    }
    float Height(XMFLOAT3 p)const noexcept{
        const auto key=PageAt(p.x,p.z);
        const auto it=pages_.find(key);
        if(it==pages_.end()||it->second.published.empty()){
            if(field_)if(auto frozen=fieldFrozen_.find(FieldBlock(key));frozen!=fieldFrozen_.end()){
                if(auto detail=frozen->second.detail.find(key);detail!=frozen->second.detail.end())
                    return y_+Sample(detail->second.heights,double(p.x)-x_-key.x*PageM,double(p.z)-z_-key.y*PageM);
            }
            if(auto seed=fieldSeeds_.find(key);seed!=fieldSeeds_.end())
                return y_+Sample(seed->second.heights,double(p.x)-x_-key.x*PageM,double(p.z)-z_-key.y*PageM);
            return y_+float(field_?patch_.FieldHeight(double(p.x)-x_,double(p.z)-z_):0.);
        }
        return y_+Sample(it->second.published,double(p.x)-x_-key.x*PageM,double(p.z)-z_-key.y*PageM);
    }
    Matter::FieldMaterial FieldAt(double x,double z)const noexcept{
        return patch_.FieldTile(int64_t(std::floor((x-x_)/PageM)),int64_t(std::floor((z-z_)/PageM)));
    }
    bool FieldGrassStand(double x,double z,double radius)const noexcept{
        if(!field_)return false;
        const auto kind=FieldAt(x,z);if(!Matter::FieldGrass(kind))return false;
        const auto a=PageAt(x-radius,z-radius),b=PageAt(x+radius,z+radius);
        for(auto j=a.y;j<=b.y;++j)for(auto i=a.x;i<=b.x;++i)
            if(!Core({i,j})||patch_.FieldTile(i,j)!=kind)return false;
        return true;
    }
    double FieldRootHeight(double x,double z)const noexcept{
        return y_+patch_.FieldHeight(x-x_,z-z_)-(FieldAt(x,z)==Matter::FieldMaterial::SnowGrass?.25:0.);
    }
    XMFLOAT3 TrackForward()const noexcept{
        const float d=reverse_?-1.f:1.f;
        return longX_?XMFLOAT3{d,0,0}:XMFLOAT3{0,0,d};
    }
    float ParkingYaw()const noexcept{const auto f=TrackForward();return std::atan2(f.x,f.z);}
    XMFLOAT3 TrackPoint(float distance,float lateral)const noexcept{
        const auto f=TrackForward();
        const XMFLOAT3 center{x_+float(xPages_*PageM*.5),y_,z_+float(zPages_*PageM*.5)};
        return {center.x+f.x*(distance-80.f)+f.z*lateral,y_,
                center.z+f.z*(distance-80.f)-f.x*lateral};
    }
    XMFLOAT3 ParkingSite(bool bike)const noexcept{return TrackPoint(-2.2f,bike?2.2f:-2.2f);}
    static constexpr float ReceptionRadiusM=500.f;
    bool InReceptionRadius(XMFLOAT3 p)const noexcept{
        if(field_)return Intersects(p,0.f);
        const auto center=TrackPoint(80.f,0.f);
        const double dx=double(p.x)-center.x,dz=double(p.z)-center.z;
        return dx*dx+dz*dz<=double(ReceptionRadiusM)*ReceptionRadiusM;
    }
    // Aim is already in the permanent metric world frame of the campus.
    // The single pulse is consumed after integrating the preceding interval:
    // a newly launched packet must not age by time before its creation.
    bool ProjectMatter(Pose aim,Matter::SoilHistory history){
        if(matterPulse_||!std::isfinite(aim.p.x)||!std::isfinite(aim.p.y)||!std::isfinite(aim.p.z)||
           !Intersects(aim.p,0.f)||!patch_.InMatterDomain(patch_.Key({double(aim.p.x)-x_,double(aim.p.z)-z_})))return false;
        matterPulse_=MatterPulse{aim,history};return true;
    }
private:
    // Four compact bulk packets form one 32-litre pulse. Their real volume
    // reaches the same columns queried by the FourTrax wheels and blade.
    void EmitMatter(Pose aim,Matter::SoilHistory history){
        const auto position=aim.p;
        const auto model=Matrix(aim);
        constexpr float speed=10.f;
        constexpr double packetVolume=.008,footprint=.25;
        for(unsigned i=0;i<4;++i){
            const float sx=(i&1u)? .085f:-.085f,sy=(i&2u)? .055f:-.055f;
            const auto direction=Unit(TransformDirection({sx,sy,1.f},model));
            mobility_.Supply({double(position.x)-x_,double(position.z)-z_},double(position.y)-y_,
                {speed*direction.x,speed*direction.z},speed*direction.y,packetVolume,history,footprint);
        }
    }
public:
    void SetCohesionScale(double scale){mobility_.SetCohesionScale(scale);}
    VehicleLab::AtcSoilDrive& Drive(){return drive_;}
    void AppendClods(RenderScene& render)const{
        render.objects.insert(render.objects.end(),clodVisuals_.begin(),clodVisuals_.end());
        render.count=uint32_t(render.objects.size());
    }

    void Install(SceneData& scene,WorldRegistry& world,uint32_t firmMaterial){
        if(!pages_.empty()||!fieldCoarse_.empty())Fail("CAPACITES mud installed twice");
        // Flat pages share one native quad, without an underlying duplicate.
        AssetMaterial mud{};
        mud.colorRoughness={.145f,.085f,.045f,.48f};
        mudMaterial_=uint32_t(scene.materials.size());
        scene.materials.push_back(mud);scene.materialNames.emplace_back("CAPACITES wet earth");
        AssetMaterial fun=mud;fun.colorRoughness={.205f,.137f,.078f,.62f};
        forgivingClodMaterial_=uint32_t(scene.materials.size());
        scene.materials.push_back(fun);scene.materialNames.emplace_back("CAPACITES forgiving earth clods");
        InstallSurfaceMaterial(scene,firmMaterial);
        auto& m=scene.meshes;
        const float side=float(PageM);
        for(unsigned kind=0;kind<flatMeshes_.size();++kind){
            MeshRange range{};range.firstVertex=uint32_t(m.vertices.size());range.firstIndex=uint32_t(m.indices.size());
            range.firstMeshlet=uint32_t(m.meshlets.size());
            const auto i=range.firstVertex;
            const auto uv=[&](float x,float z){return kind==3?XMFLOAT2{x*side/2.1f,z*side/2.1f}:AtlasUv(kind,x,z);};
            m.vertices.insert(m.vertices.end(),{Vertex{{0,0,0},{0,1,0},uv(0,0)},
                Vertex{{0,0,side},{0,1,0},uv(0,1)},Vertex{{side,0,side},{0,1,0},uv(1,1)},
                Vertex{{side,0,0},{0,1,0},uv(1,0)}});
            m.indices.insert(m.indices.end(),{i,i+1,i+2,i,i+2,i+3});
            FinishRange(m,range);flatMeshes_[kind]=uint32_t(m.ranges.size());m.ranges.push_back(range);
            m.deformations.emplace_back();m.motions.emplace_back();
        }
        m.skin.resize(m.vertices.size());
        if(!scene.triangleSolids.empty())scene.triangleSolids.resize(m.indices.size()/3u,Invalid);
        if(field_){InstallField(scene,world);return;}
        std::vector<WorldObject> objects;objects.reserve(GeometryPages);
        std::vector<Key> keys;keys.reserve(GeometryPages);
        for(int z=-Halo;z<zPages_+Halo;++z)for(int x=-Halo;x<xPages_+Halo;++x){
            const Key key{x,z};
            const unsigned kind=SurfaceKind({key.x*Cells+Cells/2,key.y*Cells+Cells/2});
            const auto heights=Snapshot(key);const auto covers=CoverSnapshot(key);
            const bool flat=std::all_of(heights.begin(),heights.end(),[&](float h){return h==heights.front();})&&
                std::all_of(covers.begin(),covers.end(),[&](uint8_t c){return c==kind;});
            WorldObject o{};o.mesh=flatMeshes_[kind];o.material=Core(key)?stripMaterial_:firmMaterial_;
            float radius=float(PageM*std::sqrt(2.));
            if(!flat){
                auto vertices=Geometry(key,heights,covers,radius);
                MeshRange range{};range.firstVertex=uint32_t(m.vertices.size());range.firstIndex=uint32_t(m.indices.size());
                range.firstMeshlet=uint32_t(m.meshlets.size());
                m.vertices.insert(m.vertices.end(),vertices.begin(),vertices.end());
                for(uint32_t j=0;j<uint32_t(vertices.size());++j)m.indices.push_back(range.firstVertex+j);
                FinishRange(m,range);o.mesh=uint32_t(m.ranges.size());m.ranges.push_back(range);
                m.deformations.emplace_back();m.motions.emplace_back();initialMeshes_.insert(o.mesh);
                o.material=stripMaterial_;
            }
            o.current.p={x_+float(x*PageM),y_+(flat?heights.front():0.f),z_+float(z*PageM)};o.previous=o.current;
            o.boundRadius=radius;o.tileLayer=TerrainTileLayer;
            objects.push_back(o);keys.push_back(key);
        }
        // The transparent free surface is not the collision floor.
        AssetMaterial water{};water.colorRoughness={.045f,.13f,.17f,.085f};
        water.alphaMode=2;water.alpha=.52f;water.doubleSided=1;
        water.opticalPolicy={1.f,.02037f,.04f,1.f};water.opticalTransmission={1.333f,.8f};
        const auto waterMat=uint32_t(scene.materials.size());scene.materials.push_back(water);
        scene.materialNames.emplace_back("CAPACITES shallow water");
        MeshRange wr{};wr.firstVertex=uint32_t(m.vertices.size());wr.firstIndex=uint32_t(m.indices.size());
        wr.firstMeshlet=uint32_t(m.meshlets.size());const auto wi=wr.firstVertex;
        m.vertices.insert(m.vertices.end(),{Vertex{{-5,0,-5},{0,1,0},{0,0}},Vertex{{-5,0,5},{0,1,0},{0,1}},
            Vertex{{5,0,5},{0,1,0},{1,1}},Vertex{{5,0,-5},{0,1,0},{1,0}}});
        m.indices.insert(m.indices.end(),{wi,wi+1,wi+2,wi,wi+2,wi+3});FinishRange(m,wr);
        WorldObject wo{};wo.mesh=uint32_t(m.ranges.size());wo.material=waterMat;wo.flags=NoCollision;
        m.ranges.push_back(wr);m.deformations.emplace_back();m.motions.emplace_back();
        wo.current.p=TrackPoint(95.f,0.f);wo.current.p.y+=.001f;wo.previous=wo.current;wo.boundRadius=7.1f;
        m.skin.resize(m.vertices.size());
        if(!scene.triangleSolids.empty())scene.triangleSolids.resize(m.indices.size()/3u,Invalid);
        InstallClods(scene);
        const auto ids=world.CreateBatch(objects);
        world.CreateBatch(std::vector<WorldObject>{wo});
        for(size_t i=0;i<ids.size();++i)pages_.emplace(keys[i],Page{ids[i],objects[i],Snapshot(keys[i]),CoverSnapshot(keys[i])});
        InstallSigns(scene,world);
        char line[220];std::snprintf(line,sizeof(line),
            "capacites_mud size_m=10x160 sections=16 origin=%.3f,%.3f,%.3f pages=%u matter_columns=%zu\r\n",
            x_,y_,z_,GeometryPages,patch_.Edits().size());DiagnosticLine(line);
    }

    void Tick(Graphics& graphics,WorldRegistry& world,double dt,XMFLOAT3 viewer){
        if(!field_&&pages_.empty())return;
        const auto viewerPage=PageAt(viewer.x,viewer.z);
        const auto t0=GetTickCount64();
        mobility_.Step(dt);
        if(matterPulse_){const auto pulse=*matterPulse_;matterPulse_.reset();EmitMatter(pulse.aim,pulse.history);}
        const auto t1=GetTickCount64();
        PublishClods(graphics);
        const auto t2=GetTickCount64();
        if(field_){
            peakWork_=std::max(peakWork_,mobility_.LastWork());
            peakSnowWork_=std::max(peakSnowWork_,mobility_.LastSnowWork());
            peakSnowTransfers_=std::max(peakSnowTransfers_,mobility_.LastSnowTransfers());
            peakSprayBlocks_=std::max(peakSprayBlocks_,sprayBlocks_.size());
            peakMobilityMs_=std::max(peakMobilityMs_,uint64_t(t1-t0));
        }
        const auto reportSlow=[&]{
            const auto t3=GetTickCount64();
            if(field_)peakPublicationMs_=std::max(peakPublicationMs_,uint64_t(t3-t2));
            if(t3-t0>=20){char line[224];std::snprintf(line,sizeof(line),
                "capacites_mud_slow mobility_ms=%llu clods_ms=%llu publish_ms=%llu parcels=%zu pending=%zu dirty=%zu active=%zu\r\n",
                static_cast<unsigned long long>(t1-t0),static_cast<unsigned long long>(t2-t1),
                static_cast<unsigned long long>(t3-t2),mobility_.Parcels().size(),pending_.size(),dirty_.size(),mobility_.ActiveCells());DiagnosticLine(line);}
        };
        const auto changed=surface_.AffectedPages(patch_.TakeSurfaceChanges(),2);
        // The idle path owns no GPU upload, registry patch or BLAS work.
        // The previous published routes are already ordinary static objects.
        if(field_&&t0-lastFieldReport_>=5000){
            lastFieldReport_=t0;size_t detail=0;
            for(const auto& [k,p]:pages_)if(!IsFlat(p.object.mesh))++detail;
            char line[240];std::snprintf(line,sizeof(line),"capacites_field edited_columns=%zu history_blocks=%zu coarse=%zu split=%zu frozen=%zu detail=%zu active=%zu pending=%zu dirty=%zu\r\n",
                patch_.Edits().size(),fieldTouched_.size(),fieldCoarse_.size(),fieldActive_.size(),fieldFrozen_.size(),detail,mobility_.ActiveCells(),pending_.size(),dirty_.size());DiagnosticLine(line);
            char work[384];std::snprintf(work,sizeof(work),"capacites_field_work peak_cells=%zu peak_snow_cells=%zu peak_snow_edges=%zu peak_spray_blocks=%zu peak_mobility_ms=%llu peak_publish_ms=%llu mesh_wait_frames=%llu submitted_pages=%llu\r\n",
                peakWork_,peakSnowWork_,peakSnowTransfers_,peakSprayBlocks_,static_cast<unsigned long long>(peakMobilityMs_),static_cast<unsigned long long>(peakPublicationMs_),static_cast<unsigned long long>(meshWaitFrames_),static_cast<unsigned long long>(submittedPages_));DiagnosticLine(work);
            peakWork_=peakSnowWork_=peakSnowTransfers_=peakSprayBlocks_=0;
            peakMobilityMs_=peakPublicationMs_=meshWaitFrames_=submittedPages_=0;
        }
        const bool lifecycle=field_&&(fieldJob_||(fieldActive_.size()>freezeBlocked_.size()&&t0>=nextFreezeCheck_)||(trimDue_&&t0>=trimDue_));
        if(!lifecycle&&changed.empty()&&pending_.empty()&&dirty_.empty()&&deferred_.empty()&&(!field_||(fieldView_&&*fieldView_==viewerPage))){
            reportSlow();return;
        }
        for(const auto k:changed){
            if(!Core(k))continue;
            if(field_){
                const auto b=FieldBlock(k);
                fieldTouched_[b].insert(k);
                if(fieldActive_.contains(b)){fieldLastChange_[b]=t0;freezeBlocked_.erase(b);}
                if(auto f=fieldFrozen_.find(b);f!=fieldFrozen_.end())f->second.stale.insert(k);
                if(auto p=pages_.find(k);p!=pages_.end()){
                    p->second.resolved=false;++p->second.revision;
                }
                if(FieldNear(k,viewerPage,FieldEnter))dirty_.insert(k);
            }else if(pages_.contains(k))dirty_.insert(k);
        }
        // A change from a loaded root mat may have no mobility frontier.
        // Treat that frame as active too. At rest only the exact last
        // snapshot is published, independently of other working pages.
        std::set<Key> activePages;
        if(!deferred_.empty()||!dirty_.empty()){
            activePages=surface_.AffectedPages(mobility_.ActiveKeys(),2);
            activePages.insert(changed.begin(),changed.end());
            for(const auto k:deferred_)if(!activePages.contains(k))dirty_.insert(k);
        }
        // Publish a ready group atomically; old routes remain valid until then.
        if(!pending_.empty()){
            bool ready=true;
            for(const auto& p:pending_)if(!graphics.RuntimeMeshReady(p.mesh))ready=false;
            if(!ready){if(field_)++meshWaitFrames_;reportSlow();return;}
            std::vector<WorldRegistry::Change> changes;changes.reserve(pending_.size());
            std::vector<uint32_t> retired;
            for(const auto& p:pending_){
                const auto& page=pages_.at(p.key);
                auto o=page.object;
                if(!IsFlat(o.mesh)&&!initialMeshes_.contains(o.mesh))retired.push_back(o.mesh);
                o.current.p.y=o.previous.p.y=y_;
                o.mesh=p.mesh;o.boundRadius=p.radius;o.material=stripMaterial_;
                changes.push_back({page.route,o});
            }
            world.ApplyBatch(changes,{},{});
            for(size_t i=0;i<pending_.size();++i){
                auto& p=pending_[i];auto& page=pages_.at(p.key);
                page.object=changes[i].object;page.published=std::move(p.heights);page.cover=std::move(p.cover);page.resolved=page.revision==p.revision&&!dirty_.contains(p.key);
            }
            for(auto mesh:retired)graphics.ReleaseRuntimeMesh(mesh);
            pending_.clear();if(field_)trimDue_=t0+TrimDelayMs;
        }
        if(field_){
            if(AdvanceBlockJob(graphics,world,viewerPage,changed,t0)){reportSlow();return;}
            FieldResidency(graphics,world,viewerPage);
            for(auto it=deferred_.begin();it!=deferred_.end();){
                if(!FieldNear(*it,viewerPage,FieldEnter)){
                    if(auto p=pages_.find(*it);p!=pages_.end())p->second.resolved=false;
                    it=deferred_.erase(it);
                }else ++it;
            }
            for(auto it=dirty_.begin();it!=dirty_.end();){
                if(!FieldNear(*it,viewerPage,FieldEnter))it=dirty_.erase(it);else ++it;
            }
        }
        if(field_){
            // New contact reopens only its affected consolidated block.
            // No re-split merely because the viewer crossed a page boundary.
            for(auto k:dirty_)if(t0>=nextThawCheck_&&fieldFrozen_.contains(FieldBlock(k))){
                StartThaw(FieldBlock(k));AdvanceBlockJob(graphics,world,viewerPage,changed,t0);
                reportSlow();return;
            }
            if(dirty_.empty()&&t0>=nextFreezeCheck_&&fieldActive_.size()>freezeBlocked_.size()){
                nextFreezeCheck_=t0+SettleMs;
                std::set<Key> busy;
                for(auto k:surface_.AffectedPages(mobility_.ActiveKeys(),2))busy.insert(FieldBlock(k));
                for(auto k:deferred_)busy.insert(FieldBlock(k));
                for(auto k:changed)busy.insert(FieldBlock(k));
                for(auto b:fieldActive_){
                    if(freezeBlocked_.contains(b)||busy.contains(b)||t0-fieldLastChange_.at(b)<SettleMs)continue;
                    StartFreeze(b);AdvanceBlockJob(graphics,world,viewerPage,changed,t0);
                    reportSlow();return;
                }
            }
            if(dirty_.empty()&&deferred_.empty()&&trimDue_&&t0>=trimDue_){
                trimDue_=graphics.TrimRuntimeMeshWork()?0:t0+TrimDelayMs;
            }
        }
        // Nearest work first, bounded submission; the physical state is not capped.
        if(dirty_.empty()){reportSlow();return;}
        std::vector<Key> order(dirty_.begin(),dirty_.end());
        if(field_)std::sort(order.begin(),order.end(),[&](Key a,Key b){
            const auto d=[&](Key k){return std::max(std::abs(k.x-viewerPage.x),std::abs(k.y-viewerPage.y));};
            return d(a)<d(b);
        });
        if(field_&&std::all_of(order.begin(),order.end(),[&](Key k){return fieldFrozen_.contains(FieldBlock(k));})){
            reportSlow();return;
        }
        graphics.BeginRuntimeMeshBatch();
        for(const auto k:order){
            if(field_&&pending_.size()>=4u)break;
            if(field_&&fieldFrozen_.contains(FieldBlock(k)))continue;
            if(field_)EnsureFieldBlock(world,FieldBlock(k));
            auto h=Snapshot(k);auto cover=CoverSnapshot(k);
            auto& page=pages_.at(k);
            if(field_&&IsFlat(page.object.mesh)&&!fieldSeeds_.contains(k)){
                const auto kind=Matter::FieldKind(patch_.FieldTile(k.x,k.y));
                bool intact=std::all_of(cover.begin(),cover.end(),[&](uint8_t v){return v==kind;});
                for(int z=-1;intact&&z<=Grid;++z)for(int x=-1;intact&&x<=Grid;++x)
                    intact=std::abs(h[HeightIndex(x,z)]-patch_.BaseVertexHeight({k.x*Cells+x,k.y*Cells+z}))<1.e-7;
                if(intact){page.resolved=true;deferred_.erase(k);dirty_.erase(k);continue;}
            }
            // The physical solver keeps every edit in double precision.
            // Do not allocate a new BLAS for an identical native payload.
            if(h==page.published&&cover==page.cover){
                page.resolved=true;deferred_.erase(k);dirty_.erase(k);continue;
            }
            if(activePages.contains(k)&&cover==page.cover&&h.size()==page.published.size()){
                float error=0.f;
                for(size_t i=0;i<h.size();++i)error=std::max(error,std::abs(h[i]-page.published[i]));
                if(error<PublicationErrorM){
                    deferred_.insert(k);dirty_.erase(k);continue;
                }
            }
            float radius=0.f;auto vertices=Geometry(k,h,cover,radius);
            const auto mesh=graphics.CreateRuntimeMesh(vertices);
            if(!mesh){
                if(!reportedPressure_){DiagnosticLine("capacites_mud runtime mesh admission pending\r\n");reportedPressure_=true;}
                break;
            }
            reportedPressure_=false;
            pending_.push_back({k,*mesh,radius,std::move(h),std::move(cover),page.revision});
            if(field_)++submittedPages_;
            deferred_.erase(k);dirty_.erase(k);
        }
        graphics.EndRuntimeMeshBatch();
        reportSlow();
    }
};

} // namespace OASIS
