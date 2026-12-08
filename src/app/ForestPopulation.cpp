#include "ForestPopulation.h"
#include "BotanicalVariation.h"
#include "OrganicForest.h"
#include <algorithm>
#include <bit>
#include <cmath>

namespace OASIS::Forest {
Population BuildPopulation(const SceneData& scene,const BuildingCampus& building,const AtmosphereSettings& atmosphere){
    const auto& territory=building.Territory();
    Population result;
    result.groundY=territory.Position({0,0},0u).y;
    result.treesPerCell=TreeSlotsPerCell; // candidate capacity, never a compulsory occupancy
    constexpr uint32_t cells=ContinentalCells;
    static_assert(TerritorialCatalog::CellsPerSide==1000);
    if(scene.canopy.assemblies.size()!=ContinentalTreeModels)Fail("Forest biology model order");
    if(scene.canopy.assemblies[3].variation!=BushyBroadleafVariant||
       scene.canopy.assemblies[4].variation!=YoungTreeVariant||
       scene.canopy.assemblies[5].variation!=VeteranBroadleafVariant||
       scene.canopy.assemblies[6].variation!=YoungTreeVariant||
       scene.canopy.assemblies[7].variation!=YoungTreeVariant)Fail("Forest biology age recipes");
    result.instances.reserve(size_t(cells)*6u);
    std::array<float,ContinentalTreeModels> radius{};
    for(unsigned model=0;model<radius.size();++model){
        const auto& assembly=scene.canopy.assemblies[model];
        // Actual horizontal crown/root envelope, not a height-inflated sphere.
        for(const auto& p:assembly.placements)for(const auto& end:{p.root,p.tip})
            radius[model]=std::max(radius[model],std::hypot(end.x,end.z)+std::max(p.radius0,p.radius1));
    }
    const auto domain=territory.Domain();
    const auto densityAt=[&](XMFLOAT3 p){
        return BotanicalVariation::ForestDensity(float(p.x-domain.left),float(p.z-domain.front));
    };
    const auto random=[](uint32_t seed,uint32_t salt){return BotanicalVariation::Random(seed^salt);};
    // Check nearby accepted trunks across cell boundaries. Crowns may overlap;
    // this is natural competition, not a uniform minimum-distance plantation.
    std::vector<uint32_t> cellStart(size_t(cells)+1u);
    const auto isYoung=[](unsigned model){return model==4u||model>=6u;};
    for(int z=0;z<TerritorialCatalog::CellsPerSide;++z)for(int x=0;x<TerritorialCatalog::CellsPerSide;++x){
        const TerritorialCatalog::Cell cell{x,z};
        const uint32_t index=ContinentalCellIndex(cell);
        cellStart[index]=uint32_t(result.instances.size());
        for(unsigned ordinal=0;ordinal<TreeSlotsPerCell;++ordinal){
            const uint32_t seed=TerritorialCatalog::Seed(cell,0x54524545u^(ordinal+1u)*0x9e3779b9u);
            const auto pos=territory.Position(cell,0x504c414eu^(ordinal+1u)*0x85ebca6bu);
            const float d=densityAt(pos);
            const bool young=ordinal>=2u;
            const float grove=BotanicalVariation::Field(float(pos.x-domain.left),float(pos.z-domain.front),37.f,0x47524f56u);
            // Eight young candidate slots vs two established-tree slots:
            // fourfold regeneration opportunity, strongest in dense groves.
            const float chance=young?std::clamp(d*(.5f+.5f*d)*(.65f+.7f*grove),0.f,1.f):std::min(1.f,1.12f*d);
            if(random(seed,0x44454e53u)>=chance)continue;
            const float roll=random(seed,0x53504543u);
            unsigned species=roll<atmosphere.firShare?0u:roll<atmosphere.firShare+atmosphere.spruceShare?1u:2u;
            const float growth=BotanicalVariation::Plant(random(seed,0x414745u),atmosphere.treeMin,atmosphere.treeMax);
            // Rare conifers are emergent adults, not saplings hidden among
            // the deciduous canopy. Preserve the species roll and candidate IDs.
            const bool conifer=species<2u;
            unsigned model=species;
            if(!conifer)model=young?4u:growth<.80f?2u:growth<1.25f?3u:5u;
            const bool youngTree=isYoung(model);
            const float sizeRoll=random(seed,0x53495a45u);
            const float scale=conifer?std::lerp(2.1f,2.7f,sizeRoll):std::lerp(.85f,1.15f,sizeRoll);
            if(!building.AllowsTree(pos,radius[model]*scale))continue;
            bool separated=true;
            for(int dz=-1;dz<=0&&separated;++dz)for(int dx=-1;dx<=1&&separated;++dx){
                const TerritorialCatalog::Cell c{x+dx,z+dz};
                if(!TerritorialCatalog::Valid(c)||(dz==0&&dx>0))continue;
                const uint32_t neighbour=ContinentalCellIndex(c);
                const size_t begin=cellStart[neighbour],end=neighbour==index?result.instances.size():cellStart[neighbour+1u];
                for(size_t k=begin;k<end;++k){
                    const auto& other=result.instances[k];
                    const bool otherYoung=isYoung(other.species);
                    const float gap=youngTree&&otherYoung?.48f:youngTree||otherYoung?.85f:2.2f;
                    if(std::hypot(pos.x-other.x,pos.z-other.z)<gap){separated=false;break;}
                }
            }
            if(!separated)continue;
            result.instances.push_back({pos.x,pos.z,scale,XM_2PI*random(seed,0x816u),model,ContinentalTreeId(cell,ordinal)});
        }
        cellStart[index+1u]=uint32_t(result.instances.size());
    }
    if(!scene.forestUnderstory.empty()){
        if(scene.forestUnderstory.size()!=7u)Fail("Continental understory model order");
        result.fernBakedDensity=.25f*float(std::clamp(std::lround(atmosphere.fernDensity*4.f),4l,16l));
        for(unsigned family=0;family<2u;++family)
            for(int z=0;z<TerritorialCatalog::CellsPerSide;++z)for(int x=0;x<TerritorialCatalog::CellsPerSide;++x){
                const TerritorialCatalog::Cell cell{x,z};
                const unsigned slots=family?FruitSlotsPerCell:FernSlotsPerCell;
                for(unsigned ordinal=0;ordinal<slots;++ordinal){
                    const uint32_t seed=TerritorialCatalog::Seed(cell,(family?0x46525549u:0x4645524eu)^(ordinal+1u)*0x9e3779b9u);
                    const auto pos=territory.Position(cell,(family?0x42555348u:0x46524f54u)^(ordinal+1u)*0x85ebca6bu);
                    const float d=densityAt(pos);
                    const float patch=BotanicalVariation::Field(float(pos.x-domain.left),float(pos.z-domain.front),19.f,family?0x46525549u:0x4645524eu);
                    const float chance=std::clamp(d*(.65f+.70f*patch)*(family?1.f:.92f),0.f,1.f);
                    if(random(seed,0x434f5645u)>=chance)continue;
                    const unsigned form=seed%3u,model=family*3u+form;
                    float scale=1.f;
                    if(family){
                        constexpr float lo[]{.75f,.667f,.727f},hi[]{1.25f,1.333f,1.273f};
                        scale=std::clamp(BotanicalVariation::Plant(random(seed,0x5343414cu),
                            atmosphere.fruitMin,atmosphere.fruitMax),lo[form],hi[form]);
                    }
                    if(!building.AllowsTree(pos,scene.forestUnderstory[model].radius*scale))continue;
                    const uint32_t id=family?ContinentalFruitId(cell,ordinal):
                        1u+TreeIdLimit+FernSlotsPerCell*ContinentalCellIndex(cell)+ordinal;
                    const uint32_t densityKey=uint32_t(random(seed,0x44454e53u)*16777215.f);
                    result.instances.push_back({pos.x,pos.z,scale,XM_2PI*random(seed,0x816u),ContinentalTreeModels+model,id,{0u,densityKey}});
                }
            }
    }
    if(scene.forestUnderstory.size()==7u){
        constexpr unsigned side=TerritorialCatalog::CellsPerSide;
        constexpr unsigned grassModel=ContinentalTreeModels+6u;
        // Keep the original three normal stands and their IDs/positions.
        // The formerly omitted cell gets a short stand with its own stable ID.
        // Append the new range after all existing grass IDs to preserve ordering.
        std::vector<Instance> lowGrass;
        lowGrass.reserve(ContinentalCells/4u);
        for(unsigned gz=0;gz<side/2u;++gz)for(unsigned gx=0;gx<side/2u;++gx){
            const TerritorialCatalog::Cell block{int(2u*gx),int(2u*gz)};
            const uint32_t blockSeed=TerritorialCatalog::Seed(block,0x47524153u);
            const unsigned omitted=blockSeed%4u;
            unsigned slot=0;
            for(unsigned q=0;q<4u;++q){
                const bool low=q==omitted;
                const uint32_t blockIndex=gz*(side/2u)+gx;
                const uint32_t id=low?1u+GrassHighIdLimit+blockIndex:
                    1u+FruitIdLimit+3u*blockIndex+slot++;
                const TerritorialCatalog::Cell cell{block.x+int(q%2u),block.z+int(q/2u)};
                const auto seed=TerritorialCatalog::Seed(cell,0x47524153u);
                const auto pos=territory.Position(cell,0x47524150u);
                // Smooth density plus the actual accepted local canopy.
                // The continuous kernel reaches zero before the search edge.
                float cover=0.f;
                for(int dz=-2;dz<=2;++dz)for(int dx=-2;dx<=2;++dx){
                    const TerritorialCatalog::Cell neighbourCell{cell.x+dx,cell.z+dz};
                    if(!TerritorialCatalog::Valid(neighbourCell))continue;
                    const auto index=ContinentalCellIndex(neighbourCell);
                    for(uint32_t k=cellStart[index];k<cellStart[index+1u];++k){
                        const auto& tree=result.instances[k];
                        const float reach=std::min(9.f,2.f+radius[tree.species]*tree.scale);
                        const float r=std::hypot(pos.x-tree.x,pos.z-tree.z)/reach;
                        const float w=std::max(0.f,1.f-r*r);
                        cover+=w*w*(isYoung(tree.species)?.30f:1.f);
                    }
                }
                const float d=std::clamp(.75f*densityAt(pos)+.25f*std::min(1.f,cover*.65f),0.f,1.f);
                const auto smooth=[](float x){x=std::clamp(x,0.f,1.f);return x*x*(3.f-2.f*x);};
                // Continuous habitat height, with a visible minimum everywhere.
                // Keep the same stand IDs, positions, density and horizontal extent.
                constexpr float gladeHeight=1.68f,forestHeight=.35f,minHeight=.25f;
                const float height=d<.55f?std::lerp(gladeHeight,forestHeight,smooth(d/.55f)):
                    std::lerp(forestHeight,minHeight,smooth((d-.55f)/.45f));
                if(!building.AllowsTree(pos,scene.forestUnderstory[6].radius))continue;
                const float factor=low?std::lerp(.85f,1.f,random(seed,0x4c4f5748u)):
                    (.94f+.12f*random(seed,0x48454947u));
                const float varied=std::clamp(height*factor,minHeight,gladeHeight);
                auto& target=low?lowGrass:result.instances;
                target.push_back({pos.x,pos.z,1.f,XM_2PI*random(seed,0x816u),
                    grassModel,id,{0u,std::bit_cast<uint32_t>(varied)}});
            }
        }
        result.instances.insert(result.instances.end(),lowGrass.begin(),lowGrass.end());
    }
    if(!std::is_sorted(result.instances.begin(),result.instances.end(),[](const Instance& a,const Instance& b){return a.id<b.id;}))
        Fail("Continental biology identity order");
    return result;
}
}
