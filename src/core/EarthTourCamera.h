#pragma once
#include "EarthTour.h"
#include <iomanip>
#include <sstream>
#include <optional>
#include <string>

namespace OASIS::Tour {
inline std::string Key(const Place& site){
    std::string key=site.title;
    std::replace(key.begin(),key.end(),' ','_');
    return key;
}

struct Camera {
    WorldPoint up{},forward{};
    double altitude{},pitch{};
    std::string Encode()const{
        std::ostringstream out;
        out.imbue(std::locale::classic());
        out<<std::setprecision(std::numeric_limits<double>::max_digits10)
           <<"OASIS_TOUR_V1 "<<up.x<<' '<<up.y<<' '<<up.z<<' '<<altitude
           <<' '<<forward.x<<' '<<forward.y<<' '<<forward.z<<' '<<pitch;
        return out.str();
    }
    static std::optional<Camera> Decode(std::istream& in){
        Camera c;
        std::string version;
        in.imbue(std::locale::classic());
        if(!(in>>version>>c.up.x>>c.up.y>>c.up.z>>c.altitude
             >>c.forward.x>>c.forward.y>>c.forward.z>>c.pitch)||version!="OASIS_TOUR_V1")return {};
        if(!(std::abs(c.pitch)<=EarthFlight::Nadir&&std::abs(c.altitude)<Planet::Radius&&
            c.up.Length()>0.&&std::isfinite(c.up.Length())))return {};
        c.up=c.up*(1./c.up.Length());
        c.forward=c.forward-c.up*Inner(c.forward,c.up);
        const double len=c.forward.Length();
        if(!(len>0.&&std::isfinite(len)))return {};
        c.forward=c.forward*(1./len);
        return c;
    }
};
struct Controls {
    double side{},ahead{},yaw{},tilt{},lift{};
    bool Active()const{return side||ahead||yaw||tilt||lift;}
};
template<class Floor>
WorldPoint Translate(const Planet& body,WorldPoint head,WorldPoint right,WorldPoint forward,
                     Controls pad,double seconds,const EarthFlight& flight,Floor floor){
    if(!pad.side&&!pad.ahead&&!pad.lift)return head;
    const double altitude=body.Altitude(head);
    const double agl=std::max(flight.EyeHeight(),altitude-floor(head));
    // Traverse one visible half-width during the existing approach duration.
    const double step=agl*std::tan(flight.HalfAngle())*seconds/EarthFlight::ArrivalSeconds;
    const auto point=head+(right*pad.side+forward*pad.ahead)*step;
    return body.Surface(point,std::max(altitude+step*pad.lift,floor(point)+flight.EyeHeight()));
}
}
