#pragma once
#include "EarthDestinations.h"
#include "EarthFlight.h"
#include <iterator>
#include <numeric>
#include <limits>

namespace OASIS::Tour {
struct Selection {
    int group{},slot{}; // zero is the distant globe
    const Group& Category()const{return groups[group];}
    const Place* Site()const{return slot?&Category().places[slot-1]:nullptr;}
    void Step(int x,int y){
        if(y){
            constexpr int n=int(std::size(groups));
            group=(group+y+n)%n;
            slot=0;
        }else{
            const int n=Category().Count()+1;
            slot=(slot+x+n)%n;
        }
    }
};

inline double Inner(WorldPoint a,WorldPoint b){return a.x*b.x+a.y*b.y+a.z*b.z;}
struct Framing {
    WorldPoint back{};
    double depression{EarthFlight::Nadir};
};

// Compare cardinal and diagonal sightlines. Sample each at successive
// half-distances down to eye scale, once per selection, never per frame.
template<class Floor>
Framing Scout(const Planet& body,const EarthFlight& flight,WorldPoint up,WorldPoint east,
              WorldPoint north,double ground,double span,Floor floor){
    const double range=flight.TourClearance(span);
    const double eye=flight.EyeHeight();
    double best=std::numeric_limits<double>::infinity();
    Framing result;
    for(int x=-1;x<=1;++x)for(int z=-1;z<=1;++z){
        if(!x&&!z)continue;
        const auto back=(east*x+north*z)*(1./std::hypot(x,z));
        double skyline=-EarthFlight::Nadir;
        for(double d=range;d>=eye;d*=.5){
            const auto p=body.center+up*(Planet::Radius+ground)+back*d;
            const auto terrain=body.Surface(p,floor(p));
            const auto delta=terrain-(body.center+up*(Planet::Radius+ground));
            skyline=std::max(skyline,std::atan2(Inner(delta,up),Inner(delta,back)));
        }
        if(skyline>=best)continue;
        best=skyline;
        // On level ground the upper edge reaches the horizon. Favour a
        // lower view from downhill and lift above intervening ridges.
        const double margin=std::asin(std::min(1.,eye/range));
        double pitch=std::atan(std::tan(flight.HalfAngle())+std::tan(skyline));
        pitch=std::clamp(pitch,margin,EarthFlight::Nadir);
        pitch=std::min(EarthFlight::Nadir,std::max(pitch,skyline+margin));
        const auto camera=body.center+up*(Planet::Radius+ground+range*std::sin(pitch))
                          +back*(range*std::cos(pitch));
        const auto offset=body.Surface(camera,floor(camera)+eye)-
                          (body.center+up*(Planet::Radius+ground));
        pitch=std::max(pitch,std::atan2(Inner(offset,up),Inner(offset,back)));
        result={back,std::min(pitch,EarthFlight::Nadir)};
    }
    return result;
}

// Transport along the short great-circle arc only after clearing the globe.
// Signed ground heights are kept separate from the positive zoom distances.
class Route {
    Framing view_{};
    double yaw_{},yawApplied_{},yawStep_{};
    bool announced_{},hadView_{};
    WorldPoint from_{},to_{},tangent_{};
    double ascentBase_{},angle_{},fit_{},start_{},pitch_{},ground_{},clearance_{};
    double elapsed_{},rise_{},turn_{},end_{};
    static double Ease(double t){
        t=std::clamp(t,0.,1.);
        return t*t*(3.-2.*t);
    }
    static double Zoom(double a,double b,double t){
        return std::expm1(std::lerp(std::log1p(a),std::log1p(b),t));
    }
public:
    bool active{};
    double YawStep()const{return yawStep_;}
    bool TakeZoomIn(bool descending){
        if(!descending||!active||announced_||end_==turn_||elapsed_<=turn_)return false;
        announced_=true;
        return true;
    }
    void Frame(Framing view,WorldPoint right,WorldPoint forward){
        view_=view;
        // Inverse parallel transport of the desired gaze along the arc.
        const auto finish=tangent_*std::cos(angle_)-from_*std::sin(angle_);
        const auto gaze=view.back*(-1.);
        const auto initial=gaze+(tangent_-finish)*Inner(gaze,finish);
        yaw_=std::atan2(Inner(initial,right),Inner(initial,forward));
    }
    bool Moving()const{return active&&elapsed_<end_;}
    void Start(const Planet& body,WorldPoint head,EarthFlight& flight,WorldPoint target,
               WorldPoint east,double ground,double span,double departureFloor=0.){
        hadView_=flight.Oblique();
        active=true;
        view_={};yaw_=yawApplied_=yawStep_=0.;announced_=false;
        from_=body.Up(head);
        to_=span?target:from_;
        const double dot=from_.x*to_.x+from_.y*to_.y+from_.z*to_.z;
        const auto axis=to_-from_*dot;
        const double sine=axis.Length();
        tangent_=sine>std::numeric_limits<double>::epsilon()?axis*(1./sine):east;
        angle_=span?std::atan2(sine,dot):0.;
        fit_=flight.Fit();
        start_=body.Altitude(head);
        ascentBase_=std::min(start_,departureFloor);
        pitch_=flight.Pitch();
        ground_=ground;
        clearance_=flight.TourClearance(span);
        elapsed_=0.;
        // Use the standard arrival clock, one quarter revolution per arrival.
        const double zoom=std::abs(std::log1p(start_-ascentBase_)-std::log1p(fit_-ascentBase_));
        const double full=std::log1p(fit_-ascentBase_);
        rise_=EarthFlight::ArrivalSeconds*std::max(1.-pitch_/EarthFlight::Nadir,zoom/full);
        turn_=rise_+EarthFlight::ArrivalSeconds*angle_/EarthFlight::Nadir;
        end_=turn_+(span?EarthFlight::ArrivalSeconds:0.);
        flight.BeginTour();
    }
    WorldPoint Advance(const Planet& body,EarthFlight& flight,double dt){
        elapsed_=std::min(end_,elapsed_+dt);
        yawStep_=0.;
        if(elapsed_<rise_){
            const double u=Ease(elapsed_/rise_);
            flight.TourPitch(std::lerp(pitch_,EarthFlight::Nadir,u),hadView_);
            const double base=ascentBase_;
            return body.center+from_*(Planet::Radius+base+Zoom(start_-base,fit_-base,u));
        }
        flight.TourPitch(EarthFlight::Nadir);
        // Complete the heading correction while still high above the site.
        const double middle=std::midpoint(turn_,end_);
        if(middle>rise_){
            const double next=yaw_*Ease((elapsed_-rise_)/(middle-rise_));
            yawStep_=next-yawApplied_;
            yawApplied_=next;
        }
        if(elapsed_<turn_){
            const double a=angle_*Ease((elapsed_-rise_)/(turn_-rise_));
            return body.center+(from_*std::cos(a)+tangent_*std::sin(a))*(Planet::Radius+fit_);
        }
        const double h=end_==turn_?fit_:ground_+Zoom(fit_-ground_,clearance_,Ease((elapsed_-turn_)/(end_-turn_)));
        if(elapsed_<=middle||view_.back.Length()==0.)return body.center+to_*(Planet::Radius+h);
        const double u=Ease((elapsed_-middle)/(end_-middle));
        const double back=clearance_*std::cos(view_.depression)*u;
        const double above=h-ground_-clearance_*(1.-std::sin(view_.depression))*u;
        // Correct for local vertical at the displaced camera on the sphere.
        const double radius=Planet::Radius+ground_+above;
        flight.TourPitch(std::atan2(above,back)+std::atan2(back,radius),true);
        return body.center+to_*radius+view_.back*back;
    }
};
}
