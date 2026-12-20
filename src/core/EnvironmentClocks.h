#pragma once
#include <algorithm>
#include <cmath>

namespace OASIS {
// Accumulate the increment, never rescale elapsed time on a dial change.
// The physical river, player and vehicles use ordinary simulation seconds.
struct EnvironmentClocks {
    double fauna{},flora{},season{};
    static constexpr double Year=3600.; // game seconds, start in midsummer
    static double Rate(double factor){
        return std::isfinite(factor)?std::clamp(factor,0.,4.):1.;
    }
    void Advance(double dt,double animalRate,double plantRate,double seasonRate){
        if(!(dt>0.)||!std::isfinite(dt))return;
        fauna+=dt*Rate(animalRate);
        flora+=dt*Rate(plantRate);
        season=std::fmod(season+dt*Rate(seasonRate),Year);
    }
    double Dormancy()const{return .5-.5*std::cos(season*(6.283185307179586/Year));}
};
}
