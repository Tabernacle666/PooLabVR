#include "../src/app/marine/Reef.h"
#include "../src/app/marine/Wrecks.h"
#include "../src/app/marine/Surface.h"
#include "../src/app/marine/ContactMesh.h"
#include "../src/app/marine/Wayfinding.h"
#include "../src/app/marine/Colossus.h"
#include "MarinePose.h"
#include "../src/app/marine/Optics.h"
#include <cassert>
#include <cstdio>
using namespace OASIS::Pelagic;
void inspect(const Form& f,const char* name){
    assert(!f.surfaces.empty());
    size_t blends=0;
    for(size_t i=0;i<f.skeleton.size();++i){
        const auto& j=f.skeleton[i];
        assert(j.parent<int(i)&&j.parent>=-1);
        auto q=drive(j,1.82,1.,{.1,.2,.3});
        assert(std::isfinite(q.Length()));
    }
    for(auto& [m,s]:f.surfaces){
        assert(s.i.size()%3==0);
        for(auto i:s.i)assert(i<s.v.size());
        for(auto& v:s.v){
            assert(std::isfinite(v.p.Length())&&std::abs(v.n.Length()-1.)<.001);
            assert(v.w.a>=0&&v.w.b>=0&&v.w.t>=0.&&v.w.t<=1.);
            assert(v.w.a<int(f.skeleton.size())&&v.w.b<int(f.skeleton.size()));
            blends+=v.w.a!=v.w.b&&v.w.t>.01&&v.w.t<.99;
        }
    }
    for(auto g:f.anchors)assert((g.a-g.b).Length()>0.&&g.r>0);
    std::printf("%-15s %8zu triangles, %3zu nodes, %7zu blended, %zu grips\n",name,f.triangles(),f.skeleton.size(),blends,f.anchors.size());
}
// Orthographic probe of the exposed pupil, along the actual approach.
// A nominal globe diameter alone says nothing about the occluding eyelid.
static void squidSilhouette(const Form& f){
    V toward{-std::sin(FacingAngle),0,std::cos(FacingAngle)};
    V across=norm(cross(Y,toward));
    V centre=eyeCentre(-1.);
    double lo=100.,hi=-100.,left=100.,right=-100.;
    for(const auto& [_,s]:f.surfaces)for(const auto& v:s.v){
        lo=std::min(lo,v.p.z);hi=std::max(hi,v.p.z);
        left=std::min(left,dot(across,v.p));right=std::max(right,dot(across,v.p));
    }
    int visible=0;
    for(int i=-124;i<=124;i+=4){
        V origin=centre+across*(.001*i);
        double front=-100.;
        Finish paint=Finish::MantleRed;
        for(auto& [m,s]:f.surfaces)for(size_t j=0;j<s.i.size();j+=3){
            auto p=s.v[s.i[j]].p;
            auto e=s.v[s.i[j+1]].p-p,b=s.v[s.i[j+2]].p-p;
            auto h=cross(toward,b);
            double det=dot(e,h);
            if(std::abs(det)<1.e-13)continue;
            auto d=origin-p;
            double u=dot(d,h)/det;if(u<0.||u>1.)continue;
            auto k=cross(d,e);
            double v=dot(toward,k)/det;if(v<0.||u+v>1.)continue;
            double t=dot(b,k)/det;
            if(t>front){front=t;paint=m;}
        }
        visible+=paint==Finish::Glass||paint==Finish::WhaleIris;
    }
    std::printf("Squid axial %.2f m, approach %.2f m, eye %d/63 samples exposed\n",hi-lo,right-left,visible);
    assert(hi-lo>12.&&right-left>10.&&visible>=60);
}
int main(){
    for(int i=1;i<=4;i++){
        Form sign;marker(sign,i,i==1?1.8:i==2?30.:70.);
        inspect(sign,"marker");
        assert(sign.surfaces.count(Finish::Glow)&&sign.surfaces.count(Finish::Enamel));
    }
    {
        Form lamp;diveLight(lamp);inspect(lamp,"dive lamp");
        assert(lamp.surfaces.at(Finish::Glow).v.front().p.z>.16);
    }
    {
        Form w;humpback(w);inspect(w,"humpback");
        assert(w.triangles()>1800000&&w.skeleton.size()>=32);
        auto a=Reference::pose(w,.42),c=Reference::pose(w,2.95);
        double sweep=std::abs(a[19].point({0,0,-6.31}).y-c[19].point({0,0,-6.31}).y);
        std::printf("Tail vertical travel between sampled poses %.3f m\n",sweep);
        assert(sweep>.6&&sweep<4.);
        for(size_t i=1;i<w.skeleton.size();++i){
            auto& joint=w.skeleton[i];
            assert((a[i].point(joint.pivot)-a[joint.parent].point(joint.pivot)).Length()<1.e-8);
        }
        Reference::deform(w,2.95);inspect(w,"humpback swim");
        auto& j=w.skeleton.at(14);
        assert((drive(j,0,1.,{})-drive(j,1.9,1.,{})).Length()>.01);
    }
    {
        Form f;coral(f);inspect(f,"gorgonian");
        std::array<Form,3> calyx{Form{},Form{},Form{}};
        for(int i=0;i<3;i++){polyp(calyx[i],i);inspect(calyx[i],"polyp");}
        auto n=f.triangles();for(auto b:f.buds)n+=calyx.at(b.form).triangles();
        std::printf("Coral with %zu instanced polyps: %zu triangles\n",f.buds.size(),n);
        assert(n>1800000);
        openPolyps(f);
        inspect(f,"complete coral");
        assert(n==f.triangles());
    }
    {
        Form w;leviathan(w);inspect(w,"whale 60m");
        assert(std::abs(whaleSpan(w)-60.)<1.e-6);
        PoseEnvelope envelope;envelope.build(w);
        for(double t:{0.,.42,1.65,2.95,4.7}){
            auto pose=Reference::pose(w,t);
            V spin{.077*std::sin(t),t,.117*std::cos(t)};
            for(size_t i=1;i<w.skeleton.size();++i)
                envelope.joint(i,w.skeleton[i],drive(w.skeleton[i],t,1.,{}));
            double top=envelope.top(spin);
            for(auto& [_,s]:w.surfaces)for(const auto& v:s.v){
                auto p=mix(pose[v.w.a].point(v.p),pose[v.w.b].point(v.p),v.w.t);
                assert(Reference::rotate(p,spin).y<=top);
            }
        }
        assert(!transmitted(3.,-15.,150.,42.,9.));
        assert(transmitted(-15.,-15.,31.,42.,9.));
    }
    {
        Form f;colossus(f);inspect(f,"colossal squid");
        int hooks=0,gazes=0,clubs=0;
        for(auto& j:f.skeleton){
            if(j.drive==Action::Hook){
                hooks++;
                assert(drive(j,18,1.,{}).z-drive(j,0.,1.,{}).z>tau);
            }
            gazes+=j.drive==Action::Gaze;
            clubs+=j.drive==Action::Club;
        }
        assert(gazes==2&&clubs==140&&hooks==164);
        assert(2.*EyeRadius==.25);
        double reach=0.;
        for(auto& [_,s]:f.surfaces)for(auto& v:s.v)reach=std::max(reach,v.p.Length());
        assert(!transmitted(-68.,-64.6,34.,reach*1.3,reach));
        assert(transmitted(-65.,-64.6,14.,reach*1.3,reach));
        assert(-stalk({0,1,4},0).z-reach>TorchReach);
        assert(-stalk({0,4,-22},1).z-reach>18.);
        std::printf("Eyes %d hooks %d radial extent %.2f\n",gazes,hooks,reach);
        squidSilhouette(f);
        Reference::deform(f,2.46);inspect(f,"colossus swim");
        squidSilhouette(f);
    }
    for(auto k:{Fish::Shark,Fish::Tuna,Fish::Reef}){
        Form f;swimmer(f,k);inspect(f,"swimmer");
        size_t rigid=0;
        for(auto& [_,s]:f.surfaces)if(!needsSkin(s))rigid+=s.i.size()/3;
        assert(rigid&&rigid<f.triangles());
        std::printf("Rigid root %zu triangles, skin %zu\n",rigid,f.triangles()-rigid);
    }
    for(bool deep:{false,true}){
        Form a;kelp(a,deep?4.7:1.55,deep);inspect(a,"kelp");
        Form b;crab(b,deep);inspect(b,"crab");
        Form c;relic(c,deep);inspect(c,"relic");
    }
    for(auto make:{octopus,jelly,stone,shell,trawler,aircraft}){
        Form f;make(f);inspect(f,"specimen");
        if(make==trawler||make==aircraft){
            ContactMesh mesh;mesh.insert(f,{});
            auto q=f.surfaces.begin()->second.v[5].p;
            assert(mesh.contact(q,.002)&&!mesh.contact({0,35,0},.3));
        }
    }
}
