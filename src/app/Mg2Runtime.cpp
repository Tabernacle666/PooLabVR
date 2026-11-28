#include "Mg2Catalog.h"
#include "OasisMetric.h"
#include "OrganicForest.h"
#include "BotanicalVariation.h"
#include "AppSession.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <limits>
#include <unordered_map>

namespace OASIS {
bool Mg2Catalog::PrepareForest(const BuildingSiteTerrain& terrain,std::span<const BuildingFootprint> sites,
                              unsigned treeDensity,unsigned variantsPerSpecies){
    forest_.clear();
    plantedCells_=0;
    if(terrain.soil.empty())return false;
    const auto started=QpcCounter();
    const auto envelopes=BuildOrganicTreeEnvelopes(variantsPerSpecies);
    float minScale=std::numeric_limits<float>::max(),maxScale=0.f;
    size_t giantTrees=0,limitedTrees=0;
    constexpr float units=OasisSceneUnitsPerMeter;
    // One candidate per 64 m2 at the default density, before crown checks.
    const float spacingMeters=float(BotanicalVariation::TreeSpacingMeters(treeDensity));
    std::vector<BotanicalVariation::TreeCrown> plantedCrowns;
    size_t crownRejected=0;
    const float spacing=spacingMeters*units;
    double soilArea=0.;
    for(const auto& t:terrain.soil){
        const auto ab=Sub(t[1],t[0]),ac=Sub(t[2],t[0]);
        soilArea+=.5*std::abs(double(ab.x)*ac.z-double(ab.z)*ac.x)/(double(units)*units);
    }
    float left=std::numeric_limits<float>::max(),right=-left,front=left,back=-left;
    for(const auto& triangle:terrain.soil)for(const auto& p:triangle){
        left=std::min(left,p.x);right=std::max(right,p.x);
        front=std::min(front,p.z);back=std::max(back,p.z);
    }
    // Bin triangles for fast height sampling after the surface has been
    // tessellated. Avoid the previous candidates x all-triangles scan.
    constexpr float binWidth=4.36893203f;
    const auto coordinate=[=](float p){return int32_t(std::floor(p/binWidth));};
    const auto key=[](int32_t x,int32_t z){return (uint64_t(uint32_t(x))<<32)|uint32_t(z);};
    std::unordered_map<uint64_t,std::vector<uint32_t>> bins;
    for(uint32_t i=0;i<terrain.soil.size();++i){
        const auto& t=terrain.soil[i];
        const int32_t loX=coordinate(std::min({t[0].x,t[1].x,t[2].x}));
        const int32_t hiX=coordinate(std::max({t[0].x,t[1].x,t[2].x}));
        const int32_t loZ=coordinate(std::min({t[0].z,t[1].z,t[2].z}));
        const int32_t hiZ=coordinate(std::max({t[0].z,t[1].z,t[2].z}));
        for(int32_t x=loX;x<=hiX;++x)for(int32_t z=loZ;z<=hiZ;++z)
            bins[key(x,z)].push_back(i);
    }
    const auto height=[&](float x,float z)->std::optional<float>{
        const auto cell=bins.find(key(coordinate(x),coordinate(z)));
        if(cell==bins.end())return {};
        std::optional<float> best;
        for(const auto index:cell->second){
            const auto& [a,b,c]=terrain.soil[index];
            const auto ab=Sub(b,a),ac=Sub(c,a);
            const float det=ab.x*ac.z-ab.z*ac.x;
            if(std::abs(det)<0.00000848336316f)continue;
            const float dx=x-a.x,dz=z-a.z;
            const float u=(dx*ac.z-dz*ac.x)/det,v=(ab.x*dz-ab.z*dx)/det;
            if(u<-1.e-5f||v<-1.e-5f||u+v>1.00001f)continue;
            const float y=a.y+u*ab.y+v*ac.y;
            if(!best||y>*best)best=y;
        }
        return best;
    };
    const auto hash=[](uint32_t n){
        n^=n>>16;n*=0x7feb352du;n^=n>>15;
        n*=0x846ca68bu;n^=n>>16;
        return float(n&0x00ffffffu)/16777215.f;
    };
    // Freeze the original OASIS soil lattice origin and legacy seed stride.
    // They are authoring coordinates, not the current terrain's extent or
    // a streaming radius. Extending terrain never reseeds existing trees.
    constexpr float anchorX=-96.88636779785156f,anchorZ=62.48756790161133f;
    constexpr float legacyRight=98.14971160888672f,legacyBack=255.6785430908203f;
    const int32_t legacyColumns=int32_t(std::floor((legacyRight-anchorX)/spacing));
    const int32_t legacyRows=int32_t(std::floor((legacyBack-anchorZ)/spacing));
    const int32_t x0=int32_t(std::floor((left-anchorX)/spacing));
    const int32_t x1=int32_t(std::ceil((right-anchorX)/spacing));
    const int32_t z0=int32_t(std::floor((front-anchorZ)/spacing));
    const int32_t z1=int32_t(std::ceil((back-anchorZ)/spacing));
    for(int32_t iz=z0;iz<z1;++iz){
        for(int32_t ix=x0;ix<x1;++ix){
            const float x=anchorX+(float(ix)+.5f)*spacing;
            const float z=anchorZ+(float(iz)+.5f)*spacing;
            const bool legacy=ix>=0&&ix<legacyColumns&&iz>=0&&iz<legacyRows;
            if(!legacy&&x>=anchorX&&x<=legacyRight&&z>=anchorZ&&z<=legacyBack)continue;
            const uint32_t cell=legacy?uint32_t(iz)*uint32_t(legacyColumns)+uint32_t(ix):
                uint32_t(ix)*0x9e3779b9u^uint32_t(iz)*0x85ebca6bu^0x4f415349u;
            const uint32_t seed=0x4f415349u^((cell+1u)*0x9e3779b9u);
            const float px=x+(hash(seed^0x314u)-.5f)*spacing*BotanicalVariation::TreeJitter;
            const float pz=z+(hash(seed^0x928u)-.5f)*spacing*BotanicalVariation::TreeJitter;
            const auto y=height(px,pz);
            if(!y)continue;
            const size_t species=BotanicalVariation::TreeSpecies(hash(seed^0x611u));
            const float baseline=units*(.83f+.38f*hash(seed^0x21au));
            const float scale=baseline;
            const float crown=(species==2u?3.6f:3.3f)*scale;
            constexpr float foundationMargin=.65f*units;
            const bool foundation=std::any_of(sites.begin(),sites.end(),[&](const auto& site){
                const float sx=std::clamp(px,site.origin.x,site.origin.x+site.width);
                const float sz=std::clamp(pz,site.origin.z,site.origin.z+site.depth);
                return std::hypot(px-sx,pz-sz)<crown+foundationMargin;
            });
            if(foundation)continue;
            const XMFLOAT3 root{px,*y,pz};
            const auto local=Sub(root,SpectacleCenter);
            const float horizontal=std::hypot(local.x,local.z)+crown;
            const float vertical=std::max(std::abs(local.y),
                                          std::abs(local.y+(species==1u?12.6f:11.8f)*scale));
            // Retain the authored island silhouette only on the original campus.
            if(legacy&&std::hypot(horizontal,vertical)>SpectacleRadius-1.60194175f)continue;
            const float halfYaw=XM_PI*hash(seed^0x816u);
            const float requested=BotanicalVariation::Tree(hash(seed^0x21au));
            const unsigned variant=BotanicalVariation::TreeForm(cell,variantsPerSpecies,requested);
            const auto& envelope=envelopes.at(size_t(variant)*3u+species);
            const auto fits=[&](float s){
                const float radius=envelope.radius*s;
                const bool overlaps=std::any_of(sites.begin(),sites.end(),[&](const auto& site){
                    const float sx=std::clamp(px,site.origin.x,site.origin.x+site.width);
                    const float sz=std::clamp(pz,site.origin.z,site.origin.z+site.depth);
                    return std::hypot(px-sx,pz-sz)<radius+foundationMargin;
                });
                const float h=std::hypot(local.x,local.z)+radius;
                const float v=std::max(std::abs(local.y+envelope.low*s),
                                       std::abs(local.y+envelope.high*s));
                return !overlaps&&(!legacy||std::hypot(h,v)<=SpectacleRadius-1.60194175f);
            };
            float fitted=requested*units;
            if(!fits(fitted)){
                // The original candidate grid remains unchanged; fit the
                // specimen rather than dropping an accepted planting site.
                float lo=.35f*units,hi=fitted;
                if(!fits(lo))continue;
                for(unsigned i=0;i<18u;++i){
                    const float mid=(lo+hi)*.5f;
                    if(fits(mid))lo=mid;else hi=mid;
                }
                fitted=lo;++limitedTrees;
            }
            const BotanicalVariation::TreeCrown canopy{px,pz,envelope.radius*fitted};
            if(std::any_of(plantedCrowns.begin(),plantedCrowns.end(),
                           [&](const auto& other){return BotanicalVariation::CrownsOverlap(canopy,other);})){
                ++crownRejected;
                continue;
            }
            plantedCrowns.push_back(canopy);
            const float relative=fitted/units;
            minScale=std::min(minScale,relative);maxScale=std::max(maxScale,relative);
            giantTrees+=relative>=2.8f;
            forest_.push_back({species,{root,{0.f,std::sin(halfYaw),0.f,std::cos(halfYaw)}},fitted,cell,variant,
                TerritorialIdentity(TerritorialProducer::Tree,ix,iz)});
            ++plantedCells_;
        }
    }
    prepareMs_+=1000.0*QpcSeconds(QpcCounter()-started);
    char densityLine[256];
    std::snprintf(densityLine,sizeof(densityLine),
        "arb3_population spacing_m=%.3f target_trees_ha=%.2f soil_projected_m2=%.2f actual_trees=%zu actual_trees_ha=%.2f crown_rejected=%zu projected_pair_overlap_pct_max=5\r\n",
        spacingMeters,10000.0/(double(spacingMeters)*spacingMeters),soilArea,forest_.size(),
        soilArea>0.?10000.0*double(forest_.size())/soilArea:0.,crownRejected);
    DiagnosticLine(densityLine);
    std::snprintf(densityLine,sizeof(densityLine),
        "arb5_4_tree_scale min=%.3f max=%.3f giant_ge_2_8=%zu spatially_limited=%zu\r\n",
        forest_.empty()?0.f:minScale,maxScale,giantTrees,limitedTrees);
    DiagnosticLine(densityLine);
    return !forest_.empty();
}

Mg2Worktop::Layout Mg2Worktop::Fit(Buildings::MountSurface surface,float width,float depth,uint64_t stableHost)const{
    Layout result;
    std::vector<Buildings::Rect> occupied;
    std::vector<size_t> placedEntries;
    constexpr float gap=.006f;
    constexpr float separation=gap-1.e-6f;
    const auto& candidates=surfaces[size_t(surface)];
    const size_t limit=surface==Buildings::MountSurface::OfficeDesktop?12u:11u;
    for(size_t i=0;i<candidates.size()&&occupied.size()<limit;++i){
        const auto& prop=candidates[i];
        // Keep every source asset unique per desk, even if the optional
        // authoring catalogue contains additional mugs, notebooks or mice.
        if(std::find(placedEntries.begin(),placedEntries.end(),prop.sourceEntry)!=placedEntries.end())
            continue;
        uint64_t seed=stableHost^(uint64_t(i+1u)*0x9e3779b97f4a7c15ull);
        seed^=seed>>30;seed*=0xbf58476d1ce4e5b9ull;
        seed^=seed>>27;seed*=0x94d049bb133111ebull;seed^=seed>>31;
        if(double(uint32_t(seed))/4294967296.0>=double(prop.chance))continue;
        const float left=-width*.5f+gap-prop.lower.x,right=width*.5f-gap-prop.upper.x;
        const float front=-depth*.5f+gap-prop.lower.z,back=depth*.5f-gap-prop.upper.z;
        if(left>right||front>back)continue;
        std::vector<float> xs{std::clamp(prop.offset.x,left,right),left,right};
        std::vector<float> zs{std::clamp(prop.offset.z,front,back),front,back};
        // A free position nearest the authored offset lies on that offset
        // or on a boundary of the plate or an already placed footprint.
        for(const auto& used:occupied){
            xs.push_back(std::clamp(used.left-prop.upper.x-gap,left,right));
            xs.push_back(std::clamp(used.right-prop.lower.x+gap,left,right));
            zs.push_back(std::clamp(used.front-prop.upper.z-gap,front,back));
            zs.push_back(std::clamp(used.back-prop.lower.z+gap,front,back));
        }
        float best=std::numeric_limits<float>::infinity();
        XMFLOAT3 offset{};
        Buildings::Rect footprint{};
        for(const float x:xs)for(const float z:zs){
            const float dx=x-prop.offset.x,dz=z-prop.offset.z,cost=dx*dx+dz*dz;
            if(cost>=best)continue;
            const Buildings::Rect bounds{x+prop.lower.x,z+prop.lower.z,x+prop.upper.x,z+prop.upper.z};
            const bool overlaps=std::any_of(occupied.begin(),occupied.end(),[&](const auto& used){
                return bounds.left<used.right+separation&&bounds.right>used.left-separation&&
                       bounds.front<used.back+separation&&bounds.back>used.front-separation;
            });
            if(overlaps)continue;
            best=cost;
            // Place the lowest actual vertex on the desktop surface.
            offset={x,prop.offset.y-prop.lower.y+tabletopClearance,z};
            footprint=bounds;
        }
        if(!std::isfinite(best))continue;
        occupied.push_back(footprint);
        placedEntries.push_back(prop.sourceEntry);
        result.keyboards+=(prop.kind==PropKind::Keyboard);
        for(auto part:prop.parts){
            part.current.p=offset;
            part.previous=part.current;
            result.parts.push_back(part);
        }
    }
    return result;
}

void Mg2Catalog::InstallForest(SceneData& scene,WorldRegistry& world,unsigned variantsPerSpecies)const{
    constexpr int32_t forestLayer=64;
    const auto before=scene.mg2ForestParts.size();
    if(forest_.empty())return;
    const auto models=BuildOrganicTreeSources(scene,variantsPerSpecies);
    std::vector<WorldObject> instances;
    instances.reserve(forest_.size()*2u);
    std::vector<uint64_t> identities;identities.reserve(forest_.size()*2u);
    std::vector<uint32_t> assemblies;
    assemblies.reserve(forest_.size());
    uint64_t sourceTriangles=0,instanceTriangles=0;
    for(const auto& model:models)sourceTriangles+=model.triangles;
    for(const auto& plant:forest_){
        const auto& variants=scene.canopy.species.at(plant.entry).assemblies;
        const auto assembly=variants.at(plant.variant);
        const auto& model=models.at(assembly);
        assemblies.push_back(assembly);
        instanceTriangles+=model.triangles;
        uint32_t route=0;
        for(auto part:model.parts){
            part.current=part.previous=plant.pose;
            part.scale={plant.scale,plant.scale,plant.scale};
            part.tileLayer=forestLayer;
            instances.push_back(part);
            identities.push_back(plant.identity+route++);
        }
    }
    world.CreateCanopyBatch(instances,assemblies,identities);
    char line[320];
    std::snprintf(line,sizeof(line),
        "mg2_foret_3d cellules=%zu arbres=%zu especes=%zu instances=%zu "
        "triangles_3d_source=%llu triangles_instancies=%llu sources_clas=%zu cartes_alpha=1\r\n",
        plantedCells_,forest_.size(),scene.canopy.species.size(),instances.size(),
        static_cast<unsigned long long>(sourceTriangles),
        static_cast<unsigned long long>(instanceTriangles),
        scene.mg2ForestParts.size()-before);
    DiagnosticLine(line);
    std::snprintf(line,sizeof(line),
        "canopy_plants_total=%zu canopy_parts_unique=%zu canopy_assemblies=%zu canopy_variants_per_species=%u\r\n",
        forest_.size(),scene.canopy.parts.size(),scene.canopy.assemblies.size(),variantsPerSpecies);
    DiagnosticLine(line);
}

void Mg2Catalog::WriteSummary()const{
    uint64_t triangles=0,preparedTriangles=0;
    size_t prepared=0,meshes=0,materials=0,textures=0;
    for(const auto& entry:entries_){
        triangles+=entry.triangles;
        if(!entry.scene)continue;
        ++prepared;
        preparedTriangles+=entry.triangles;
        meshes+=entry.scene->meshes.ranges.size();
        materials+=entry.scene->materials.size();
        textures+=entry.scene->textures.size();
    }
    char line[320];
    std::snprintf(line,sizeof(line),"mg2_catalog pack_revision=%llu assets=%zu triangles=%llu assets_prepares=%zu "
        "triangles_prepares=%llu meshes_prepares=%zu materials_prepares=%zu textures_preparees=%zu preparation_ms=%.2f\r\n",
        static_cast<unsigned long long>(packRevision_),entries_.size(),static_cast<unsigned long long>(triangles),
        prepared,static_cast<unsigned long long>(preparedTriangles),meshes,materials,textures,prepareMs_);
    DiagnosticLine(line);
    using Buildings::MountSurface;
    std::snprintf(line,sizeof(line),"mg2_liaisons bureau=%zu reunion=%zu bandes_foret=%zu\r\n",
        worktops_[size_t(MountSurface::OfficeDesktop)].size(),worktops_[size_t(MountSurface::MeetingTable)].size(),
        forestRows_.size());
    DiagnosticLine(line);
}
}
