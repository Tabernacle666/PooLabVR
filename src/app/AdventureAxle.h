#pragma once
#include "WorldCoordinates.h"
#include <algorithm>
#include <array>

namespace OASIS::VehicleLab {
// Positions in cab metres relative to the nominal axle centre. A three-link
// front conversion allows independent roll without winding up a pair of
// rigid radius forks. At the rear the two top stays form one rigid A-frame.
struct AdventureAxle {
    using V=WorldPoint;
    struct Bar {
        V fixed,local;
        double length()const{return (fixed-local).Length();}
    };
    static constexpr Bar lower(double s,bool rear){
        return {{s*.316,.109,rear?.91:-.91},{s*(rear?.401:.373),-.071,0}};
    }
    static constexpr Bar panhard(){return {{-.335,.211,.174},{.388,.069,.174}};}
    static constexpr Bar upper(){return {{-.176,.166,-.687},{-.184,.108,0}};}
    static constexpr Bar wish(double s){return {{s*.186,.28,.67},{0,.164,0}};}
    static constexpr V cup(double s){return {.425*s,.077,0};}
    static constexpr V tower(double s){return {.425*s,.391,0};}
    static constexpr V shock(double s){return {.425*s,.514,0};}
    static constexpr V swivel(double s){return {.623*s,0,0};}
    V centre{},x{},y{},z{};
    V at(V v)const{return centre+x*v.x+y*v.y+z*v.z;}
    using Q=std::array<double,4>;
    static AdventureAxle solve(bool rear,double left,double right){
        // The wheel heights fix heave and the vertical part of the axle
        // vector. Solve lateral shift, fore/aft sweep, steer and pinion pitch
        // together. Four distances close the chain, no scaling of links.
        const double h=(left+right)*.5,sr=(right-left)/1.552,cr=std::sqrt(1.-sr*sr);
        AdventureAxle pose{};
        auto errors=[&](const Q& q){
            const double a=std::sin(q[2]),b=std::cos(q[2]),c=std::sin(q[3]),d=std::cos(q[3]);
            const V v{-sr*b,cr,sr*a},w{a,0,b};
            pose={{q[0],h,q[1]},{cr*b,sr,-cr*a},v*d+w*c,w*d-v*c};
            auto residual=[&](Bar bar){
                const auto p=pose.at(bar.local)-bar.fixed,r=bar.local-bar.fixed;
                return (p.x-r.x)*(p.x+r.x)+(p.y-r.y)*(p.y+r.y)+(p.z-r.z)*(p.z+r.z);
            };
            return Q{residual(lower(-1,rear)),residual(lower(1,rear)),
                residual(rear?wish(-1):panhard()),residual(rear?wish(1):upper())};
        };
        Q q{};
        for(int step=0;step<6;++step){
            const Q e=errors(q);
            if(std::abs(e[0])+std::abs(e[1])+std::abs(e[2])+std::abs(e[3])<1.e-11)return pose;
            double m[4][5]{};
            for(int j=0;j<4;++j){
                auto t=q;t[j]+=1.e-6;
                auto f=errors(t);
                for(int i=0;i<4;++i)m[i][j]=(f[i]-e[i])*1.e6;
                m[j][4]=-e[j];
            }
            for(int j=0;j<4;++j){
                int p=j;
                for(int i=j+1;i<4;++i)if(std::abs(m[i][j])>std::abs(m[p][j]))p=i;
                std::swap(m[j],m[p]);
                const double pivot=m[j][j];
                if(std::abs(pivot)<1.e-10)return pose;
                for(int k=j;k<5;++k)m[j][k]/=pivot;
                for(int i=0;i<4;++i)if(i!=j){
                    const double t=m[i][j];
                    for(int k=j;k<5;++k)m[i][k]-=t*m[j][k];
                }
            }
            for(int i=0;i<4;++i)q[i]+=m[i][4];
        }
        errors(q);
        return pose;
    }
    static V arm(double s,double angle,bool drag=false){
        const double u=drag?-.047*s:-.077*s,w=drag?.271:-.211;
        return swivel(s)+V{u*cos(angle)+w*sin(angle),drag?-.031:-.155,w*cos(angle)-u*sin(angle)};
    }
    static constexpr double tieLength=2.*(.623-.077);
    static std::array<double,2> steer(double demand){
        // The inside lock is the travel stop. The other knuckle follows
        // the ball centres of a fixed-length rear track rod.
        double a=std::abs(demand),b=a;
        for(int i=0;i<4;++i){
            V v=arm(1,a)-arm(-1,b);
            const auto l=arm(-1,b)-swivel(-1);
            b-=(v.x*v.x+v.z*v.z-tieLength*tieLength)/(2.*(v.z*l.x-v.x*l.z));
        }
        if(demand<0.)return {-a,-b};
        return {b,a};
    }
    static constexpr V boxAxis{-.284,.082,.489};
    static constexpr double dropRadius=.185;
    static constexpr V dropHome{boxAxis.x,boxAxis.y,boxAxis.z-dropRadius};
    static double dragLength(){return (arm(1,0,true)-dropHome).Length();}
    V pitman(V end)const{
        // Intersect the horizontal sector-arm circle with the drag-link sphere.
        const V d=end-boxAxis;
        const double r=std::hypot(d.x,d.z),l=dragLength();
        const double u=(r*r+d.y*d.y+dropRadius*dropRadius-l*l)/(2.*r);
        const double v=std::sqrt(std::max(0.,dropRadius*dropRadius-u*u));
        return boxAxis+V{(u*d.x+v*d.z)/r,0,(u*d.z-v*d.x)/r};
    }
};
}
