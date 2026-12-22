// Embedded after EarthSample in EarthAtlas.h. East and north from Mac-Mac Falls.
// The pin and drop are geographic. The gorge cross section and trail soils are
// authored at game scale. No dependence on session, vehicle or camera.
struct MacMac {
    static constexpr double Lat=-25.00052,Lon=30.81610,Drop=65.;
    static constexpr double M=EarthGeo::Rad*Planet::Radius;
    static bool Near(EarthGeo::Coord c){return std::abs(c.lat-Lat)<.009&&std::abs(c.lon-Lon)<.010;}
    static WorldPoint At(double x,double z){
        return EarthGeo::Direction(Lat+z/M,Lon+x/(M*std::cos(Lat*EarthGeo::Rad)))*Planet::Radius;
    }
    static WorldPoint Lip(){static const auto a=At(0,0);return a;}
    static WorldPoint Park(){return At(54,135);}
    static WorldPoint Player(){return At(55.52,135.18);}
    static WorldPoint Right(){return EarthGeo::LongitudeEast(EarthGeo::Geographic(Park()).lon)*(-1.);}
    static double Mud(double z){return 54.+9.*std::sin((135.-z)*.048);}
    static double Sand(double z){return 85.+7.*std::sin(z*.058);}
    static EarthSample Sample(EarthGeo::Coord c,EarthSample outer){
        const double x=(c.lon-Lon)*M*std::cos(Lat*EarthGeo::Rad),z=(c.lat-Lat)*M;
        const double distance=std::hypot(x,z);
        if(distance>=800.)return outer;
        const auto smooth=[](double v){v=std::clamp(v,0.,1.);return v*v*(3.-2.*v);};
        const double channel=x-9.*sin(z*.028)*smooth(z/60.);
        const double bank=std::abs(channel);
        const double cliff=1.-smooth((z+6.+.003*x*x)/13.);
        const double wall=smooth((bank-91.)/136.);
        const double rise=std::max(0.,128.-z);
        const double grade=smooth((rise-5.)/70.)*9.2+smooth((rise-80.)/33.)*4.7;
        const double ridge=grade*smooth((bank-17.)/25.)+wall*(44.+9.*sin(z*.024));
        const double wash=smooth((bank-7.)/17.)*(1.2+.6*sin(.08*z)+.45*cos(.16*x));
        const double sand=std::abs(x-Sand(z)),mud=std::abs(x-Mud(z));
        const double ripples=(1.-smooth(sand/8.))*smooth((126.-z)/8.)*(.31*sin(z*.69)+.17*sin(x*.79));
        const double h=1219.-Drop+Drop*cliff+(ridge+wash+ripples)*(1.-cliff)-.012*z;
        outer.height=float(std::lerp(h,double(outer.height),smooth((distance-315.)/485.)));
        if(distance>315.)return outer;
        EarthSample a{8,outer.height};
        const bool chute=z<9.&&z> -10.;
        if((chute?std::abs(bank-3.)<2.6:bank<5.+10.*smooth(1.-std::abs(z-16.)/21.))){
            a.biome=16;a.waterDepth=1.f;
        }else if(cliff>.02||wall>.45)a.facies=EarthFacies::Outcrop;
        else if(z>=19.&&z<130.&&mud<5.3+.85*sin(z*.23))a.biome=14;
        else if(z>=18.&&z<131.&&sand<5.8+.64*cos(z*.33))a.land=EarthCover::QuarrySand;
        else if((x>34.&&x<99.&&((z>=129.&&z<143.)||(z>14.&&z<24.)))||
                (std::min(sand,mud)<7.&&z>19.&&z<134.))a.land=EarthCover::Exposed;
        else if(bank<16.)a.facies=EarthFacies::Strand;
        else a.land=std::sin(x*.088)+std::cos(z*.076)>.47?EarthCover::WoodEdge:EarthCover::Open;
        return a;
    }
};
