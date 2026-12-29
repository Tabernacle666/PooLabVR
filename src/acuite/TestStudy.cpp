// C++20, portable tests. Never linked into the headset executable.
#include "Visibility.h"
#include <cassert>
#include <iostream>
#include <set>
using namespace Relief;
int main(){
    static_assert(sizeof(Vertex)==28);
    std::set<std::string> places;
    for(auto& s:sites)places.insert(s.name);
    assert(places.size()==24);
    for(unsigned seed=0;seed<500;++seed){
        Study study(seed);
        std::set<int> seen;
        float clip=study.farPlane();
        int mix[tracks][2]{},controls[3]{},angle[tracks]{};
        float anchor[tracks]{};
        while(auto opt=study.next()){
            Trial t=*opt;auto& s=sites[t.patch];Pair p(t);
            assert(seen.insert(t.patch).second);
            ++mix[t.track()][t.side()];angle[t.track()]+=t.angle()==42;
            assert(t.distance()>0&&t.distance()+width<clip);
            if(!t.band()){++controls[t.material()];assert(p.ref==p.alt);}
            else assert(s.before>s.after&&p.visibleRms>0);
            if(!t.slot())anchor[t.track()]=t.range;
            if(t.slot()<2)assert(t.range==anchor[t.track()]&&p.peak==t.band()&&p.rms<=1.5&&p.normalRms<=3.2&&s.mode==2);
            double peak=0;
            for(int y=0;y<11;++y)for(int x=0;x<11;++x){
                float delta=p.alt[y*11+x]-p.ref[y*11+x];
                if(!x||!y||x==10||y==10)assert(delta==0);
                if(x>first&&x<last&&y>first&&y<last)peak=std::max(peak,std::abs(double(delta)));
            }
            assert(peak==p.peak);
            Answer a{t};a.reply=!t.band()?No:Reply(1+seed%3);
            if(seed==0){
                Scene ref(p.ref,t),alt(p.alt,t);
                assert(ref.mesh.size()==alt.mesh.size()&&ref.treeCount==alt.treeCount);
                assert(bool(ref.treeCount)==bool(t.cover()));
                float bound=0;
                for(size_t i=0;i<ref.mesh.size();++i){
                    auto u=ref.mesh[i],v=alt.mesh[i];
                    assert(u.p.x==v.p.x&&u.p.z==v.p.z&&u.flex==v.flex);
                    assert(std::isfinite(u.c.x+v.c.x));
                    bound=std::max({bound,halfWidth(t,u),halfWidth(t,v)});
                }
                if(t.side())assert(2*(bound*180/pi+1)<45);
                visibility(a,982.481f);
                std::cout<<t.patch<<" d="<<t.range<<" angle="<<t.angle()<<" band="<<t.band()<<" arc="<<p.arc(t)
                         <<" field="<<bound*180/pi<<" trees="<<ref.treeCount<<" triangles="<<ref.mesh.size()/3<<" visible="<<a.exposed<<std::endl;
                assert(a.exposed>0&&a.exposed<=100);
                if(!t.cover())assert(a.exposed==100);
            }
            study.log.push_back(a);
            auto next=study.next();study.log.pop_back();assert(study.next()->patch==t.patch);
            study.log.push_back(a);assert(bool(study.next())==bool(next));
            if(next)assert(study.next()->range==next->range);
        }
        assert(seen.size()==questions);
        for(int k=0;k<6;++k)assert(mix[k][0]==2&&mix[k][1]==2&&angle[k]==2);
        for(int k:controls)assert(k==1);
        auto report=study.report(true);
        assert(report.find("3/3")!=std::string::npos);
        if(!seed)std::cout<<report;
        if(seed==1){
            for(auto& a:study.log)if(!a.trial.band())a.reply=Yes;
            assert(study.report(true).find("fausses alertes")!=std::string::npos);
        }
    }
    Study mixed(839760406);
    while(auto t=mixed.next()){
        Answer a{*t};
        a.reply=!t->band()||t->band()==4?No:t->band()==5?Unsure:Yes;
        mixed.log.push_back(a);
    }
    auto text=mixed.report(true);
    assert(text.find("4 m   B 6 · X 0 · A 0")!=std::string::npos);
    assert(text.find("5 m   B 0 · X 6 · A 0")!=std::string::npos);
    assert(text.find("sortie de l'invisible")!=std::string::npos);
    std::cout<<"500 sessions OK\n";
}
