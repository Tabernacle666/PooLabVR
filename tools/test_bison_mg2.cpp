// C++20, link with Core. No headset, atlas or D3D device required.
#include "../src/app/BisonMg2.h"
#include "../src/core/GpuInstanceVisual.h"
#include <cassert>
#include <cstdio>
using namespace OASIS::Lamar;
int main(){
    static_assert(block*block==OASIS_RIGID_BLOCK);
    std::vector<std::array<unsigned,4>> table;
    unsigned meshes=0;
    size_t triangles=0,vertices=0;
    auto compile=[&](const Model& m){
        vertices+=m.vertices.size();
        auto part=CompilePart(m,table,[&](const auto& indices){
            assert(!indices.empty()&&indices.size()%3==0);
            for(auto i:indices)assert(i<m.vertices.size());
            triangles+=indices.size()/3;
            return meshes++;
        });
        assert(part.count&&part.triangles==m.indices.size()/3);
        assert(table.back()[1]==0&&table.back()[0]==part.reference);
        for(unsigned i=1;i<part.count;++i)
            assert(table[part.first+i-1][1]>table[part.first+i][1]);
        return part;
    };
    auto value=[](unsigned bits){return std::bit_cast<float>(bits);};
    auto select=[&](unsigned first,float distance,float scale){
        const float depth=std::max(0.f,distance-value(table.at(first)[2])*scale);
        auto i=first;
        while(OASIS::Mg2Refine(value(table.at(i)[1])*scale,depth,1200.,1.1))++i;
        assert(i<meshes&&table[i][0]<meshes);
        return table[i][3];
    };
    Model body;body.Body();body.Coat(12400);
    const auto coat=compile(body);
    assert(coat.count>1);
    Part legs[72];
    for(unsigned j=0;j<72;++j){
        Model gait;gait.Legs(j/72.);legs[j]=compile(gait);
        assert(legs[j].triangles+coat.triangles==53713);
    }
    Formation recipes[patterns][72];
    for(unsigned p=0;p<patterns;++p)for(unsigned frame=0;frame<72;++frame){
        const auto recipe=FormationRecipe(table,p,frame,coat,legs);
        recipes[p][frame]=recipe;
        for(unsigned k=0;k<block*block;++k){
            const auto a=Member(p,k);
            auto pos=table.at(recipe.first+2*k),parts=table.at(recipe.first+2*k+1);
            assert(value(pos[0])==float(a.x)&&value(pos[2])==float(a.z));
            assert(parts[2]==2*(k/block*lanes+k%block));
            const auto scale=value(pos[3]);
            unsigned last=53713;
            for(float d:{0.f,1.f,10.f,100.f,1000.f,10000.f}){
                const auto n=select(parts[0],d,scale)+select(parts[1],d,scale);
                assert(n<=last&&n>0);
                if(d==0)assert(n==53713);
                last=n;
            }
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
    std::printf("cuts=%u triangles=%zu vertices=%zu table_bytes=%zu\n",meshes,triangles,vertices,table.size()*sizeof(table[0]));
}
