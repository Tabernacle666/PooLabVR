#pragma once
#include "EarthTourCamera.h"
#include "EarthAtlas.h"
#include "PlanetSurface.h"

namespace OASIS::Tour {
// A camera is distinct from the geographic subject. Bearings are clockwise
// from true north. Recorded player views always take precedence.
struct Lookout {std::string_view title; double lat,lon,bearing;};
inline constexpr Lookout lookouts[]={
    {"HORSESHOE BEND",36.879012,-111.51169,270}, // east rim looking across the bend
    {"GRAND CANYON",36.06643,-112.118,315},          // south rim, Yavapai sector
    {"GORGES DU VERDON",43.791,6.397,210},
    {"CANYON DE WAIMEA",22.074,-159.660,58},
    {"GORGES DU TARN",44.306,3.248,35},
    {"CHUTES DE KAIETEUR",5.18,-59.477,216},
    {"CHUTES DU NIAGARA",43.081,-79.074,197},
    {"EVEREST",27.975,86.909,48},
};
template<class Floor>
Camera Panorama(const Planet& body,const EarthFlight& flight,const Place& place,Floor floor){
    for(const auto& point:lookouts)if(point.title==place.title){
        const auto up=EarthGeo::Direction(point.lat,point.lon);
        const auto north=EarthGeo::Direction(point.lat+90.,point.lon);
        const auto east=EarthGeo::LongitudeEast(point.lon);
        const auto az=point.bearing*EarthGeo::Rad;
        const auto forward=north*std::cos(az)+east*std::sin(az);
        const double ground=floor(body.center+up*Planet::Radius);
        double level=ground;
        // Carry the rim height to the first clear sample just ahead of it.
        if(point.title=="GRAND CANYON")level=floor(body.center+EarthGeo::Direction(36.0653,-112.118)*Planet::Radius);
        if(point.title=="HORSESHOE BEND")level=floor(body.center+EarthGeo::Direction(36.879012,-111.510597)*Planet::Radius);
        if(point.title=="EVEREST"){
            level=floor(body.center+EarthGeo::Direction(place.lat,place.lon)*Planet::Radius)
                -((up-EarthGeo::Direction(place.lat,place.lon))*Planet::Radius).Length()*std::tan(flight.HalfAngle())/3.;
        }
        if(point.title=="CHUTES DE KAIETEUR"||
           point.title=="GORGES DU VERDON"||point.title=="CANYON DE WAIMEA")
            level=floor(body.center+EarthGeo::Direction(place.lat,place.lon)*Planet::Radius);
        if(point.title=="CHUTES DU NIAGARA")level=floor(body.center+EarthGeo::Direction(43.075,-79.076)*Planet::Radius);
        return {up,forward,std::max(ground,level)+flight.EyeHeight(),0.};
    }
    const auto up=EarthGeo::Direction(place.lat,place.lon);
    const auto east=EarthGeo::LongitudeEast(place.lon);
    const auto north=EarthGeo::Direction(place.lat+90.,place.lon);
    const auto target=body.center+up*Planet::Radius;
    const double h=floor(target);
    const double range=flight.TourClearance(place.widthMetres)*2.;
    const int steps=std::max(1,int(std::ceil(range/PlanetSurface::Step)));
    Camera chosen{};
    double best=std::numeric_limits<double>::infinity();
    // The camera is level. Start the subject on the lower rule-of-thirds
    // line and lift the eye only where relief intersects the line of sight.
    for(int z=-1;z<=1;++z)for(int x=-1;x<=1;++x){
        if(!x&&!z)continue;
        const auto back=(east*x+north*z)*(1./std::hypot(x,z));
        double grade=std::tan(flight.HalfAngle())/3.;
        double foreground=0.;
        for(int i=1;i<=steps;++i){
            const double d=range*i/steps;
            const auto q=target+back*d;
            const double ground=floor(q);
            grade=std::max(grade,(ground-h+flight.EyeHeight())/d);
            if(i==steps)foreground=ground;
        }
        const double elevation=h+range*grade;
        const double score=grade+(elevation-foreground)/range;
        if(score>=best)continue;
        const auto eyeUp=body.Up(target+back*range);
        const auto axis=up-eyeUp*Inner(eyeUp,up);
        chosen={eyeUp,axis*(1./axis.Length()),elevation,0.};
        best=score;
    }
    return chosen;
}
}
