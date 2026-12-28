// Standalone C++20 tests. Never linked into the VR program.
#include "Visibility.h"
#include <cassert>
#include <iostream>
#include <cstring>
#include <set>
using namespace Relief;

void geometry(){
    static_assert(sizeof(Vertex)==28);
    float extent=0,lowest=90;
    for(int patch=0;patch<questions;++patch){
        Trial t{};t.patch=patch;
        for(auto kind:{Dictionary,Edges,Same}){
            double error=0;t.kind=kind;
            for(int n:{64,40,24,12,6,2,0}){
                if(kind!=Dictionary&&n)continue;
                t.preserve=n;
                Pair p(t);
                assert(std::isfinite(p.normalMax)&&p.normalMax>=p.normalRms);
                assert(p.peak>=p.rms);
                assert((p.rms==0)==(kind==Same));
                if(kind==Dictionary){
                    assert(p.code>=0&&p.code<248&&p.rms>=error);error=p.rms;
                    int identical=0;
                    for(int i=0;i<121;++i)identical+=p.ref[i]==p.alt[i];
                    assert(identical>=40+n);
                }
                for(int j=0;j<=10;++j)for(int i=0;i<=10;++i)
                    if(!i||!j||i==10||j==10)assert(p.ref[11*j+i]==p.alt[11*j+i]);
                if(n!=0)continue;
                for(t.track=covers;t.track<tracks;++t.track){
                    Scene a(p.ref,t,p.base()),b(p.alt,t,p.base());
                    assert(a.mesh.size()==b.mesh.size());
                    if(kind==Same)assert(!std::memcmp(a.mesh.data(),b.mesh.data(),a.mesh.size()*sizeof(Vertex)));
                    for(size_t i=0;i<a.mesh.size();++i){
                        const auto u=a.mesh[i],v=b.mesh[i];
                        assert(u.p.x==v.p.x&&u.p.z==v.p.z&&u.flex==v.flex);
                    }
                    for(t.view=0;t.view<rounds;t.view+=2){
                        float angle=float(pi*t.angle()/180);
                        float half=0;
                        for(auto scene:{&a,&b})for(auto& v:scene->mesh)
                            half=std::max(half,halfWidth(t,v));
                        float offset=half+float(pi/180);
                        for(auto scene:{&a,&b})for(auto& v:scene->mesh){
                            float z=t.distance()+v.p.z*cosf(angle)-v.p.y*sinf(angle);
                            float y=v.p.z*sinf(angle)+v.p.y*cosf(angle);
                            float depth=z*cosf(offset)-fabsf(v.p.x)*sinf(offset);
                            assert(depth>0&&atan2f(fabsf(v.p.x),z)<offset);
                            lowest=std::min(lowest,4+atan2f(y,depth)*float(180/pi));
                        }
                        extent=std::max(extent,(half+offset)*float(180/pi));
                    }
                }
            }
        }
    }
    assert(extent<40&&lowest>-90);
    std::cout<<"Nominal lateral extent "<<extent<<" deg, lowest elevation "<<lowest<<" deg\n";
}
void protocol(unsigned seed,int reply){
    Study s(seed);
    int nearTrials=0,dual=0;
    int count[tracks][rounds]{},nulls[covers]{},probes[tracks]{},reversed[2]{};
    std::set<int> used;
    std::mt19937 rng(seed);
    for(int i=0;i<questions;++i){
        auto z=s.next();assert(z);Trial t=*z;
        assert(t.patch>=0&&t.patch<questions&&used.insert(t.patch).second);
        ++count[t.track][t.view];
        nearTrials+=t.distance()==12;dual+=t.side();
        assert(!t.side()||t.distance()==30);
        nulls[t.cover()]+=t.kind==Same;
        probes[t.track]+=t.probe;reversed[t.side()]+=t.reverse;
        if(t.probe)assert(t.shared());
        if(i)assert(s.log.back().trial.cover()!=t.cover());
        Answer a{t};a.reply=reply?Reply(reply):Reply(1+rng()%3);
        if(seed==1&&reply==No){
            visibility(a,1080);
            assert(a.exposed>0&&a.exposed<=100);
            assert(t.cover()?a.exposed<100:a.exposed==100);
            assert(a.exposedError>=0&&a.exposedError<=100*Pair(t).peak+.001);
            if(t.kind==Same)assert(a.exposedError<.001);
        }
        s.log.push_back(a);
        if(seed<3){
            s.log.pop_back();auto again=s.next();
            assert(again&&again->patch==t.patch&&again->kind==t.kind&&again->preserve==t.preserve);
            s.log.push_back(a);
        }
    }
    assert(nearTrials==6&&dual==12);
    assert(!s.next()&&used.size()==questions);
    for(auto& row:count)for(int n:row)assert(n==1);
    for(int n:nulls)assert(n==1);
    for(int n:probes)assert(n==1);
    for(int n:reversed)assert(n==6);
    if(seed==1){
        auto txt=s.report(true);
        assert(txt.find("24/24")!=std::string::npos);
        if(reply==No)std::cout<<txt.substr(0,890)<<"\n";
    }
}
int main(){
    geometry();
    for(unsigned seed=0;seed<125;++seed)for(int reply=0;reply<=3;++reply)protocol(seed,reply);
    std::cout<<"500 sessions OK\n";
}
