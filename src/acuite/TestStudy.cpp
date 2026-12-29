// C++20, portable tests. Never linked into the headset executable.
#include "Visibility.h"
#include "NativeTrees.h"
#include <cassert>
#include <iostream>
#include <set>
using namespace Relief;
int main(){
    static_assert(sizeof(Vertex)==28);
    static_assert(width==500);
    float radius[4],height[4];
    unsigned counts[4];
    for(unsigned i=0;i<4;++i){
        auto tree=nativeBroadleaf(i);
        assert(tree.woodTriangles>0&&tree.woodTriangles<tree.normals.size());
        assert(tree.indices.size()==3*tree.normals.size());
        assert(*std::max_element(tree.indices.begin(),tree.indices.end())<tree.positions.size());
        radius[i]=tree.radius;height[i]=tree.height;counts[i]=unsigned(tree.normals.size());
    }
    std::set<std::string> places;
    for(auto& s:sites)places.insert(s.name);
    assert(places.size()==24);
    for(unsigned seed=0;seed<500;++seed){
        Study study(seed);
        std::set<int> seen;
        float clip=study.farPlane();
        int mix[tracks][2]{},controls[3]{},angle[tracks]{};
        int features[std::size(bands)]{};
        while(auto opt=study.next()){
            Trial t=*opt;auto& s=sites[t.patch];Pair p(t);
            assert(seen.insert(t.patch).second);
            ++mix[t.track()][t.side()];angle[t.track()]+=t.angle()==42;
            assert(t.distance()>0&&t.distance()+width<clip);
            if(!t.band()){++controls[t.material()];assert(p.ref==p.alt);}
            else assert(s.mode>=1&&s.mode<=5&&s.before>s.after&&p.rms>0&&p.peak==4&&p.rms<=1.5&&p.normalRms<=3.2);
            ++features[t.band()];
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
                a.treeCount=ref.trees.size();
                for(size_t i=0;i<a.treeCount;++i){
                    auto u=ref.trees[i],v=alt.trees[i];
                    assert(u.root.x==v.root.x&&u.root.z==v.root.z&&u.scale==v.scale&&u.model==v.model&&u.phase==v.phase);
                    a.triangleCount+=counts[u.model];
                    for(auto tr:{u,v})bound=std::max(bound,crownWidth(t,tr,radius[tr.model],height[tr.model]));
                }
                for(size_t i=0;i<ref.mesh.size();++i){
                    auto u=ref.mesh[i],v=alt.mesh[i];
                    assert(u.p.x==v.p.x&&u.p.z==v.p.z&&u.flex==v.flex);
                    assert(std::isfinite(u.c.x+v.c.x));
                    bound=std::max({bound,halfWidth(t,u),halfWidth(t,v)});
                }
                float vert=0;
                for(const auto* g:{&p.ref,&p.alt})for(int j=0;j<121;++j){
                    double z=step*(5-j/11),y=(*g)[j],angle=t.angle()*pi/180;
                    double depth=t.distance()+cos(angle)*z-sin(angle)*y;
                    assert(depth>0&&depth<clip);
                    vert=std::max(vert,float(atan2(abs(z*sin(angle)+y*cos(angle)),depth)*180/pi));
                }
                double err=visibleError(t,982.481f);
                std::cout<<sites[t.patch].name<<" angle="<<t.angle()<<" band="<<t.band()<<" slope="<<p.slopeMax
                         <<" field="<<bound*180/pi<<" vertical="<<vert<<" trees="<<ref.treeCount
                         <<" triangles="<<a.triangleCount<<" error="<<err<<std::endl;
                if(t.side())assert(2*(bound*180/pi+1)<45);
                else assert(bound*180/pi<45);
                assert(vert<41);
                if(!t.cover()&&t.band())assert(err>0);
            }
            study.log.push_back(a);
            auto next=study.next();study.log.pop_back();assert(study.next()->patch==t.patch);
            study.log.push_back(a);assert(bool(study.next())==bool(next));
            if(next)assert(study.next()->range==next->range);
        }
        assert(seen.size()==questions&&features[0]==3);
        for(int n:features)assert(n>0);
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
    std::cout<<"500 sessions OK\n";
}
