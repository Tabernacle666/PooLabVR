// C++20, link with Core. No headset, atlas or D3D device required.
#include "../src/app/BisonMg2.h"
#include <cassert>
#include <cstdio>
using namespace OASIS::Lamar;
int main(){
    unsigned meshes=0;
    unsigned long long triangles=0;
    auto bake=[&](const Model& m){
        assert(!m.indices.empty()&&m.indices.size()%3==0);
        for(auto i:m.indices)assert(i<m.vertices.size());
        triangles+=m.indices.size()/3;
        return meshes++;
    };
    Model body,terminal;
    body.Body();body.Coat(12400);
    auto coat=CompilePart(body,terminal,bake);
    assert(coat.cuts.size()>1);
    auto check=[](const Part& part){
        assert(part.cuts.back().error==0);
        for(double scale:{.9,1.,1.1})for(double d:{0.,1.,10.,100.,1000.,10000.}){
            const auto& selected=part.Select(d,scale,1200.,1.1);
            const auto depth=std::max(0.,d-part.radius*scale);
            for(const auto& c:part.cuts){
                const bool fits=c.error*scale*1200.<=depth*1.1;
                if(c.mesh==selected.mesh){assert(fits);break;}
                assert(!fits);
            }
        }
    };
    check(coat);
    for(unsigned j=0;j<72;++j){
        Model gait,feet;gait.Legs(double(j)/72);
        auto legs=CompilePart(gait,feet,bake);
        check(legs);
        assert(legs.cuts.back().triangles+coat.cuts.back().triangles==53713);
        Model batch;
        for(unsigned i=0;i<block*block;++i){
            const auto a=Member(j%patterns,i);
            AppendPart(batch,terminal,{a.x,Bounce(a.phase)*a.scale,a.z},a.scale);
            AppendPart(batch,feet,{a.x,0,a.z},a.scale);
        }
        assert(batch.indices.size()==block*block*(terminal.indices.size()+feet.indices.size()));
        for(auto i:batch.indices)assert(i<batch.vertices.size());
    }
    std::vector<unsigned char> seen(218000);
    unsigned count=0;
    Blocks(unsigned(seen.size()),0.,[&](unsigned id,double,double,unsigned,double,unsigned n){
        for(unsigned i=0;i<n;++i){
            const auto key=id+i/block*lanes+i%block;
            assert(key<seen.size()&&!seen[key]);seen[key]=1;++count;
        }
    });
    assert(count==seen.size());
    std::printf("population=%u meshes=%u triangles=%llu\n",count,meshes,triangles);
}
