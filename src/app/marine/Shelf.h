#pragma once
#include "Anatomy.h"
namespace OASIS::Pelagic {
// Timing regulates simulation publications only. It never selects a mesh.
// Evaluate the analytic trajectory on the session clock, even after a missed
// sample. Nearby hands and fast camera motion can reclaim every frame.
struct Timing {
    double last=-1.e6,period{},credit{};
    bool due(double t,double dt,double distance,double speed,double focal,double error,
             double facing,double angular,bool touching){
        const double pixelsPerSecond=focal*(speed/std::max(.05,distance)+angular);
        const double rate=touching?1./dt:std::clamp(pixelsPerSecond/std::max(.01,error),24.,std::max(24.,1./dt));
        period=touching||facing>-.24?1./rate:1./24.;
        // Preserve fractional frames (e.g. 24 samples/s on a 70 Hz display).
        // A sudden approach must not wait for the old, slower phase.
        credit+=dt/period;
        if(credit+1.e-7<1.&&t-last+1.e-7<period)return false;
        credit=std::clamp(credit-1.,0.,.999999);
        last=t;
        return true;
    }
};
enum class Stock {Coral,Kelp,Reef,Tuna,Shark,Bottom,Bell,Crab,Octopus};
struct Habitat {
    Stock kind;
    double x,z,scale,phase,depth;
    unsigned key;
};
// 5 x 5 rolling pages. Integer addresses are stable across any traversal,
// including reverse travel. A page carries complete instances at every range.
inline constexpr int PageCount=5,PerPage=28;
inline constexpr double PageSize=14.;
inline int pageSlot(int x,int z){
    auto wrap=[](int n){return (n%PageCount+PageCount)%PageCount;};
    return wrap(x)+PageCount*wrap(z);
}
inline Habitat seedHabitat(int x,int z,int index){
    const unsigned seed=unsigned(x)*0xc217a3d3u^unsigned(z)*0x493b829fu^0x9b19c967u;
    const unsigned id=seed+unsigned(index)*1399u;
    const int band=index<2?0:index<13?1:index<20?2:index<23?3:index<24?4:index<25?5:index<26?6:index<27?7:8;
    const bool schooling=band>=2;
    const double spread=schooling?.26:.89;
    unsigned group=schooling?seed+unsigned(band)*43u:id;
    auto offset=[&](unsigned n){return (1.-spread)*noise(group+17+n)+spread*noise(id+95+n);};
    return {Stock(band),PageSize*(x+offset(1)),PageSize*(z+offset(2)),
            .71+.66*noise(id+61),tau*noise(id+84),noise(id+33),id};
}
}
