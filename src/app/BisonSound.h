#pragma once
#include "../core/EarthAtlas.h"
#include <array>

namespace OASIS::Lamar {
// Four spatial sectors integrate acoustic energy, not amplitudes. Each has
// one image source. The direct and reflected paths read the SAME deterministic
// pressure field at different emission times (including the first wavefront).
struct Strike {double time{};float gain{},pitch{};};
struct Path {
    WorldPoint direction{};
    double emitted{};
    float gain{},presence{};
    std::array<Strike,6> feet{};
};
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
        const double gain=.061*std::tanh(.16*energy)/(1.+distance*.0038);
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
    // Keep only the strongest local transients per quadrant. The listener
    // hears the same foot, mass, stagger, and impact time as the soil solver.
    if(distance<55.)LocalBlocks(count,now,listener.x,listener.z,
        [&](unsigned id,double x,double z,unsigned pattern,double seed,unsigned n){
        if(x<listener.x-24.||x>listener.x+24.+(block-1)*spacing+15.||z<listener.z-61.||z>listener.z+36.)return;
        for(unsigned i=0;i<n;++i){
            const auto m=Member(pattern,i);
            const auto lateral=Across(x+m.x,z+m.z,seed+m.phase);
            const double dx=x+m.x-listener.x,dz=lateral-listener.z;
            if(dx*dx+dz*dz>24.*24.)continue;
            const double dy=listener.y-ActiveEarthAtlas->At(v.Relative(x+m.x,lateral)).height;
            const double cycles=now*speed/stride+seed+m.phase;
            for(unsigned leg=0;leg<4;++leg){
                const double age=Frac(cycles-Lead(leg))*stride/speed;
                if(age>now||age>.235)continue;
                const double a=dx-speed*age+FootX(leg,m.scale,0.),b=Across(listener.x+a,z+m.z,seed+m.phase)+FootZ(leg,m.scale)-listener.z;
                const double d=std::sqrt(a*a+b*b+dy*dy);
                if(d>20.||age-d/343.>.17)continue;
                const unsigned q=unsigned(a>=0.)+2u*unsigned(b>=0.);
                auto& feet=paths[q].feet;
                auto light=std::min_element(feet.begin(),feet.end(),[](auto l,auto r){return l.gain<r.gain;});
                const float gain=float((leg<2?1.:.78)*m.scale*m.scale*std::max(0.,1.-d/20.)/(1.+.145*d));
                if(gain>light->gain)*light={now-age+d/343.,gain,float((.92+.17*Unit(id+i*181u+leg))/m.scale)};
            }
        }
    });
    return paths;
}
struct Pressure {
    double cursor=-1.;
    float body{},slow{};
    double footClock=-1.,footScale=1.;
    std::array<Strike,6> feet{};
    void SetFeet(const std::array<Strike,6>& contacts,double now){
        feet=contacts;
        // Game frames and XAudio buffers have independent clocks. Keep each
        // transient continuous when the producer hands us the next snapshot.
        if(footClock<0.||std::abs(now-footClock)>.16)footClock=now;
        footScale=std::clamp(1.+2.*(now-footClock),.9,1.1);
    }
    float Close(double step,unsigned sector){
        footClock+=step*footScale;
        double sound=0.;
        for(const auto& hit:feet){
            if(hit.gain<=0.f)continue;
            double t=footClock-hit.time;
            if(t<0.||t>.164)continue;
            const double p=t*hit.pitch;
            // Sole impulse, second toe and a much shorter grit burst.
            const double attack=std::min(t*840.,1.);
            const double thump=std::exp(-28.*t)*std::sin(tau*p*(121.-171.*p));
            const double knock=std::exp(-64.*t)*std::sin(tau*(p*376.-2540.*p*p));
            const double crack=Noise(p*7200.,sector*7183u)*std::exp(-83.*std::abs(t-.014));
            const double scrape=Noise(p*1980.,sector*533u)*std::exp(-21.*t);
            sound+=attack*hit.gain*(thump+knock*.65+crack*.72+scrape*.37);
        }
        return float(.107*std::tanh(1.22*sound));
    }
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
        const double debris=.13*Noise(t*955.,seed+102)*(.43+level);
        return float(std::tanh(level*((body-slow)*1.92+debris+presence*(strike*.9+.25*Noise(t*700.,seed+7)))));
    }
};
}
