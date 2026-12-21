#pragma once
#include "../core/EnvironmentClocks.h"
#include <array>

namespace OASIS {
struct RadioWorld {
    EnvironmentClocks clocks;
    double origin{},startTime{};
    bool started{},natural=true;
    // An advected shower field. Drive through it, or park and let it pass.
    // The sun, the weather renderer and weather audio own the resulting signals.
    double Front(double metres,double time,int preset){
        if(!started){origin=metres;startTime=time;started=true;}
        if(preset!=0)natural=false;
        if(!natural)return 0.;
        const double x=metres-origin+9.*(time-startTime);
        const double field=.52-.58*std::cos(x*.0048)+.18*std::sin(.011*x);
        const double u=std::clamp(field,0.,1.);
        return u*u*(3.-2.*u);
    }
    // Only alter the rain/snow phase on naturally generated fronts.
    bool Snow(double elevation)const{return elevation*.0065+27.*clocks.Dormancy()>=21.;}
};
}
