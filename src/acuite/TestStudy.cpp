// Portable test, deliberately separate from the headset executable.
#include "Scene.h"
#include <cassert>
#include <iostream>
#include <cstring>
using namespace Relief;
void geometry(){
    static_assert(sizeof(Vertex)==28);
    for(int patch=0;patch<int(std::size(patches));++patch){
        Trial t{};t.patch=patch;
        for(auto kind:{Dictionary,Displace,Same,Positive}){
            double error=0;t.kind=kind;
            for(t.level=0;t.level<grades;++t.level){
                Pair p(t);
                assert(std::isfinite(p.normalMax)&&p.normalMax>=p.normalRms);
                assert(p.peak>=p.rms);
                assert((p.rms==0)==(kind==Same));
                if(kind==Dictionary){
                    assert(p.code>=0&&p.code<248&&p.rms>=error);error=p.rms;
                    int identical=0;
                    for(int i=0;i<121;++i)identical+=p.ref[i]==p.alt[i];
                    assert(identical>=40+keep[t.level]);
                }
                for(int j=0;j<=10;++j)for(int i=0;i<=10;++i)
                    if(!i||!j||i==10||j==10)assert(p.ref[11*j+i]==p.alt[11*j+i]);
                if(t.level!=grades-1)continue;
                for(t.cell=0;t.cell<3;++t.cell){
                    Scene a(p.ref,t,p.base()),b(p.alt,t,p.base());
                    assert(a.mesh.size()==b.mesh.size());
                    if(kind==Same)assert(!std::memcmp(a.mesh.data(),b.mesh.data(),a.mesh.size()*sizeof(Vertex)));
                    for(size_t i=0;i<a.mesh.size();++i){
                        const auto u=a.mesh[i],v=b.mesh[i];
                        assert(u.p.x==v.p.x&&u.p.z==v.p.z&&u.flex==v.flex);
                    }
                }
            }
        }
    }
}
int main(){
    geometry();
    for(int i=0;i<=grades;++i)for(int j=i;j<=grades;++j){
        Bounds b;
        for(int n=0;b.next()>=0;++n){
            assert(n<grades);int level=b.next();
            b.add(level,level<i?No:level<j?Unsure:Yes);
        }
        assert(b.hi==i&&b.clear==j);
    }
    size_t shortest=SIZE_MAX,longest=0;
    for(unsigned r=0;r<500;++r){
        Study s(r);std::mt19937 g(r);
        int check[cells][5]{};
        while(auto t=s.next()){
            assert(s.log.size()<cells*(grades*2+5));assert(t->level>=0&&t->level<grades);
            if(t->repeatOf>=0){
                auto a=s.log.at(t->repeatOf).trial;
                assert(a.kind==t->kind&&a.level==t->level&&a.cell==t->cell);
                assert((a.reverse!=t->reverse)+(a.motion!=t->motion)+(a.patch!=t->patch)==1);
                ++check[t->cell][a.reverse!=t->reverse?2:a.motion!=t->motion?3:4];
            }else if(t->kind>=Same)++check[t->cell][t->kind-Same];
            Answer a{*t};a.reply=r<3?Reply(r+1):Reply(1+g()%3);
            s.log.push_back(a);
            if(r<5){
                s.log.pop_back();auto u=s.next();
                assert(u&&u->kind==t->kind&&u->level==t->level&&u->patch==t->patch&&u->cell==t->cell);
                s.log.push_back(a);
            }
        }
        for(auto& set:check)for(int count:set)assert(count==1);
        shortest=std::min(shortest,s.log.size());longest=std::max(longest,s.log.size());
        if(r==3)assert(s.report(true).find("Séance terminée")!=std::string::npos);
    }
    std::cout<<"OK, 500 simulations, "<<shortest<<" to "<<longest<<" trials\n";
}
