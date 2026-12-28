#pragma once
#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>

namespace OASIS::Matter {
// Local altitudes above the planetary datum. Native strata remain implicit.
// Each connected air interval has a floor and a ceiling. No depth discretisation.
struct AirSpan { double floor,roof; };
struct SoilIntervals {
    std::vector<AirSpan> air;
    static constexpr double sky=std::numeric_limits<double>::infinity();
    // Return the solid part of [a,b] outside a sorted union of voids.
    template<class Emit> void Solid(double a,double b,Emit emit)const{
        for(auto v:air){
            if(v.roof<=a)continue;
            if(v.floor>=b)break;
            if(v.floor>a)emit(a,v.floor);
            a=std::max(a,v.roof);
        }
        if(a<b)emit(a,b);
    }
    // Debit only newly cut material, even for a stationary tooth inside a void.
    double Cut(double a,double b,double top,double allowance){
        b=std::min(b,top);
        if(!(a<b&&allowance>0&&std::isfinite(a)&&std::isfinite(b)))return 0.;
        double removed=0.,end=a;
        Solid(a,b,[&](double lo,double hi){
            if(removed>=allowance)return;
            end=std::min(hi,lo+(allowance-removed));
            removed+=end-lo;
        });
        if(removed<=0.)return 0.;
        auto first=air.begin();
        while(first!=air.end()&&first->roof<a)++first;
        auto last=first;
        while(last!=air.end()&&last->floor<=end){
            a=std::min(a,last->floor);end=std::max(end,last->roof);++last;
        }
        air.insert(air.erase(first,last),{a,end});
        return removed;
    }
    AirSpan Space(double top,double z)const{
        for(auto v:air){
            if(v.floor>=top)break;
            if(v.roof>=top)return {v.floor,sky};
            if(z>=v.floor&&z<v.roof)return v;
        }
        return {top,sky};
    }
    bool Open(double top)const{return Space(top,top).floor<top;}
    // Return the thickness accepted by the interval containing the discharge.
    double Fill(double z,double depth){
        for(auto it=air.begin();it!=air.end();++it){
            if(z<it->floor||z>=it->roof)continue;
            const double put=std::clamp(depth,0.,it->roof-it->floor);
            it->floor+=put;
            if(it->floor>=it->roof)air.erase(it);
            return put;
        }
        return 0.;
    }
};
}
