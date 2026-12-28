// C++20, link with Core. No headset, atlas or D3D device required.
#include "../src/app/BisonMg2.h"
#include "../src/core/GpuInstanceVisual.h"
#include "../src/forest/ForestCuts.h"
#include <cassert>
#include <cstdio>
using namespace OASIS::Lamar;
int main(){
    static_assert(block*block==OASIS_RIGID_BLOCK);
    std::vector<std::array<unsigned,4>> table;
    namespace F=OASIS::Forest;
    OASIS::SceneData scene;
    // No plant geometry or population is required to build the herd.
    scene.materials.resize(2);
    Model body;body.Body();body.Coat(12400);
    const auto coat=RegisterMobile(scene,std::move(body),1);
    Part legs[72];
    for(unsigned j=0;j<72;++j){
        Model gait;gait.Legs(j/72.);legs[j]=RegisterMobile(scene,std::move(gait),1);
    }
    assert(scene.meshes.indices.empty()&&scene.meshes.ranges.empty());
    const auto catalog=F::BuildMobileCatalog(scene);
    assert(catalog.plantModels==0&&catalog.mobileGroups==catalog.groups.size());
    // A plant bake in the same scene must ignore all 73 mobile sources.
    scene.meshes.vertices.resize(3);
    scene.meshes.vertices[1].position.x=1;
    scene.meshes.vertices[2].position.y=1;
    for(auto& v:scene.meshes.vertices)v.normal.z=1;
    scene.meshes.indices={0,1,2};
    auto& r=scene.meshes.ranges.emplace_back();
    r.vertexCount=3;r.indexCount=3;
    auto& plant=scene.canopy.assemblies.emplace_back();
    plant.meshes={0,0};plant.materials={0,0};
    const auto plants=F::BuildCatalog(scene);
    assert(plants.modelCount==1&&plants.mobileGroups==0&&plants.geometry.size()==2);
    F::Residency residency;
    residency.Init(catalog.groups,catalog.clusters,unsigned(catalog.vertices.size()),unsigned(catalog.indices.size()));
    auto cuts=F::BuildCuts(catalog,residency);
    assert(cuts.models.size()==73);
    auto full=[&](Part part){
        auto& m=cuts.models.at(part.model);
        unsigned triangles=0;
        for(auto id:cuts.variants.at(m.first+m.count-1).clusters)
            triangles+=catalog.clusters.at(id).indexCount/3;
        return triangles;
    };
    for(auto leg:legs)assert(full(coat)+full(leg)==53713);
    unsigned mobileResident=0;
    for(unsigned m=catalog.plantModels;m<catalog.modelCount;++m)
        for(auto g:cuts.models[m].groups)mobileResident+=residency.Table()[g].Loaded();
    assert(mobileResident&&mobileResident<catalog.mobileGroups);
    residency.Published();
    std::vector<unsigned> demand(cuts.models.size()),groups(catalog.groups.size()),hits(groups),hitCut(groups);
    const auto& last=cuts.models.back();
    demand.back()=last.first+last.count;
    F::ApplyFeedback(cuts,residency,demand,groups,hits,hitCut);
    assert(residency.Pending().empty());
    residency.Published();
    for(auto g:last.groups)hits[g]=1;
    F::ApplyFeedback(cuts,residency,demand,groups,hits,hitCut);
    assert(!residency.Pending().empty());
    F::RefreshMergedCuts(catalog,cuts,residency,hitCut);
    assert(last.mergedIndex!=F::Invalid);
    assert(cuts.variants.at(last.mergedIndex).error==0.f);
    const auto metadata=cuts.Metadata();
    assert(metadata.size()==4*cuts.models.size()+cuts.variants.size());
    for(auto g:last.groups)assert(residency.Table()[g].Loaded());
    const auto admitted=residency.Resident();
    residency.Published();
    demand.back()=0;
    F::ApplyFeedback(cuts,residency,demand,groups,hits,hitCut);
    assert(residency.Resident()==admitted&&residency.Unloaded()==0);
    auto value=[](unsigned bits){return std::bit_cast<float>(bits);};
    Formation recipes[patterns][72];
    for(unsigned p=0;p<patterns;++p)for(unsigned frame=0;frame<72;++frame){
        const auto recipe=FormationRecipe(table,p,frame,coat,legs);
        recipes[p][frame]=recipe;
        for(unsigned k=0;k<block*block;++k){
            const auto a=Member(p,k);
            auto pos=table.at(recipe.first+2*k),parts=table.at(recipe.first+2*k+1);
            assert(value(pos[0])==float(a.x)&&value(pos[2])==float(a.z));
            assert(parts[2]==2*(k/block*lanes+k%block));
            assert(parts[0]==coat.model&&parts[1]>0&&parts[1]<=72);
        }
    }
    for(unsigned n:{1u,63u,64u,511u,512u,513u,218000u,2000000u}){
        std::vector<unsigned char> seen(n*2),written(n*2);
        unsigned individual=0,groups=0;
        Blocks(n,0.,[&](unsigned,double,double,unsigned,double,unsigned count){
            if(count==block*block)++groups;else individual+=count*2;
        });
        assert(individual+groups*OASIS_RIGID_SPAN==2*n);
        unsigned direct=0,batch=0;
        Blocks(n,0.,[&](unsigned id,double,double,unsigned p,double,unsigned count){
            const auto base=individual+batch*OASIS_RIGID_SPAN;
            for(unsigned k=0;k<count;++k)for(unsigned j=0;j<2;++j){
                const auto key=id*2+table.at(recipes[p][0].first+2*k+1)[2]+j;
                const auto dst=count==block*block?base+k+j*OASIS_RIGID_BLOCK:direct++;
                assert(key<seen.size()&&!seen[key]++);
                assert(dst<written.size()&&!written[dst]++);
            }
            if(count==block*block)++batch;
        });
        assert(batch==groups&&direct==individual);
        std::printf("population=%u parts=%u headers=%u\n",n,n*2,groups+individual);
    }
    // A shrinking or empty frame still processes the old tail once so that
    // no previous animal can remain visible through an enabled PTLAS mask.
    unsigned previous=0;
    for(unsigned current:{436000u,2u,0u,0u,436000u}){
        const unsigned partitions=(std::max(current,previous)+255u)/256u;
        assert(partitions*256u>=current&&partitions*256u>=previous);
        previous=current;
    }
    std::printf("mobile groups=%u initial=%u mobile mask bytes per partition=%u\n",
        catalog.mobileGroups,mobileResident,4*((catalog.mobileGroups+31)/32));
}
