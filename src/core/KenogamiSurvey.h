#pragma once
#include "EarthAtlas.h"

namespace OASIS {
// The mode is chosen before creating the session or any terrain/forest jobs.
enum class KenoPass { Beach, River, Basin, Works, Crops, Woods };
inline KenoPass KenoMode=KenoPass::Beach;
inline bool KenogamiHasWorks(){return KenoMode==KenoPass::Works||KenoMode==KenoPass::Beach;}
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
    // GRHQ reach 122. Use the chord as the metric frame only. The
    // cross-stream offsets of the thalweg come from the surveyed polyline.
    struct WorkSite {
        WorldPoint center,along,across;
        double half,datum,grade;
        Kenogami::Axis axis;
        std::array<double,65> thalweg{};
        double Level(double s)const{return datum-grade*std::clamp(s,-half,half);}
        bool Clearance(WorldPoint relative,double buffer)const{
            const auto p=relative-center;
            if(EarthGeo::Dot(p,p)>150.*150.)return false;
            const double s=EarthGeo::Dot(p,along),n=EarthGeo::Dot(p,across);
            return (std::abs(s)<half+6.+buffer&&std::abs(n)<16.+buffer)||
                   (std::abs(s)<27.+buffer&&std::abs(n+26.)<22.+buffer);
        }
        WorldPoint At(double s,double n)const{return center+along*s+across*n;}
        WorldPoint Forward()const{return across;}
        WorldPoint Right()const{return along;}
        WorldPoint Machine()const{return At(-3.,-12.5);}
        WorldPoint Driver()const{return Machine()-Right()*1.51-Forward()*.59;}
    };
    static const WorkSite& Works(){
        static const auto site=[]{
            const auto& map=ActiveEarthAtlas->Hydrography();
            const auto length=HydroArcs[122].metres;
            const auto radial=[&](double m){
                const auto a=map.AtStation(122,m);
                return EarthGeo::Direction(a.lat,a.lon)*Planet::Radius;
            };
            const auto a=radial(0.),b=radial(length);
            const auto c=(a+b)*(Planet::Radius/(a+b).Length()),t=(b-a)*(1./(b-a).Length());
            const double top=ActiveEarthAtlas->At(a).height,bottom=ActiveEarthAtlas->At(b).height;
            WorkSite result{c,t,BankRight(t,c),(b-a).Length()*.5,(top+bottom)*.5,
                            (top-bottom)/(b-a).Length(),map.AtStation(122,length*.5)};
            for(size_t i=1;i+1<result.thalweg.size();++i){
                const double x=result.half*(double(i)/32.-1.);
                double lo=0.,hi=length;
                for(int j=0;j<18;++j){
                    const double m=(lo+hi)*.5;
                    if(EarthGeo::Dot(radial(m)-c,t)<x)lo=m;
                    else hi=m;
                }
                result.thalweg[i]=EarthGeo::Dot(radial((lo+hi)*.5)-c,result.across);
            }
            return result;
        }();
        return site;
    }
    static WorldPoint LaunchAlong(){
        if(KenoMode==KenoPass::Works)return Works().along;
        if(KenoMode!=KenoPass::Basin)return Downstream();
        const auto a=BasinAxis();
        const auto east=EarthGeo::LongitudeEast(a.lon);
        return east*a.east+BankRight(east,BasinCentre())*a.north;
    }
    static WorldPoint Across(){
        if(KenoMode==KenoPass::Works)return Works().across;
        const auto e=LaunchAlong(),u=(KenoMode==KenoPass::Basin?BasinCentre():Centre())*(1./Planet::Radius);
        return {e.y*u.z-e.z*u.y,e.z*u.x-e.x*u.z,e.x*u.y-e.y*u.x};
    }
    static constexpr double Parking=-5.8,Offset=1.35;
    static WorldPoint Quad(){
        if(KenoMode==KenoPass::Works)return Works().Machine();
        return (KenoMode==KenoPass::Basin?BasinCentre():Centre())+Across()*Parking;}
    static WorldPoint Player(){
        if(KenoMode==KenoPass::Works)return Works().Driver();
        return Quad()-LaunchAlong()*Offset;
    }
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
    static bool Meadow(const EarthSample& sample){
        return sample.land==EarthCover::WoodEdge||sample.land==EarthCover::Open;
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
    static float ForestShare(const EarthSample& geo,bool localWood,float grove){
        const auto share=geo.ConiferShare();
        if(!localWood||!KenogamiHasWorks())return share;
        // Keep the local mixed-wood recipe inside the surveyed woodland.
        return std::clamp(.3f*(share>0.f?share:.35f)+.18f+.5f*grove,.28f,.91f);
    }
    static bool InTriangle(EarthGeo::Coord q){
        return InArea(EarthGeo::Direction(q.lat,q.lon));
    }
};
}
