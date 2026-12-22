#pragma once
#include "UrbanServices.h"
#include "building/BuildingPlan.h"
#include <algorithm>
#include <array>
#include <span>

namespace OASIS::Drops {
using P=WorldPoint;
constexpr double Reach=45.;
constexpr unsigned Variant(uint64_t id){return unsigned(id^(id>>2))&1u;}
inline double DotXZ(P a,P b){return a.x*b.x+a.z*b.z;}
inline double Flat(P a){return std::hypot(a.x,a.z);}
constexpr P Up{0,1,0};
struct Mount {
    P foot,out;
    P Point(double x,double h,double depth)const{
        return foot+P{-out.z,0,out.x}*x+Up*h+out*depth;
    }
};
struct Building {
    uint64_t id{};
    P origin,u,v;
    double width,depth,height;
    std::vector<Mount> mounts;
    P Center()const{return origin+u*(.5*width)+v*(.5*depth);}
};
// Intersect real opaque panels with the whole cabinet band. Merge touching
// half-piers before testing width, so doors and glass never count as backing.
inline Building Survey(const Buildings::Definition& d,const Buildings::Sector& ground,P origin,double yaw){
    Building b{d.id,origin,{std::cos(yaw),0,-std::sin(yaw)},{std::sin(yaw),0,std::cos(yaw)},
               d.width*d.xScale,d.depth,d.height,{}};
    for(int face=0;face<4;++face){
        const bool side=face>=2,rear=(face%2)!=0;
        const double length=side?b.depth:b.width,cross=side?b.width:b.depth;
        const P along=side?b.v:b.u,normal=side?b.u:b.v;
        std::vector<std::pair<double,double>> panels;
        for(const auto& part:ground.parts){
            const auto& [a,z]=part.bounds;
            if(!part.solid||!part.facade||part.material==Buildings::Material::Glass||a.y>1.08||z.y<1.81)continue;
            const double lo=side?a.x*d.xScale:a.z,hi=side?z.x*d.xScale:z.z;
            if(std::abs(rear?hi-cross:lo)>.002||hi-lo>.35)continue;
            panels.emplace_back(side?a.z:a.x*d.xScale,side?z.z:z.x*d.xScale);
        }
        std::sort(panels.begin(),panels.end());
        for(size_t i=0;i<panels.size();){
            auto [a,z]=panels[i++];
            while(i<panels.size()&&panels[i].first<=z+.001){z=std::max(z,panels[i].second);++i;}
            a=std::max(.04,a)+.332;z=std::min(length-.04,z)-.332;
            if(z<a)continue;
            const int n=int(std::ceil((z-a)/2.5));
            for(int j=0;j<=n;++j){
                const auto t=n?a+(z-a)*j/n:a;
                b.mounts.push_back({origin+along*t+normal*(rear?cross:0.),normal*(rear?1.:-1.)});
            }
        }
    }
    return b;
}
struct Crown {P root;double radius;};
inline bool Hits(P a,P b,Crown tree,double pad){
    const P d=b-a;
    const double t=std::clamp(DotXZ(tree.root-a,d)/std::max(1.e-12,DotXZ(d,d)),0.,1.);
    return Flat(tree.root-(a+d*t))<tree.radius+pad;
}
inline bool Hits(P a,P z,const Building& b,double pad){
    double first=0.,last=1.;
    const auto clip=[&](double start,double delta,double length){
        if(std::abs(delta)<1.e-9)return start>=-pad&&start<=length+pad;
        double lo=(-pad-start)/delta,hi=(length+pad-start)/delta;
        if(lo>hi)std::swap(lo,hi);
        first=std::max(first,lo);last=std::min(last,hi);
        return first<=last;
    };
    const P q=a-b.origin,r=z-a;
    return clip(DotXZ(q,b.u),DotXZ(r,b.u),b.width)&&clip(DotXZ(q,b.v),DotXZ(r,b.v),b.depth);
}
struct Span {
    P a,b;
    double sag,radius;
    P At(double t)const{return a+(b-a)*t-Up*(4.*sag*t*(1.-t));}
    int Steps()const{return std::max(6,int(std::ceil(std::sqrt(sag/.002))));}
};
struct Service {
    Mount wall{};
    bool mounted{},connected{};
    P pole{};
    double height{},roof{};
    std::array<Span,3> lines{};
};
struct Network {
    std::vector<P> poles;
    std::vector<Crown> obstacles;
};
template<class Contact> Network Streets(Contact contact){
    using namespace UrbanServices;
    Network net;
    for(const auto& s:Layout()){
        const auto p=contact(s.x,s.z);
        if(s.kind==Kind::Pole)net.poles.push_back(p);
        if(s.kind==Kind::Lamp){
            net.obstacles.push_back({p,.28});
            // Include the curved arm and the full head over the lane.
            for(double t=.25;t<3.55;t+=.35)
                net.obstacles.push_back({p-(s.alongX?P{0,0,t}:P{t,0,0}),.38});
        }
    }
    net.obstacles.push_back({contact(8.5,34.),4.});
    net.obstacles.push_back({contact(.5*Block,.5*Block),7.});
    return net;
}
constexpr double TapX[]={.237,-.216,.204},TapY[]={7.73,6.18,5.72};
// Order: secondary, coax, telephone. Sag is a visual fit, not a load
// calculation. Fixed effective tension per cable gives f proportional to L².
constexpr double R[]={.012,.005,.0037},Dip[]={.00053,.00065,.00059};
constexpr double InletX[]={-.166,.062,.232},InletY[]={1.79,1.52,1.56},InletZ[]={.073,.048,.046};
inline Service Connect(const Building& b,const Network& net,std::span<const Building> lots,
                       std::span<const Crown> trees,bool surveyed=true){
    Service best{};
    double score=Reach+1.;
    for(const auto& m:b.mounts){
        const auto face=m.foot+m.out*.18;
        const auto blocked=[&](P a,P z,double pad){
            for(const auto& lot:lots)if(lot.id!=b.id&&Hits(a,z,lot,pad))return true;
            for(auto tree:trees)if(Hits(a,z,tree,pad))return true;
            for(auto obstacle:net.obstacles)if(Hits(a,z,obstacle,pad))return true;
            return false;
        };
        if(blocked(face,face,.39))continue;
        if(!best.mounted){best.wall=m;best.mounted=true;}
        if(!surveyed)continue;
        for(const auto p:net.poles){
            const auto distance=Flat(p-face);
            if(distance>Reach||distance>=score||distance<1.||DotXZ(m.out,p-face)<.22*distance)continue;
            if(blocked(p,face,.52))continue;
            bool free=true;
            for(auto other:net.poles)if(Flat(other-p)>.1&&Hits(p,face,{other,1.35},.52))free=false;
            if(!free)continue;
            // Heights stay in the service band of the pole, independent of
            // tower height. A low roof gets a mast. Raise it on longer runs.
            const double baseHeight=std::clamp(b.height-.45,6.45,7.22)+.00021*distance*distance;
            const double sign=face.x<p.x?-1.:1.;
            for(double height=baseHeight;height<=8.05;height+=.10){
                bool clearance=true;
                Service s{m,true,true,p,height,b.height,{}};
                for(int i=0;i<3;++i){
                    const P a=p+P{sign*std::abs(TapX[i]),TapY[i],0};
                    const P z=m.Point(InletX[0],height-(i==0?0.:i==1?.77:1.15),i?.158:.227);
                    const double sag=std::max(.0001,DotXZ(z-a,z-a)*Dip[i]);
                    s.lines[i]={a,z,sag,R[i]};
                    // Parabola minimum relative to the chord between the two
                    // ground contacts. The pilot district is a tangent street grid.
                    const double t=std::clamp(.5-(z.y-m.foot.y-TapY[i])/(8.*sag),0.,1.);
                    if(s.lines[i].At(t).y-(p.y+(m.foot.y-p.y)*t)<5.05)clearance=false;
                }
                if(clearance){score=distance;best=s;break;}
            }
        }
    }
    return best;
}
// All runs including the mast, the entry fittings and pole-side jumpers.
// Shared with the portable geometry test and the Blender inspection scene.
template<class Emit> void Geometry(const Service& s,Emit emit){
    if(!s.mounted)return;
    const auto& m=s.wall;
    for(int i=0;i<3;++i){
        const auto inlet=m.Point(InletX[i],InletY[i],InletZ[i]);
        if(!s.connected){
            // No path: capped wall penetration only. Never invent a feeder.
            emit(inlet,m.Point(InletX[i],InletY[i]+.095,InletZ[i]),i?R[i]:.028,!i);
            emit(m.Point(InletX[i],InletY[i]+.095,InletZ[i]),m.Point(InletX[i],InletY[i]+.095,0.),i?R[i]:.028,!i);
            continue;
        }
        const auto& line=s.lines[i];
        P tap=s.pole+P{TapX[i],TapY[i],0};
        if(Flat(tap-line.a)>.01){
            P a=tap+P{0,0,-.20},b=line.a+P{0,0,-.20};
            emit(tap,a,R[i],false);emit(a,b,R[i],false);emit(b,line.a,R[i],false);
        }
        const int n=line.Steps();
        for(int j=0;j<n;++j)emit(line.At(double(j)/n),line.At(double(j+1)/n),line.radius,false);
        if(!i){
            emit(inlet,m.Point(InletX[0],s.height,InletZ[0]),.028,true);
            for(double h=2.55;h<std::min(s.height,s.roof)-.1;h+=1.55)
                emit(m.Point(InletX[0],h,0),m.Point(InletX[0],h,.08),.021,true);
        }else{
            const double h=2.05+.17*i,x=InletX[0]+.036*i;
            const P a=m.Point(InletX[i],h,InletZ[i]),b=m.Point(x,h+.09,.073);
            const P c=m.Point(x,line.b.y,.073);
            emit(inlet,a,R[i],false);emit(a,b,R[i],false);emit(b,c,R[i],false);
            emit(c,line.b,R[i],false);
            emit(line.b,m.Point(InletX[0],line.b.y,.073),.014,true);
        }
    }
}
}
