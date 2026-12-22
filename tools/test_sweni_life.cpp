#include "../src/app/SweniLife.h"
#include "../src/app/SavannaModels.h"
#include <cassert>
#include <iostream>
using namespace OASIS::Sweni;
// Check the skin before separate details (tusks, lashes, ears) are added.
static void checkTrunk(unsigned tier){
    auto f=Form::For(Species::Elephant);
    Sculpt model{f,tier};
    model.shape(); model.bindLimbs(); model.surface();
    const auto& skin=model.m;
    const auto& v=skin.vertices;
    const auto& ix=skin.indices;
    std::map<std::pair<unsigned,unsigned>,unsigned> edges;
    std::vector<std::vector<unsigned>> adjacent(v.size());
    std::vector<size_t> muzzle;
    for(size_t i=0;i<ix.size();i+=3){
        if(v[ix[i]].p.x>1.98)muzzle.push_back(i);
        for(unsigned j=0;j<3;++j){
            unsigned a=ix[i+j],b=ix[i+(j+1)%3];
            ++edges[std::minmax(a,b)];
            adjacent[a].push_back(b);adjacent[b].push_back(a);
        }
    }
    for(auto& e:edges)assert(e.second==2);
    std::vector<bool> seen(v.size());
    std::vector<unsigned> queue{0};seen[0]=true;
    for(size_t k=0;k<queue.size();++k)for(unsigned j:adjacent[queue[k]])if(!seen[j]){
        queue.push_back(j);seen[j]=true;
    }
    assert(queue.size()==v.size());
    assert((v.back().p-f.trunk(12)).length()<1.e-6);
    for(double calf:{0.,1.})for(double drink:{0.,1.})for(int j=0;j<=195;++j){
        Action a{};a.calf=calf;a.drink=drink;a.time=j/30.;a.water=.1;
        a.gaze=1.-drink;a.turn=.29*std::sin(.91*a.time);a.tilt=.29*std::sin(.96*a.time);
        Skeleton sk;sk.pose(f,a);
        const V tip=v.back().apply(sk);
        if(drink&&j==0)assert(tip.y<a.water);
        if(drink&&j==98)assert((tip-sk.bone[Head](f.mouth)).length()<.01);
        for(size_t i:muzzle){
            auto& p=v[ix[i]];auto& q=v[ix[i+1]];auto& r=v[ix[i+2]];
            const V u=p.apply(sk);
            const V n=(q.apply(sk)-u).cross(r.apply(sk)-u);
            assert(n.dot(p.apply(sk,true)+q.apply(sk,true)+r.apply(sk,true))>0.);
        }
    }
}
static void checkSubmersion(){
    const auto f=Form::For(Species::Hippo);
    for(int j=0;j<1000;++j)for(double motion:{0.,1.}){
        Action a{};a.time=j*.075;a.cycle=a.time*.79;a.moving=motion;
        a.gaze=a.breath=1.;a.turn=.4*std::sin(.14*a.time);a.tilt=.3*std::sin(a.time);
        Skeleton sk;sk.pose(f,a);
        for(double s:{-1.,1.}){
            const auto nose=sk.bone[Head](Form::hippoNostril(s));
            const auto eye=sk.bone[Head]({f.eye.x,f.eye.y,s*f.eye.z});
            assert(nose.y>Form::hippoWaterline&&nose.y<Form::hippoWaterline+.1);
            assert(eye.y>Form::hippoWaterline);
        }
        assert(sk.bone[Jaw](f.mouth).y<Form::hippoWaterline);
    }
}
int main(){
    for(unsigned tier=0;tier<3;++tier)checkTrunk(tier);
    checkSubmersion();
    Population p;
    double left=0.,right=0.,south=0.,north=0.;
    for(unsigned i=1;i<Population::lions;++i){
        const auto q=p.herd[i].p-clearing;
        left=std::min(left,q.x);right=std::max(right,q.x);
        south=std::min(south,q.z);north=std::max(north,q.z);
        assert(Population::dry(p.herd[i].p));
    }
    assert(Population::territory==500.&&right-left>375.&&north-south>375.);
    std::cout<<"lioness span "<<right-left<<" x "<<north-south<<" m\n";
    for(unsigned i=0;i<5;++i){
        Form f=Form::For(Species(i));
        for(unsigned tier=0;tier<3;++tier){
            auto m=Sculpt{f,tier}.build();Skeleton sk;Action a{};
            for(unsigned frame=0;frame<12;++frame){
                a.time=.35*frame;a.cycle=frame/12.;a.moving=1.;a.calf=f.bull()&&frame%2;
                a.drink=frame>7&&f.bull();a.rest=f.cat()&&frame==11;
                sk.pose(f,a);
                for(auto& v:m.vertices){
                    assert(v.bone<JointCount&&v.other<JointCount&&v.third<JointCount&&v.fourth<JointCount);
                    assert(v.blend+v.w3+v.w4<=1.00001&&std::isfinite(v.apply(sk).length()));
                }
            }
            for(auto v:m.indices)assert(v<m.vertices.size());
            std::cout<<i<<" / "<<tier<<" "<<m.indices.size()/3<<" triangles"<<std::endl;
        }
    }
    for(unsigned i=0;i<5;++i){
        auto f=Form::For(Species(i));Action a{};Skeleton b{},c{};
        a.moving=1.;a.cycle=.334;b.pose(f,a);a.cycle+=.0001;c.pose(f,a);
        for(unsigned k=0;k<4;++k)if(b.down[k]&&c.down[k]){
            double slide=std::abs((c.soles[k].x-b.soles[k].x)+f.cycle*.0001);
            assert(slide<1.e-8);
        }
    }
    for(int j=0;j<196;++j){
        auto f=Form::For(Species::Elephant);
        Action a{};a.drink=1.;a.time=j/30.;a.water=.1;
        Skeleton b{};b.pose(f,a);
        auto tip=b.bone[Trunk+11](f.trunk(12));
        if(!j)assert(tip.y<a.water);
        if(j==98)assert((tip-b.bone[Head](f.mouth)).length()<.01);
        for(unsigned k=0;k<12;++k){
            auto d=f.trunk(k+1)-f.trunk(k);
            const double ratio=b.bone[Trunk+k].vector(d).length()/d.length();
            assert(ratio>.88&&ratio<1.1);
        }
    }
    for(auto a:p.herd){
        double load=0.;a.sole(true,[&](P,double,double w){load+=w;});
        assert(std::abs(load-1.)<1.e-6);
    }
    for(unsigned i=0;i<2;++i){
        std::array<bool,Population::count> drank{};
        for(int k=0;k<300*24;++k){
            p.step(1./24.,{510.,-220.},8.);
            bool e=false,r=false;
            for(auto& a:p.herd){
                if(a.form().cat())assert(std::abs(a.p.x-clearing.x)<=250.&&std::abs(a.p.z-clearing.z)<=250.&&bank(a.p)<=-1.5);
                if(a.calf)assert(((p.herd[a.id-1].p+p.herd[a.id+1].p)*.5-a.p).norm()<1.e-8);
                if(a.sip>.9){drank[a.id]=true;e|=a.form().bull();r|=a.form().rhino();}
            }
            assert(!(r&&e));
        }
        for(auto& a:p.herd)if((a.form().bull()||a.form().rhino())&&!drank[a.id])std::cout<<"missed "<<a.id<<" cycle "<<i<<std::endl;
        assert(std::count(drank.begin(),drank.end(),true)==49);
        std::cout<<"drank "<<std::count(drank.begin(),drank.end(),true)<<std::endl;
    }
    for(auto& a:p.herd)if(!a.guardian()){
        const double y=a.form().eyeAtRest().y*a.scale;
        p.step(.04,a.p+P{0.,6.1},y);assert(a.watching);
        p.step(.04,a.p+P{0.,2.98},y);assert(a.fleeing);
        for(int k=0;k<70;++k)p.step(.04,{900.,1000.},0.);
    }
}
