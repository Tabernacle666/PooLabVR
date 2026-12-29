#pragma once
#include "EarthDestinations.h"
#include "EarthFlight.h"
#include <iterator>
#include <string_view>
#include <numeric>
#include <limits>

namespace OASIS::Tour {
struct Stop {int group{},slot{};};
inline constexpr int Total=[]{
    int n=0;
    for(const auto& g:groups)n+=g.Count();
    return n;
}();
using Order=std::array<Stop,Total>;
inline const Place& At(Stop s){return groups[s.group].places[s.slot-1];}
inline WorldPoint GlobePoint(const Place& site){
    const double radians=std::numbers::pi/180.;
    const double lat=site.lat*radians,lon=site.lon*radians;
    return {std::cos(lat)*std::cos(lon),std::cos(lat)*std::sin(lon),std::sin(lat)};
}
inline const Order& Itinerary(){
    static const Order circuit=[]{
        Order order{};
        int n=0,start=0;
        for(int g=0;g<int(std::size(groups));++g)for(int i=1;i<=groups[g].Count();++i){
            order[n]={g,i};
            if(std::string_view(At(order[n]).title)=="CHUTES DE KAIETEUR")start=n;
            ++n;
        }
        std::swap(order[0],order[start]);
        // Chord and great-circle distance have the same order on a sphere.
        for(int i=1;i<n;++i){
            const auto last=GlobePoint(At(order[i-1]));
            int best=i;
            double distance=std::numeric_limits<double>::infinity();
            for(int j=i;j<n;++j){
                const double d=(GlobePoint(At(order[j]))-last).Length();
                if(d<distance){distance=d;best=j;}
            }
            std::swap(order[i],order[best]);
        }
        return order;
    }();
    return circuit;
}
struct Selection {
    static constexpr int Automatic=int(std::size(groups));
    int group{},slot{};
    // A local reach does not alter the global itinerary or saved slots.
    Place reach{};
    bool Auto()const{return !reach.title&&group==Automatic;}
    Stop Current()const{return Auto()&&slot?Itinerary()[slot-1]:Stop{group,slot};}
    const Group& Category()const{
        static constexpr Group visit{L"Groupe visite automatique","VISITE AUTOMATIQUE",{}};
        return group==Automatic?visit:groups[group];
    }
    const Place* Site()const{return reach.title?&reach:slot?&At(Current()):nullptr;}
    void Step(int x,int y){
        if(y){
            constexpr int n=Automatic+1;
            group=(group+y+n)%n;
            slot=0;
        }else{
            const int n=(Auto()?Total:Category().Count())+1;
            slot=(slot+x+n)%n;
        }
    }
};

// Menu navigation is deliberately independent of the in-flight selection.
// Up/down never clear the rider or dereference a changing route destination.
struct Guide {
    bool visible{};
    Selection cursor{};
    void Vertical(int step){
        if(!visible){
            visible=true;
            const int first=step>0?0:Selection::Automatic;
            if(cursor.group!=first){cursor.group=first;cursor.slot=0;}
            return;
        }
        const int next=cursor.group+step;
        if(next<0||next>Selection::Automatic){visible=false;return;}
        cursor.group=next;cursor.slot=0;
    }
    Selection PlaceStep(int step){
        const int n=cursor.Auto()?Total:cursor.Category().Count();
        if(!cursor.slot)cursor.slot=step>0?1:n;
        else cursor.slot=1+(cursor.slot-1+step+n)%n;
        return cursor;
    }
};
struct Playback {
    double elapsed{};
    bool paused{};
    bool Tick(const Selection& choice,double dt){
        if(!choice.Auto()||paused)return false;
        elapsed+=dt;
        // Allow the group one announcement, and each scene one round trip.
        const double dwell=choice.slot?EarthFlight::ArrivalSeconds+EarthFlight::ArrivalSeconds:EarthFlight::ArrivalSeconds;
        if(elapsed<dwell)return false;
        elapsed=0.;
        return true;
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
    bool custom_{};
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
    void UpdateGround(double ground){ground_=ground;}
    double UntilDescent()const{return std::max(0.,turn_-elapsed_);}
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
    void Restore(WorldPoint forward,double depression,double heightAboveFloor,WorldPoint right,WorldPoint facing){
        Frame({forward*(-1.),depression},right,facing);
        custom_=true;
        clearance_=heightAboveFloor;
    }
    bool Moving()const{return active&&elapsed_<end_;}
    void Start(const Planet& body,WorldPoint head,EarthFlight& flight,WorldPoint target,
               WorldPoint east,double ground,double span,double departureFloor=0.){
        hadView_=flight.Oblique();
        active=true;
        custom_=false;view_={};yaw_=yawApplied_=yawStep_=0.;announced_=false;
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
        if(custom_){
            flight.TourPitch(std::lerp(EarthFlight::Nadir,view_.depression,u),true);
            return body.center+to_*(Planet::Radius+h);
        }
        const double back=clearance_*std::cos(view_.depression)*u;
        const double above=h-ground_-clearance_*(1.-std::sin(view_.depression))*u;
        // Correct for local vertical at the displaced camera on the sphere.
        const double radius=Planet::Radius+ground_+above;
        flight.TourPitch(std::atan2(above,back)+std::atan2(back,radius),true);
        return body.center+to_*radius+view_.back*back;
    }
};
}
