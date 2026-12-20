#pragma once
#include "EarthAtlas.h"

namespace OASIS {
// The mode is chosen before creating the session or any terrain/forest jobs.
enum class KenoPass { Beach, River, Basin, Crops, Woods };
inline KenoPass KenoMode=KenoPass::Beach;
struct KenogamiSurvey {
    // GRHQ 10f899aef2ed5894e05358f2298e1981, digitized downstream
    // from lake 10f899b00a655894e05358f2298e1981 to Lac Moise.
    static constexpr EarthGeo::Coord Pilot{48.339961117,-71.591549198};
    static constexpr double SourceArea=1204.0805,MoiseArea=340461.6492; // square metres
    static constexpr double Length=573.5283,Station=182.2; // metres along GRHQ
    static constexpr double Grade=(340.6-298.)/Length; // inferred GLO-30 lake elevations
    // Launch upstream of two junctions, with >2 km of open channel.
    static Kenogami::Axis BasinAxis(){return ActiveEarthAtlas->Hydrography().AtStation(63,300.);}
    static WorldPoint BasinCentre(){
        const auto a=BasinAxis();
        return EarthGeo::Direction(a.lat,a.lon)*Planet::Radius;
    }
    static WorldPoint Centre(){return EarthGeo::Direction(Pilot.lat,Pilot.lon)*Planet::Radius;}
    static WorldPoint Downstream(){
        const auto d=EarthGeo::Direction(48.3399592,-71.5914415)-EarthGeo::Direction(48.3399650,-71.5917653);
        return d*(1./d.Length());
    }
    static WorldPoint LaunchAlong(){
        if(KenoMode!=KenoPass::Basin)return Downstream();
        const auto a=BasinAxis();
        const auto east=EarthGeo::LongitudeEast(a.lon);
        return east*a.east+BankRight(east,BasinCentre())*a.north;
    }
    static WorldPoint Across(){
        const auto e=LaunchAlong(),u=(KenoMode==KenoPass::Basin?BasinCentre():Centre())*(1./Planet::Radius);
        return {e.y*u.z-e.z*u.y,e.z*u.x-e.x*u.z,e.x*u.y-e.y*u.x};
    }
    static constexpr double Parking=-5.8,Offset=1.35;
    static WorldPoint Quad(){return (KenoMode==KenoPass::Basin?BasinCentre():Centre())+Across()*Parking;}
    static WorldPoint Player(){return Quad()-LaunchAlong()*Offset;}
    static WorldPoint BankRight(WorldPoint radial,WorldPoint forward){
        WorldPoint r{radial.y*forward.z-radial.z*forward.y,radial.z*forward.x-radial.x*forward.z,radial.x*forward.y-radial.y*forward.x};
        return r*(1./r.Length());
    }
    // Standing height in metres, inferred from the summer parcel ID.
    static constexpr float CropHeight(EarthCover land){
        switch(land){
        case EarthCover::Pasture:return .38f;
        case EarthCover::Wheat:return 1.05f;
        case EarthCover::Canola:return 1.35f;
        case EarthCover::Hay:return .90f;
        case EarthCover::Oats:return 1.15f;
        case EarthCover::Barley:return .95f;
        case EarthCover::Corn:return 1.68f;
        case EarthCover::Soy:return .80f;
        case EarthCover::Potato:case EarthCover::Market:return .45f;
        case EarthCover::FieldDry:case EarthCover::Fallow:return .60f;
        case EarthCover::OtherCrop:case EarthCover::Field:case EarthCover::FieldGreen:return .75f;
        default:return 0.f;
        }
    }
    static bool Wooded(const EarthSample& sample){
        return (sample.land==EarthCover::Woodland||sample.land==EarthCover::WoodEdge)
            &&sample.bank< -4.f&&sample.TreeWeight()>0.f;
    }
    // Use great-circle edges instead of treating degrees as a Cartesian
    // plane. The local transverse Mercator survey covers about 100.68 km2.
    static bool InArea(WorldPoint p){
        static const auto a=EarthGeo::Direction(48.429877,-72.062505);
        static const auto b=EarthGeo::Direction(48.33091,-71.733749);
        static const auto c=EarthGeo::Direction(48.3388,-71.51483333);
        const auto cross=[](WorldPoint u,WorldPoint v){
            return WorldPoint{u.y*v.z-u.z*v.y,u.z*v.x-u.x*v.z,u.x*v.y-u.y*v.x};
        };
        static const auto ab=cross(a,b),bc=cross(b,c),ca=cross(c,a);
        return EarthGeo::Dot(ab,p)<=0.&&EarthGeo::Dot(bc,p)<=0.&&EarthGeo::Dot(ca,p)<=0.;
    }
    static bool InTriangle(EarthGeo::Coord q){
        return InArea(EarthGeo::Direction(q.lat,q.lon));
    }
};
}
