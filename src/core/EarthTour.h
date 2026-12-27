#pragma once
#include "EarthDestinations.h"
#include "EarthFlight.h"
#include <iterator>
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

// Transport along the short great-circle arc only after clearing the globe.
// Signed ground heights are kept separate from the positive zoom distances.
class Route {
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
    bool Moving()const{return active&&elapsed_<end_;}
    void Start(const Planet& body,WorldPoint head,EarthFlight& flight,WorldPoint target,
               WorldPoint east,double ground,double span,double departureFloor=0.){
        active=true;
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
        if(elapsed_<rise_){
            const double u=Ease(elapsed_/rise_);
            flight.TourPitch(std::lerp(pitch_,EarthFlight::Nadir,u));
            const double base=ascentBase_;
            return body.center+from_*(Planet::Radius+base+Zoom(start_-base,fit_-base,u));
        }
        flight.TourPitch(EarthFlight::Nadir);
        if(elapsed_<turn_){
            const double a=angle_*Ease((elapsed_-rise_)/(turn_-rise_));
            return body.center+(from_*std::cos(a)+tangent_*std::sin(a))*(Planet::Radius+fit_);
        }
        const double h=end_==turn_?fit_:ground_+Zoom(fit_-ground_,clearance_,Ease((elapsed_-turn_)/(end_-turn_)));
        return body.center+to_*(Planet::Radius+h);
    }
};
}
