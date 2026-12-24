#pragma once
#include "Road94.h"
#include "../core/CanadaRoute.h"

namespace OASIS::Departure94 {
// Local +X follows traffic. +Z is the left shoulder. Both the lights and
// the streamed mesh use radial contact at the foot of each structure.
constexpr float enamel=74,red=75,steel=78,glass=81,roof=82,brick=83,lit=84,sodium=85,fluorescent=86;
struct Lamp {double x,z,reach,height;};
inline constexpr Lamp lamps[]{{-34.,-7.6,3.1,7.1},{40.,7.6,-3.1,7.1},{0.,-17.,0.,4.65}};
template<class Ground> WorldPoint Foot(const Canada::Village& v,Ground ground,double x,double z){
    return ground(v.p+v.along*x+v.side*z);
}
template<class Ground,class Face> void Build(const Canada::Village& v,Ground ground,Face face,bool christmas=false,bool advance=false){
    const auto up=Canada::UnitVector(v.p);
    WorldPoint origin{};
    const auto anchor=[&](double x,double z){origin=Foot(v,ground,x,z);};
    const auto p=[&](double x,double y,double z){return origin+v.along*x+up*y+v.side*z;};
    const auto quad=[&](WorldPoint a,WorldPoint b,WorldPoint c,WorldPoint d,float mat){
        face(a,b,c,mat);face(c,d,a,mat);
    };
    const auto box=[&](double x,double y,double z,double w,double h,double depth,float mat){
        const auto a=p(x-w*.5,y,z-depth*.5),b=a+v.along*w,c=b+v.side*depth,d=a+v.side*depth;
        const auto dy=up*h;
        quad(a,b,c,d,mat);quad(a+dy,d+dy,c+dy,b+dy,mat);
        quad(b,a,a+dy,b+dy,mat);quad(c,b,b+dy,c+dy,mat);
        quad(d,c,c+dy,d+dy,mat);quad(a,d,d+dy,a+dy,mat);
    };
    const auto beam=[&](WorldPoint a,WorldPoint b,double r,float mat){
        const auto d=Canada::UnitVector(b-a);
        const auto u=Canada::Across(d,std::abs(EarthGeo::Dot(d,up))>.9?v.side:up);
        const auto w=Canada::Across(d,u);
        const auto rim=[&](int j){return u*(r*std::cos(j*.78539816339745))+w*(r*std::sin(j*.78539816339745));};
        for(int j=0;j<8;++j){
            const auto q=rim(j),t=rim(j+1);
            quad(a+q,a+t,b+t,b+q,mat);
        }
    };
    if(christmas||advance){
        const double scale=advance?5.:9.;
        anchor(advance?0.:24.,advance?-18.:-17.);
        Road94::Board({0.,0.,Road94::Plate::Destination,"MONTREAL",true,advance?"NOEL":"JOYEUX NOEL"},
            [&](WorldPoint a,WorldPoint b,WorldPoint c,float mat){
                const auto transform=[&](WorldPoint q){return p(q.x*scale,q.y*scale,q.z*scale);};
                face(transform(a),transform(b),transform(c),mat==Road94::Green?red:mat==Road94::Ink?fluorescent:mat);
            });
        if(advance)return;
        for(int j=0;j<5;++j){
            anchor(-24.+12.*j,-29.);
            box(0,-.35,0,.22,7.4,.22,steel);
            box(0,6.8,0,.85,.35,.85,j%2?sodium:fluorescent);
            if(!j)continue;
            const auto end=origin;
            const auto start=Foot(v,ground,-24.+12.*(j-1),-29.);
            auto previous=start+up*6.6;
            for(int i=1;i<=18;++i){
                const double t=i/18.;
                origin=start+(end-start)*t+up*(6.6-4.*t*(1.-t));
                beam(previous,origin,.023,steel);
                box(0,-.18,0,.18,.19,.18,i%3==0?lit:i%3==1?fluorescent:sodium);
                previous=origin;
            }
        }
        // A conical fir with a stepped garland at each entrance.
        for(double x:{-23.,19.}){
            anchor(x,-14.);
            box(0,-.3,0,.42,1.5,.42,brick);
            for(int tier=0;tier<4;++tier)for(int i=0;i<16;++i){
                const double a=i*.3926990817,b=a+.3926990817;
                const double r=1.9-.32*tier,h=.74+tier*1.14;
                const auto l=p(r*std::sin(a),h,r*std::cos(a)),right=p(r*std::sin(b),h,r*std::cos(b));
                face(l,right,p(0,h+2.28,0),Road94::Green);
                box(r*std::sin(a),h,r*std::cos(a),.14,.15,.14,i%2?sodium:fluorescent);
            }
            box(0,6.25,0,.42,.48,.42,lit);
        }
        return;
    }
    for(const auto& l:lamps)if(l.reach){
        anchor(l.x,l.z);
        box(0,-.35,0,.42,.73,.42,68);
        beam(p(0,0,0),p(0,l.height-.94,0),.091,steel);
        beam(p(0,l.height-.94,0),p(0,l.height,l.reach*.56),.056,steel);
        beam(p(0,l.height,l.reach*.56),p(0,l.height,l.reach),.053,steel);
        box(0,l.height-.09,l.reach,.42,.2,.88,steel);
        box(0,l.height-.16,l.reach,.32,.08,.66,sodium);
    }
    const auto canopy=lamps[2];
    anchor(canopy.x,canopy.z);
    box(0,4.65,0,17.,.61,8.5,enamel);
    box(0,4.96,0,17.06,.22,8.56,red);
    for(double x:{-5.,0.,5.}){
        box(x,-.5,-.7,.36,5.16,.36,steel);
        box(x,4.57,1.3,2.5,.09,.29,fluorescent);
    }
    for(double x:{-5.,5.}){
        anchor(x,canopy.z);
        box(0,-.3,0,3.6,.44,1.8,68);
        for(double dx:{-1.,1.}){
            box(dx,.14,0,.64,.86,.54,red);
            box(dx,1.,0,.72,.67,.58,enamel);
            box(dx,1.65,0,.76,.12,.64,red);
            for(double s:{-1.,1.}){
                box(dx,1.28,s*.30,.54,.23,.035,glass);
                box(dx,1.34,s*.32,.29,.05,.012,lit);
                box(dx,1.09,s*.30,.16,.08,.04,roof);
            }
            WorldPoint last=p(dx+.32,1.48,0);
            for(int j=1;j<=12;++j){
                const double f=j/12.;
                const auto q=p(dx+.34+.32*std::sin(f*3.141593),1.48-.39*f-.95*std::sin(f*3.141593),-.17*f);
                beam(last,q,.025,roof);last=q;
            }
            box(dx+.375,.93,-.17,.07,.34,.09,steel);
        }
    }
    // Storefront and a roll-up service bay.
    anchor(0,-30.);
    box(0,-.6,0,20.,5.,9.,brick);
    box(0,4.37,0,20.5,.32,9.5,roof);
    box(0,3.66,4.63,20.1,.65,.27,enamel);
    box(0,3.68,4.79,20.1,.16,.08,red);
    for(int i=0;i<7;++i){
        const double x=-8.7+i*1.65;
        box(x,.1,4.56,1.64,2.98,.13,steel);
        box(x,i==4?.24:.69,4.645,1.51,i==4?2.68:2.23,.07,i%3==0?glass:lit);
        box(x,2.4,4.70,1.59,.09,.05,roof);
    }
    for(int i=0;i<10;++i)box(6.,.35*i,4.55,5.8,.332,.11,i==6?glass:steel);
    anchor(-17.,-10.);
    box(0,-.45,0,.23,5.7,.23,steel);
    Road94::Board({0.,0.,Road94::Plate::Destination,"ESSENCE",false},[&](auto a,auto b,auto c,float m){
        const auto at=[&](auto q){return p(q.x-.19,q.y+3.1,q.z);};
        if(m!=steel||std::min({a.y,b.y,c.y})>.8)face(at(a),at(b),at(c),m==Road94::Green?red:m==Road94::Ink?fluorescent:m);
    });
    // Staggered lots, pitched roofs and a lit room facing the street.
    for(int i=0;i<8;++i){
        const double sign=i<5?1.:-1.;
        anchor(i<5?-59.+i*29.:37.+(i-5)*25.,sign*(21.+i%3*2.));
        const double h=i%3==0?5.8:3.3;
        box(0,-.8,0,12.,h+.8,9.,i%2?brick:enamel);
        box(0,-.44,0,12.18,.92,9.18,68);
        for(double s:{-1.,1.}){
            const auto a=p(-6.4,h,5.*s),b=p(6.4,h,5.*s),c=p(6.4,h+2.4,0),d=p(-6.4,h+2.4,0);
            if(s>0)quad(a,b,c,d,roof);else quad(d,c,b,a,roof);
            const auto f=p(6.*s,h,-4.5),g=p(6.*s,h,4.5),k=p(6.*s,h+2.4,0);
            if(s>0)face(g,f,k,brick);else face(f,g,k,brick);
        }
        box(2.8,h+1.,.5,.78,2.21,.8,brick);
        box(0,.25,-4.56*sign,1.15,2.32,.16,roof);
        for(double y=1.1;y+1.23<h;y+=2.6)for(double x:{-3.6,3.6}){
            box(x,y,-4.56*sign,2.46,1.37,.15,steel);
            box(x,y+.06,-4.65*sign,2.32,1.24,.065,x>0&&i%3?lit:glass);
            box(x,y,-4.7*sign,.08,1.37,.04,enamel);
        }
    }
}
}
