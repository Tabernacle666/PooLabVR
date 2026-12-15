#include "../src/app/VehicleBigRedDynamics.h"
#include <cassert>
#include <iostream>
using namespace OASIS::Matter;
using namespace OASIS::VehicleLab;
static constexpr SoilMaterial mud{1500.,800.,.55,.48,450000.,90000.,1.,120000.,.13,20000.,1600.,.55,.12};
static void Balance(const SoilPatch& p,const SoilMobility& mobility){
    auto organic=p.EditedOrganicVolumeDelta();
    for(const auto& c:mobility.Parcels()){
        organic[0]+=c.volumeM3*c.history.grassFraction;
        organic[1]+=c.volumeM3*c.history.mossFraction;
    }
    assert(std::abs(p.EditedVolumeDelta()+mobility.MobileVolume())<1e-8);
    assert(std::abs(organic[0])+std::abs(organic[1])<1e-8);
}
int main(){
    SoilPatch p(.1,100,2.,1000);p.ConfigureReceptionCover(false);
    SoilMobility mb(p,mud);AtcSoilDrive d(p,mud,0.,0.);d.BindMobility(mb);
    AtcDynamics a{};a.x=5.;a.z=-1.;a.soilDrive=&d;
    int band=-2;double elapsed=0.;
    for(int i=0;i<12000;++i){
        a.Step({0.,std::min(.5,.5*i/360.),0.,0.,AtcGear::SuperLow},-200.,200.,-200.,200.);mb.Step(AtcDynamics::Tick);
        const int b=int(std::floor(a.z/10.));
        if(b!=band){band=b;std::cout<<"band="<<band<<", t="<<i/120.<<", speed="<<a.speed<<'\n';Balance(p,mb);}
        elapsed=(i+1)*AtcDynamics::Tick;
        if(a.z>=101.)break;
    }
    assert(a.z>=101.);Balance(p,mb);
    std::cout<<"traversal end="<<a.z<<", seconds="<<elapsed<<", edited="<<p.Edits().size()<<'\n';
    // Compare the same grass and same vehicle from idle and pre-rev. Do not
    // prescribe a percentage of cover that must fail or a travel distance.
    for(bool revved:{false,true}){
        SoilPatch grass(.1,100,2.,1000);grass.ConfigureReceptionCover(false);
        SoilMobility motion(grass,mud);AtcSoilDrive drive(grass,mud,0.,0.);drive.BindMobility(motion);
        AtcDynamics v{};v.x=5.;v.z=5.;v.soilDrive=&drive;
        if(revved)v.engine=6000./RpmPerRadSecond;
        double slip=0.;
        for(int i=0;i<1440;++i){
            v.Step({0.,1.,0.,0.,AtcGear::SuperLow},-200.,200.,-200.,200.);motion.Step(AtcDynamics::Tick);
            slip=std::max(slip,std::abs(v.rearOmega*AtcDynamics::radius-v.speed));
        }
        Balance(grass,motion);
        unsigned severed=0,rooted=0;
        for(const auto& [k,c]:grass.Edits()){
            if(k.y<0||k.y>=200||k.x<0||k.x>=100)continue;
            if(c.rooted)++rooted;else ++severed;
        }
        std::cout<<"grass revved="<<revved<<", travel="<<v.z-5.<<", slip="<<slip<<", severed="<<severed<<", rooted="<<rooted<<'\n';
    }
}
