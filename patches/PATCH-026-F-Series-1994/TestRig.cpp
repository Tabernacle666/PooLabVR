#include "../../src/app/FSeries94Rig.h"
#include <cassert>
#include <iostream>
using namespace OASIS::FSeries94;
int main(){
    Panel panel;panel.installed=0x85;panel.lit=0x86;
    assert(!panel.active(0)&&!panel.active(1)&&panel.active(2)&&panel.active(7)&&!panel.active(8));
    const auto end=anchor(tiltMax);
    const double pitch=std::hypot(end.y+.065,end.z-1.001)/32.;
    for(int i=0;i<=1000;++i){
        double f=i/1000.;
        const auto chain=restraint(f);
        const auto b=anchor(f*tiltMax);
        assert(std::hypot(b.y-chain.back().y,b.z-chain.back().z)<.00001);
        for(int j=0;j<32;++j)
            assert(std::abs(std::hypot(chain[j].y-chain[j+1].y,chain[j].z-chain[j+1].z)-pitch)<1.e-8);
        if(i==0)assert(chain[10].z<chain[0].z);
    }
    for(auto model:{Variant::F190,Variant::F256,Variant::FT154}){
        const Layout g=geometry(model);
        int count=0;
        const auto flat=support(g,[&](double,double){++count;return 6.25;});
        assert(count==2+4*(g.axles-1));
        assert(flat.height==6.25&&flat.pitch==0.&&flat.roll==0.);
        const auto ramp=support(g,[](double,double f){return f*.035;});
        assert(std::abs(ramp.pitch+std::atan(.035))<1.e-7);
        for(int j=0;j<g.axles;++j)assert(std::abs(ramp.rise[j])<1.e-7);
        const auto bump=support(g,[](double x,double f){return (x>1.&&f<0.&&f>-3.5)?.12:0.;});
        if(g.axles==3){
            assert(bump.rise[1]>0&&bump.rise[2]<0&&bump.bank[1]>0);
            assert(bump.equaliser[1]>bump.equaliser[0]);
        }
        Motion m;m.range=1;
        for(int i=0;i<144;++i)m.step(g,1./72.,1,1,0,true);
        assert(m.speed>3.&&m.z>2.&&m.x>0.&&m.yaw>0.);
        assert(m.frontAngle(g,1)>m.frontAngle(g,0));
        assert(std::abs(m.spin[0]-m.spin[1])>1.e-5);
        for(int i=0;i<72;++i)m.step(g,1./72.,0.,0.,1.,true);
        assert(m.speed==0.);
        m.range=-1;m.step(g,.04,0,1,0,true);assert(m.speed<0.);
        m.hood=.5;m.step(g,.04,0,1,0,true);assert(m.speed==0.&&m.pedal==0.);
        auto& d=m.doors[0];d.lift=1;d.screw={1,1,1,.8};assert(d.detached()==0.);
        d.screw[3]=1;assert(d.detached()==1.);
        std::cout<<count<<" contacts, empattement "<<g.wb<<" m OK\n";
    }
}
