#pragma once
#include "../core/EarthAtlas.h"
#include <array>

namespace OASIS::Lamar {
// Four spatial sectors integrate acoustic energy, not amplitudes. Each has
// one image source. The direct and reflected paths read the SAME deterministic
// pressure field at different emission times (including the first wavefront).
struct Path {WorldPoint direction{};double emitted{};float gain{},presence{};};
inline std::array<Path,8> Paths(WorldPoint ear,double now,unsigned count,const Planet& body){
    LamarValley v;
    const auto listener=v.Local(ear-body.center);
    std::array<Path,8> paths{};
    const double front=Front(now);
    const double length=spacing*std::ceil(double(count)/lanes);
    const double extent=std::min(lanes,count)*breadth;
    const double nearestX=std::clamp(listener.x,front-length,front);
    const double nearestZ=std::clamp(listener.z,0.,extent);
    const auto site=[&](double x,double z){
        const auto d=v.Relative(x,z);
        return body.center+d*(1.+(ActiveEarthAtlas->At(d).height+1.)/Planet::Radius);
    };
    const auto nearPoint=site(nearestX,nearestZ);
    const double distance=(nearPoint-ear).Length();
    if(distance>14000.)return paths;
    // Search the surrounding valley walls at the listener's station. Broad,
    // delayed returns use the more prominent slopes on either side.
    for(unsigned j=0;j<4;++j){
        const double side=j&1u?1.:-1.;
        const auto source=site(std::clamp(nearestX+side*(j<2?14.:145.),front-length,front),
            std::clamp(nearestZ+(j<2?9.:90.)*(listener.z<extent*.5?1.:-1.),0.,extent));
        const double d=(source-ear).Length();
        const double energy=std::log1p(double(count)*.38/(1.+d*d*.00028));
        const double gain=.064*std::tanh(.16*energy)/(1.+distance*.0014);
        paths[j]={source-ear,now-d/343.,float(gain),float(1./(1.+d*.025))};
        double best=-1.e9;
        WorldPoint wall{};
        for(int k=1;k<=12;++k){
            const auto p=site(nearestX+side*320.,(j<2?0.:extent)+(j<2?-1.:1.)*(300.*k));
            const double slope=(body.Altitude(p)-body.Altitude(source))/(k*300.);
            if(slope>best){wall=p;best=slope;}
        }
        const double travel=(source-wall).Length()+(wall-ear).Length();
        paths[j+4]={wall-ear,now-travel/343.,float(gain*(.12+.37*std::clamp(best*3.,0.,1.))),.015f};
    }
    return paths;
}
struct Pressure {
    double cursor=-1.;
    float body{},slow{};
    static double Noise(double t,unsigned seed){
        const auto i=unsigned(std::floor(t));const double f=t-i;
        return std::lerp(Unit(seed+i),Unit(seed+i+1),f)*2.-1.;
    }
    // Fractional delay slew also gives a moving listener the local Doppler shift.
    double Step(double emitted,unsigned samples,double rate){
        if(cursor<0.||std::abs(emitted-cursor)>.23)cursor=emitted;
        return std::clamp(1./rate+.07*(emitted-cursor)/samples,.8/rate,1.2/rate);
    }
    float Sample(double step,unsigned sector,float presence){
        cursor+=step;
        const double t=cursor;if(t<=0.)return 0.f;
        const auto seed=sector*17471u;
        const double mass=Noise(t*117.,seed)+.39*Noise(t*260.,seed+311);
        // Two pairs of staggered hoof impacts, varied without a sampled loop.
        double strike=0.;
        for(unsigned i=0;i<4;++i){
            double age=Frac(t*speed/stride+Unit(seed)-Lead(i))*stride/speed;
            if(age<.112)strike+=std::exp(-36.*age)*(std::sin(tau*age*(94.-265.*age))+
                .64*Noise(t*2780.,seed+17)*std::exp(-70.*age));
        }
        const double level=.79+.21*Noise(t*3.4,seed+441);
        body+=.024f*(float(mass)-body);
        slow+=.0035f*(body-slow);
        return float(std::tanh(level*((body-slow)*2.15+presence*(strike*1.7+.35*Noise(t*700.,seed+7)))));
    }
};
}
