#include "BuildingSession.h"
#include "OasisMetric.h"
#include "building/SectorBake.h"
#include "AppSession.h"
#include "Mg2Catalog.h"
#include "building/BuildingMaterials.h"
#include "PhysicalMaterials.h"
#include "SphereGeometry.h"
#include "SolarSystem.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <limits>
#include <map>
#include <unordered_set>
#include <utility>

namespace OASIS {
namespace {
using namespace Buildings;
// Nominal collision-body reference above the feet; not a tracked eye constraint.
constexpr float EyeHeight=PedestrianEyeHeight,Radius=.25f;
constexpr float Pi=3.14159265358979323846f;
uint64_t HallDecorKey(uint64_t definitionId,int level){
    return 0x8000000000000000ull|
        ((definitionId&0x7fffffffull)<<32)|
        (uint64_t(level+2)<<16)|0xf1u;
}
float ResolveHeroFacingYaw(const Mg2Worktop::HeroVisual& hero,float desiredX,float desiredZ){
    // The recipe uses original glTF axes; Mg2Catalog converts the front
    // vector once to engine coordinates, including the importer Z inversion.
    const float length=std::hypot(desiredX,desiredZ);
    if(!(length>1.e-5f))return 0.f;
    const float requested=std::atan2(desiredX/length,desiredZ/length);
    const float authored=std::atan2(hero.engineFront.x,hero.engineFront.y);
    return std::remainder(requested-authored,2.f*Pi);
}
uint64_t RoomDecorHash(const Definition& definition,const Room& room){
    uint64_t hash=room.id^(uint64_t(room.variant)<<32)^definition.seed;
    hash^=hash>>30;hash*=0xbf58476d1ce4e5b9ull;
    hash^=hash>>27;hash*=0x94d049bb133111ebull;hash^=hash>>31;
    return hash;
}
Mg2Worktop::Layout FitWorktop(const Mg2Worktop& worktop,const Mount& mount,float xScale){
    const auto& bounds=mount.support;
    const uint64_t stableHost=mount.host^(mount.room<<1u);
    return worktop.Fit(mount.surface,(bounds.right-bounds.left)*xScale,
                       bounds.back-bounds.front,stableHost);
}
bool In(float x,float z,Rect r){return x>=r.left&&x<r.right&&z>=r.front&&z<r.back;}
bool LiftLanding(const Definition& definition,unsigned bank,int level){
    if((definition.urban&&level<0)||!Serves(bank,level,definition.floors))return false;
    const auto r=Shafts[bank];
    const auto bands=GlyphBands(definition,level);
    return std::any_of(bands.begin(),bands.end(),[&](Rect band){
        return r.left>=band.left&&r.right<=band.right;
    });
}
bool HorizontalOverlap(Point p,const Box& b,float xScale){
    const auto x=p.x-std::clamp(p.x,b.lo.x,b.hi.x);
    const auto z=p.z-std::clamp(p.z,b.lo.z,b.hi.z);
    return (x*xScale)*(x*xScale)+z*z<Radius*Radius;
}
std::vector<Damage> DamageOn(const Plan& plan,int level){
    std::vector<Damage> damage;
    for(const auto& record:plan.damage)
        if(DamageLevel(record)==level)damage.push_back(record);
    return damage;
}
void BuildLevels(const Definition& definition,const Plan& plan,int first,int end,
                 std::vector<Sector>& sectors,std::vector<std::shared_ptr<const Sector>>& sources){
    for(int level=first;level<end;++level){
        auto source=std::make_shared<Sector>(BuildSector(definition,plan,level));
        auto sector=*source;
        ApplyDamage(definition,sector,DamageOn(plan,level));
        BuildContactIndex(sector);
        sectors.push_back(std::move(sector));
        sources.push_back(std::move(source));
    }
}
template<typename BoundsTest,typename PartTest>
bool VisitParts(const Sector& sector,BoundsTest&& testBounds,PartTest&& testPart){
    if(sector.contactNodes.empty())return false;
    const auto visit=[&](auto&& self,uint32_t index)->bool{
        const auto& node=sector.contactNodes[index];
        if(!testBounds(node.bounds))return false;
        if(!node.count)return self(self,index+1)||self(self,node.right);
        for(uint32_t i=0;i<node.count;++i)
            if(testPart(sector.parts[sector.contactParts[node.first+i]]))return true;
        return false;
    };
    return visit(visit,0);
}

bool Overlaps(const Box& a,const Box& b){
    return a.lo.x<=b.hi.x&&a.hi.x>=b.lo.x&&a.lo.y<=b.hi.y&&a.hi.y>=b.lo.y&&
        a.lo.z<=b.hi.z&&a.hi.z>=b.lo.z;
}
bool Blocks(Point feet,float height,const Part& part,float xScale){
    return part.solid&&feet.y+.003f<part.bounds.hi.y&&feet.y+height>part.bounds.lo.y+.002f&&
        HorizontalOverlap(feet,part.bounds,xScale);
}
}
namespace {
constexpr float GroundTileWidth=3.64077669f;
int GroundCell(float coordinate){return int(std::floor(coordinate/GroundTileWidth));}
uint64_t GroundKey(int x,int z){return (uint64_t(uint32_t(x))<<32u)|uint32_t(z);}
}

void BuildingGround::Set(std::span<const TerrainTriangle> triangles){
    tiles_.clear();
    craters_=0;
    for(const auto& tri:triangles){
        const auto& [a,b,c]=tri;
        const int left=GroundCell(std::min({a.x,b.x,c.x})),right=GroundCell(std::max({a.x,b.x,c.x}));
        const int front=GroundCell(std::min({a.z,b.z,c.z})),back=GroundCell(std::max({a.z,b.z,c.z}));
        for(int z=front;z<=back;++z)for(int x=left;x<=right;++x)
            tiles_[GroundKey(x,z)].triangles.push_back(tri);
    }
}

void BuildingGround::ResetCraters(){
    if(!craters_)return;
    for(auto it=tiles_.begin();it!=tiles_.end();){
        if(it->second.triangles.empty())it=tiles_.erase(it);
        else {it->second.craters.clear();++it;}
    }
    craters_=0;
}

void BuildingGround::AddCrater(XMFLOAT3 center,float radius){
    if(!std::isfinite(center.x)||!std::isfinite(center.y)||!std::isfinite(center.z)||
       !std::isfinite(radius)||radius<=0.f)return;
    const int left=GroundCell(center.x-radius),right=GroundCell(center.x+radius);
    const int front=GroundCell(center.z-radius),back=GroundCell(center.z+radius);
    for(int z=front;z<=back;++z)for(int x=left;x<=right;++x)
        tiles_[GroundKey(x,z)].craters.push_back({center,radius});
    ++craters_;
}

std::optional<float> BuildingGround::Height(XMFLOAT3 position)const{
    const auto tile=tiles_.find(GroundKey(GroundCell(position.x),GroundCell(position.z)));
    if(tile==tiles_.end())return extensionHeight_?extensionHeight_(extensionContext_,position):std::optional<float>{};
    const auto excavated=[&](float y){
        // Same axial, diagonal and corner clip planes as Cut.LocalBlocks.
        for(const auto& crater:tile->second.craters){
            const auto d=Sub({position.x,y,position.z},crater.center);
            const float x=std::abs(d.x),h=std::abs(d.y),z=std::abs(d.z);
            const float r=crater.radius;
            if(h>r)continue;
            const float diagonal=r*1.41421356f,corner=r*1.73205081f;
            const float edge=std::max({x/r,z/r,(x+z)/diagonal,
                x/(diagonal-h),z/(diagonal-h),(x+z)/(corner-h)});
            // CraterBottom shrinks the flat floor to 60% of its aperture.
            y-=r*.75f*std::clamp((1.f-edge)/.40f,0.f,1.f);
        }
        return y;
    };
    std::optional<float> highest;
    for(const auto& [a,b,c]:tile->second.triangles){
        const auto ab=Sub(b,a),ac=Sub(c,a),ap=Sub(position,a);
        const float area=ab.x*ac.z-ab.z*ac.x;
        if(std::abs(area)<8.48336316e-8f)continue;
        const float u=(ap.x*ac.z-ap.z*ac.x)/area,v=(ab.x*ap.z-ab.z*ap.x)/area;
        if(u<-1.e-5f||v<-1.e-5f||u+v>1.00001f)continue;
        const float y=excavated(a.y+u*ab.y+v*ac.y);
        if(!highest||y>*highest)highest=y;
    }
    if(!highest&&extensionHeight_){
        if(auto y=extensionHeight_(extensionContext_,position))return excavated(*y);
    }
    return highest;
}

BuildingSession::BuildingSession(const std::filesystem::path& profile,std::filesystem::path save)
    :definition_(ReadDefinition(profile)),savePath_(std::move(save)),
     plan_(Load(savePath_,definition_)){
    std::vector<Sector> initial;
    std::filesystem::path baked;
    bool restored=false;
    try{
        baked=DiskBake::Key(L"building",OASIS_SECTOR_BAKE_KEY,{profile,savePath_,Buildings::CurrentSave(savePath_)});
        if(!baked.empty()){
            restored=SectorBake::Read(baked,initial,sources_,definition_.floors);
            if(restored)++DiskBake::building.hits;else ++DiskBake::building.misses;
        }
    }catch(const std::exception&){initial.clear();sources_.clear();}
    if(!restored){
        BuildLevels(definition_,plan_,-1,definition_.floors,initial,sources_);
        if(!baked.empty())try{if(SectorBake::Write(baked,initial,sources_))++DiskBake::building.writes;}catch(const std::exception&){}
    }
    for(auto& sector:initial)sectors_.push_back(std::make_shared<Sector>(std::move(sector)));
}
BuildingSession::BuildingSession(Buildings::Definition definition,std::filesystem::path save)
    :definition_(definition),savePath_(std::move(save)),plan_(Load(savePath_,definition_)){
    std::vector<Sector> initial;
    BuildLevels(definition_,plan_,-1,definition_.floors,initial,sources_);
    for(auto& sector:initial)sectors_.push_back(std::make_shared<Sector>(std::move(sector)));
}
void BuildingSession::InstallUrbanRecipe(WorldRegistry& world,const BuildingSession& source){
    // A recipe is published with the exact same geometry and materials as the
    // existing native architectural producer. No runtime mesh upload.
    mesh_=source.mesh_;paneMesh_=source.paneMesh_;materials_=source.materials_;
    paneMaterials_=source.paneMaterials_;fixtureMaterials_=source.fixtureMaterials_;
    interiorCeramicFloorMaterial_=source.interiorCeramicFloorMaterial_;
    std::vector<const Sector*> initial;
    for(const auto& sector:sectors_)initial.push_back(sector.get());
    Publish(world,initial);
}
XMFLOAT3 BuildingSession::CanonicalScene(Point p)const{
    const auto o=definition_.origin;
    return Add({o.x,o.y,o.z},Scale({p.x*definition_.xScale,p.y,p.z},OasisSceneUnitsPerMeter));
}
XMFLOAT3 BuildingSession::PlaceDirection(XMFLOAT3 p)const{
    if(!dispersed_)return p;
    const float c=std::cos(placementYaw_),s=std::sin(placementYaw_);
    return {c*p.x+s*p.z,p.y,-s*p.x+c*p.z};
}
XMFLOAT3 BuildingSession::UnplaceDirection(XMFLOAT3 p)const{
    if(!dispersed_)return p;
    const float c=std::cos(placementYaw_),s=std::sin(placementYaw_);
    return {c*p.x-s*p.z,p.y,s*p.x+c*p.z};
}
Pose BuildingSession::PlacePose(Pose p)const{
    if(!dispersed_)return p;
    const auto o=definition_.origin;
    p.p=Add(placementOrigin_,PlaceDirection(Sub(p.p,{o.x,o.y,o.z})));
    XMStoreFloat4(&p.q,XMQuaternionMultiply(XMLoadFloat4(&p.q),XMQuaternionRotationRollPitchYaw(0.f,placementYaw_,0.f)));
    return p;
}
XMFLOAT3 BuildingSession::Scene(Point p)const{
    const auto canonical=CanonicalScene(p);
    if(!dispersed_)return canonical;
    const auto o=definition_.origin;
    return Add(placementOrigin_,PlaceDirection(Sub(canonical,{o.x,o.y,o.z})));
}
Buildings::Point BuildingSession::Local(XMFLOAT3 p)const{
    const auto value=Scale(UnplaceDirection(Sub(p,PlacementOrigin())),1.f/OasisSceneUnitsPerMeter);
    return {value.x/definition_.xScale,value.y,value.z};
}
void BuildingSession::PlaceDecorBatch(std::vector<WorldObject>& objects,std::vector<Pose>& canonical)const{
    if(!dispersed_)return;
    canonical.reserve(objects.size());
    for(auto& o:objects){
        canonical.push_back(o.current);
        o.current=PlacePose(o.current);o.previous=PlacePose(o.previous);
    }
}
void BuildingSession::RememberDecor(std::span<const uint64_t> removed,std::span<const uint64_t> handles,std::span<const Pose> poses){
    if(!dispersed_)return;
    for(auto id:removed)canonicalDecorPoses_.erase(id);
    for(size_t i=0;i<handles.size();++i)canonicalDecorPoses_.insert_or_assign(handles[i],poses[i]);
}
WorldObject BuildingSession::CanonicalVisual(const Part& part,int level)const{
    const auto [a,b]=part.bounds;
    WorldObject o{};
    o.current.p=CanonicalScene({(a.x+b.x)*.5f,(a.y+b.y)*.5f,(a.z+b.z)*.5f});
    o.previous=o.current;
    o.scale=Scale({(b.x-a.x)*definition_.xScale,b.y-a.y,b.z-a.z},OasisSceneUnitsPerMeter);
    // AppendBuildingBox emits the exact centered unit cube or pane.
    // Imported campus furniture and organic trees must not inherit this flag.
    o.flags=BuildingObject|StructuralBoxObject;
    o.mesh=mesh_;o.material=materials_[size_t(part.material)];o.boundRadius=.87f;
    if(part.interiorCeramicFloor&&part.material==Material::Ceramic&&interiorCeramicFloorMaterial_!=Invalid)
        o.material=interiorCeramicFloorMaterial_;
    if(heroDeskProxyIds_.contains(part.id))o.enabled=false;
    if(worktop_){
        // Render-only suppression: retain the original structural host ID
        // for collisions, destruction and mounted workstation props.
        if(part.officeDoor&&!worktop_->heroes[Mg2Worktop::Door].parts.empty())
            o.enabled=false;
        if(part.fireExtinguisher&&!worktop_->heroes[Mg2Worktop::Extinguisher].parts.empty())
            o.enabled=false;
        if(part.bathroomFixture&&!worktop_->heroes[Mg2Worktop::Toilet].parts.empty())
            o.enabled=false;
        if(part.technicalPlaceholder&&!worktop_->heroes[Mg2Worktop::ServerRack].parts.empty())
            o.enabled=false;
    }
    if(part.ceilingFixture){
        const size_t lens=part.material==Material::Lamp?1u:part.material==Material::LampAmber?2u:
            part.material==Material::LampRed?3u:0u;
        o.material=fixtureMaterials_[lens];
    }
    // Internal steel-looking planar shaft walls in the corridor were
    // mistakenly rendered with glossy exterior metal. Their actual
    // structural concrete receives the photographed matte finish.
    if(!part.facade&&part.material==Material::Metal&&!part.room){
        const float h=b.y-a.y;
        const float span=std::max((b.x-a.x)*definition_.xScale,b.z-a.z);
        if(h>1.65f&&span>1.f)
            o.material=materials_[size_t(Material::Concrete)];
    }
    if(!part.solid)o.flags|=NoCollision;
    if(part.material==Material::Glass){
        o.flags|=AlphaBlendObject|NoShadow;
        o.mesh=paneMesh_;
        if(b.x-a.x<b.z-a.z){
            std::swap(o.scale.x,o.scale.z);
            o.current.q=o.previous.q={0.f,.70710678f,0.f,.70710678f};
        }
    }
    if(part.paneRoom){
        const size_t lens=part.paneLens==Material::Lamp?1u:part.paneLens==Material::LampAmber?2u:
            part.paneLens==Material::LampRed?3u:0u;
        // Facade glazing remains identical regardless of room streaming.
        // Never signal "empty room" by changing the glass material.
        o.material=paneMaterials_[lens];
        if(a.z>definition_.depth*.5f)o.current.q=o.previous.q={0.f,1.f,0.f,0.f};
    }
    o.tileLayer=int32_t(definition_.id%16384u)*64+level+2;
    return o;
}
WorldObject BuildingSession::Visual(const Part& part,int level)const{
    auto o=CanonicalVisual(part,level);
    o.current=PlacePose(o.current);o.previous=PlacePose(o.previous);
    return o;
}
void BuildingSession::Install(SceneData& scene,WorldRegistry& world,uint32_t carpetNormal,const Mg2Worktop* worktop,const Mg2ArchitecturalPalette* pbr,bool mg2Review){
    resident_.clear();
    canonicalDecorPoses_.clear();
    dormantParts_.clear();
    dormantDecor_.clear();
    dormantWorktops_.clear();
    partByRenderId_.clear();
    residentRooms_.clear();
    heroDeskProxyIds_.clear();
    forceRoomDecor_.clear();
    roomViewer_.reset();
    roomForward_.reset();
    roomViewFarMeters_=0.f;
    worktop_=worktop;
    heroRecipes_.clear();
    if(worktop_){
        heroRecipes_.reserve(sectors_.size());
        for(const auto& sector:sectors_)heroRecipes_.push_back(BuildHeroRecipe(*sector));
    }
    if(worktop_&&!worktop_->heroes[Mg2Worktop::Desk].parts.empty()){
        for(const auto& sector:sectors_)for(const auto& mount:sector->mounts)
            if(mount.surface==MountSurface::OfficeDesktop){
                for(uint64_t i=0;i<3u;++i)heroDeskProxyIds_.insert(mount.host+i);
                if(mount.detailPlaceholder)heroDeskProxyIds_.insert(mount.detailPlaceholder);
            }
    }
    if(mg2Review)for(const auto& sector:sectors_)for(const auto& mount:sector->mounts){
        if(mount.surface==MountSurface::OfficeDesktop){
            for(uint64_t i=0;i<3u;++i)heroDeskProxyIds_.insert(mount.host+i);
        }else if(mount.surface==MountSurface::MeetingTable)heroDeskProxyIds_.insert(mount.host);
        if(mount.detailPlaceholder)heroDeskProxyIds_.insert(mount.detailPlaceholder);
    }
    roomDecor_.clear();
    roomDecorViewer_.reset();
    roomDecorRevision_=0;
    roomDecorGeometryRevision_=0;
    worktops_.clear();
    worktopViewer_.reset();
    mesh_=AppendBuildingBox(scene);
    paneMesh_=AppendBuildingBox(scene,true);
    for(size_t i=0;i<materials_.size();++i){
        const auto& spec=Describe(Material(i));
        AssetMaterial m{};
        const auto material=Material(i);
        const uint32_t pbrIndex=pbr?pbr->material[i]:Invalid;
        const bool scanned=pbrIndex!=Invalid&&pbrIndex<scene.materials.size();
        if(scanned){
            m=scene.materials[pbrIndex];
            // The scanned albedo replaces the old dark material tint.
            const float rough=m.colorRoughness.w;
            m.colorRoughness={1.f,1.f,1.f,rough};
            if(material==Material::Wall)m.colorRoughness={.93f,.93f,.91f,rough};
            else if(material==Material::Ceiling)m.colorRoughness={.96f,.95f,.93f,rough};
            else if(material>=Material::Sage&&material<=Material::Cherry){
                const float greatest=std::max({spec.color[0],spec.color[1],spec.color[2],.001f});
                const float brightness=.80f*std::sqrt(greatest/.55f);
                m.colorRoughness={std::clamp(brightness*spec.color[0]/greatest,.04f,1.f),
                    std::clamp(brightness*spec.color[1]/greatest,.04f,1.f),
                    std::clamp(brightness*spec.color[2]/greatest,.04f,1.f),rough};
            }else if(material==Material::BlueCarpet)m.colorRoughness={.42f,.55f,.73f,rough};
            else if(material==Material::GreyCarpet)m.colorRoughness={.67f,.68f,.71f,rough};
            else if(material==Material::VioletCarpet)m.colorRoughness={.65f,.38f,.72f,rough};
            // Building box UVs cover each surface once: repeat the real scanned
            // texels rather than stretch one plank across an entire room.
            const float repeat=(material==Material::Wall||material==Material::Ceiling||
                (material>=Material::Sage&&material<=Material::Cherry))?4.f:
                material==Material::Floor||material==Material::Concrete?6.f:2.f;
            for(auto& mapping:m.mapping){
                mapping.offsetScale.z*=repeat;
                mapping.offsetScale.w*=repeat;
            }
        }else{
            m.colorRoughness={spec.color[0],spec.color[1],spec.color[2],spec.roughness};
            m.emissionMetallic={spec.emission[0],spec.emission[1],spec.emission[2],spec.metallic};
            m.macroVariation=spec.textureVariation;
        }
        if(material==Material::BlueCarpet||material==Material::GreyCarpet||material==Material::VioletCarpet){
            const bool deep=material==Material::VioletCarpet;
            // Tight, anisotropic, high-frequency carpet weave. Real scanned
            // normal gets independent UV repeat; no expensive mesh tessellation.
            m.colorRoughness.w=std::max(m.colorRoughness.w,.96f);
            m.emissionMetallic.w=0.f;
            m.normalScale=deep?.54f:.36f;
            if(!scanned){
                m.normal=carpetNormal;
                m.mapping[1].offsetScale={0.f,0.f,deep?12.f:24.f,deep?9.f:18.f};
            }else{
                m.mapping[1].offsetScale.z*=deep?6.f:11.f;
                m.mapping[1].offsetScale.w*=deep?5.f:9.f;
            }
        }
        if(material==Material::Concrete){
            m.colorRoughness.w=std::max(m.colorRoughness.w,.91f);
            m.emissionMetallic.w=0.f;
            m.normalScale=std::min(m.normalScale,.27f);
        }
        if(material==Material::Glass){
            m.alphaMode=2;m.alpha=.32f;m.doubleSided=1;m.unlit=5u;
        }
        // 9 = interior matte plaster; uses the same bounded room-light model
        // as interior furniture (7), with a nonmetallic rough surface.
        const bool plaster=material==Material::Wall||material==Material::Ceiling||
            material==Material::BlackCeiling||
            (material>=Material::Sage&&material<=Material::Cherry);
        if(plaster){
            m.unlit=9u;
            m.colorRoughness.w=std::max(m.colorRoughness.w,.94f);
            m.emissionMetallic.w=0.f;
            m.normalScale=std::min(m.normalScale,.08f);
            m.macroVariation=std::min(m.macroVariation,.015f);
        }else if((material>=Material::Moulding&&material<=Material::Ceramic)||
                 material==Material::Wood)
            m.unlit=7u;
        if(material==Material::Lamp||material==Material::LampAmber||material==Material::LampRed||
           material==Material::LampOff)m.unlit=6u;
        ApplyPhysicalMaterial(m,spec.physicalMaterial);
        materials_[i]=uint32_t(scene.materials.size());
        scene.materials.push_back(m);scene.materialNames.emplace_back(spec.name);
    }
    // LEAN III-C: white rough diffuser on the existing structural box.
    // Preserve colored emission and the independent RoomLight recipe.
    constexpr std::array<Material,4> fixtureLenses{
        Material::LampOff,Material::Lamp,Material::LampAmber,Material::LampRed};
    for(size_t i=0;i<fixtureLenses.size();++i){
        auto m=scene.materials[materials_[size_t(fixtureLenses[i])]];
        m.colorRoughness={.92f,.92f,.90f,.92f};
        m.emissionMetallic.w=0.f;
        m.albedo=m.normal=m.metalRough=m.emissive=Invalid;
        m.normalScale=0.f;m.macroVariation=0.f;
        if(i==0)m.unlit=9u; // off: white matte surface under room lighting
        fixtureMaterials_[i]=uint32_t(scene.materials.size());
        scene.materials.push_back(m);
        scene.materialNames.emplace_back("OASIS diffuseur plafond plat");
    }
    // Publish structural opaque solids too; pane meshes remain translucent.
    scene.mg2ForestParts.push_back({mesh_,materials_[size_t(Material::Concrete)]});
    constexpr std::array<XMFLOAT4,4> light{{
        {0.f,0.f,0.f,0.f},{1.f,.94f,.84f,0.f},{1.f,.68f,.36f,0.f},{1.f,.055f,.10f,0.f}
    }};
    for(size_t lens=0;lens<light.size();++lens){
        auto m=scene.materials[materials_[size_t(Material::Glass)]];
        m.emissionMetallic=light[lens];
        m.macroVariation=0.f;
        paneMaterials_[lens]=uint32_t(scene.materials.size());
        scene.materials.push_back(m);
        scene.materialNames.emplace_back("Room window");
    }
    // LEAN III-D.1: all semantic interior ceramic floor finishes share the
    // identical physical material with a distinct reflection admission role.
    // 2 denotes structured detail only for a camera not certainly outside;
    // all historical >.5 eligibility tests continue to treat it as structured.
    auto interiorCeramicFloor=scene.materials[materials_[size_t(Material::Ceramic)]];
    if(interiorCeramicFloor.opticalPolicy.x==1.f)interiorCeramicFloor.opticalPolicy.x=2.f;
    interiorCeramicFloorMaterial_=uint32_t(scene.materials.size());
    scene.materials.push_back(interiorCeramicFloor);
    scene.materialNames.emplace_back("OASIS ceramique sols interieurs");
    for(const auto& sector:sectors_){
        // Relief Ultra captures see the complete structural model at startup.
        for(const auto& room:sector->rooms)residentRooms_.insert(room.id);
        const auto* initial=sector.get();
        Publish(world,std::span(&initial,1));
    }
    PublishMoving(world);
}
namespace {
// One shared local anchor for the mast and analytical light. Keep clear of
// the central helipad and rooftop HVAC; respect the top glyph's real band.
Buildings::Point AviationMastAnchor(const Buildings::Definition& d){
    const auto bands=Buildings::GlyphBands(d,d.floors-1);
    const auto& band=bands[0];
    return {band.left+.85f/d.xScale,d.Elevation(d.floors),.85f};
}
constexpr float AviationBeaconHeight=5.f;
}
XMFLOAT3 BuildingSession::AviationBeaconPosition()const{
    auto anchor=AviationMastAnchor(definition_);
    anchor.y+=AviationBeaconHeight;
    return Scene(anchor);
}
void BuildingSession::InstallAviationMast(SceneData& scene,WorldRegistry& world)const{
    const auto a=AviationMastAnchor(definition_);
    // Native lightweight rooftop accessory, independent of room ownership
    // and architectural MG2 recipes. The lens is passive; flashing is optical.
    AssetMaterial lens{};
    lens.colorRoughness={.30f,.008f,.006f,.34f};
    const auto lensMaterial=uint32_t(scene.materials.size());
    scene.materials.push_back(lens);scene.materialNames.emplace_back("Aviation red Fresnel lens (passive)");
    const auto metal=materials_[size_t(Material::Metal)];
    std::vector<WorldObject> parts;
    const auto box=[&](float x,float y,float z,float sx,float sy,float sz,uint32_t material){
        WorldObject o{};
        o.current.p=Scene({a.x+x/definition_.xScale,a.y+y,a.z+z});
        XMStoreFloat4(&o.current.q,XMQuaternionRotationRollPitchYaw(0.f,PlacementYaw(),0.f));
        o.previous=o.current;
        o.scale=Scale({sx,sy,sz},OasisSceneUnitsPerMeter);
        o.mesh=mesh_;o.material=material;o.boundRadius=.87f;
        o.flags=NoCollision;
        parts.push_back(o);
    };
    box(0.f,.075f,0.f,.65f,.15f,.65f,metal);
    box(0.f,2.45f,0.f,.12f,4.65f,.12f,metal);
    // Three antenna crossarms, dark lens housing and cap.
    for(float y:{1.45f,2.65f,3.85f})box(0.f,y,0.f,1.10f,.045f,.045f,metal);
    box(0.f,4.76f,0.f,.28f,.16f,.28f,metal);
    box(0.f,AviationBeaconHeight,0.f,.30f,.32f,.30f,lensMaterial);
    box(0.f,5.19f,0.f,.32f,.06f,.32f,metal);
    world.CreateBatch(parts);
}
void BuildingSession::WriteLeanInventory(const Mg2Catalog& catalog)const{
    size_t rooms=0,parts=0,glass=0,fixtures=0,lights=0,roofLights=0,desks=0,meeting=0,doors=0,services=0;
    size_t fixtureLit=0,fixtureOff=0,hallFloorParts=0,otherCeramicParts=0,interiorFloorParts=0;
    std::array<size_t,Mg2Worktop::HeroCount> heroes{};
    std::map<size_t,size_t> placed;
    for(const auto& sector:sectors_){
        rooms+=sector->rooms.size();parts+=sector->parts.size();services+=sector->services.size();
        for(const auto& part:sector->parts){
            glass+=part.facade&&part.material==Material::Glass;
            fixtures+=part.ceilingFixture;doors+=part.officeDoor;
            if(part.material==Material::Ceramic){
                if(part.interiorCeramicFloor){
                    ++interiorFloorParts;
                    if(part.hallFloor&&sector->level==0)++hallFloorParts;
                }else ++otherCeramicParts;
            }
            if(part.ceilingFixture){
                if(part.material==Material::LampOff)++fixtureOff;else ++fixtureLit;
            }
        }
        for(const auto& light:sector->lights){
            if(light.position.y>definition_.Elevation(definition_.floors))++roofLights;else ++lights;
        }
        for(const auto& mount:sector->mounts){
            desks+=mount.surface==MountSurface::OfficeDesktop;
            meeting+=mount.surface==MountSurface::MeetingTable;
            if(!worktop_||!worktop_->Has(mount.surface))continue;
            const auto layout=FitWorktop(*worktop_,mount,definition_.xScale);
            for(auto entry:layout.placedSources)++placed[entry];
        }
        if(worktop_){
            const auto& recipe=heroRecipes_.at(size_t(sector->level+1));
            for(const auto& [id,room]:recipe.rooms)for(const auto& hero:room.placements)++heroes.at(hero.kind);
            for(const auto& hero:recipe.hall)++heroes.at(hero.kind);
        }
    }
    char line[512];
    std::snprintf(line,sizeof(line),"lean_inventory letter=%llu rooms=%zu parts=%zu glass=%zu desk_hosts=%zu meeting_hosts=%zu doors=%zu fixtures=%zu interior_lights=%zu roof_lights=%zu services=%zu\r\n",
        static_cast<unsigned long long>(definition_.id),rooms,parts,glass,desks,meeting,doors,fixtures,lights,roofLights,services);
    DiagnosticLine(line);
    std::snprintf(line,sizeof(line),"lean3_fixture letter=%llu panels=%zu lit=%zu off=%zu hero_instances=%zu shared_box=1 width_mm=1219.2 depth_mm=609.6 thickness_mm=3\r\n",
        static_cast<unsigned long long>(definition_.id),fixtures,fixtureLit,fixtureOff,heroes[Mg2Worktop::CeilingFixture]);
    DiagnosticLine(line);
    std::snprintf(line,sizeof(line),"lean3_hall_floor letter=%llu target_parts=%zu other_ceramic_parts=%zu material=%u exterior_margin_m=0.5 hall_parts=%zu other_floor_parts=%zu\r\n",
        static_cast<unsigned long long>(definition_.id),interiorFloorParts,otherCeramicParts,interiorCeramicFloorMaterial_,hallFloorParts,interiorFloorParts-hallFloorParts);
    DiagnosticLine(line);
    for(size_t i=0;i<heroes.size();++i){
        std::snprintf(line,sizeof(line),"lean_hero letter=%llu slot=%zu instances=%zu\r\n",static_cast<unsigned long long>(definition_.id),i,heroes[i]);
        DiagnosticLine(line);
    }
    for(const auto& [entry,count]:placed){
        const auto key=catalog.AssetKey(entry);
        std::snprintf(line,sizeof(line),"lean_worktop letter=%llu asset=%.*s fitted=%zu\r\n",static_cast<unsigned long long>(definition_.id),int(key.size()),key.data(),count);
        DiagnosticLine(line);
    }
}
// Exhaustive startup audit, requested by the architectural benchmark
// only. No new per-frame sampling or user play-through is required.
void BuildingSession::WriteFreeplayInventory()const{
    std::unordered_set<uint64_t> roomIds,partIds;
    size_t duplicateRooms=0,duplicateParts=0,unboundRear=0;
    for(const auto& current:sectors_){
        const auto& sector=*current;
        const auto& intact=*sources_.at(size_t(sector.level+1));
        const auto* planned=plan_.At(sector.level);
        if(!planned)continue;
        std::unordered_set<uint64_t> generated,sourceRooms;
        std::unordered_map<uint64_t,size_t> linked,sourceLinked,mounts,lights,fixtures,doors,decor,work;
        std::array<size_t,4> panes{},unlinked{};
        for(const auto& r:intact.rooms)sourceRooms.insert(r.id);
        for(const auto& p:intact.parts)
            if(p.facade&&p.material==Material::Glass&&p.paneRoom)++sourceLinked[p.paneRoom];
        for(const auto& r:sector.rooms){
            generated.insert(r.id);
            if(!roomIds.insert(r.id).second)++duplicateRooms;
            const auto found=roomDecor_.find(r.id);
            if(found!=roomDecor_.end())decor[r.id]=found->second.handles.size();
        }
        std::unordered_map<uint64_t,uint64_t> roomByPart;
        for(const auto& p:sector.parts){
            if(!partIds.insert(p.id).second)++duplicateParts;
            if(p.room){
                roomByPart.emplace(p.id,p.room);
                if(p.ceilingFixture)++fixtures[p.room];
                if(p.officeDoor)++doors[p.room];
            }
            if(!p.facade||p.material!=Material::Glass)continue;
            const float x=(p.bounds.lo.x+p.bounds.hi.x)*.5f;
            const float z=(p.bounds.lo.z+p.bounds.hi.z)*.5f;
            const int side=z<=.45f?0:z>=definition_.depth-.45f?1:
                x<=.45f?2:x>=definition_.width-.45f?3:-1;
            if(side<0)continue;
            ++panes[size_t(side)];
            if(p.paneRoom&&generated.contains(p.paneRoom))++linked[p.paneRoom];
            else ++unlinked[size_t(side)];
        }
        for(const auto& m:sector.mounts)if(m.room){
            ++mounts[m.room];
            const auto found=worktops_.find(m.host);
            if(found!=worktops_.end())++work[m.room];
        }
        for(const auto& l:sector.lights){
            const auto found=roomByPart.find(l.liveHost?l.liveHost:l.host);
            if(found!=roomByPart.end())++lights[found->second];
        }
        for(const auto& r:planned->rooms){
            const bool rear=r.bounds.front>.65f;
            const bool authored=sourceRooms.contains(r.id),present=generated.contains(r.id);
            const char* reason="generated";
            if(!authored){
                if(sector.level<0)reason="basement";
                else if(rear&&(r.bounds.back<definition_.depth-.65f||!FreeplayRearWork(r.use)))reason="rear_scope";
                else{
                    float width=0.f;
                    for(const auto band:GlyphBands(definition_,sector.level))
                        width=std::max(width,std::min(r.bounds.right,band.right)-std::max(r.bounds.left,band.left));
                    reason=(definition_.letter=='A'||definition_.letter=='S')&&
                        width*definition_.xScale<1.65f?"glyph_clip":"no_glazing";
                }
            }else if(!present)reason="not_current";
            else if(!sourceLinked[r.id])reason="no_source_pane_binding";
            else if(!linked[r.id])reason="no_current_pane_binding";
            if(rear&&authored&&!sourceLinked[r.id])++unboundRear;
            char line[512];
            std::snprintf(line,sizeof(line),
                "freeplay_room letter=%llu level=%d facade=%s room=%llu use=%u planned=1 generated=%u present=%u "
                "source_panes=%zu panes=%zu mount_hosts=%zu worktops=%zu decor_routes=%zu fixtures=%zu lights=%zu doors=%zu reason=%s\r\n",
                static_cast<unsigned long long>(definition_.id),sector.level,rear?"rear":"front",
                static_cast<unsigned long long>(r.id),unsigned(r.use),unsigned(authored),unsigned(present),
                sourceLinked[r.id],linked[r.id],mounts[r.id],work[r.id],decor[r.id],
                fixtures[r.id],lights[r.id],doors[r.id],reason);
            DiagnosticLine(line);
        }
        char line[384];
        std::snprintf(line,sizeof(line),
            "freeplay_panes letter=%llu level=%d front=%zu front_unlinked=%zu rear=%zu rear_unlinked=%zu "
            "west=%zu west_unlinked=%zu east=%zu east_unlinked=%zu\r\n",
            static_cast<unsigned long long>(definition_.id),sector.level,panes[0],unlinked[0],panes[1],unlinked[1],
            panes[2],unlinked[2],panes[3],unlinked[3]);
        DiagnosticLine(line);
    }
    char line[256];
    std::snprintf(line,sizeof(line),
        "freeplay_identity letter=%llu rooms=%zu parts=%zu duplicate_rooms=%zu duplicate_parts=%zu rear_source_unbound=%zu\r\n",
        static_cast<unsigned long long>(definition_.id),roomIds.size(),partIds.size(),
        duplicateRooms,duplicateParts,unboundRear);
    DiagnosticLine(line);
}

void BuildingSession::PrepareRooms(WorldRegistry& world,XMFLOAT3 from,XMFLOAT3 to,
                                   std::optional<XMFLOAT3> forward,float farMeters){
    if(definition_.urbanRecipe)return;
    const auto a=Local(from),b=Local(to);
    std::array<int,2> destinations{};
    for(size_t i=0;i<lifts_.size();++i)
        destinations[i]=lifts_[i].phase?lifts_[i].destination:-2;
    const bool preparingBreach=!breaches_.empty()||!activeBreaches_.empty();
    const auto direction=forward?std::optional(Unit(*forward)):roomForward_;
    const float viewRange=forward?std::clamp(farMeters,0.f,260.f):roomViewFarMeters_;
    const bool sameDirection=!forward||(roomForward_&&
        Dot(*roomForward_,*direction)>.996f);
    const bool sameRange=!forward||std::abs(viewRange-roomViewFarMeters_)<.5f;
    if(preparingBreach)roomViewer_.reset();
    else{
        const auto nearby=[&](Point p){
            const auto c=*roomViewer_;
            return std::hypot((p.x-c.x)*definition_.xScale,p.y-c.y,p.z-c.z)<.25f;
        };
        if(roomViewer_&&roomGeometryRevision_==geometryRevision_&&
           roomDestinations_==destinations&&sameDirection&&sameRange&&nearby(a)&&nearby(b))
            return;
        roomViewer_=b;
        roomDestinations_=destinations;
        roomGeometryRevision_=geometryRevision_;
    }
    roomForward_=direction;
    roomViewFarMeters_=viewRange;
    const Box swept{{std::min(a.x,b.x),std::min(a.y,b.y)-EyeHeight,std::min(a.z,b.z)},
                    {std::max(a.x,b.x),std::max(a.y,b.y),std::max(a.z,b.z)}};
    constexpr float enter=16.f,leave=20.f,verticalEnter=4.0f,verticalLeave=5.5f;
    auto reached=[&](const Box& room,const Box& approach,float horizontal,float vertical){
        const float x=std::max({0.f,room.lo.x-approach.hi.x,approach.lo.x-room.hi.x})*definition_.xScale;
        const float z=std::max({0.f,room.lo.z-approach.hi.z,approach.lo.z-room.hi.z});
        return room.lo.y<=approach.hi.y+vertical&&room.hi.y>=approach.lo.y-vertical&&
               x*x+z*z<=horizontal*horizontal;
    };
    std::unordered_set<uint64_t> requested;
    std::vector<const Sector*> changed;
    for(const auto& sector:sectors_){
        const float floor=definition_.Elevation(sector->level),top=definition_.Elevation(sector->level+1);
        // Window-to-room bindings are the truthful exterior visibility
        // sources. Select by the actual glass pane facing the camera, not
        // the room midpoint and not a 140-degree cone through the building.
        // All rooms physically near the player remain resident regardless.
        std::unordered_set<uint64_t> visibleWindowRooms;
        if(roomForward_&&roomViewFarMeters_>0.f){
            const auto eye=Local(to);
            for(const auto& part:sector->parts){
                if(!part.paneRoom||!part.facade||part.material!=Material::Glass)continue;
                const auto& b=part.bounds;
                const Point pane{(b.lo.x+b.hi.x)*.5f,(b.lo.y+b.hi.y)*.5f,
                                 (b.lo.z+b.hi.z)*.5f};
                const bool front=pane.z<=.45f&&eye.z<pane.z-.05f;
                const bool rear=pane.z>=definition_.depth-.45f&&eye.z>pane.z+.05f;
                const bool west=pane.x<=.45f&&eye.x<pane.x-.05f/definition_.xScale;
                const bool east=pane.x>=definition_.width-.45f&&eye.x>pane.x+.05f/definition_.xScale;
                // A genuine outside-facing window, not just a transparent
                // interior partition. The headset can approach any elevation.
                if(!front&&!rear&&!west&&!east)continue;
                const auto delta=Scale(Sub(Scene(pane),to),
                    1.f/OasisSceneUnitsPerMeter);
                const float distance2=Dot(delta,delta);
                const float depth=Dot(delta,*roomForward_);
                const float paneRadius=.5f*Length({
                    (b.hi.x-b.lo.x)*definition_.xScale,
                    b.hi.y-b.lo.y,b.hi.z-b.lo.z});
                const bool alreadyResident=residentRooms_.contains(part.paneRoom);
                const float margin=alreadyResident?4.f:2.f;
                // Five metres of approach lead, without shrinking the
                // original stereo cone or removing any visible-room recipe.
                constexpr float wakeLead=5.f;
                const float reach=roomViewFarMeters_+paneRadius+margin+wakeLead;
                // 62-degree half-angle encloses the union of both eyes plus
                // a margin. Geometry behind a wall remains depth-occluded.
                const float aperture=std::max(0.f,depth)*1.90f+paneRadius+margin;
                if(depth>=-paneRadius-margin&&distance2<=reach*reach&&
                   std::max(0.f,distance2-depth*depth)<=aperture*aperture)
                    visibleWindowRooms.insert(part.paneRoom);
            }
        }
        bool sectorChanged=false;
        for(const auto& room:sector->rooms){
            const bool resident=residentRooms_.contains(room.id);
            const auto& r=room.bounds;
            const Box bounds{{r.left,floor,r.front},{r.right,top,r.back}};
            bool needed=reached(bounds,swept,resident?leave:enter,resident?verticalLeave:verticalEnter);
            if(!needed)needed=visibleWindowRooms.contains(room.id);
            if(!needed){
                for(size_t i=0;i<lifts_.size();++i){
                    if(destinations[i]!=sector->level)continue;
                    const auto shaft=Shafts[i];
                    const Box landing{{shaft.left,floor,shaft.front},{shaft.right,top,shaft.back}};
                    needed|=reached(bounds,landing,enter,0.f);
                }
            }
            const auto nearOpening=[&](const Damage& damage){return reached(bounds,damage.opening,2.2f,verticalEnter);};
            if(!needed)needed=std::any_of(breaches_.begin(),breaches_.end(),nearOpening)||
                             std::any_of(activeBreaches_.begin(),activeBreaches_.end(),nearOpening);
            if(needed)requested.insert(room.id);
            sectorChanged|=needed!=resident;
        }
        if(sectorChanged)changed.push_back(sector.get());
    }
    if(changed.empty()&&requested.size()==residentRooms_.size())return;
    const auto previousRooms=residentRooms_.size();
    residentRooms_.swap(requested);
    Publish(world,changed,true);
    ++publicationRevision_;
    char line[256];
    std::snprintf(line,sizeof(line),
        "lean2_dormancy letter=%llu rooms_before=%zu rooms_after=%zu dormant_parts=%zu changed_sectors=%zu\r\n",
        static_cast<unsigned long long>(definition_.id),previousRooms,residentRooms_.size(),
        dormantParts_.size(),changed.size());
    DiagnosticLine(line);
}
std::optional<Mount> BuildingSession::WorktopSupport(const Mount& mount,int level)const{
    if(!worktop_||!worktop_->Has(mount.surface)||
       (mount.detailPlaceholder&&!resident_.contains(mount.detailPlaceholder)))return {};
    const auto host=resident_.find(mount.host);
    if(host==resident_.end())return {};
    const auto& bounds=host->second.part.bounds;
    auto supported=mount;
    if(mount.surface==MountSurface::OfficeDesktop){
        const auto& desk=worktop_->heroes[Mg2Worktop::Desk];
        if(!desk.parts.empty())
            supported.height=definition_.Elevation(level)-desk.lower.y+
                worktop_->deskSurfaceY;
    }
    auto& plate=supported.support;
    plate={std::max(plate.left,bounds.lo.x),std::max(plate.front,bounds.lo.z),
           std::min(plate.right,bounds.hi.x),std::min(plate.back,bounds.hi.z)};
    if(plate.left>=plate.right||plate.front>=plate.back)return {};
    return supported;
}
std::optional<Pose> BuildingSession::WorktopSpawn()const{
    if(!worktop_)return {};
    const auto& ground=*sectors_.at(1);
    const auto& rooms=plan_.At(ground.level)->rooms;
    const float floor=definition_.Elevation(ground.level);
    for(const auto& source:ground.mounts){
        if(source.surface!=MountSurface::OfficeDesktop)continue;
        const auto mount=WorktopSupport(source,ground.level);
        if(!mount)continue;
        const auto room=std::find_if(rooms.begin(),rooms.end(),[&](const Room& r){return r.id==mount->room;});
        if(room==rooms.end())continue;
        const auto& b=mount->support;
        if(FitWorktop(*worktop_,*mount,definition_.xScale).parts.empty())continue;
        const float x=(b.left+b.right)*.5f,z=(b.front+b.back)*.5f;
        for(const float offset:{.94f,.73f}){
            Point feet{x,floor,z-offset};
            if(!In(feet.x,feet.z,room->bounds))continue;
            feet.y=Support(feet,floor-.08f,floor+.06f);
            if(!std::isfinite(feet.y)||!Clear(feet,EyeHeight+.13f))continue;
            const auto eye=Scene({feet.x,feet.y+EyeHeight,feet.z});
            const auto target=Scene({x,mount->height+.37f,z+.20f});
            if(!Trace(eye,target))return SolarLookAt(eye,target);
        }
    }
    return {};
}

// Compile final semantic hero anchors once per generated sector. No world
// handles, render state or camera participate in this recipe.
BuildingSession::SectorHeroRecipe BuildingSession::BuildHeroRecipe(const Buildings::Sector& source)const{
    SectorHeroRecipe result;
    if(!worktop_)return result;
    const auto* sector=&source;
    const float floor=definition_.Elevation(sector->level);
    std::unordered_map<uint64_t,std::vector<const Buildings::Part*>> roomParts;
    std::unordered_map<uint64_t,std::vector<const Buildings::Mount*>> roomMounts;
    for(const auto& part:sector->parts)
        if(part.room&&part.officeDoor)roomParts[part.room].push_back(&part);
    for(const auto& mount:sector->mounts)roomMounts[mount.room].push_back(&mount);
    for(const auto& room:sector->rooms){
        auto& recipe=result.rooms[room.id];
        const auto& b=room.bounds;
        const Point center{(b.left+b.right)*.5f,floor+.7f,(b.front+b.back)*.5f};
        const auto hash=RoomDecorHash(definition_,room);
        const float roomWidth=(b.right-b.left)*definition_.xScale;
        const auto addHero=[&](Mg2Worktop::HeroSlot kind,Point position,float yaw,
                               bool lit=true,float portalYaw=0.f){
            recipe.placements.push_back({uint32_t(kind),position,yaw,lit,portalYaw});
        };
            const bool office=room.use==Buildings::Use::Office||
                              room.use==Buildings::Use::Research;
            auto& occupied=recipe.occupied;
            // Respect resident desk footprints: decorations do not occupy
            // workstations or the player's clear walking path.
            for(const auto* mountPtr:roomMounts[room.id]){
                const auto& mount=*mountPtr;
                const auto& box=mount.support;
                occupied.push_back({(box.left-center.x)*definition_.xScale,box.front-center.z,
                                    (box.right-center.x)*definition_.xScale,box.back-center.z});
                if(mount.surface==MountSurface::OfficeDesktop&&sector->level!=-1){
                    const float midX=(box.left+box.right)*.5f,midZ=(box.front+box.back)*.5f;
                    addHero(Mg2Worktop::Desk,
                        {midX,floor-worktop_->heroes[Mg2Worktop::Desk].lower.y,midZ},0.f);
                    // FitWorktop converts glTF local Z to engine -Z. The
                    // monitor's authored negative-Z offset becomes +Z in
                    // engine coordinates. NEVER infer the chair side from
                    // a fixed world axis: use the actual monitor recipe.
                    const float screenSide=worktop_->screenSideZ;
                    const float xJitter=(float((hash>>19)&255ull)/255.f-.5f)*
                        2.f*worktop_->seatJitterX;
                    const float zJitter=(float((hash>>31)&255ull)/255.f-.5f)*
                        2.f*worktop_->seatJitterZ;
                    const float chairX=std::clamp(midX+xJitter/definition_.xScale,
                        b.left+worktop_->seatClearance/definition_.xScale,
                        b.right-worktop_->seatClearance/definition_.xScale);
                    const float desiredZ=midZ-screenSide*worktop_->seatDistance+zJitter;
                    float chairZ=std::clamp(desiredZ,b.front+worktop_->seatClearance,
                        b.back-worktop_->seatClearance);
                    // Choose the canonical seat anchor on the operator side.
                    if((chairZ-midZ)*screenSide>-worktop_->seatScreenGap)
                        chairZ=std::clamp(midZ-screenSide*worktop_->seatDistance,
                            b.front+worktop_->seatClearance,b.back-worktop_->seatClearance);
                    const float rnd=float((hash>>44)&1023ull)/1023.f;
                    const float spread=hash%19ull==0ull?1.33f:
                                       hash%5ull==0ull?.78f:.28f;
                    const float seatYaw=ResolveHeroFacingYaw(
                        worktop_->heroes[Mg2Worktop::OfficeChair],0.f,screenSide)
                        +(rnd*2.f-1.f)*spread;
                    const Point actual{chairX,
                        floor-worktop_->heroes[Mg2Worktop::OfficeChair].lower.y,chairZ};
                    addHero(Mg2Worktop::OfficeChair,actual,seatYaw);
                    occupied.push_back({(chairX-center.x)*definition_.xScale-.40f,chairZ-center.z-.40f,
                                        (chairX-center.x)*definition_.xScale+.40f,chairZ-center.z+.40f});
                    // No second visitor chair at an ordinary workstation.
                }
            }
            if(office&&hash%2ull==0ull){
                const float sideX=b.right-worktop_->extinguisherWallGap/definition_.xScale;
                const float z=b.front>6.f?b.front+worktop_->extinguisherEndGap:b.back-worktop_->extinguisherEndGap;
                const Point anchor{sideX,floor+worktop_->extinguisherHeight,z};
                const float yaw=ResolveHeroFacingYaw(
                    worktop_->heroes[Mg2Worktop::Extinguisher],-1.f,0.f);
                addHero(Mg2Worktop::Extinguisher,anchor,yaw);
            }
            for(const auto* partPtr:roomParts[room.id]){
                const auto& part=*partPtr;
                const auto& lo=part.bounds.lo;
                const auto& hi=part.bounds.hi;
                if(part.officeDoor){
                    const float sx=(hi.x-lo.x)*definition_.xScale;
                    const float sz=hi.z-lo.z;
                    if(sz>sx*2.f){
                        const bool rear=b.front>6.f;
                        float leafYaw=rear?1.570796327f:-1.570796327f;
                        if(rear&&worktop_->doorSwingAwayFromStairs){
                            // Rear-office open leaves must not enter the stairs.
                            for(float offset:{0.f,EastStairOffset}){
                                const auto stair=StairAt(offset);
                                if(lo.x<=stair.right+.15f/definition_.xScale&&
                                   lo.x+1.02f/definition_.xScale>=stair.left-.15f/definition_.xScale){
                                    leafYaw=-1.570796327f;
                                    break;
                                }
                            }
                        }
                        // The frame is aligned with the wall; only the leaf is
                        // yawed +/-90 degrees toward its open position.
                        const float portalYaw=0.f;
                        const Point anchor{lo.x,lo.y,rear?hi.z:lo.z};
                        addHero(Mg2Worktop::Door,anchor,leafYaw,true,portalYaw);
                    }else{
                        addHero(Mg2Worktop::Door,{lo.x,lo.y,lo.z},0.f,true,0.f);
                    }
                }
            }
            if(sector->level==-1){
                // Rack face is glTF +Z, but loader maps it to ENGINE -Z.
                // The maintenance aisle is toward the room's center (+Z).
                const unsigned rackCount=roomWidth>3.1f?3u:2u;
                const float rackStep=.76f;
                const float rackYaw=ResolveHeroFacingYaw(
                    worktop_->heroes[Mg2Worktop::ServerRack],0.f,1.f);
                for(unsigned j=0;j<rackCount;++j){
                    const float side=(float(j)-(float(rackCount)-1.f)*.5f)*rackStep;
                    const float px=center.x+side/definition_.xScale;
                    const Point rack{px,
                        floor-worktop_->heroes[Mg2Worktop::ServerRack].lower.y,b.front+.44f};
                    addHero(Mg2Worktop::ServerRack,rack,rackYaw);
                    occupied.push_back({side-.36f,b.front+.04f-center.z,
                                        side+.36f,b.front+.84f-center.z});
                }
                // The monitor side is the SAME recipe as an office desktop.
                // Put the chair on the opposite side; keep a real walkway.
                const float adminZ=b.back-.65f,adminX=center.x;
                const float side=worktop_->screenSideZ;
                addHero(Mg2Worktop::Desk,
                    {adminX,floor-worktop_->heroes[Mg2Worktop::Desk].lower.y,adminZ},0.f);
                occupied.push_back({-.78f,adminZ-center.z-.40f,
                                    .78f,adminZ-center.z+.40f});
                const float deskTop=floor-worktop_->heroes[Mg2Worktop::Desk].lower.y+
                    worktop_->deskSurfaceY;
                const auto desktopY=[&](Mg2Worktop::HeroSlot kind){
                    return deskTop-worktop_->heroes[size_t(kind)].lower.y+
                        worktop_->tabletopClearance;
                };
                if(!worktop_->heroes[Mg2Worktop::Desk].parts.empty()){
                const Point screen{adminX,desktopY(Mg2Worktop::SysadminMonitor),adminZ+side*.20f};
                const float monitorYaw=ResolveHeroFacingYaw(
                    worktop_->heroes[Mg2Worktop::SysadminMonitor],0.f,-side);
                addHero(Mg2Worktop::SysadminMonitor,screen,monitorYaw);
                addHero(Mg2Worktop::SysadminKeyboard,
                    {adminX,desktopY(Mg2Worktop::SysadminKeyboard),adminZ-side*.15f},0.f);
                addHero(Mg2Worktop::SysadminMouse,
                    {adminX+.36f/definition_.xScale,desktopY(Mg2Worktop::SysadminMouse),
                     adminZ-side*.17f},0.f);
                }
                const float chairZ=std::clamp(adminZ-side*.78f,
                    b.front+worktop_->seatClearance,b.back-worktop_->seatClearance);
                const float jitter=(float((hash>>12)&255ull)/255.f-.5f)*.28f;
                const float chairYaw=ResolveHeroFacingYaw(
                    worktop_->heroes[Mg2Worktop::OfficeChair],0.f,side)+jitter;
                const Point chair{adminX,
                    floor-worktop_->heroes[Mg2Worktop::OfficeChair].lower.y,chairZ};
                addHero(Mg2Worktop::OfficeChair,chair,chairYaw);
                occupied.push_back({-.40f,chairZ-center.z-.40f,
                                     .40f,chairZ-center.z+.40f});
            }

    }
    const auto hallHero=[&](Mg2Worktop::HeroSlot kind,Point position,float yaw,
                            bool lit=true,float portalYaw=0.f){
        result.hall.push_back({uint32_t(kind),position,yaw,lit,portalYaw});
    };
            for(const auto& part:sector->parts){
                if(part.room||!(part.officeDoor||part.fireExtinguisher))continue;
                const auto& lo=part.bounds.lo;
                const auto& hi=part.bounds.hi;
                const Point p{(lo.x+hi.x)*.5f,lo.y,(lo.z+hi.z)*.5f};
                if(part.fireExtinguisher){
                    // The cylinder body occupies the prism's physical
                    // mounting height; the label faces the walking path.
                    const Point anchor{p.x,lo.y-worktop_->corridorExtinguisherBaseOffset,p.z};
                    const float yaw=ResolveHeroFacingYaw(
                        worktop_->heroes[Mg2Worktop::Extinguisher],0.f,worktop_->corridorTrafficZ-p.z);
                    hallHero(Mg2Worktop::Extinguisher,anchor,yaw);
                }else if(part.officeDoor){
                    const float width=(hi.x-lo.x)*definition_.xScale;
                    const float depth=hi.z-lo.z;
                    if(width>depth*2.f){
                        hallHero(Mg2Worktop::Door,{lo.x,lo.y,lo.z},0.f);
                    }else{
                        hallHero(Mg2Worktop::Door,{lo.x,lo.y,hi.z},1.570796327f);
                    }
                }
            }
            // No sanitary placements: the physical hosts have been removed.
            // Detailed PBR-surface pipes and distinct network cable jackets
            // at the existing real risers: no fabricated service endpoints.
            for(const auto& service:sector->services){
                const auto& lo=service.bounds.lo;
                const auto& hi=service.bounds.hi;
                const Point p{(lo.x+hi.x)*.5f,lo.y,(lo.z+hi.z)*.5f};
                if((service.kind==ServiceKind::ColdWater||
                    service.kind==ServiceKind::HotWater||
                    service.kind==ServiceKind::Gas||
                    service.kind==ServiceKind::Drain)){
                    hallHero(Mg2Worktop::ServicePipe,{p.x,floor+.08f,p.z+.18f},0.f);
                }else if(service.kind==ServiceKind::Data&&
                         hi.y-lo.y>1.f){
                    // The actual vertical DATA riser owns the cable bundle.
                    const Point anchored{p.x,
                        floor+worktop_->networkCableBaseHeight-
                            worktop_->heroes[Mg2Worktop::CableBundle].lower.y,
                        lo.z-worktop_->networkChaseFaceGap};
                    hallHero(Mg2Worktop::CableBundle,anchored,0.f);
                }
            }

    return result;
}

void BuildingSession::TickGhosts(WorldRegistry& world,const GhostAssets& assets,XMFLOAT3 head,double now,double age,bool night,bool enabled){
    if(definition_.urbanRecipe)return;
    if(!enabled||!assets.Valid()){ghosts_.Disable(world);return;}
    if(ghostGeometryRevision_!=geometryRevision_){
        std::vector<GhostDesk> desks;std::vector<GhostMeeting> meetings;
        std::vector<GhostToilet> toilets;std::vector<XMFLOAT3> basement;
        for(const auto& sector:sectors_){
            const int level=sector->level;if(level<0)continue;
            const float floor=definition_.Elevation(level);
            for(const auto& mount:sector->mounts){
                const auto& b=mount.support;
                const auto room=std::find_if(sector->rooms.begin(),sector->rooms.end(),[&](const auto& r){return r.id==mount.room;});
                if(room==sector->rooms.end())continue;
                const float x=(b.left+b.right)*.5f,z=(b.front+b.back)*.5f;
                if(mount.surface==Buildings::MountSurface::OfficeDesktop){
                    const float side=worktop_&&worktop_->screenSideZ<0.f?-1.f:1.f;
                    float chairX=x,chairZ=z-side*.78f;
                    if(size_t(level+1)<heroRecipes_.size()){
                        const auto& recipes=heroRecipes_[size_t(level+1)].rooms;
                        if(const auto it=recipes.find(mount.room);it!=recipes.end()){
                            float best=std::numeric_limits<float>::max();
                            for(const auto& h:it->second.placements)if(h.kind==Mg2Worktop::OfficeChair){
                                const float distance=std::hypot((h.position.x-x)*definition_.xScale,h.position.z-z);
                                if(distance<best){best=distance;chairX=h.position.x;chairZ=h.position.z;}
                            }
                        }
                    }
                    const auto look=PlaceDirection({0,0,side});
                    const auto& r=room->bounds;
                    const float windowZ=r.front<=.65f?r.front+.60f:r.back-.60f;
                    const auto windowLook=PlaceDirection({0,0,r.front<=.65f?-1.f:1.f});
                    desks.push_back({mount.host,level,Scene({chairX,floor,chairZ}),Scene({(r.left+r.right)*.5f,floor,windowZ}),std::atan2(look.x,look.z),std::atan2(windowLook.x,windowLook.z)});
                }else if(mount.surface==Buildings::MountSurface::MeetingTable){
                    GhostMeeting m{};m.id=mount.host;
                    // Canonical Furnish meeting stools, mirrored around table.
                    for(float side:{-1.f,1.f})for(int i=-1;i<=1;++i){
                        const auto dir=PlaceDirection({0,0,-side});
                        m.seats.push_back({Scene({x+.66f*float(i),floor,z+side*.81f}),std::atan2(dir.x,dir.z)});
                    }
                    meetings.push_back(std::move(m));
                }
            }
            // The old sanitary fixtures are not generated in Legacy. Reserve
            // their semantic footprints only, without restoring architecture.
            for(unsigned wing=0;wing<2;++wing)if(Buildings::BathroomFitsGlyph(definition_,level,wing)){
                const auto b=Buildings::BathroomBounds(definition_,wing);
                if(b.right>b.left&&b.back>b.front)
                    toilets.push_back({level,wing,Scene({(b.left+b.right)*.5f,floor,(b.front+b.back)*.5f})});
            }
        }
        if(const auto* lower=plan_.At(-1))for(const auto& r:lower->rooms){
            const auto& b=r.bounds;
            for(float z=b.front+.45f;z<b.back-.35f;z+=.85f)
                for(float x=b.left+.45f/definition_.xScale;x<b.right-.35f/definition_.xScale;x+=.85f/definition_.xScale)
                    basement.push_back(Scene({x,definition_.Elevation(-1),z}));
        }
        if(basement.empty())basement.push_back(Scene({definition_.width*.5f,definition_.Elevation(-1),definition_.depth*.5f}));
        ghosts_.SetAnchors(world,definition_.id,std::move(desks),std::move(meetings),std::move(toilets),std::move(basement));
        ghostGeometryRevision_=geometryRevision_;
    }
    const auto p=Local(head);
    const bool playerNearBuilding=p.x>=-3.f/definition_.xScale&&p.x<=definition_.width+3.f/definition_.xScale&&p.z>=-3.f&&p.z<=definition_.depth+3.f&&p.y>=definition_.Elevation(-1)-3.f&&p.y<=definition_.height+3.f;
    ghosts_.Tick(world,assets,head,playerNearBuilding,now,age,night);
}

void BuildingSession::StreamRoomDecor(WorldRegistry& world,XMFLOAT3 head){
    if(!worktop_)return;
    const auto view=Local(head);
    const auto dist2=[&](Point p){
        const float dx=(p.x-view.x)*definition_.xScale,dy=p.y-view.y,dz=p.z-view.z;
        return dx*dx+dy*dy+dz*dz;
    };
    if(roomDecorViewer_&&forceRoomDecor_.empty()&&
       roomDecorRevision_==publicationRevision_&&
       dist2(*roomDecorViewer_)<.16f)return;
    roomDecorViewer_=view;
    // Residency changes update the list of rooms to publish, but they
    // must NEVER regenerate decorations already resident in unchanged rooms.
    // Only structural geometry changes or an explicit FIX-ROOM request may
    // rebuild an existing room's props.
    const bool rebuild=roomDecorGeometryRevision_!=geometryRevision_;
    if(rebuild)dormantDecor_.clear();
    for(const auto key:forceRoomDecor_)dormantDecor_.erase(key);
    roomDecorRevision_=publicationRevision_;
    roomDecorGeometryRevision_=geometryRevision_;
    constexpr float units=OasisSceneUnitsPerMeter;
    std::unordered_set<uint64_t> keep;
    struct Pending {uint64_t room;size_t first,count;};
    std::vector<Pending> pending;
    std::vector<WorldObject> added;
    for(const auto& sector:sectors_){
        const float floor=definition_.Elevation(sector->level);
        for(const auto& room:sector->rooms){
            if(definition_.urban&&sector->level==0&&room.use==Buildings::Use::Lounge)continue;
            if(!residentRooms_.contains(room.id))continue;
            const auto& b=room.bounds;
            const Point center{(b.left+b.right)*.5f,floor+.7f,(b.front+b.back)*.5f};
            const auto existing=roomDecor_.find(room.id);
            if(existing!=roomDecor_.end()&&!rebuild&&!forceRoomDecor_.contains(room.id)){
                keep.insert(room.id);continue;
            }
            const uint64_t hash=RoomDecorHash(definition_,room);
            // Programme prioritaire puis identite individuelle. An occupied
            // office never silently inherits the sparse/abandoned templates.
            constexpr std::array<size_t,11> officeProfiles{
                0u,1u,2u,3u,8u,9u,10u,11u,12u,13u,14u};
            size_t profile=officeProfiles[size_t(hash%officeProfiles.size())];
            switch(room.use){
            case Buildings::Use::Meeting:profile=7u;break;
            case Buildings::Use::Reception:profile=15u;break;
            case Buildings::Use::Penthouse:profile=2u;break;
            case Buildings::Use::Machine:profile=14u;break;
            case Buildings::Use::Service:profile=4u;break;
            case Buildings::Use::Research:profile=(hash&1ull)?8u:13u;break;
            case Buildings::Use::Lobby:profile=16u;break;
            case Buildings::Use::Shop:profile=17u;break;
            case Buildings::Use::Concierge:profile=18u;break;
            case Buildings::Use::Kitchen:profile=19u;break;
            case Buildings::Use::Gym:profile=20u;break;
            case Buildings::Use::Spa:profile=21u;break;
            case Buildings::Use::Sauna:profile=22u;break;
            case Buildings::Use::Suite:profile=23u;break;
            case Buildings::Use::Lounge:profile=sector->level==0?26u:24u;break;
            case Buildings::Use::Maintenance:profile=25u;break;
            default:break;
            }
            if(sector->level==-1)profile=4u; // server workstations remain authored
            const float roomWidth=(b.right-b.left)*definition_.xScale,roomDepth=b.back-b.front;
            const size_t start=added.size();
            const auto addHero=[&](Mg2Worktop::HeroSlot kind,Point position,float yaw,
                                  bool lit=true,float portalYaw=0.f){
                const auto& hero=worktop_->heroes[size_t(kind)];
                if(hero.parts.empty())return;
                const auto at=CanonicalScene(position);
                const auto emit=[&](const std::vector<WorldObject>& parts,float angle){
                    const float half=angle*.5f;
                    for(auto part:parts){
                        part.current.p=at;
                        part.current.q={0.f,std::sin(half),0.f,std::cos(half)};
                        part.previous=part.current;
                        part.scale={units,units,units};
                        part.tileLayer=int32_t(definition_.id%16384u)*64+sector->level+2;
                        added.push_back(part);
                    }
                };
                emit(lit?hero.parts:worktop_->unlitFixture,yaw);
                if(kind==Mg2Worktop::Door)emit(worktop_->doorFrameParts,portalYaw);
            };
            const auto& heroRecipe=heroRecipes_.at(size_t(sector->level+1)).rooms.at(room.id);
            for(const auto& item:heroRecipe.placements)
                addHero(static_cast<Mg2Worktop::HeroSlot>(item.kind),item.position,item.yaw,item.lit,item.portalYaw);
            auto occupied=heroRecipe.occupied;
            const auto& catalog=worktop_->roomProfiles[profile];
            // Countertop and wall objects are *not* floor decorations.
            // First materialize ground furniture, then bind dependent props
            // to an authoritative support on that already placed furniture.
            struct Countertop {
                float x{},z{},top{},halfX{},halfZ{};
            };
            std::vector<Countertop> tops;
            std::vector<Buildings::Rect> countertopOccupied;
            for(const auto& mount:sector->mounts)if(mount.room==room.id){
                const auto support=mount.support;
                tops.push_back({((support.left+support.right)*.5f-center.x)*definition_.xScale,
                    (support.front+support.back)*.5f-center.z,
                    mount.surface==MountSurface::OfficeDesktop?
                        floor-worktop_->heroes[Mg2Worktop::Desk].lower.y+
                        worktop_->deskSurfaceY:mount.height,
                    (support.right-support.left)*definition_.xScale*.5f,
                    (support.back-support.front)*.5f});
            }
            // The room recipe and physical supports determine its content.
            // MG2 determines representation, never how many props may exist.
            for(unsigned phase=0;phase<2;++phase)
            for(size_t k=0;k<catalog.size();++k){
                const size_t slot=(k+size_t((hash>>32)%catalog.size()))%catalog.size();
                const auto& prop=catalog[slot];
                if((phase==0)!=(prop.mount==Mg2Worktop::RoomMount::Floor))continue;
                uint64_t dice=hash^(uint64_t(slot+1)*0x9e3779b97f4a7c15ull);
                dice^=dice>>30;dice*=0xbf58476d1ce4e5b9ull;
                dice^=dice>>27;dice*=0x94d049bb133111ebull;dice^=dice>>31;
                if(double(uint32_t(dice))/4294967296.0>double(prop.chance))continue;
                const float margin=.18f;
                // Reserve yaw-rotated bounds; no furniture crosses a desk.
                const auto unit=[&](unsigned shift){
                    return float((dice>>shift)&65535ull)/65535.f;
                };
                // Independent, stable micro-variation: collision footprint
                // and mesh are rotated by the same angle.
                const float angle=prop.yawDeg*(Pi/180.f)+(unit(16)-.5f)*.11f;
                const float c=std::cos(angle),s=std::sin(angle);
                float minX=std::numeric_limits<float>::infinity();
                float maxX=-minX,minZ=minX,maxZ=-minX;
                for(float lx:{prop.lower.x,prop.upper.x})
                    for(float lz:{prop.lower.z,prop.upper.z}){
                        const float rx=c*lx+s*lz,rz=-s*lx+c*lz;
                        minX=std::min(minX,rx);maxX=std::max(maxX,rx);
                        minZ=std::min(minZ,rz);maxZ=std::max(maxZ,rz);
                    }
                const float radiusX=std::max(std::abs(minX),std::abs(maxX));
                const float radiusZ=std::max(std::abs(minZ),std::abs(maxZ));
                const float travelX=roomWidth*.5f-radiusX-margin;
                const float travelZ=roomDepth*.5f-radiusZ-margin;
                if(travelX<=0.f||travelZ<=0.f)continue;
                const float x=std::clamp(prop.nx*travelX+(unit(0)-.5f)*.16f,-travelX,travelX);
                const float z=std::clamp(prop.nz*travelZ+(unit(32)-.5f)*.16f,-travelZ,travelZ);
                const Buildings::Rect footprint{x+minX,z+minZ,x+maxX,z+maxZ};
                const auto emitRoomProp=[&](Point at,float yaw){
                    const auto position=CanonicalScene(at);
                    const float halfYaw=yaw*.5f;
                    for(auto part:prop.parts){
                        part.current.p=position;
                        part.current.q={0.f,std::sin(halfYaw),0.f,std::cos(halfYaw)};
                        part.previous=part.current;
                        part.scale={units,units,units};
                        part.tileLayer=int32_t(definition_.id%16384u)*64+sector->level+2;
                        added.push_back(part);
                    }
                };
                if(prop.mount==Mg2Worktop::RoomMount::Countertop){
                    // Real horizontal supports only (building worktops or
                    // previously installed desks, counters, kitchen units).
                    const float childWidth=maxX-minX,childDepth=maxZ-minZ;
                    float best=std::numeric_limits<float>::infinity();
                    Buildings::Rect chosen{};
                    Point anchor{};
                    bool found=false;
                    for(const auto& host:tops){
                        const float freeX=host.halfX-childWidth*.5f-.025f;
                        const float freeZ=host.halfZ-childDepth*.5f-.025f;
                        if(freeX<0.f||freeZ<0.f)continue;
                        const float cx=std::clamp(x,host.x-freeX,host.x+freeX);
                        const float cz=std::clamp(z,host.z-freeZ,host.z+freeZ);
                        const Buildings::Rect test{cx+minX,cz+minZ,cx+maxX,cz+maxZ};
                        if(std::any_of(countertopOccupied.begin(),countertopOccupied.end(),
                            [&](const auto& other){
                                constexpr float gap=.045f;
                                return test.left<other.right+gap&&test.right>other.left-gap&&
                                    test.front<other.back+gap&&test.back>other.front-gap;
                            }))continue;
                        const float dist=(cx-x)*(cx-x)+(cz-z)*(cz-z);
                        if(dist>=best)continue;
                        best=dist;chosen=test;
                        anchor={center.x+cx/definition_.xScale,host.top-prop.lower.y,
                                center.z+cz};
                        found=true;
                    }
                    if(!found)continue; // Missing support, never put a cup on the floor.
                    countertopOccupied.push_back(chosen);
                    emitRoomProp(anchor,angle);
                    continue;
                }
                if(prop.mount==Mg2Worktop::RoomMount::Wall){
                    const auto wanted=Point{center.x+x/definition_.xScale,floor,center.z+z};
                    float best=std::numeric_limits<float>::infinity(),face=0.f;
                    Point anchor{};
                    bool found=false;
                    for(const auto& part:sector->parts){
                        if(part.room!=room.id||part.facade)continue;
                        const auto m=part.material;
                        if(m!=Material::Wall&&!(m>=Material::Sage&&m<=Material::Cherry))
                            continue;
                        const auto& lo=part.bounds.lo,&hi=part.bounds.hi;
                        if(hi.y-lo.y<1.60f)continue;
                        const float sx=(hi.x-lo.x)*definition_.xScale,sz=hi.z-lo.z;
                        Point at{};
                        float yaw{};
                        if(sx<.28f&&sz>maxX-minX+.12f){
                            const float wx=(lo.x+hi.x)*.5f;
                            const float inward=center.x>=wx?1.f:-1.f;
                            at={wx+inward*.045f/definition_.xScale,
                                floor+prop.mountHeight-prop.lower.y,
                                std::clamp(wanted.z,lo.z+(maxX-minX)*.5f,
                                    hi.z-(maxX-minX)*.5f)};
                            yaw=inward>0.f?-Pi*.5f:Pi*.5f;
                        }else if(sz<.28f&&sx>maxX-minX+.12f){
                            const float wz=(lo.z+hi.z)*.5f;
                            const float inward=center.z>=wz?1.f:-1.f;
                            const float offset=(maxX-minX)*.5f/definition_.xScale;
                            at={std::clamp(wanted.x,lo.x+offset,hi.x-offset),
                                floor+prop.mountHeight-prop.lower.y,wz+inward*.045f};
                            yaw=inward>0.f?Pi:0.f;
                        }else continue;
                        const float dx=(at.x-wanted.x)*definition_.xScale;
                        const float dz=at.z-wanted.z;
                        const float dist=dx*dx+dz*dz;
                        if(dist>=best)continue;
                        best=dist;anchor=at;face=yaw;found=true;
                    }
                    if(!found)continue;
                    emitRoomProp(anchor,face);
                    continue;
                }
                if(prop.mount==Mg2Worktop::RoomMount::Service){
                    // Service furniture follows a true duct/pipe in THIS room.
                    // Hall risers are already installed by the service layer.
                    const Buildings::ServiceNode* bestService=nullptr;
                    float best=std::numeric_limits<float>::infinity();
                    for(const auto& service:sector->services){
                        const auto lo=service.bounds.lo,hi=service.bounds.hi;
                        const float cx=(lo.x+hi.x)*.5f,cz=(lo.z+hi.z)*.5f;
                        if(cx<b.left||cx>b.right||cz<b.front||cz>b.back)continue;
                        const float dx=(cx-center.x)*definition_.xScale-x;
                        const float dz=cz-center.z-z;
                        const float dist=dx*dx+dz*dz;
                        if(dist>=best)continue;
                        best=dist;bestService=&service;
                    }
                    if(!bestService)continue;
                    const auto& host=bestService->bounds;
                    const Point at{(host.lo.x+host.hi.x)*.5f,
                        host.lo.y-prop.lower.y+.025f,(host.lo.z+host.hi.z)*.5f};
                    emitRoomProp(at,angle);
                    continue;
                }
                if(std::any_of(occupied.begin(),occupied.end(),[&](const auto& other){
                    constexpr float gap=.12f;
                    return footprint.left<other.right+gap&&footprint.right>other.left-gap&&
                           footprint.front<other.back+gap&&footprint.back>other.front-gap;
                }))continue;
                occupied.push_back(footprint);
                const float localX=center.x+x/definition_.xScale,localZ=center.z+z;
                const float base=floor-prop.lower.y;
                if(prop.providesCountertop)
                    tops.push_back({x,z,base+prop.upper.y,
                        (maxX-minX)*.45f,(maxZ-minZ)*.45f});
                emitRoomProp({localX,base,localZ},angle);
            }
            // Wall-mounted art is selected from the existing 100 original
            // poster designs. Find an actual opaque resident wall rather than
            // placing a rectangle through windows or in open space.
            if(room.use!=Buildings::Use::Machine&&room.use!=Buildings::Use::Service&&
               size_t((hash>>15)&7ull)!=0u){
                const Buildings::Part* host=nullptr;
                bool alongX=false;
                float span=0.f;
                for(const auto& part:sector->parts){
                    if(part.room!=room.id||part.facade)continue;
                    const auto mat=part.material;
                    if(mat!=Material::Wall&&
                       !(mat>=Material::Sage&&mat<=Material::Cherry))continue;
                    const auto& box=part.bounds;
                    if(box.hi.y-box.lo.y<1.4f)continue;
                    const float sizeX=(box.hi.x-box.lo.x)*definition_.xScale;
                    const float sizeZ=box.hi.z-box.lo.z;
                    const bool faceX=sizeX<.28f&&sizeZ>1.25f;
                    const bool faceZ=sizeZ<.28f&&sizeX>1.25f;
                    if(!faceX&&!faceZ)continue;
                    const float length=faceX?sizeZ:sizeX;
                    if(length<=span)continue;
                    span=length;host=&part;alongX=faceX;
                }
                if(host){
                    const auto& box=host->bounds;
                    Point p{(box.lo.x+box.hi.x)*.5f,
                            std::clamp(floor+1.62f,box.lo.y+.55f,box.hi.y-.55f),
                            (box.lo.z+box.hi.z)*.5f};
                    const bool inward=alongX?center.x>=p.x:center.z>=p.z;
                    const float yaw=alongX?(inward?1.570796327f:-1.570796327f):
                                            (inward?0.f:3.141592654f);
                    if(alongX)p.x+=(inward?.05f:-.05f)/definition_.xScale;
                    else p.z+=inward?.05f:-.05f;
                    const unsigned genre=room.use==Buildings::Use::Reception?2u:
                        room.use==Buildings::Use::Research?4u:
                        room.use==Buildings::Use::Penthouse?0u:
                        unsigned((hash>>23)%5ull);
                    const unsigned count=(room.use==Buildings::Use::Reception||
                        room.use==Buildings::Use::Meeting)&&span>3.2f?2u:1u;
                    for(unsigned j=0;j<count;++j){
                        const unsigned id=5u*unsigned(((hash>>32)+j*7u+
                            uint64_t(sector->level+2)*3u)%20ull)+genre;
                        const auto& poster=worktop_->posterParts[id];
                        if(poster.size()!=2u)continue;
                        Point at=p;
                        if(count==2u){
                            const float side=j==0?-.55f:.55f;
                            if(alongX)at.z+=side;
                            else at.x+=side/definition_.xScale;
                        }
                        const auto position=CanonicalScene(at);
                        for(auto part:poster){
                            part.current.p=position;
                            part.current.q={0.f,std::sin(yaw*.5f),0.f,std::cos(yaw*.5f)};
                            part.previous=part.current;
                            part.scale={units,units,units};
                            part.tileLayer=int32_t(definition_.id%16384u)*64+sector->level+2;
                            added.push_back(part);
                        }
                    }
                }
            }
            if(added.size()!=start)pending.push_back({room.id,start,added.size()-start});
        }
        // Corridors, washrooms and exposed technical services are outside
        // sector->rooms. They must share the exact same resident dressing
        // lifecycle rather than leave their original prism proxies in view.
        const uint64_t hallKey=HallDecorKey(definition_.id,sector->level);
        // Corridors and bathrooms follow the same visible-floor residency
        // as their rooms. Roof equipment belongs to the real exterior.
        const bool hallResident=sector->level==definition_.floors-1||
            std::ranges::any_of(sector->rooms,[&](const auto& room){
                return residentRooms_.contains(room.id);
            })||forceRoomDecor_.contains(hallKey);
        const auto existingHall=roomDecor_.find(hallKey);
        if(!hallResident){
            // An offscreen floor's prior hall assets are retired below.
        }else if(existingHall!=roomDecor_.end()&&!rebuild&&!forceRoomDecor_.contains(hallKey)){
            keep.insert(hallKey);
        }else{
            const size_t hallStart=added.size();
            const auto hallHero=[&](Mg2Worktop::HeroSlot kind,Point p,float yaw,
                                   bool lit=true,float portalYaw=0.f){
                const auto& source=worktop_->heroes[size_t(kind)];
                if(source.parts.empty())return;
                const auto& models=kind==Mg2Worktop::CeilingFixture&&!lit?
                    worktop_->unlitFixture:source.parts;
                const auto at=CanonicalScene(p);
                const auto emit=[&](const std::vector<WorldObject>& parts,float angle){
                    const float half=angle*.5f;
                    for(auto part:parts){
                        part.current.p=at;
                        part.current.q={0.f,std::sin(half),0.f,std::cos(half)};
                        part.previous=part.current;
                        part.scale={units,units,units};
                        part.tileLayer=int32_t(definition_.id%16384u)*64+sector->level+2;
                        added.push_back(part);
                    }
                };
                emit(models,yaw);
                if(kind==Mg2Worktop::Door)emit(worktop_->doorFrameParts,portalYaw);
            };
            // Place the actual PBR-ready HVAC meshes over their geometry
            // source's stable roof pads, not in a synthetic room coordinate.
            if(sector->level==definition_.floors-1&&!worktop_->rooftopHvac.empty()){
                const float roof=definition_.Elevation(definition_.floors)+.265f;
                for(unsigned wing=0;wing<2u;++wing){
                    const float x=wing?definition_.width-2.75f:9.44f;
                    const Point anchor{x,roof,12.f};
                    const auto at=CanonicalScene(anchor);
                    for(auto part:worktop_->rooftopHvac){
                        part.current.p=at;
                        part.current.q={0.f,0.f,0.f,1.f};
                        part.previous=part.current;
                        part.scale={units,units,units};
                        part.tileLayer=int32_t(definition_.id%16384u)*64+sector->level+2;
                        added.push_back(part);
                    }
                }
            }
            for(const auto& item:heroRecipes_.at(size_t(sector->level+1)).hall)
                hallHero(static_cast<Mg2Worktop::HeroSlot>(item.kind),item.position,item.yaw,item.lit,item.portalYaw);
            if(added.size()!=hallStart)
                pending.push_back({hallKey,hallStart,added.size()-hallStart});
        }
    }
    std::vector<uint64_t> removed;
    for(auto it=roomDecor_.begin();it!=roomDecor_.end();){
        if(keep.contains(it->first)){++it;continue;}
        if(!rebuild&&!forceRoomDecor_.contains(it->first)){
            auto& tokens=dormantDecor_[it->first];
            tokens.clear();
            for(const auto handle:it->second.handles)tokens.push_back(world.IdentityForDormancy(handle));
        }
        removed.insert(removed.end(),it->second.handles.begin(),it->second.handles.end());
        it=roomDecor_.erase(it);
    }
    if(removed.empty()&&added.empty()){
        forceRoomDecor_.clear();
        return;
    }
    const std::vector<WorldRegistry::Change> changes;
    std::vector<WorldRegistry::RouteIdentity> revived(added.size());
    for(const auto& item:pending){
        const auto old=dormantDecor_.find(item.room);
        if(old==dormantDecor_.end())continue;
        if(old->second.size()==item.count)
            std::copy(old->second.begin(),old->second.end(),revived.begin()+item.first);
        dormantDecor_.erase(old);
    }
    std::vector<Pose> canonical;
    PlaceDecorBatch(added,canonical);
    const auto handles=world.ApplyBatch(changes,removed,added,{},revived,true);
    RememberDecor(removed,handles,canonical);
    for(const auto& item:pending){
        RoomDecorResident state;
        state.handles.assign(handles.begin()+item.first,handles.begin()+item.first+item.count);
        roomDecor_.emplace(item.room,std::move(state));
    }
    if(!forceRoomDecor_.empty())status_="FIX-ROOM APPLIQUE";
    forceRoomDecor_.clear();
}

void BuildingSession::StreamWorktops(WorldRegistry& world,XMFLOAT3 head){
    if(!worktop_)return;
    StreamRoomDecor(world,head);
    const auto view=Local(head);
    const auto distanceSquared=[&](Point point){
        const float x=(view.x-point.x)*definition_.xScale,y=view.y-point.y,z=view.z-point.z;
        return x*x+y*y+z*z;
    };
    if(worktopViewer_&&worktopRevision_==publicationRevision_&&distanceSquared(*worktopViewer_)<.16f)
        return;
    worktopViewer_=view;
    const bool geometryChanged=worktopRevision_!=publicationRevision_;
    worktopRevision_=publicationRevision_;
    struct PendingWorktop {WorktopResident item;size_t first,count;};
    std::unordered_set<uint64_t> keep;
    std::vector<PendingWorktop> pending;
    std::vector<WorldObject> added;
    constexpr float units=OasisSceneUnitsPerMeter;
    for(const auto& sector:sectors_){
        for(const auto& source:sector->mounts){
            // Basement offices have a single explicitly mounted sysadmin
            // workstation. Never leave props floating above a hidden old desk.
            if(sector->level==-1)continue;
            const auto mount=WorktopSupport(source,sector->level);
            if(!mount)continue;
            const auto old=worktops_.find(mount->host);
            if(old!=worktops_.end()&&old->second.mount==*mount){
                keep.insert(mount->host);
                continue;
            }
            const auto layout=FitWorktop(*worktop_,*mount,definition_.xScale);
            if(layout.parts.empty())continue;
            pending.push_back({{*mount,sector->level,{},layout.keyboards},added.size(),layout.parts.size()});
            const auto& bounds=mount->support;
            const auto position=CanonicalScene({(bounds.left+bounds.right)*.5f,mount->height,
                                       (bounds.front+bounds.back)*.5f});
            for(auto part:layout.parts){
                part.current.p=Add(position,Scale(part.current.p,units));
                part.previous=part.current;
                part.scale={units,units,units};
                part.tileLayer=int32_t(definition_.id%16384u)*64+sector->level+2;
                added.push_back(part);
            }
        }
    }
    std::vector<WorldRegistry::Change> changes;
    std::vector<uint64_t> removed;
    auto showPlaceholder=[&](const WorktopResident& item,bool visible){
        const auto part=resident_.find(item.mount.detailPlaceholder);
        if(part==resident_.end())return;
        auto object=Visual(part->second.part,item.level);
        object.enabled=visible&&!heroDeskProxyIds_.contains(item.mount.detailPlaceholder);
        changes.push_back({part->second.handle,object});
    };
    for(auto it=worktops_.begin();it!=worktops_.end();){
        const auto& item=it->second;
        if(keep.contains(it->first)){
            if(geometryChanged)showPlaceholder(item,false);
            ++it;
        }else{
            showPlaceholder(item,true);
            auto& asleep=dormantWorktops_[it->first];
            asleep.mount=item.mount;asleep.routes.clear();
            for(const auto handle:item.handles)asleep.routes.push_back(world.IdentityForDormancy(handle));
            removed.insert(removed.end(),item.handles.begin(),item.handles.end());
            it=worktops_.erase(it);
        }
    }
    for(const auto& entry:pending)showPlaceholder(entry.item,false);
    if(changes.empty()&&removed.empty()&&added.empty())return;
    std::vector<WorldRegistry::RouteIdentity> revived(added.size());
    for(const auto& entry:pending){
        const auto old=dormantWorktops_.find(entry.item.mount.host);
        if(old==dormantWorktops_.end())continue;
        if(old->second.mount==entry.item.mount&&old->second.routes.size()==entry.count)
            std::copy(old->second.routes.begin(),old->second.routes.end(),revived.begin()+entry.first);
        dormantWorktops_.erase(old);
    }
    std::vector<Pose> canonical;
    PlaceDecorBatch(added,canonical);
    const auto handles=world.ApplyBatch(changes,removed,added,{},revived,true);
    RememberDecor(removed,handles,canonical);
    for(auto& entry:pending){
        const auto first=handles.begin()+entry.first;
        entry.item.handles.assign(first,first+entry.count);
        if(worktop_->pcIdleMaterial!=Invalid&&entry.item.mount.surface==MountSurface::OfficeDesktop){
            const WorldObject* screen=nullptr;const WorldObject* mouse=nullptr;size_t screenIndex=0,mouseIndex=0;
            for(size_t i=0;i<entry.count;++i){
                const auto& part=added[entry.first+i];
                if(part.material==worktop_->pcIdleMaterial){screen=&part;screenIndex=i;}
                if(part.mesh==worktop_->pcMouseMesh){mouse=&part;mouseIndex=i;}
            }
            const auto& roomRecipes=heroRecipes_.at(size_t(entry.item.level+1)).rooms;
            const auto recipe=roomRecipes.find(entry.item.mount.room);
            // The CRT is the workstation. Optional dressing (mouse or
            // chair) must never determine whether it can be interacted with.
            if(screen){
                const auto& bounds=entry.item.mount.support;
                const float midX=(bounds.left+bounds.right)*.5f,midZ=(bounds.front+bounds.back)*.5f;
                const float side=worktop_->screenSideZ>=0.f?1.f:-1.f;
                const auto point=[](const WorldObject& o,XMFLOAT3 local){
                    return TransformPoint({local.x*o.scale.x,local.y*o.scale.y,local.z*o.scale.z},Matrix(o.current));
                };
                OfficePcStation pc{};pc.building=definition_.id;pc.host=entry.item.mount.host;
                pc.screen=point(*screen,worktop_->pcScreenCenter);
                const auto screenLocal=Local(pc.screen);
                const float floor=definition_.Elevation(entry.item.level);
                // Center the seated view on the CRT, on the operator side
                // of the desk. Use the chair's depth if it is suitable, not
                // its randomized lateral position or orientation.
                float seatZ=midZ-side*worktop_->seatDistance;
                float best=1.5f;
                if(recipe!=roomRecipes.end())for(const auto& h:recipe->second.placements){
                    if(h.kind!=Mg2Worktop::OfficeChair||(midZ-h.position.z)*side<.20f||
                       (screenLocal.z-h.position.z)*side<.45f)continue;
                    const float d=std::hypot((h.position.x-midX)*definition_.xScale,h.position.z-midZ);
                    if(d<best){best=d;seatZ=h.position.z;}
                }
                // Never put the eye inside the glass, even if the layout
                // solver moved the monitor toward the front of the desk.
                const float eyeDistance=std::clamp((screenLocal.z-seatZ)*side,.55f,.95f);
                seatZ=screenLocal.z-side*eyeDistance;
                const float seatX=screenLocal.x;
                pc.chair=Scene({seatX,floor+.78f,seatZ});
                pc.eye=Scene({seatX,floor+1.18f,seatZ});
                pc.forward=PlaceDirection({0,0,side});
                pc.mouse=mouse?point(*mouse,worktop_->pcMouseGrip):
                    Scene({midX+.20f/definition_.xScale,entry.item.mount.height+.027f,midZ-side*.15f});
                entry.item.pc=pc;entry.item.screenHandle=handles[entry.first+screenIndex];
                entry.item.screenObject=*screen;
                if(mouse){entry.item.mouseHandle=handles[entry.first+mouseIndex];entry.item.mouseObject=*mouse;}
                if(pc.host==awakePcHost_){
                    auto active=*screen;active.material=worktop_->pcAwakeMaterial;
                    world.Update(entry.item.screenHandle,active);
                }
            }
        }
        const auto key=entry.item.mount.host;
        worktops_.emplace(key,std::move(entry.item));
    }
}
std::optional<OfficePcStation> BuildingSession::NearbyPc(XMFLOAT3 head)const{
    constexpr float units=OasisSceneUnitsPerMeter;
    const auto local=Local(head);
    std::optional<OfficePcStation> found;float best=2.0f*units;
    for(const auto& [id,desk]:worktops_)if(desk.pc){
        // Select from the current room and floor, including level zero.
        // No controller pose, collision with furniture, or gaze gate.
        const float floor=definition_.Elevation(desk.level);
        if(local.y<floor-.05f||local.y>=definition_.Elevation(desk.level+1))continue;
        const auto& rooms=sectors_.at(size_t(desk.level+1))->rooms;
        const auto room=std::find_if(rooms.begin(),rooms.end(),[&](const auto& r){return r.id==desk.mount.room;});
        if(room!=rooms.end()&&!In(local.x,local.z,room->bounds))continue;
        const auto& pc=*desk.pc;
        const float d=std::min(std::hypot(head.x-pc.screen.x,head.z-pc.screen.z),
                               std::hypot(head.x-pc.eye.x,head.z-pc.eye.z));
        if(d<best||(found&&d==best&&pc.host<found->host)){best=d;found=pc;}
    }
    return found;
}
bool BuildingSession::SetPcScreen(WorldRegistry& world,uint64_t host,bool awake){
    if(awake)awakePcHost_=host;
    else if(awakePcHost_==host)awakePcHost_=0;
    const auto it=worktops_.find(host);
    if(it==worktops_.end()||!it->second.pc||!worktop_)return false;
    auto screen=it->second.screenObject;
    screen.material=awake?worktop_->pcAwakeMaterial:worktop_->pcIdleMaterial;
    return world.Update(it->second.screenHandle,screen);
}
void BuildingSession::MovePcMouse(WorldRegistry& world,uint64_t host,XMFLOAT3 offset){
    const auto it=worktops_.find(host);
    if(it==worktops_.end()||!it->second.mouseHandle)return;
    auto& desk=it->second;
    if(Length(Sub(offset,desk.mouseOffset))<.0005f)return;
    auto mouse=desk.mouseObject;
    mouse.current.p=Add(mouse.current.p,offset);
    if(world.Update(desk.mouseHandle,mouse))desk.mouseOffset=offset;
}
size_t BuildingSession::ResidentKeyboards()const{
    size_t count=0;
    for(const auto& entry:worktops_)count+=entry.second.keyboards;
    return count;
}
void BuildingSession::AppendLights(std::vector<SceneLight>& lights,uint32_t beaconStep)const{
    constexpr float units=OasisSceneUnitsPerMeter;
    for(const auto& sector:sectors_)for(size_t i=0;i<sector->lights.size();++i){
        const auto& source=sector->lights[i];
        if(!resident_.contains(source.liveHost?source.liveHost:source.host))continue;
        const auto [lo,hi]=source.room;
        SceneLight light{};
        light.position=Scene(source.position);
        light.direction=Scale({(hi.x-lo.x)*definition_.xScale*.5f,source.position.y-lo.y,
            (hi.z-lo.z)*.5f},units);
        light.outerCos=(hi.y-source.position.y)*units;
        light.radius=Length(light.direction)*1.40f;
        switch(source.lens){
        case Material::LampRed:light.color={1.f,.44f,.37f};light.power=15.2700537f;break;
        case Material::LampAmber:light.color={1.f,.76f,.55f};light.power=24.6017532f;break;
        default:light.color={1.f,.96f,.90f};light.power=25.4500895f;break;
        }
        if(source.lens==Material::LampAmber&&
           source.position.y>definition_.Elevation(definition_.floors)){
            // The four rooftop corners chase in sequence, using a light-only
            // update; never invalidate the sphere geometry cache to flash.
            light.power=((uint32_t(i)+beaconStep)%4u)==0u?97.5586764f:0.848336316f;
            light.radius*=1.45f;
        }
        light.flags=BuildingLightFlag;
        if(ghosts_.AffectsLight(light.position,light.direction,PlacementYaw(),light.outerCos))light.flags|=OASIS_LIGHT_GHOST_OCCLUSION;
        // Room-light GPU contract: innerCos is yaw for BuildingLightFlag only.
        light.innerCos=PlacementYaw();
        light.id=0x71000000u+((uint32_t(definition_.id)&0xfffu)<<12u)+
            uint32_t(sector->level+1)*64u+uint32_t(i);
        lights.push_back(light);
    }
}
void BuildingSession::Publish(WorldRegistry& world,std::span<const Sector* const> sectors,bool replace){
    std::unordered_set<uint64_t> keep;
    std::vector<uint64_t> removed;
    std::vector<WorldRegistry::Change> changes;
    std::vector<std::pair<Part,int>> added;
    std::vector<WorldObject> visuals;
    std::vector<WorldRegistry::RouteIdentity> revived;
    for(const auto* sector:sectors)for(const auto& part:sector->parts){
        if(!RoomResident(part))continue;
        if(!keep.insert(part.id).second)Fail("Duplicate building component identity");
        const auto i=resident_.find(part.id);
        if(i==resident_.end()){
            visuals.push_back(Visual(part,sector->level));
            added.emplace_back(part,sector->level);
            const auto asleep=dormantParts_.find(part.id);
            if(asleep==dormantParts_.end())revived.push_back({});
            else{
                revived.push_back(asleep->second);
                dormantParts_.erase(asleep);
            }
        }else if(i->second.part!=part){
            const auto& old=i->second.part;
            if((part.id&0xf0000000u)==0x80000000u&&
               (old.source!=part.source||old.bounds!=part.bounds))
                Fail("Overlapping building fragment identities");
            changes.push_back({i->second.handle,Visual(part,sector->level)});
            i->second.part=part;
        }
    }
    if(replace)for(const auto* sector:sectors){
        for(const auto& part:sectors_.at(size_t(sector->level+1))->parts){
            if(keep.contains(part.id))continue;
            const auto i=resident_.find(part.id);
            if(i==resident_.end())continue;
            if(sector==sectors_.at(size_t(sector->level+1)).get()&&part.room)
                dormantParts_.insert_or_assign(part.id,world.IdentityForDormancy(i->second.handle));
            partByRenderId_.erase(world.RenderId(i->second.handle));
            removed.push_back(i->second.handle);
            resident_.erase(i);
        }
    }
    const auto handles=world.ApplyBatch(changes,removed,visuals,{},revived,true);
    for(size_t i=0;i<handles.size();++i){
        const auto& part=added[i].first;
        resident_.emplace(part.id,Resident{part,handles[i]});
        partByRenderId_.emplace(world.RenderId(handles[i]),added[i].first.id);
    }
}
void BuildingSession::FixRoom(Target target){
    if(!worktop_||!target.inside||target.level<-1||target.level>=definition_.floors){
        status_="HORS EDIFICE";
        return;
    }
    if(Busy()){status_="TRAVAIL EN COURS";return;}
    uint64_t key=HallDecorKey(definition_.id,target.level);
    // Actual room IDs are selected directly; stairs, circulation and
    // washrooms share their stable hall/utility decoration host.
    const auto& sector=*sectors_.at(size_t(target.level+1));
    for(const auto& room:sector.rooms)
        if(room.id==target.room){key=room.id;break;}
    forceRoomDecor_.insert(key);
    roomDecorViewer_.reset(); // bypass normal near-camera residency throttling
    status_="FIX-ROOM DEMANDE";
    char message[200];
    std::snprintf(message,sizeof(message),
        "mg2_fix_room request building=%llu level=%d target=%llu host=%llu\r\n",
        static_cast<unsigned long long>(definition_.id),target.level,
        static_cast<unsigned long long>(target.room),
        static_cast<unsigned long long>(key));
    DiagnosticLine(message);
}
void BuildingSession::Request(Command command){
    if(definition_.urbanRecipe){status_="RECETTE URBAINE";return;}
    if(Busy()){status_="TRAVAIL EN COURS";return;}
    if(unsaved_){
        status_="SAUVEGARDE";
        saving_=std::async(std::launch::async,[path=savePath_,d=definition_,p=plan_]{return Save(path,d,p);});
        return;
    }
    status_="PREPARATION";
    job_=std::async(std::launch::async,[d=definition_,p=plan_,command]() mutable{
        Candidate result;
        result.changed=Apply(d,p,command,result.status);
        if(result.changed&&command.action==Action::Regenerate){
            const bool all=command.scope==Scope::Building;
            BuildLevels(d,p,all?-1:command.target.level,all?d.floors:command.target.level+1,
                        result.sectors,result.sources);
        }
        result.plan=std::move(p);
        return result;
    });
}
const Buildings::Joint* BuildingSession::Inspect(const Pose& aim)const{
    const auto origin=Local(aim.p);
    auto forward=Sub(Transform({0,0,1},aim),aim.p);
    if(dispersed_){forward=Scale(UnplaceDirection(forward),1.f/OasisSceneUnitsPerMeter);forward.x/=definition_.xScale;}
    const std::array p{origin.x,origin.y,origin.z};
    const std::array direction{forward.x,forward.y,forward.z};
    float nearest=4.f;
    const Joint* result=nullptr;
    for(const auto& sector:sectors_){
        if(definition_.Elevation(sector->level)>origin.y+4.f||
           definition_.Elevation(sector->level+1)<origin.y-4.f)continue;
        for(const auto& joint:sector->joints){
            const auto& b=joint.seam;
            const std::array lower{b.lo.x-.09f,b.lo.y,b.lo.z-.09f},upper{b.hi.x+.09f,b.hi.y,b.hi.z+.09f};
            float entry=0.f,exit=nearest;
            for(size_t axis=0;axis<3&&exit>=entry;++axis){
                if(std::abs(direction[axis])<1.e-6f){
                    if(p[axis]<lower[axis]||p[axis]>upper[axis])exit=-1.f;
                }else{
                    const auto a=(lower[axis]-p[axis])/direction[axis];
                    const auto z=(upper[axis]-p[axis])/direction[axis];
                    entry=std::max(entry,std::min(a,z));exit=std::min(exit,std::max(a,z));
                }
            }
            if(exit>=entry&&entry<nearest){nearest=entry;result=&joint;}
        }
    }
    return result;
}
size_t BuildingSession::JointCount(JointKind kind)const{
    size_t count=0;
    for(const auto& sector:sectors_)
        for(const auto& joint:sector->joints)
            if(joint.kind==kind&&!joint.approved)++count;
    return count;
}
void BuildingSession::Repair(uint64_t id,JointKind kind,PatchQuality quality,uint64_t revision){
    if(Busy()||unsaved_)return;
    if(revision!=plan_.revision){status_="CIBLE PERIMEE";return;}
    const auto index=size_t(kind);
    if(index>=plan_.jointRepairs.size()||plan_.jointRepairs[index]){
        status_="JOINT CANNE";return;
    }
    bool found=false;
    for(const auto& sector:sectors_)
        for(const auto& joint:sector->joints)
            found|=joint.id==id&&joint.kind==kind&&!joint.approved;
    if(!found){status_="CIBLE PERIMEE";return;}
    status_="PREPARATION";
    job_=std::async(std::launch::async,[d=definition_,p=plan_,index,quality]() mutable{
        p.jointRepairs[index]=uint8_t(quality);
        ++p.revision;
        Candidate result{std::move(p),{},"JOINTS CANNES",true,false,{}};
        BuildLevels(d,result.plan,-1,d.floors,result.sectors,result.sources);
        return result;
    });
}
void BuildingSession::Tick(WorldRegistry& world,XMFLOAT3 head,float dt,
                           XMFLOAT3 forward,float farMeters,std::optional<XMFLOAT3> bodyReference){
    AdvanceLifts(world,dt);
    PrepareRooms(world,head,head,forward,farMeters);
    const auto ready=[](const auto& f){return f.valid()&&f.wait_for(std::chrono::seconds(0))==std::future_status::ready;};
    if(ready(saving_)){
        try{unsaved_=!saving_.get();}catch(...){unsaved_=true;}
        status_=unsaved_?"SAUVEGARDE ECHEC":savedStatus_;
    }
    if(ready(job_)){
        try{candidate_=job_.get();}
        catch(...){
            breaches_.insert(breaches_.begin(),activeBreaches_.begin(),activeBreaches_.end());
            activeBreaches_.clear();
            status_="GENERATION ECHEC";
            return;
        }
    }
    if(!candidate_){StartBreach();return;}
    auto& next=*candidate_;
    if(!next.changed){status_=next.status;activeBreaches_.clear();candidate_.reset();return;}
    auto feet=Local(bodyReference.value_or(head));feet.y-=EyeHeight;
    for(const auto& sector:next.sectors){
        if(next.onlyRemoves)break;
        if(std::abs(definition_.Elevation(sector.level)-feet.y)>4.f)continue;
        for(const auto& part:sector.parts){
            const auto old=resident_.find(part.id);
            if((old==resident_.end()||old->second.part!=part)&&Blocks(feet,EyeHeight+.18f,part,definition_.xScale)){
                status_="ZONE OCCUPEE";
                return;
            }
        }
    }
    if(!next.sectors.empty()){
        // Geometry edits invalidate dormant placement recipes. Live IDs
        // remain subject to the existing exact source/damage checks.
        dormantParts_.clear();
        dormantDecor_.clear();
        dormantWorktops_.clear();
        std::vector<const Sector*> changed;
        changed.reserve(next.sectors.size());
        for(const auto& sector:next.sectors)changed.push_back(&sector);
        if(worktop_){
            for(const auto& sector:next.sectors)
                heroRecipes_.at(size_t(sector.level+1))=BuildHeroRecipe(sector);
        }
        Publish(world,changed,true);
        for(size_t i=0;i<next.sectors.size();++i){
            auto& sector=next.sectors[i];
            const auto index=size_t(sector.level+1);
            if(!next.sources.empty())sources_.at(index)=std::move(next.sources[i]);
            sectors_.at(index)=std::make_shared<Sector>(std::move(sector));
        }
        ++geometryRevision_;
        ++publicationRevision_;
        PrepareRooms(world,head,head);
    }
    plan_=std::move(next.plan);
    savedStatus_=std::move(next.status);
    activeBreaches_.clear();
    candidate_.reset();
    status_="SAUVEGARDE";
    saving_=std::async(std::launch::async,[path=savePath_,d=definition_,p=plan_]{return Save(path,d,p);});
}
void BuildingSession::PublishMoving(WorldRegistry& world){
    movingParts_.clear();
    uint64_t id=(definition_.id<<32)|0xff000000u;
    for(unsigned bank=0;bank<lifts_.size();++bank){
        const auto& lift=lifts_[bank];
        const auto r=Shafts[bank];
        const float y=lift.height,mid=(r.left+r.right)*.5f;
        auto add=[&](Box box,Material material){movingParts_.push_back({++id,box,material,true});};
        add({{r.left+.135f,y-.16f,r.front+.04f},{r.right-.135f,y,r.back-.135f}},Material::Floor);
        add({{r.left+.14f,y,r.back-.25f},{r.right-.14f,y+2.34f,r.back-.14f}},Material::Metal);
        add({{r.left+.14f,y+2.34f,r.front+.10f},{r.right-.14f,y+2.43f,r.back-.14f}},Material::Lamp);
        for(int level=-1;level<definition_.floors;++level){
            if(!LiftLanding(definition_,bank,level))continue;
            const float v=definition_.Elevation(level);
            const float slide=level==lift.stop?.68f*lift.door:0.f;
            add({{mid-.71f-slide,v,r.front+.014f},{mid-slide,v+2.12f,r.front+.095f}},Material::Metal);
            add({{mid+slide,v,r.front+.014f},{mid+.71f+slide,v+2.12f,r.front+.095f}},Material::Metal);
        }
    }
    for(const auto& p:movingParts_){
        auto found=resident_.find(p.id);
        if(found==resident_.end())resident_.emplace(p.id,Resident{p,world.Create(Visual(p,definition_.floors))});
        else if(found->second.part!=p){
            world.Update(found->second.handle,Visual(p,definition_.floors));
            found->second.part=p;
        }
    }
}
void BuildingSession::AdvanceLifts(WorldRegistry& world,float dt){
    bool dirty=false;
    for(auto& lift:lifts_){
        if(!lift.phase)continue;
        dirty=true;
        if(lift.phase==1){
            lift.door=std::max(0.f,lift.door-2.5f*dt);
            if(lift.door==0)lift.phase=2;
        }else if(lift.phase==2){
            const float target=definition_.Elevation(lift.destination);
            lift.height+=std::clamp(target-lift.height,-4.5f*dt,4.5f*dt);
            if(std::abs(target-lift.height)<.001f){
                lift.height=target;
                lift.stop=lift.destination;lift.phase=3;
            }
        }else{
            lift.door=std::min(1.f,lift.door+2.5f*dt);
            if(lift.door==1.f)lift.phase=0;
        }
    }
    if(dirty)PublishMoving(world);
}
void BuildingSession::RequestLift(XMFLOAT3 head,int direction){
    if(definition_.urbanRecipe)return;
    auto p=Local(head);p.y-=EyeHeight;
    const int level=std::clamp(int(std::floor((p.y+.17f)*definition_.floors/definition_.height)),-1,definition_.floors-1);
    for(unsigned i=0;i<lifts_.size();++i){
        const auto r=Shafts[i];
        auto& lift=lifts_[i];
        if(!In(p.x,p.z,{r.left-.32f,r.front-1.30f,r.right+.32f,r.back})||
           lift.phase||!LiftLanding(definition_,i,level))continue;
        if(In(p.x,p.z,r)&&p.z>=r.front+.36f&&lift.stop==level&&lift.door>.8f){
            for(int n=level+direction;n>=-1&&n<definition_.floors;n+=direction)
                if(LiftLanding(definition_,i,n)){
                    lift.destination=n;lift.phase=1;return;
                }
        }else if(lift.stop!=level){
            lift.destination=level;lift.phase=1;return;
        }else{
            lift.phase=3;return;
        }
    }
}
bool BuildingSession::Clear(Point feet,float height)const{
    const auto x=Radius/definition_.xScale;
    const Box query{{feet.x-x,feet.y,feet.z-Radius},{feet.x+x,feet.y+height,feet.z+Radius}};
    for(const auto& sector:sectors_)
        if(VisitParts(*sector,[&](const Box& b){return Overlaps(b,query);},
            [&](const Part& part){return RoomResident(part)&&Blocks(feet,height,part,definition_.xScale);}))return false;
    for(const auto& part:movingParts_)if(Blocks(feet,height,part,definition_.xScale))return false;
    return true;
}
float BuildingSession::Support(Point p,float bottom,float top,bool floorsOnly)const{
    float best=-std::numeric_limits<float>::infinity();
    // The floor of a crater can be well below the original grade.
    if(ground_&&bottom<=.40f)if(const auto ground=ground_->Height(Scene(p))){
        const float localY=(*ground-PlacementOrigin().y)/OasisSceneUnitsPerMeter;
        if(localY>=bottom&&localY<=top)best=localY;
    }
    auto check=[&](const Part& part){
        const auto& box=part.bounds;
        const float y=box.hi.y;
        if(floorsOnly&&((part.material!=Material::Concrete&&part.material!=Material::Metal)||
           (box.hi.x-box.lo.x)*definition_.xScale<.55f||box.hi.z-box.lo.z<.24f))return;
        if(part.solid&&y>=bottom&&y<=top&&y>best&&RoomResident(part)&&HorizontalOverlap(p,box,definition_.xScale))best=y;
    };
    const auto x=Radius/definition_.xScale;
    const Box query{{p.x-x,bottom,p.z-Radius},{p.x+x,top,p.z+Radius}};
    for(const auto& sector:sectors_)
        VisitParts(*sector,[&](const Box& b){return Overlaps(b,query);},
            [&](const Part& part){check(part);return false;});
    for(const auto& part:movingParts_)check(part);
    return best;
}
void BuildingSession::ContinueWalk(const BuildingSession* previous){
    grounded_=previous&&previous->grounded_;
    fallSpeed_=previous?previous->fallSpeed_:0.f;
    riding_=-1;
}
bool BuildingSession::ClearVrHeight(XMFLOAT3 nominal,float clearance)const{
    auto feet=Local(nominal);feet.y-=EyeHeight;
    return Clear(feet,std::clamp(clearance,.40f,EyeHeight+.13f));
}
std::optional<XMFLOAT3> BuildingSession::FindVrFloor(XMFLOAT3 head)const{
    const auto local=Local(head);
    // Search at the current XZ first, then around it if the rig is in a wall.
    // Reject floors whose standing capsule overlaps geometry, including doors.
    const auto onFloor=[&](Point point)->std::optional<XMFLOAT3>{
        // A solid top at eye height bounds how far a return can move upward.
        float top=point.y-EyeHeight+.24f;
        const float bottom=std::min(-19.f,point.y-3.f);
        while(top>=bottom){
            const float floor=Support(point,bottom,top,true);
            if(!std::isfinite(floor))break;
            point.y=floor;
            if(Clear(point,EyeHeight+.13f))return Scene({point.x,floor+EyeHeight,point.z});
            top=floor-.001f;
        }
        return {};
    };
    if(auto floor=onFloor(local))return floor;
    for(float radius:{.40f,.85f,1.35f})
        for(unsigned i=0;i<8;++i){
            const float angle=float(i)*2.f*Pi/8.f;
            if(auto floor=onFloor({local.x+radius*std::cos(angle)/definition_.xScale,
                                   local.y,local.z+radius*std::sin(angle)}))return floor;
        }
    return {};
}
XMFLOAT3 BuildingSession::Move(XMFLOAT3 previous,XMFLOAT3 proposed,double elapsed,bool gravity,bool reset,float clearance){
    const float bodyClearance=std::clamp(clearance,.40f,EyeHeight+.13f);
    const auto a=Local(previous),b=Local(proposed);
    if(reset){
        ContinueWalk(nullptr);
        if(!gravity)return proposed;
        const float foot=b.y-EyeHeight;
        const float floor=Support(b,foot-.35f,foot+.23f);
        if(!std::isfinite(floor))return proposed;
        grounded_=true;
        return Scene({b.x,floor+EyeHeight,b.z});
    }
    if(!gravity){fallSpeed_=0;grounded_=false;riding_=-1;return proposed;}
    Point p{a.x,a.y-EyeHeight,a.z};
    if(!definition_.urbanRecipe&&riding_>=0)p.y=lifts_[size_t(riding_)].height;
    const float dt=float(std::clamp(elapsed,0.,.08));
    const auto down=ground_?UnplaceDirection(ground_->Down(previous)):XMFLOAT3{0,-1,0};
    const float fall=std::min(12.f,fallSpeed_+9.81f*dt)*dt;
    const float drift=grounded_?0.f:fall;
    const float dx=b.x-a.x+down.x*drift/definition_.xScale,dz=b.z-a.z+down.z*drift;
    const int steps=std::clamp(int(std::ceil(std::hypot(dx,dz)/.10f)),1,64);
    for(int n=0;n<steps;++n){
        auto move=[&](float x,float z){
            Point trial{p.x+x,p.y,p.z+z};
            if(grounded_){
                const float level=Support(trial,p.y-.19f,p.y+.23f);
                if(std::isfinite(level)){
                    Point supported{trial.x,level,trial.z};
                    if(Clear(supported,bodyClearance)){p=supported;return;}
                }
            }
            if(Clear(trial,bodyClearance))p=trial;
        };
        move(dx/steps,0);move(0,dz/steps);
    }
    fallSpeed_=std::min(12.f,fallSpeed_+9.81f*dt);
    const float reach=std::max(-down.y*fall,grounded_?.19f:.012f);
    const float floor=Support(p,p.y-reach,p.y+.011f);
    grounded_=std::isfinite(floor);
    if(grounded_){p.y=floor;fallSpeed_=0;}
    else p.y+=down.y*fall;
    riding_=-1;
    if(!definition_.urbanRecipe)for(unsigned i=0;i<lifts_.size();++i)
        if(In(p.x,p.z,Shafts[i])&&std::abs(p.y-lifts_[i].height)<.025f)riding_=int(i);
    if(p.y<-19.f&&(!ground_||!ground_->Height(Scene(p)))){
        const auto fallen=Scene(p);
        char line[256];std::snprintf(line,sizeof(line),"pedestrian_respawn reason=fall pos=%.3f,%.3f,%.3f\r\n",fallen.x,fallen.y,fallen.z);DiagnosticLine(line);
        fallSpeed_=0;return Spawn().p;
    }
    p.y+=EyeHeight;
    return Scene(p);
}
Buildings::Target BuildingSession::Locate(XMFLOAT3 head){
    auto p=Local(head);
    if(!In(p.x,p.z,{0,0,definition_.width,definition_.depth})||
       p.y<definition_.Elevation(definition_.urban?0:-1)||p.y>=definition_.height+.1f)return {};
    int floor=std::clamp(int(std::floor(p.y*definition_.floors/definition_.height)),-1,definition_.floors-1);
    if(definition_.urbanRecipe)return {floor,0,true};
    const auto bands=GlyphBands(definition_,floor);
    if(std::none_of(bands.begin(),bands.end(),[&](Rect band){return In(p.x,p.z,band);}))return {};
    if(In(p.x,p.z,StairOpening)||In(p.x,p.z,StairAt(EastStairOffset))){
        const auto feet=p.y-EyeHeight;
        if(std::abs(feet-definition_.Elevation(floor))>.21f)floor=lastLevel_;
        return {floor,UINT64_MAX,true};
    }
    for(unsigned i=0;i<Shafts.size();++i)if(In(p.x,p.z,Shafts[i])){
        return {lifts_[i].stop,UINT64_MAX-1-i,true};
    }
    lastLevel_=floor;
    const auto& retained=*sectors_.at(size_t(floor+1));
    for(const auto& r:retained.rooms)
        if(In(p.x,p.z,r.bounds)&&std::any_of(bands.begin(),bands.end(),[&](Rect band){
            return In(p.x,p.z,band)&&(std::min(r.bounds.right,band.right)-std::max(r.bounds.left,band.left))*definition_.xScale>=1.65f;
        }))return {floor,r.id,true};
    if(definition_.letter=='O'&&definition_.HasVoid(floor)&&In(p.x,p.z,definition_.atrium)&&!(floor==15&&p.z>=4.02f&&p.z<=6.02f))
        return {floor,UINT64_MAX-3,true};
    return {floor,0,true};
}
const char* BuildingSession::RoomLabel(Target t)const{
    if(!t.inside)return "DEHORS";
    if(t.room==UINT64_MAX)return "ESCALIER";
    if(t.room==UINT64_MAX-1||t.room==UINT64_MAX-2)return "ASCENSEUR";
    if(t.room==UINT64_MAX-3)return "VIDE";
    if(t.room==BathroomTarget)return "SALLE DE BAIN";
    if(t.room)for(const auto& r:plan_.At(t.level)->rooms)if(r.id==t.room)
        return definition_.urban&&t.level==0&&r.use==Buildings::Use::Lounge?
            ((r.id&0xffffu)==9u?"BIBLIOTHEQUE":"STUDIO MUSICAL"):Label(r.use);
    return "CIRCULATION";
}
float BuildingSession::LotDistance(XMFLOAT3 head)const{
    const auto p=Local(head);
    const auto x=(p.x-std::clamp(p.x,0.f,definition_.width))*definition_.xScale;
    const auto z=p.z-std::clamp(p.z,0.f,definition_.depth);
    return x*x+z*z;
}
std::optional<BuildingSession::Hit> BuildingSession::Trace(XMFLOAT3 from,XMFLOAT3 to)const{
    const auto a=Local(from),b=Local(to);
    if(std::max(a.x,b.x)<-1.f||std::min(a.x,b.x)>definition_.width+1.f||
       std::max(a.z,b.z)<-1.f||std::min(a.z,b.z)>definition_.depth+1.f)return {};
    const std::array point{a.x,a.y,a.z},direction{b.x-a.x,b.y-a.y,b.z-a.z};
    std::optional<Hit> result;
    float closest=1.f;
    const auto hitBox=[&](const Box& box)->std::optional<float>{
        const auto [lo,hi]=box;
        const std::array lower{lo.x,lo.y,lo.z},upper{hi.x,hi.y,hi.z};
        float enter=0.f,leave=closest;
        for(unsigned i=0;i<3;++i){
            if(std::abs(direction[i])<1.e-6f){
                if(point[i]<lower[i]||point[i]>upper[i])return {};
                continue;
            }
            const auto l=(lower[i]-point[i])/direction[i],r=(upper[i]-point[i])/direction[i];
            enter=std::max(enter,std::min(l,r));
            leave=std::min(leave,std::max(l,r));
            if(enter>leave)return {};
        }
        return enter;
    };
    const auto test=[&](const Part& part){
        if(!RoomResident(part))return false;
        if(!part.solid&&part.material!=Material::LampOff&&part.material!=Material::Lamp&&
           part.material!=Material::LampAmber&&part.material!=Material::LampRed)return false;
        if(auto hit=hitBox(part.bounds);hit&&(*hit<closest||
           (*hit==closest&&result&&part.id<result->part.id))){
            closest=*hit;
            result=Hit{*hit,part};
        }
        return false;
    };
    for(const auto& sector:sectors_)
        VisitParts(*sector,[&](const Box& b){return hitBox(b).has_value();},test);
    for(const auto& part:movingParts_)test(part);
    return result;
}
std::vector<BuildingSession::Hit> BuildingSession::TraceAll(XMFLOAT3 from,XMFLOAT3 to)const{
    const auto a=Local(from),b=Local(to);
    if(std::max(a.x,b.x)<-1.f||std::min(a.x,b.x)>definition_.width+1.f||
       std::max(a.z,b.z)<-1.f||std::min(a.z,b.z)>definition_.depth+1.f)return {};
    const std::array point{a.x,a.y,a.z},direction{b.x-a.x,b.y-a.y,b.z-a.z};
    std::vector<Hit> result;
    const auto hitBox=[&](const Box& box)->std::optional<float>{
        const auto [lo,hi]=box;
        const std::array lower{lo.x,lo.y,lo.z},upper{hi.x,hi.y,hi.z};
        float enter=0.f,leave=1.f;
        for(unsigned i=0;i<3;++i){
            if(std::abs(direction[i])<1.e-6f){
                if(point[i]<lower[i]||point[i]>upper[i])return {};
                continue;
            }
            const auto l=(lower[i]-point[i])/direction[i],r=(upper[i]-point[i])/direction[i];
            enter=std::max(enter,std::min(l,r));
            leave=std::min(leave,std::max(l,r));
            if(enter>leave)return {};
        }
        return enter;
    };
    const auto test=[&](const Part& part){
        if(!RoomResident(part))return false;
        if(!part.solid&&part.material!=Material::LampOff&&part.material!=Material::Lamp&&
           part.material!=Material::LampAmber&&part.material!=Material::LampRed)return false;
        if(auto hit=hitBox(part.bounds);hit&&*hit<1.f)result.push_back(Hit{*hit,part});
        return false;
    };
    for(const auto& sector:sectors_)
        VisitParts(*sector,[&](const Box& b){return hitBox(b).has_value();},test);
    for(const auto& part:movingParts_)test(part);
    std::sort(result.begin(),result.end(),[](const Hit& a,const Hit& b){return a.fraction!=b.fraction?a.fraction<b.fraction:a.part.id<b.part.id;});
    return result;
}
void BuildingSession::Breach(const Hit& hit,XMFLOAT3 position){
    const auto& part=hit.part;
    const auto source=part.source?part.source:part.id;
    if((source&0xff000000u)!=0u)return;
    const auto original=part.source?part.original:part.bounds;
    Box hole=original;
    if(part.material!=Material::Glass){
        const auto c=Local(position);
        const std::array spans{(original.hi.x-original.lo.x)*definition_.xScale,
            original.hi.y-original.lo.y,original.hi.z-original.lo.z};
        const auto axis=unsigned(std::min_element(spans.begin(),spans.end())-spans.begin());
        constexpr float half=.81f;
        if(axis!=0){hole.lo.x=c.x-half/definition_.xScale;hole.hi.x=c.x+half/definition_.xScale;}
        if(axis!=1){hole.lo.y=c.y-1.35f;hole.hi.y=c.y+.85f;}
        if(axis!=2){hole.lo.z=c.z-half;hole.hi.z=c.z+half;}
    }
    QueueBreach({source,original,hole});
}
void BuildingSession::Saw(const Hit& hit,XMFLOAT3 from,XMFLOAT3 to){
    const auto& part=hit.part;
    const auto source=part.source?part.source:part.id;
    if((source&0xff000000u)!=0u)return;
    const auto original=part.source?part.original:part.bounds;
    const float xScale=definition_.xScale;
    const std::array spans{(original.hi.x-original.lo.x)*xScale,
        original.hi.y-original.lo.y,original.hi.z-original.lo.z};
    const size_t axis=std::min_element(spans.begin(),spans.end())-spans.begin();
    auto a=Local(from);
    const auto b=Local(to);
    constexpr float half=.031f,grid=.012f;
    float length=std::hypot((b.x-a.x)*xScale,b.y-a.y,b.z-a.z);
    if(length>.85f){a=b;length=0.f;}
    const unsigned steps=std::max(1u,unsigned(std::ceil(length/half)));
    const auto snap=[](float value){return std::round(value/grid)*grid;};
    for(unsigned i=0;i<=steps;++i){
        const float t=float(i)/steps;
        const Point c{snap(std::lerp(a.x,b.x,t)*xScale)/xScale,snap(std::lerp(a.y,b.y,t)),
            snap(std::lerp(a.z,b.z,t))};
        Box hole=original;
        if(axis!=0){hole.lo.x=c.x-half/xScale;hole.hi.x=c.x+half/xScale;}
        if(axis!=1){hole.lo.y=c.y-half;hole.hi.y=c.y+half;}
        if(axis!=2){hole.lo.z=c.z-half;hole.hi.z=c.z+half;}
        QueueBreach({source,original,hole});
    }
}
void BuildingSession::QueueBreach(Damage cut){
    const auto same=[&](const Damage& damage){
        return damage.part==cut.part&&damage.original==cut.original&&damage.opening==cut.opening;
    };
    if(std::any_of(activeBreaches_.begin(),activeBreaches_.end(),same)||
       std::any_of(breaches_.begin(),breaches_.end(),same))return;
    breaches_.push_back(cut);
}
void BuildingSession::StartBreach(){
    if(breaches_.empty()||Busy())return;
    job_=std::async(std::launch::async,[d=definition_,p=plan_,cuts=breaches_,
            sources=sources_,published=sectors_]()mutable{
        std::map<int,std::vector<uint64_t>> changed;
        for(const auto& cut:cuts)
            if(RecordDamage(p.damage,cut))changed[DamageLevel(cut)].push_back(cut.part);
        if(changed.empty())return Candidate{std::move(p),{},"BRECHE EXISTANTE",false,false,{}};
        std::vector<Sector> delta;
        delta.reserve(changed.size());
        for(const auto& [level,solids]:changed){
            const auto index=size_t(level+1);
            auto& sector=delta.emplace_back(*sources.at(index));
            ApplyDamage(d,sector,DamageOn(p,level),published.at(index).get(),solids);
            BuildContactIndex(sector);
        }
        ++p.revision;
        return Candidate{std::move(p),std::move(delta),"BRECHE PUBLIEE",true,true,{}};
    });
    activeBreaches_.swap(breaches_);
}
bool BuildingSession::Projectile(uint32_t renderId,XMFLOAT3 position){
    const auto identity=partByRenderId_.find(renderId);
    if(identity==partByRenderId_.end())return false;
    const auto& part=resident_.at(identity->second).part;
    const auto& b=part.bounds;
    const auto point=Local(position);
    constexpr float tolerance=.025f;
    if(point.x<b.lo.x-tolerance||point.x>b.hi.x+tolerance||
       point.y<b.lo.y-tolerance||point.y>b.hi.y+tolerance||
       point.z<b.lo.z-tolerance||point.z>b.hi.z+tolerance)return false;
    Breach(Hit{0.f,part},position);
    return true;
}

bool BuildingSession::ProjectileAggregate(std::span<const GpuResidentTileObject> children,XMFLOAT3 position){
    const auto point=Local(position);
    constexpr float tolerance=.025f;
    const Part* selected=nullptr;
    float best=std::numeric_limits<float>::infinity();
    for(const auto& child:children){
        const auto identity=partByRenderId_.find(child.renderId);
        if(identity==partByRenderId_.end())continue;
        const auto& part=resident_.at(identity->second).part;
        const auto& b=part.bounds;
        if(point.x<b.lo.x-tolerance||point.x>b.hi.x+tolerance||
           point.y<b.lo.y-tolerance||point.y>b.hi.y+tolerance||
           point.z<b.lo.z-tolerance||point.z>b.hi.z+tolerance)continue;
        // The exact aggregate preserves the structural box surfaces.
        // Choose the closest source surface, not the nearest room or an
        // unrelated part behind the actual GPU impact.
        const float distance=std::min({std::abs(point.x-b.lo.x)*definition_.xScale,
            std::abs(point.x-b.hi.x)*definition_.xScale,std::abs(point.y-b.lo.y),
            std::abs(point.y-b.hi.y),std::abs(point.z-b.lo.z),std::abs(point.z-b.hi.z)});
        if(distance<best||(distance==best&&selected&&part.id<selected->id)){
            best=distance;selected=&part;
        }
    }
    if(!selected)return false;
    Breach(Hit{0.f,*selected},position);
    return true;
}

Pose BuildingSession::Spawn()const{
    const float x=definition_.urbanRecipe?definition_.width*.5f:7.75f;
    return SolarLookAt(Scene({x,EyeHeight,-3.1f}),Scene({x,EyeHeight,3.8f}));
}
}
