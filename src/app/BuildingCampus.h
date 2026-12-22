#pragma once
#include "HandlingYard.h"
#include "Smoke.h"
#include "EarthSoilAdmission.h"
#include "BuildingSession.h"
#include "UrbanPlacement.h"
#include "PermanentTerrain.h"
#include "PlanetReception.h"
#include "MontrealParking.h"
#include "UrbanServices.h"
#include "OceanGeography.h"
#include "OasisMetric.h"
#include "LaserSweep.h"
#include "Graphics.h"
#include "SolarSystem.h"
#include <memory>
#include <algorithm>
#include <cmath>

namespace OASIS {
class BuildingCampus {
    Smoke::Field smoke_;
    void SmokeFrame(FrameInput& input,const EarthSoilAdmission::Region& r){
        const Matter::Tangent2 mid{Yard::Mid+Yard::FireX,Yard::Mid+Yard::FireZ};
        const double base=r.Ground(mid)+Yard::SandHeight;
        input.smokeOrigin=r.Position(mid,base);
        const auto axis=[](WorldPoint v){return XMFLOAT4{float(v.x),float(v.y),float(v.z),0.f};};
        input.smokeAxes={axis(r.east),axis(r.up),axis(r.north)};
        input.smokeAxes[1].w=1.f;
        if(smoke_.sources.empty()){
            for(float x:{-1.f,1.f}){
                const float y=float(r.Ground({mid.x+x,mid.y})+Yard::SandHeight-base);
                smoke_.sources.push_back({x,y+.37f,0.f});
            }
        }
        const double now=input.worldTime>=0.?input.worldTime:input.time;
        smoke_.law.wind=input.fireWind?Smoke::Parameters{}.wind:Smoke::Vec{};
        for(size_t i=0;i<smoke_.vents.size();++i){
            const auto& p=input.flameSources[i+2];
            auto& vent=smoke_.vents[i];
            vent.point={p.x,p.y+.13f,p.z};
            vent.rate=p.w*smoke_.law.emissionsPerSecond*.08f;
            if(p.w<=0)vent.carry=0;
        }
        smoke_.advance(now);
        for(size_t i=0;i<smoke_.sources.size();++i){
            const auto p=smoke_.sources[i];
            input.flameSources[i]={p.x,p.y-.37f,p.z,float(std::fmod(now,1024.))};
        }
        auto snapshot=std::make_shared<Smoke::Snapshot>();
        snapshot->kernels.reserve(smoke_.live.size());
        snapshot->keys.reserve(smoke_.live.size());
        for(const auto& a:smoke_.live){
            if(a.alpha<=0)continue;
            auto k=Smoke::kernel(a);
            k.p=k.p+a.v*float(smoke_.pending);
            snapshot->kernels.push_back(k);
            snapshot->keys.push_back(a.visibilityKey);
        }
        input.smoke=std::move(snapshot);
    }
    std::vector<std::unique_ptr<BuildingSession>> letters_;
    WorldRegistry* world_{};
    bool benchCampusEnabled_{true};
    bool forestReception_{};
    bool receptionGround_{};
    GhostAssets ghostAssets_;
    GhostClock ghostClock_;
    BuildingSession* walking_{};
    // V03: nominal eye-height point of the simulated collision body, not the HMD.
    std::optional<XMFLOAT3> vrBodyReference_;
    std::optional<WorldPoint> outerReference_;
    SurfaceWalk surfaceWalk_{};
    std::vector<uint64_t> revisions_;
    std::filesystem::path urbanSave_;
    std::vector<UrbanPlacement> urbanPlacements_;
    bool urbanSaveValid_{true};
    uint64_t revision_{1};
    std::vector<SceneLight> lights_;
    float beaconElapsed_{};
    uint32_t beaconStep_{};
    BuildingGround ground_;
    PermanentTerrain terrain_;
    std::optional<XMFLOAT3> fixedTerrainCenter_;
    std::array<XMFLOAT4,7> masterClearances_{};
    BuildingSession* laserOwner_{};
    uint64_t laserSource_{};
    XMFLOAT3 laserPosition_{};
    struct LaserTrack {BuildingSession* owner{};uint64_t source{};XMFLOAT3 position{};};
    std::vector<LaserTrack> laserTracks_;

    void UpdateLights(){
        lights_.clear();
        for(const auto& letter:letters_)letter->AppendLights(lights_,beaconStep_);
    }

    BuildingSession& Nearest(XMFLOAT3 p)const{
        BuildingSession* best=letters_.front().get();
        for(const auto& letter:letters_)
            if(letter->LotDistance(p)<best->LotDistance(p))best=letter.get();
        return *best;
    }
public:
    BuildingCampus(const std::filesystem::path& directory,const std::filesystem::path& save,bool disperse=false,bool mg2Review=false){
        constexpr std::array files{"pilot","a","s-west","i","s-east"};
        if(UrbanReception()){
            // Keep the planet's existing datum without constructing five unused offices.
            float lx=1.e20f,lz=1.e20f,rx=-1.e20f,rz=-1.e20f;
            for(const auto* file:files){
                const auto d=Buildings::ReadDefinition(directory/(std::string(file)+".json"));
                for(const auto band:Buildings::GlyphBands(d,0)){
                    if(band.left>=band.right)continue;
                    lx=std::min(lx,d.origin.x+band.left*d.xScale*OasisSceneUnitsPerMeter);
                    rx=std::max(rx,d.origin.x+band.right*d.xScale*OasisSceneUnitsPerMeter);
                    lz=std::min(lz,d.origin.z);rz=std::max(rz,d.origin.z+d.depth*OasisSceneUnitsPerMeter);
                }
            }
            fixedTerrainCenter_=XMFLOAT3{(lx+rx)*.5f,0,(lz+rz)*.5f};
            letters_.push_back(std::make_unique<BuildingSession>(directory/"urban-office.json",save.empty()?save:save/"urban-office-layout2.json"));
            revisions_.push_back(letters_.front()->PublicationRevision());
            if(!save.empty())urbanSave_=save/"urban-placements-v1.bin";
            urbanSaveValid_=RestoreUrbanPlacements(urbanSave_,urbanPlacements_);
            if(!urbanSaveValid_)DiagnosticLine("urban_placements=read_failed_original_preserved\r\n");
            return;
        }
        for(size_t i=0;i<files.size();++i){
            const auto path=save.empty()?save:save/(i==0?"building.json":std::string(files[i])+".json");
            letters_.push_back(std::make_unique<BuildingSession>(directory/(std::string(files[i])+".json"),path));
            revisions_.push_back(letters_[i]->PublicationRevision());
        }
        if(disperse)Disperse(mg2Review);
    }
    // The fixed seed controls layout only. Architectural seeds/IDs stay canonical.
    void Disperse(bool mg2Review=false){
        float lx=1.e20f,lz=1.e20f,rx=-1.e20f,rz=-1.e20f;
        for(const auto& letter:letters_){
            const auto& d=letter->Definition();
            for(const auto band:Buildings::GlyphBands(d,0)){
                if(band.left>=band.right)continue;
                const auto a=letter->Scene({band.left,0,0}),b=letter->Scene({band.right,0,d.depth});
                lx=std::min(lx,a.x);lz=std::min(lz,a.z);rx=std::max(rx,b.x);rz=std::max(rz,b.z);
            }
        }
        fixedTerrainCenter_=XMFLOAT3{(lx+rx)*.5f,0,(lz+rz)*.5f};
        if(mg2Review){
            // Freeplay: O at the centre, four other letters 450 m inside the corners.
            constexpr float edge=4550.f;
            constexpr std::array<XMFLOAT2,5> centers{{{0,0},{-edge,edge},{edge,edge},{edge,-edge},{-edge,-edge}}};
            constexpr std::array<float,5> yaws{{-XM_PIDIV2,-XM_PIDIV4,XM_PIDIV4,3.f*XM_PIDIV4,-3.f*XM_PIDIV4}};
            for(size_t i=0;i<letters_.size();++i){
                auto& letter=*letters_[i];const auto& d=letter.Definition();
                const float hx=d.width*d.xScale*.5f*OasisSceneUnitsPerMeter,hz=d.depth*.5f*OasisSceneUnitsPerMeter;
                const float c=std::cos(yaws[i]),s=std::sin(yaws[i]);
                const float x=fixedTerrainCenter_->x+centers[i].x,z=fixedTerrainCenter_->z+centers[i].y;
                letter.SetPlacement({x-c*hx-s*hz,d.origin.y,z+s*hx-c*hz},yaws[i]);
                char line[160];std::snprintf(line,sizeof(line),"freeplay_layout glyph=%c relative_center=%.1f,%.1f\r\n",d.letter,centers[i].x,centers[i].y);DiagnosticLine(line);
            }
            ReserveMasterFreeplaySites();
            const auto p=MasterFacadePoint(25.f,false);
            masterClearances_[6]={p.x,p.y,p.z,6.f};
            return;
        }
        constexpr uint64_t seed=0x4f41534953504154ull;
        uint64_t state=seed;
        const auto random=[&](){
            state=state*6364136223846793005ull+1442695040888963407ull;
            return double(state>>11)*0x1p-53;
        };
        std::array<XMFLOAT3,5> centers{};
        std::array<float,5> radii{};
        float minGap=1.e20f;
        for(size_t i=0;i<letters_.size();++i){
            auto& letter=*letters_[i];const auto& d=letter.Definition();
            const float hx=.5f*d.width*d.xScale*OasisSceneUnitsPerMeter,hz=.5f*d.depth*OasisSceneUnitsPerMeter;
            const float radius=std::hypot(hx,hz);
            // Reserve room at the continent edge for local access and the master spawns.
            const double limit=5000.-radius-100.;
            bool found=false;
            for(unsigned trial=0;trial<4096&&!found;++trial){
                const XMFLOAT3 center{fixedTerrainCenter_->x+float((2.*random()-1.)*limit),d.origin.y,
                                      fixedTerrainCenter_->z+float((2.*random()-1.)*limit)};
                const float yaw=float(random()*6.283185307179586);
                float gap=1.e20f;
                for(size_t j=0;j<i;++j)
                    gap=std::min(gap,std::hypot(center.x-centers[j].x,center.z-centers[j].z)-radius-radii[j]);
                // Circumscribed circles provide a conservative edge-to-edge guarantee.
                if(gap<200.01f)continue;
                const float c=std::cos(yaw),s=std::sin(yaw);
                const XMFLOAT3 origin{center.x-c*hx-s*hz,center.y,center.z+s*hx-c*hz};
                letter.SetPlacement(origin,yaw);centers[i]=center;radii[i]=radius;
                minGap=std::min(minGap,gap);found=true;
                char line[256];std::snprintf(line,sizeof(line),
                    "oasis_layout=v1 seed=%llu id=%llu glyph=%c master=%u origin=%.3f,%.3f,%.3f yaw_rad=%.6f\r\n",
                    static_cast<unsigned long long>(seed),static_cast<unsigned long long>(d.id),d.letter,unsigned(i==0),
                    origin.x,origin.y,origin.z,yaw);DiagnosticLine(line);
            }
            if(!found)Fail("OASIS dispersed layout exhausted");
        }
        char line[128];std::snprintf(line,sizeof(line),"oasis_layout minimum_gap_lower_bound_m=%.3f\r\n",minGap);DiagnosticLine(line);
        ReserveMasterFreeplaySites();
    }
    void ReserveMasterFreeplaySites(){
        // Preserve the historical interaction pads on the new layout.
        const std::array<float,4> distances{MasterPlayerDistance,20.f,30.f,20.f};
        const std::array<float,4> clearances{.75f,2.f,2.5f,3.5f};
        for(size_t i=0;i<distances.size();++i){
            const auto p=MasterFacadePoint(distances[i],i==3);
            masterClearances_[i]={p.x,p.y,p.z,clearances[i]};
        }
        const auto lamp=MasterLampSite();
        masterClearances_[4]={lamp.x,lamp.y,lamp.z,1.5f};
        const auto bike=Add(MasterFacadePoint(20.f,true),MasterSpawn().PlaceDirection({6.f,0.f,0.f}));
        masterClearances_[5]={bike.x,bike.y,bike.z,1.5f};
    }
    void SetPermanentTerrain(SceneData& scene,std::span<const BuildingFootprint> sites){
        if(FirstPlanetReception)terrain_.PrepareSource(scene,{},fixedTerrainCenter_.value_or(XMFLOAT3{}));
        else terrain_.PrepareSource(scene,sites,fixedTerrainCenter_);
        SetGround(std::span<const TerrainTriangle>{});
        if(UrbanReception()){
            if(ActiveEarthMatter)ActiveEarthMatter->SetDistrict(Territory().Body());
            const auto b=terrain_.Bounds();
            const float x=float(ReceptionGrid::Anchor(b.x)),z=float(ReceptionGrid::Anchor(b.y));
            XMFLOAT3 origin{x+18.f,b.z,z+105.f};
            origin.y=terrain_.Height(origin).value_or(b.z)+.025f;
            Pilot().SetPlacement(origin,XM_PIDIV2);
            const auto& d=Pilot().Definition();
            const auto center=Pilot().Scene({d.width*.5f,0,d.depth*.5f});
            masterClearances_[0]={center.x,center.y,center.z,std::hypot(d.width*.5f,d.depth*.5f)+2.f};
            masterClearances_[1]={x+float(ReceptionGrid::Spacing*.5),b.z,z+float(ReceptionGrid::Spacing*.5),7.f};
            masterClearances_[2]={x+8.5f,b.z,z+34.f,4.f};
        }
    }
    const TerritorialCatalog& Territory()const noexcept{return terrain_.Catalogue();}
    void PrepareMudExperiment(){
        // Orient the long axis of the 10 x 160 m test strip along the
        // nearest cardinal direction outward from the master facade.
        // Four metres of firm transition remain on every edge.
        const auto outward=MasterSpawn().PlaceDirection({0.f,0.f,-1.f});
        const bool longX=std::abs(outward.x)>std::abs(outward.z);
        const float halfX=longX?84.f:9.f,halfZ=longX?9.f:84.f;
        const float distance=30.f+halfX*std::abs(outward.x)+halfZ*std::abs(outward.z);
        // Section zero is at the near end, regardless of the facade's
        // cardinal orientation. The creator reads the strip in travel order.
        const bool reverse=longX?outward.x<0.f:outward.z<0.f;
        terrain_.PrepareMud(MasterFacadePoint(distance,false),longX,reverse);
    }
    NativeMudTerrain* MudExperiment()const noexcept{return terrain_.Mud();}
    NativeMudTerrain* MudAt(XMFLOAT3 p,float radius=0.f)const noexcept{return terrain_.MudAt(p,radius);}
    std::vector<NativeMudTerrain*> MudSites()const{return terrain_.MudSites();}

    struct PlantSites {
        PermanentTerrain terrain;
        std::array<XMFLOAT4,7> clearances;
        static bool Allows(const PermanentTerrain& ground,std::span<const XMFLOAT4> sites,XMFLOAT3 root,float radius){
            if(!ground.AllowsTree(root,radius))return false;
            for(const auto& site:sites){
                if(site.w<=0.f)continue;
                const float dx=root.x-site.x,dz=root.z-site.z,r=radius+site.w;
                if(dx*dx+dz*dz<r*r)return false;
            }
            return true;
        }
    };
    PlantSites SnapshotPlantSites()const{
        return {terrain_,fixedTerrainCenter_?masterClearances_:std::array<XMFLOAT4,7>{}};
    }
    bool AllowsTree(XMFLOAT3 root,float radius)const noexcept{
        return PlantSites::Allows(terrain_,std::span<const XMFLOAT4>(masterClearances_).first(
            fixedTerrainCenter_?masterClearances_.size():0),root,radius);
    }
    void SetBenchmarkCampus(WorldRegistry& world,bool enabled){
        if(!enabled){for(auto& letter:letters_)letter->TickGhosts(world,ghostAssets_,{},0.,0.,false,false);ghostClock_.Stop();}
        world.SetBenchmarkCampus(enabled);benchCampusEnabled_=enabled;
        if(!enabled)EndLaser();
    }
    XMFLOAT4 LodExtent()const noexcept{return terrain_.Bounds();}
    float OpticalFarMeters(XMFLOAT3 viewer,float minimum)const noexcept{
        double reach=terrain_.OpticalReach(viewer);
        if(!receptionGround_)for(const auto& letter:letters_){
            const auto& d=letter->Definition();
            for(float x:{0.f,d.width})for(float y:{d.Elevation(-1),d.height})for(float z:{0.f,d.depth})
                reach=std::max(reach,double(Length(Sub(letter->Scene({x,y,z}),viewer)))+10.);
        }
        // Extend the finite reversed-Z projection independently of residency.
        if(!std::isfinite(reach)||reach<=minimum)return minimum;
        return float(std::exp2(std::ceil(std::log2(reach))));
    }
    void SetGround(std::span<const TerrainTriangle> ground){
        ground_.Set(ground);
        for(const auto& letter:letters_)letter->SetGround(ground_);
    }
    // Exterior surface recipe copied from Vulkan 6df25a1e6c: AppendCampus.
    // No rooms, furniture, aviation masts, CPU room streaming or architecture
    // CLOD worker in the forest reception. Native static opaque meshlets only.
    void InstallForestReception(SceneData& scene,WorldRegistry& world){
        forestReception_=true;world_=&world;benchCampusEnabled_=true;
        terrain_.Install(scene,world);
        ground_.SetExtension(terrain_.Catalogue().Body(),&terrain_,[](const void* context,XMFLOAT3 p){
            return static_cast<const PermanentTerrain*>(context)->Height(p);
        });
        ground_.ResetCraters();lights_.clear();scene.buildingOcclusionBoxes.clear();
        const XMFLOAT4 metal{.13f,.16f,.19f,1.f},concrete{.34f,.34f,.32f,1.f},glass{.12f,.19f,.21f,1.f};
        const std::array<XMFLOAT4,3> colors{metal,concrete,glass};
        const auto materialBase=uint32_t(scene.materials.size());
        for(auto color:colors){
            AssetMaterial m{};m.colorRoughness={color.x,color.y,color.z,.85f};m.doubleSided=1;
            scene.materials.push_back(m);scene.materialNames.emplace_back("Vulkan campus exterior");
        }
        uint64_t triangleCount=0;
        for(size_t index=0;index<letters_.size();++index){
            const auto& letter=*letters_[index];const auto& d=letter.Definition();
            const auto origin=letter.PlacementOrigin();
            struct Quad {std::array<XMFLOAT3,4> points;XMFLOAT3 normal;};
            std::array<std::vector<Quad>,3> quads;
            auto quad=[&](XMFLOAT3 a,XMFLOAT3 b,XMFLOAT3 c,XMFLOAT3 e,XMFLOAT3 normal,XMFLOAT4 color,XMFLOAT3 emission={}){
                const uint32_t material=color.x==metal.x?0u:color.x==concrete.x?1u:2u;
                Quad q{};const std::array<XMFLOAT3,4> points{a,b,c,e};
                for(size_t i=0;i<4;++i)q.points[i]=Sub(letter.Scene({points[i].x,points[i].y,points[i].z}),origin);
                q.normal=letter.PlaceDirection(normal);quads[material].push_back(q);
            };
        auto horizontal=[&](float left,float right,float y,float front,float back,float normal){
            if(left>=right)return;
            quad({left,y,front},{right,y,front},{right,y,back},{left,y,back},{0,normal,0},concrete);
        };
        auto exposed=[&](auto band,const auto& covered,float y,float normal){
            float x=band.left;
            for(const auto cover:covered){
                if(cover.left>=cover.right)continue;
                horizontal(x,std::min(band.right,cover.left),y,0.f,d.depth,normal);
                x=std::max(x,cover.right);
            }
            horizontal(x,band.right,y,0.f,d.depth,normal);
        };
        const float bay=d.letter=='I'?3.25f:d.letter=='A'?2.70f:2.25f;
        for(int floor=0;floor<d.floors;++floor){
            const float low=d.Elevation(floor),high=d.Elevation(floor+1);
            const auto above=Buildings::GlyphBands(d,floor+1),below=Buildings::GlyphBands(d,floor-1);
            for(const auto band:Buildings::GlyphBands(d,floor)){
                const float left=band.left,right=band.right;
                if(left>=right)continue;
                exposed(band,above,high,1.f);
                if(floor)exposed(band,below,low,-1.f);
                quad({left,low,0},{left,low,d.depth},{left,high,d.depth},{left,high,0},{-1,0,0},metal);
                quad({right,low,0},{right,low,d.depth},{right,high,d.depth},{right,high,0},{1,0,0},metal);
                for(unsigned face=0;face<2;++face){
                    const float z=face?d.depth:0.f;
                    const XMFLOAT3 normal{0,0,face?1.f:-1.f};
                    auto panel=[&](float l,float r,float y0,float y1,XMFLOAT4 color,XMFLOAT3 emissive={}){
                        if(l>=r)return;
                        quad({l,y0,z},{r,y0,z},{r,y1,z},{l,y1,z},normal,color,emissive);
                    };
                    const bool storefront=floor==0&&face==0;
                    const float sill=low+(storefront?.22f:.82f),lintel=low+(storefront?2.72f:2.38f);
                    panel(left,right,low,sill,metal);
                    panel(left,right,lintel,high-.23f,metal);
                    panel(left,right,high-.23f,high,concrete);
                    const float stride=storefront?3.65f:bay;
                    for(unsigned col=0;left+col*stride<right-.01f;++col){
                        const float start=left+col*stride,end=std::min(right,start+stride);
                        const float mullion=std::min(end,start+.10f);
                        panel(start,mullion,sill,lintel,metal);
                        const bool lit=false;
                        panel(mullion,end,sill,lintel,glass,lit?XMFLOAT3{.39f,.30f,.18f}:XMFLOAT3{});
                    }
                }
            }
        }
        if(d.letter=='O'){
            const float y=d.Elevation(15);
            horizontal(11.3467f,22.4033f,y,4.02f,6.02f,1.f);
            horizontal(11.3467f,22.4033f,y-.23f,4.02f,6.02f,-1.f);
        }

            for(uint32_t material=0;material<3;++material){
                if(quads[material].empty())continue;
                auto& mesh=scene.meshes;MeshRange range{};
                range.firstVertex=uint32_t(mesh.vertices.size());range.firstIndex=uint32_t(mesh.indices.size());range.firstMeshlet=uint32_t(mesh.meshlets.size());
                for(const auto& q:quads[material]){
                    const auto base=uint32_t(mesh.vertices.size());
                    for(const auto& p:q.points)mesh.vertices.push_back({p,q.normal,{}});
                    mesh.indices.insert(mesh.indices.end(),{base,base+1,base+2,base,base+2,base+3});
                }
                FinishRange(mesh,range);
                RenderObject o{};o.current.p=origin;o.previous=o.current;o.mesh=uint32_t(mesh.ranges.size());
                o.material=materialBase+material;o.id=0x61000000u+uint32_t(index)*3u+material;o.flags=BuildingObject|NoCollision;
                scene.objects.push_back(o);mesh.ranges.push_back(range);mesh.deformations.emplace_back();mesh.motions.emplace_back();
                triangleCount+=range.indexCount/3;
            }
        }
        scene.meshes.skin.resize(scene.meshes.vertices.size());
        if(!scene.triangleSolids.empty())scene.triangleSolids.resize(scene.meshes.indices.size()/3,Invalid);
        char line[160];std::snprintf(line,sizeof(line),"forest_reception campus=5 exterior_triangles=%llu rooms=0 vehicles=0\r\n",static_cast<unsigned long long>(triangleCount));DiagnosticLine(line);
    }
    void InstallReceptionGround(SceneData& scene,WorldRegistry& world){
        receptionGround_=true;forestReception_=true;world_=&world;
        // SurfaceSupply owns every BETA terrain mesh, including the spawn.
        ground_.SetExtension(terrain_.Catalogue().Body(),&terrain_,[](const void* context,XMFLOAT3 p){
            return static_cast<const PermanentTerrain*>(context)->Height(p);
        });
        terrain_.InstallMudContribution(scene,world);
        ground_.ResetCraters();lights_.clear();scene.buildingOcclusionBoxes.clear();
    }
    XMFLOAT3 ReceptionSpawn(float offset=0.f)const{
        if(EarthFreeRoam()){
            const auto& body=Territory().Body();
            const auto p=body.center+(Yard::startHere?Yard::Point(offset,-38.):Sweni::startHere?SweniFrame().at(Sweni::lookout+Sweni::P{offset,0.}):Lamar::startHere?LamarValley{}.Relative(offset,Lamar::hillZ):
                MontrealParking::startHere&&offset==0.f?MontrealParking::Point(0.,-43.):KenoMode==KenoPass::Beach?
                (offset==0.f?KenogamiLaunch::Beach():KenogamiLaunch::Quad()):
                (offset==0.f?KenogamiSurvey::Player():KenogamiSurvey::Quad()));
            const auto contact=PlanetSurface{body,TerritorialCatalog::Side*.5}.RadialContact(p);
            if(!contact||ActiveEarthAtlas->At(p-body.center).Water())Fail("Terrestrial spawn not on land");
            if(KenoMode!=KenoPass::Beach&&ActivePlanetSoil){
                ActivePlanetSoil->Admit(*contact);
                if(const auto floor=ActivePlanetSoil->Floor(*contact))
                    return {float(floor->x),float(floor->y),float(floor->z)};
            }
            return {float(contact->x),float(contact->y),float(contact->z)};
        }
        const auto b=terrain_.Bounds();
        XMFLOAT3 p{float(ReceptionGrid::Anchor(b.x)),b.z,
                   float(ReceptionGrid::Anchor(b.y)+20.+offset)};
        if(auto ground=GroundHeight(p))p.y=*ground;
        return p;
    }
    void Install(SceneData& scene,WorldRegistry& world,const Mg2Worktop* worktop=nullptr,const Mg2ArchitecturalPalette* pbr=nullptr,bool mg2Review=false){
        forestReception_=false;world_=&world;benchCampusEnabled_=true;
        receptionGround_=UrbanReception();
        if(!receptionGround_)terrain_.Install(scene,world);
        ground_.SetExtension(terrain_.Catalogue().Body(),&terrain_,[](const void* context,XMFLOAT3 p){
            return static_cast<const PermanentTerrain*>(context)->Height(p);
        });
        ground_.ResetCraters();
        EndLaser();
        TextureData carpet{};
        carpet.width=carpet.height=32;
        carpet.mips=6;
        carpet.normal=true;
        carpet.format=DXGI_FORMAT_R8G8B8A8_UNORM;
        // Keep the fibre highlight stable as a projected texel becomes smaller.
        for(unsigned mip=0;mip<carpet.mips;++mip){
            const unsigned side=carpet.width>>mip;
            carpet.offsets.push_back(carpet.bytes.size());
            for(unsigned y=0;y<side;++y)for(unsigned x=0;x<side;++x){
                const float phase=(float(x)+.5f)*6.2831853f/float(side);
                const float row=(float(y)+.5f)*6.2831853f/float(side);
                const float strength=mip<3?1.f/float(1u<<mip):0.f;
                const auto fiber=Unit({strength*(.33f*std::sin(3.f*phase+row)+.22f*std::sin(5.f*row)),
                    strength*(.38f*std::cos(4.f*row-phase)+.18f*std::sin(7.f*phase)),1.f});
                for(float channel:{fiber.x,fiber.y,fiber.z})
                    carpet.bytes.push_back(std::byte(uint8_t(std::lround((channel*.5f+.5f)*255.f))));
                carpet.bytes.push_back(std::byte{255});
            }
        }
        const auto carpetNormal=uint32_t(scene.textures.size());
        scene.textures.push_back(std::move(carpet));
        scene.buildingOcclusionBoxes.clear();
        scene.buildingOcclusionBoxes.reserve(letters_.size());
        for(const auto& letter:letters_){
            const auto& d=letter->Definition();
            const auto appendBox=[&](float left,float right,int first,int end){
                if(!letter->Dispersed()){
                    const auto lo=letter->Scene({left,d.Elevation(first),0.f});
                    const auto hi=letter->Scene({right,d.Elevation(end),d.depth});
                    scene.buildingOcclusionBoxes.push_back({{lo.x,lo.y,lo.z,0.f},{hi.x,hi.y,hi.z,1.f}});
                    return;
                }
                const auto center=letter->Scene({(left+right)*.5f,(d.Elevation(first)+d.Elevation(end))*.5f,d.depth*.5f});
                const XMFLOAT3 half{(right-left)*d.xScale*.5f*OasisSceneUnitsPerMeter,
                    (d.Elevation(end)-d.Elevation(first))*.5f*OasisSceneUnitsPerMeter,
                    d.depth*.5f*OasisSceneUnitsPerMeter};
                const auto lo=Sub(center,half),hi=Add(center,half);
                // XYZ holds the unrotated box around its world centre, W holds sin/cos.
                scene.buildingOcclusionBoxes.push_back({{lo.x,lo.y,lo.z,std::sin(letter->PlacementYaw())},
                    {hi.x,hi.y,hi.z,std::cos(letter->PlacementYaw())}});
            };
            if(d.letter=='S'){
                // Follow the actual S silhouette; merge consecutive identical
                // structural bands into a single box. No door/window detail.
                int first=-1;
                auto band=Buildings::GlyphBands(d,first)[0];
                for(int level=0;level<d.floors;++level){
                    const auto current=Buildings::GlyphBands(d,level)[0];
                    if(current==band)continue;
                    appendBox(band.left,band.right,first,level);
                    first=level;
                    band=current;
                }
                appendBox(band.left,band.right,first,d.floors);
            }else{
                appendBox(0.f,d.width,-1,d.floors);
            }
            letter->Install(scene,world,carpetNormal,worktop,pbr,mg2Review);
            if(letter->Dispersed()&&!UrbanReception())letter->InstallAviationMast(scene,world);
        }
        UpdateLights();
    }
    // Reuse the pilot's shared structural assets. Nothing is loaded or
    // generated on disk for the 96 recipes until a building is selected.
    void PublishUrbanPlacement(WorldRegistry& world,const UrbanPlacement& p){
        auto d=Buildings::Urban::Define(p.recipe,p.id);
        auto path=urbanSave_.empty()?std::filesystem::path{}:
            urbanSave_.parent_path()/("urban-"+std::to_string(p.id)+".json");
        auto entry=std::make_unique<BuildingSession>(d,path);
        entry->SetPlacement(p.origin,p.yaw);entry->SetGround(ground_);
        entry->InstallUrbanRecipe(world,Pilot());
        revisions_.push_back(entry->PublicationRevision());
        letters_.push_back(std::move(entry));++revision_;
        UpdateLights();
    }
    void RestoreUrbanBuildings(WorldRegistry& world){
        if(UrbanReception()&&urbanSaveValid_)for(auto p:urbanPlacements_){
            const auto& recipe=Buildings::Urban::Get(p.recipe);
            float high=-std::numeric_limits<float>::max();
            for(auto q:UrbanCorners(p.origin,p.yaw,recipe.width,recipe.depth))
                if(const auto h=GroundHeight(q))high=std::max(high,*h);
            if(high>-std::numeric_limits<float>::max())p.origin.y=high;
            PublishUrbanPlacement(world,p);
        }
    }
    bool CanPlaceUrban(const UrbanPlacement& p,XMFLOAT3 head)const{
        if(!urbanSaveValid_||p.recipe==0||p.recipe>Buildings::Urban::Count)return false;
        const auto& r=Buildings::Urban::Get(p.recipe);
        const auto lot=UrbanCorners(p.origin,p.yaw,r.width,r.depth);
        const auto& territory=Territory();
        // The recipe contact frame is the northern tangent urban terrain,
        // not an arbitrary planet hemisphere with false vertical walls.
        for(auto q:lot){
            if(!territory.Contains(q.x,q.z)||q.y<territory.Body().center.y)return false;
        }
        // A footprint may not cross a road even when all 4 corners miss it.
        float xmin=lot[0].x,xmax=xmin,zmin=lot[0].z,zmax=zmin;
        for(auto q:lot){xmin=std::min(xmin,q.x);xmax=std::max(xmax,q.x);zmin=std::min(zmin,q.z);zmax=std::max(zmax,q.z);}
        const auto& center=territory.Body().center;
        const double ax=ReceptionGrid::Anchor(center.x),az=ReceptionGrid::Anchor(center.z);
        if(Pavement::Overlaps(xmin-ax,zmin-az,xmax-ax,zmax-az))return false;
        if(UrbanServices::Reserved(xmin-ax,zmin-az,xmax-ax,zmax-az,0.))return false;
        // Never create a wall through the player; keep one metre of reach.
        const float c=std::cos(p.yaw),s=std::sin(p.yaw);
        const float dx=head.x-p.origin.x,dz=head.z-p.origin.z;
        const float hx=c*dx-s*dz,hz=s*dx+c*dz;
        if(hx>=-1.f&&hx<=r.width+1.f&&hz>=-1.f&&hz<=r.depth+1.f)return false;
        for(size_t i=1;i<masterClearances_.size();++i){
            const auto& site=masterClearances_[i];if(site.w<=0)continue;
            const float x=site.x-p.origin.x,z=site.z-p.origin.z;
            const float u=c*x-s*z,v=s*x+c*z;
            if(std::hypot(u-std::clamp(u,0.f,r.width),v-std::clamp(v,0.f,r.depth))<site.w)return false;
        }
        for(const auto& letter:letters_){
            const auto& d=letter->Definition();
            if(UrbanLotsOverlap(lot,UrbanCorners(letter->PlacementOrigin(),letter->PlacementYaw(),d.width*d.xScale,d.depth)))return false;
        }
        return true;
    }
    bool CreateUrban(WorldRegistry& world,UrbanPlacement p,XMFLOAT3 head){
        if(!CanPlaceUrban(p,head))return false;
        if(!urbanPlacements_.empty()&&urbanPlacements_.back().id==UINT32_MAX)return false;
        p.id=urbanPlacements_.empty()?0x10000u:urbanPlacements_.back().id+1u;
        // Record placement before publication; a failed write cannot create an
        // unsaved duplicate or overwrite a damaged catalogue.
        auto next=urbanPlacements_;next.push_back(p);
        if(!StoreUrbanPlacements(urbanSave_,next))return false;
        urbanPlacements_.swap(next);PublishUrbanPlacement(world,p);
        return true;
    }
    void InstallGhostAssets(SceneData& scene){ghostAssets_.Install(scene);}
    bool TickGhosts(WorldRegistry& world,XMFLOAT3 head,bool enabled,bool night,const std::filesystem::path& clockPath,double pausedSeconds=0.){
        enabled=enabled&&benchCampusEnabled_&&!forestReception_&&ghostAssets_.Valid();
        const bool changed=enabled!=ghostClock_.Active();
        if(!enabled){if(changed){for(auto& letter:letters_)letter->TickGhosts(world,ghostAssets_,head,0.,0.,false,false);ghostClock_.Stop();UpdateLights();}return changed;}
        const auto [now,age]=ghostClock_.Sample(clockPath,pausedSeconds);
        for(auto& letter:letters_)letter->TickGhosts(world,ghostAssets_,head,now,age,night,true);
        if(changed)UpdateLights();
        return changed;
    }
    void InstallMg2Survey(SceneData& scene,WorldRegistry& world,XMFLOAT3 anchor)const{
        // One shared cube, two shared materials, two objects per marker.
        // Emissive/unlit red geometry: no scene lights, DXR, shadow or collision.
        const uint32_t mesh=AppendBuildingBox(scene);
        AssetMaterial shaft{},lamp{};
        shaft.colorRoughness={.12f,.12f,.14f,1.f};
        lamp.colorRoughness={1.f,.015f,.008f,1.f};lamp.unlit=1u;
        lamp.emissionMetallic={2.f,.01f,.005f,0.f};
        const auto metal=uint32_t(scene.materials.size()),red=metal+1u;
        scene.materials.push_back(shaft);scene.materialNames.emplace_back("MG2 survey mast");
        scene.materials.push_back(lamp);scene.materialNames.emplace_back("MG2 survey red marker");
        std::vector<WorldObject> parts;parts.reserve(80);
        const auto domain=Territory().Domain();
        const auto box=[&](XMFLOAT3 p,XMFLOAT3 scale,uint32_t material){
            WorldObject o{};o.current.p=p;o.previous=o.current;o.scale=scale;
            o.mesh=mesh;o.material=material;o.boundRadius=.87f;
            o.flags=NoCollision|NoShadow|NoRayTracing;parts.push_back(o);
        };
        const auto mast=[&](float x,float z,float height,float lens,float width){
            if(x<domain.left||x>=domain.right||z<domain.front||z>=domain.back)return;
            const auto y=GroundHeight({x,anchor.y,z});if(!y)return;
            box({x,*y+.5f*height,z},{width,height,width},metal);
            box({x,*y+height+.5f*lens,z},{lens,lens,lens},red);
        };
        // 16 parcel centres, not MG2 LOD boundaries. Oversize red optical
        // marker intentionally readable at 10km without a point light.
        for(unsigned z=0;z<4;++z)for(unsigned x=0;x<4;++x)
            mast(float(domain.left+(x+.5)*2500.),float(domain.front+(z+.5)*2500.),120.f,24.f,2.f);
        // Static horizontal distance rings about the initial survey position.
        // Omit positions outside the continent rather than extending terrain.
        for(float radius:{100.f,250.f,500.f})for(unsigned i=0;i<8;++i){
            const float a=XM_2PI*float(i)/8.f;
            mast(anchor.x+radius*std::cos(a),anchor.z+radius*std::sin(a),105.f,1.5f+radius*.008f,.45f);
        }
        world.CreateBatch(parts);
        scene.meshes.skin.resize(scene.meshes.vertices.size());
        if(!scene.triangleSolids.empty())scene.triangleSolids.resize(scene.meshes.indices.size()/3u,Invalid);
    }
    void Tick(WorldRegistry& world,const Pose& head,float dt,float farMeters){
        if(!benchCampusEnabled_||forestReception_)return;
        bool changed=false;
        const auto forward=Unit(TransformDirection({0.f,0.f,1.f},Matrix(head)));
        for(size_t i=0;i<letters_.size();++i){
            auto& letter=*letters_[i];
            letter.Tick(world,head.p,dt,forward,farMeters,vrBodyReference_);
            letter.StreamWorktops(world,head.p);
            if(revisions_[i]!=letter.PublicationRevision()){
                revisions_[i]=letter.PublicationRevision();changed=true;
            }
        }
        beaconElapsed_+=std::max(0.f,dt);
        bool beaconChanged=false;
        if(beaconElapsed_>=.28f){
            beaconElapsed_=std::fmod(beaconElapsed_,.28f);
            beaconStep_=(beaconStep_+1u)%4u;
            beaconChanged=true;
        }
        if(changed||beaconChanged)UpdateLights();
        // No world revision for light-only animation: avoids recapturing OASIS.
        if(changed)++revision_;
    }
    void AtmosphereContext(FrameInput& input,bool squareFog=false){
        input.river.reset();
        input.forestExterior=false;
        input.forestFogExtension={};
        input.radialAir={};
        input.smoke.reset();
        input.smokeAxes={};
        if(squareFog&&EarthFreeRoam()&&ActivePlanetSoil)
            if(const auto* yard=ActivePlanetSoil->YardRegion()){
                const auto p=input.head.p;
                if((WorldPoint{p.x,p.y,p.z}+input.headResidual-yard->anchor).Length()<500.)SmokeFrame(input,*yard);
            }
        input.trenchAxes={};
        input.earthSurface=input.earthBareTerrain=false;
        input.earthBarrenKind=0;
        if(UrbanReception())for(const auto& letter:letters_)if(letter->Locate(input.head.p).inside)return;
        if(squareFog&&Territory().Ready()){
            const auto p=input.head.p;
            const auto head=WorldPoint{p.x,p.y,p.z}+input.headResidual;
            if(OnOuterSurface(head)){
                const auto& body=Territory().Body();
                const auto up=body.Up(head);
                double height=body.Altitude(head);
                if(EarthFreeRoam()){
                    if(ActivePlanetSoil)if(const auto* region=ActivePlanetSoil->Flowing()){
                        const auto& chart=*region->river;
                        const auto& flow=chart.flow;
                        auto image=std::make_shared<RiverImage>();
                        image->phase=float(flow.phase);
                        image->origin=region->Position(chart.center,chart.datum);
                        const auto axis=[](WorldPoint d,double w){return XMFLOAT4{float(d.x),float(d.y),float(d.z),float(w)};};
                        const auto a=chart.along;
                        image->axes={axis(region->east*a.x+region->north*a.y,flow.extent),
                                     axis(region->up,flow.grade),
                                     axis(region->north*a.x-region->east*a.y,flow.bank)};
                        double low=0.,high=0.;
                        static_assert(RiverReach::Count==64*40);
                        for(int i=0;i<RiverReach::Count;++i){
                            const auto& c=flow.Cells()[i];
                            image->cells[i]=flow.Pack(i);
                            if(c.water<.001)continue;
                            const double h=c.Level()+flow.grade*flow.MetricCenter(i).s;
                            low=std::min(low,h-c.water);high=std::max(high,h);
                        }
                        image->bounds={float(low-.05),float(high+.05),float(flow.radius),float(flow.dn)};
                        input.river=std::move(image);
                    }
                    input.earthSurface=true;
                    input.earthAltitude=float(height);
                    if(ActivePlanetSoil)if(const auto* r=ActivePlanetSoil->YardRegion()){
                        using T=Matter::YardTrench;
                        const auto& pool=r->patch.Trench();
                        const auto centre=r->Position({T::X,T::Z},r->trenchDatum+pool.level);
                        if(pool.volume>1.e-7&&(head-centre).Length()<140.){
                            const auto axis=[](WorldPoint v,double w){
                                return XMFLOAT4{float(v.x),float(v.y),float(v.z),float(w)};
                            };
                            input.trenchOrigin=centre;
                            input.trenchAxes={axis(r->east,T::HalfWidth),axis(r->up,1.),axis(r->north,T::HalfLength)};
                            for(size_t i=0;i<input.trenchRipples.size();++i){
                                const auto& w=ActivePlanetSoil->ripples[i];
                                input.trenchRipples[i]={float(w.x),float(w.z),float(w.age),float(w.amplitude)};
                            }
                        }
                    }
                    const auto geo=ActiveEarthAtlas->At(head-body.center);
                    input.earthBareTerrain=geo.Desert()||geo.Ice();
                    input.earthBarrenKind=geo.Ice()?2u:geo.Desert()?1u:0u;
                    const PlanetSurface surface{body,TerritorialCatalog::Side*.5};
                    if(const auto ground=surface.RadialContact(head))height-=(body.Altitude(*ground));
                    else height-=geo.height;
                }
                input.radialAir={float(up.x),float(up.y),float(up.z),float(height)};
                input.forestExterior=true;
                return;
            }
        }
        if(squareFog&&benchCampusEnabled_&&!forestReception_&&!UrbanReception()){
            // O, A, S-west, I, S-east: distinct fixed signatures. Use a
            // double clock independent of sky speed, frame rate and residency.
            constexpr std::array<float,5> flashesPerMinute{20.f,25.f,30.f,35.f,40.f};
            constexpr std::array<double,5> offsets{0.,.37,.73,1.09,1.41};
            const double time=std::max(0.,input.solarTime);
            for(size_t i=0;i<letters_.size();++i){
                const auto p=letters_[i]->AviationBeaconPosition();
                const double period=60./flashesPerMinute[i];
                const double age=std::fmod(time+offsets[i],period);
                // Incandescent envelope: .05 s rise, .15 s plateau, .10 s decay.
                const float intensity=2000.f*float(std::clamp(age/.05,0.,1.)*std::clamp((.30-age)/.10,0.,1.));
                input.aviationBeacons[i]={p.x,p.y,p.z,intensity};
            }
        }
        if(benchCampusEnabled_&&!receptionGround_)for(const auto& letter:letters_)
            if(letter->Locate(input.head.p).inside)return;
        // Fog is a world field, not a volume attached to the headset.
        // Positive extension W is the historical circle; negative W is the
        // half-side of the permanent square, with the same ecological shader.
        if(squareFog){const auto b=terrain_.Bounds();input.forestFogExtension={b.x,b.y,b.z,-b.w};}
        if(const auto height=ground_.Height(input.head.p)){
            input.forestGroundY=*height;
            input.forestExterior=true;
        }
    }
    std::optional<float> GroundHeight(XMFLOAT3 position)const{
        auto h=ground_.Height(position);
        if(h&&UrbanReception())*h+=float(ReceptionGrid::UrbanWalkLift({position.x,position.y,position.z},Territory().Body()));
        return h;
    }
    // The mutable soil solver adds its own current displacement to this
    // base. Inside the reserved strip/halo, never sample the published
    // mud displacement a second time.
    double MudBaseHeight(double x,double z,double datum)const{
        const XMFLOAT3 p{float(x),float(datum),float(z)};
        if(const auto* mud=terrain_.MudAt(p))
            return double(mud->Bounds().origin.y);
        return double(GroundHeight(p).value_or(float(datum)));
    }
    uint64_t Revision()const{return revision_;}
    size_t GroundCraterCount()const{return ground_.CraterCount();}
    size_t ResidentRooms()const{
        size_t count=0;
        for(const auto& letter:letters_)count+=letter->ResidentRooms();
        return count;
    }
    size_t ResidentWorktops()const{
        size_t count=0;
        for(const auto& letter:letters_)count+=letter->ResidentWorktops();
        return count;
    }
    size_t ResidentKeyboards()const{
        size_t count=0;
        for(const auto& letter:letters_)count+=letter->ResidentKeyboards();
        return count;
    }
    std::span<const SceneLight> Lights()const{return lights_;}
    BuildingSession& Pilot()const{return *letters_.front();}
    // One explicit master owns every BETA session-start anchor.
    BuildingSession& MasterSpawn()const{return Pilot();}
    static constexpr float MasterPlayerDistance=5.f;
    XMFLOAT3 MasterFacadePoint(float distance,bool rear)const{
        const auto& master=MasterSpawn();const auto& d=master.Definition();
        float x=d.width*.5f,best=-1.f;
        for(const auto band:Buildings::GlyphBands(d,0))if(band.right-band.left>best){
            best=band.right-band.left;x=(band.left+band.right)*.5f;
        }
        return master.Scene({x,0.f,rear?d.depth+distance:-distance});
    }
    XMFLOAT3 MasterLampSite()const{
        return Add(MasterFacadePoint(MasterPlayerDistance,false),MasterSpawn().PlaceDirection({-4.f,0.f,0.f}));
    }
    const BuildingSession& Letter(size_t index)const{return *letters_.at(index);}
    const auto& Letters()const{return letters_;}
    BuildingSession& Select(XMFLOAT3 position){return Nearest(position);}
    std::optional<OfficePcStation> NearbyPc(XMFLOAT3 head)const{
        return Nearest(head).NearbyPc(head);
    }
    void SetPcScreen(uint64_t building,uint64_t host,bool awake){
        if(!world_)return;
        for(const auto& letter:letters_)if(letter->Definition().id==building){
            letter->SetPcScreen(*world_,host,awake);break;
        }
    }
    void MovePcMouse(uint64_t building,uint64_t host,XMFLOAT3 offset){
        if(!world_)return;
        for(const auto& letter:letters_)if(letter->Definition().id==building){
            letter->MovePcMouse(*world_,host,offset);break;
        }
    }
    void RequestLift(XMFLOAT3 p,int direction){if(benchCampusEnabled_)Nearest(p).RequestLift(p,direction);}
    void ResetVrBody()noexcept{vrBodyReference_.reset();outerReference_.reset();surfaceWalk_={};}
    WorldPoint PreciseBody(XMFLOAT3 p)const noexcept{return outerReference_.value_or(WorldPoint{p.x,p.y,p.z});}
    const std::optional<XMFLOAT3>& VrBodyReference()const noexcept{return vrBodyReference_;}
    void RequestVrLift(XMFLOAT3 head,int direction){RequestLift(vrBodyReference_.value_or(head),direction);}
    // head contains the full physical pose and commanded motion. Only the
    // artificial rigid motion is applied to the persistent collision body.
    // Apply the resulting body correction equally to the tracking rig.
    XMFLOAT3 MoveVrBody(XMFLOAT3 head,XMFLOAT3 artificial,double elapsed,bool gravity,FXMMATRIX turn,float clearance=1.65f){
        const auto pivot=Sub(head,artificial);
        const bool reset=!vrBodyReference_.has_value();
        const auto before=vrBodyReference_.value_or(pivot);
        const auto proposed=Add(Add(pivot,TransformDirection(Sub(before,pivot),turn)),artificial);
        const auto corrected=Move(before,proposed,elapsed,gravity,reset,clearance);
        outerReference_.reset();surfaceWalk_={};
        vrBodyReference_=corrected;
        return Add(head,Sub(corrected,proposed));
    }
    bool OnOuterSurface(WorldPoint p)const noexcept{
        const auto& territory=Territory();
        if(UrbanReception()&&p.y>=territory.Body().center.y){
            for(const auto& letter:letters_)if(letter->LotDistance({float(p.x),float(p.y),float(p.z)})<9.f&&
                std::abs(p.y-letter->PlacementOrigin().y)<letter->Definition().height+6.f)return false;
        }
        return territory.Ready()&&(receptionGround_||p.y<territory.Body().center.y||!territory.Contains(p.x,p.z));
    }
    // Intersect the same published local matter height field as vehicle
    // contacts, along the planet's radial gravity ray. The rest of the
    // planet still uses the native analytic/triangulated surface.
    std::optional<WorldPoint> LocalMatterFloor(WorldPoint p)const{
        if(EarthFreeRoam()){
            const auto& body=Territory().Body();
            const auto s=Canada::At(p-body.center);
            // A swimmer, or someone walking along the bank under the deck,
            // stays below it. Only feet arriving from above can stand here.
            if(Canada::Deck(s)&&body.Altitude(p)>=s.height+PedestrianEyeHeight-.45)
                return body.Surface(p,s.height);
        }
        if(ActivePlanetSoil)if(auto floor=ActivePlanetSoil->Floor(p))return floor;

        if(UrbanReception()){
            const auto& body=Territory().Body();
            if(ReceptionGrid::UrbanWalkLift(body.Surface(p),body)<=0.)return {};
            const auto contact=PlanetSurface{body,TerritorialCatalog::Side*.5}.RadialContact(p);
            if(!contact)return {};
            const auto lift=ReceptionGrid::UrbanWalkLift(*contact,body);
            if(lift>0.)return *contact+body.Up(*contact)*lift;
        }
        if(!MudExperiment())return {};
        const auto& body=Territory().Body();
        const auto u=body.Up(p);
        if(u.y<=0.)return {};
        const auto local=[](WorldPoint v){return XMFLOAT3{float(v.x),float(v.y),float(v.z)};};
        const auto base=body.center+u*Planet::Radius;
        const auto* mud=MudAt(local(base),2.f);
        if(!mud)return {};
        const auto datum=mud->Bounds().origin.y;
        auto q=body.center+u*((double(datum)-body.center.y)/u.y);
        if(!mud->Intersects(local(q),0.f))return {};
        // The first query is the tangent datum, the second the actual
        // published surface. Repeat once for the radial XZ displacement.
        for(int i=0;i<2;++i){
            const double y=mud->Height(local(q));
            q=body.center+u*((y-body.center.y)/u.y);
        }
        if(!mud->Intersects(local(q),0.f))return {};
        return q;
    }
    XMFLOAT3 WalkUp(WorldPoint head)const{
        if(!OnOuterSurface(head))return {0,1,0};
        const auto up=Territory().Body().Up(head);
        return {float(up.x),float(up.y),float(up.z)};
    }
    WorldPoint MoveTrackedBody(WorldPoint head,XMFLOAT3 artificial,double elapsed,bool gravity,
                               FXMMATRIX turn,float clearance=1.65f){
        const auto toFloat=[](WorldPoint p){return XMFLOAT3{float(p.x),float(p.y),float(p.z)};};
        const auto toWorld=[](XMFLOAT3 p){return WorldPoint{p.x,p.y,p.z};};
        if(!OnOuterSurface(head)){
            outerReference_.reset();surfaceWalk_={};
            const auto local=toFloat(head);
            const auto corrected=MoveVrBody(local,artificial,elapsed,gravity,turn,clearance);
            if(local.x!=corrected.x)head.x=corrected.x;
            if(local.y!=corrected.y)head.y=corrected.y;
            if(local.z!=corrected.z)head.z=corrected.z;
            return head;
        }
        const auto motion=toWorld(artificial);
        const auto pivot=head-motion;
        const auto before=outerReference_.value_or(vrBodyReference_?toWorld(*vrBodyReference_):pivot);
        const auto lever=toFloat(before-pivot);
        const auto proposed=head+toWorld(TransformDirection(lever,turn));
        const PlanetSurface surface{Territory().Body(),TerritorialCatalog::Side*.5};
        if(!gravity)surfaceWalk_={};
        const auto walk=gravity&&ActivePlanetSoil?ActivePlanetSoil->PoolWalk(before,proposed,PedestrianEyeHeight):proposed;
        const auto corrected=gravity?surfaceWalk_.Move(surface,walk,elapsed,PedestrianEyeHeight,
            OceanGeography::Coast,OceanGeography::Depth,LocalMatterFloor(walk)):proposed;
        outerReference_=corrected;
        vrBodyReference_=toFloat(corrected);
        walking_=nullptr;
        return head+(corrected-proposed);
    }
    std::optional<XMFLOAT3> ReenterVrBody(WorldPoint p){
        const XMFLOAT3 head{float(p.x),float(p.y),float(p.z)};
        if(OnOuterSurface(p)){
            const auto& body=Territory().Body();
            float shore{};
            const auto localFloor=LocalMatterFloor(p);
            const auto floor=localFloor?localFloor:PlanetSurface{body,TerritorialCatalog::Side*.5}.RadialContact(p,OceanGeography::Coast,&shore);
            if(!floor)return {};
            const auto immersion=localFloor?0.:SurfaceWalk::Immersion(OceanGeography::Depth(shore),PedestrianEyeHeight);
            const auto eye=*floor+body.Up(p)*(PedestrianEyeHeight-immersion);
            outerReference_=eye;surfaceWalk_={0.,true};walking_=nullptr;
            vrBodyReference_=XMFLOAT3{float(eye.x),float(eye.y),float(eye.z)};
            return vrBodyReference_;
        }
        outerReference_.reset();surfaceWalk_={};
        auto& next=Nearest(head);
        // C2 installs only exterior meshes; legacy room mesh/material IDs
        // have never been initialized in this reception scene.
        if(world_&&!forestReception_)next.PrepareRooms(*world_,head,head);
        const auto floor=next.FindVrFloor(head);
        if(!floor)return {};
        if(world_&&!forestReception_)next.PrepareRooms(*world_,head,*floor);
        if(!next.ClearVrHeight(*floor,1.65f))return {};
        walking_=&next;
        vrBodyReference_=next.Move(*floor,*floor,0.,true,true);
        return vrBodyReference_;
    }
    bool CanVrHeight(XMFLOAT3 nominal,float clearance)const{
        const auto reference=vrBodyReference_.value_or(nominal);
        if((receptionGround_&&!UrbanReception())||OnOuterSurface({reference.x,reference.y,reference.z}))return true;
        return Nearest(reference).ClearVrHeight(reference,clearance);
    }
    XMFLOAT3 Move(XMFLOAT3 previous,XMFLOAT3 proposed,double elapsed,bool gravity,bool reset,float clearance=1.65f){
        if(receptionGround_&&!UrbanReception()){
            if(gravity)if(auto ground=GroundHeight(proposed))proposed.y=*ground+clearance;
            return proposed;
        }
        // TERR exterior route stays outside the campus footprint.
        if(!benchCampusEnabled_){
            if(gravity&&terrain_.Catalogue().Contains(proposed.x,proposed.z))proposed.y=previous.y;
            return proposed;
        }
        auto& next=Nearest(proposed);
        if(world_&&!forestReception_)next.PrepareRooms(*world_,reset?proposed:previous,proposed);
        if(walking_!=&next){
            next.ContinueWalk(walking_);
            walking_=&next;
        }
        return next.Move(previous,proposed,elapsed,gravity,reset,clearance);
    }
    void Projectiles(std::span<const BuildingImpact> hits){
        for(const auto& hit:hits){
            if(hit.renderId==BuildingImpact::GroundCraterHit){
                ground_.AddCrater(hit.position,hit.origin.x);
                continue;
            }
            if(hit.geometryRevision!=revision_){
                // Recheck only the part of the segment known to have reached
                // the campus. Geometry beyond the original impact still needs
                // a full world query.
                const auto end=Add(hit.position,Scale(hit.direction,0.000291262136f));
                auto [owner,nearest]=ClosestPart(hit.origin,end);
                if(nearest)owner->Breach(*nearest,Add(hit.origin,Scale(Sub(end,hit.origin),nearest->fraction)));
                continue;
            }
            // A collective DXR hit carries an alternate render ID, not a
            // gameplay part ID. Resolve only its own canonical descendants.
            const auto children=world_?world_->ArchitecturalChildren(hit.renderId):
                std::span<const GpuResidentTileObject>{};
            for(auto& letter:letters_)
                if(letter->LotDistance(hit.position)<.05f&&
                   (children.empty()?letter->Projectile(hit.renderId,hit.position):
                    letter->ProjectileAggregate(children,hit.position)))break;
        }
    }
    // Read-only arbitration: use exactly the same building trace as Laser.
    bool LaserOccluded(XMFLOAT3 a,XMFLOAT3 b,float fraction){
        const auto nearest=ClosestPart(a,b).second;
        return nearest&&nearest->fraction<=fraction;
    }
    void EndLaser(){laserOwner_=nullptr;laserTracks_.clear();}
    bool Laser(LaserRay& ray,double solarTime){
        const auto body=solarTime>=0.?SolarBodyToCosmos(0,SolarBody(0,solarTime)):XMMatrixIdentity();
        const auto toLocal=XMMatrixInverse(nullptr,body);
        const auto a=TransformPoint(ray.origin,toLocal),b=TransformPoint(ray.end,toLocal);
        auto [owner,hit]=ClosestPart(a,b);
        if(!hit){EndLaser();return false;}
        const auto position=Add(a,Scale(Sub(b,a),hit->fraction));
        const auto source=hit->part.source?hit->part.source:hit->part.id;
        const bool continuous=owner==laserOwner_&&source==laserSource_;
        if(!continuous||Length(Sub(position,laserPosition_))>=.006f*OasisSceneUnitsPerMeter){
            owner->Saw(*hit,continuous?laserPosition_:position,position);
            laserOwner_=owner;
            laserSource_=source;
            laserPosition_=position;
        }
        ray.end=TransformPoint(position,body);
        return true;
    }
    // The short BETA beam reaches every structural source on its segment.
    // Preserve the existing wall Saw implementation, without truncating the
    // GPU ray or carrying a stroke from one building part into another.
    bool LaserAll(const LaserRay& ray,double solarTime){
        const auto body=solarTime>=0.?SolarBodyToCosmos(0,SolarBody(0,solarTime)):XMMatrixIdentity();
        const auto inv=XMMatrixInverse(nullptr,body);
        const auto a=TransformPoint(ray.origin,inv),b=TransformPoint(ray.end,inv);
        std::vector<LaserTrack> next;
        for(auto& letter:letters_)for(const auto& hit:letter->TraceAll(a,b)){
            auto* owner=letter.get();
            const uint64_t source=hit.part.source?hit.part.source:hit.part.id;
            if(std::any_of(next.begin(),next.end(),[&](const LaserTrack& t){return t.owner==owner&&t.source==source;}))continue;
            const auto position=Add(a,Scale(Sub(b,a),hit.fraction));
            const auto prior=std::find_if(laserTracks_.begin(),laserTracks_.end(),[&](const LaserTrack& t){return t.owner==owner&&t.source==source;});
            if(prior==laserTracks_.end()||Length(Sub(position,prior->position))>=.006f*OasisSceneUnitsPerMeter){
                owner->Saw(hit,prior==laserTracks_.end()?position:prior->position,position);
                next.push_back({owner,source,position});
            }else next.push_back(*prior);
        }
        laserTracks_=std::move(next);
        return !laserTracks_.empty();
    }
private:
    std::pair<BuildingSession*,std::optional<BuildingSession::Hit>> ClosestPart(XMFLOAT3 a,XMFLOAT3 b){
        std::optional<BuildingSession::Hit> nearest;
        BuildingSession* owner=nullptr;
        for(auto& letter:letters_){
            auto hit=letter->Trace(a,b);
            if(hit&&(!nearest||hit->fraction<nearest->fraction||
               (hit->fraction==nearest->fraction&&hit->part.id<nearest->part.id))){
                nearest=hit;
                owner=letter.get();
            }
        }
        return {owner,nearest};
    }
};
}
