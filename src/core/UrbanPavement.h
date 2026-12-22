#pragma once
#include "MontrealExit.h"
#include <array>
#include <vector>

namespace OASIS::Pavement {
// The survey, street furniture and mechanical contacts all use the same
// tangent frame. The edge coordinates are independent of mesh resolution.
using P=WorldPoint;
using Grid=ReceptionGrid;
constexpr double B=Grid::Spacing,H=Grid::RoadHalf,C=H+Grid::WalkCorner;
constexpr double Low=B*.5-500.,High=Low+1000.;
enum class Bed : unsigned { Native=0,Asphalt=60,Concrete=61,Curb=62,Gravel=63,Earth=64,Grass=65,Yellow=68,White=69 };
// Metres from the outside edge of the road or sidewalk, cumulative.
constexpr std::array<double,3> Verge{.80,1.55,3.};
constexpr std::array<Bed,3> Bands{Bed::Gravel,Bed::Earth,Bed::Grass};
constexpr double Extent=H+Grid::WalkWidth+Verge.back();
inline Bed Shoulder(double d){
    for(size_t i=0;i<Verge.size();++i)if(d<=Verge[i])return Bands[i];
    return Bed::Native;
}
inline P Origin(const Planet& body){
    return {Grid::Anchor(body.center.x),0.,Grid::Anchor(body.center.z)};
}
inline Bed At(P p,const Planet& body){
    const auto road=Canada::At(p-body.center);
    if(!road.bridge&&road.Paved())return Bed::Asphalt;
    if(!UrbanReception()||p.y<=body.center.y)return Bed::Native;
    const auto q=p-Origin(body);
    if(MontrealExit::District(p-body.center)){
        if(MontrealExit::Exit(body).Contains(q))return Bed::Asphalt;
        if(MontrealExit::Outside(q.x,q.z))return Bed::Native;
    }
    if(q.x<Low||q.x>High||q.z<Low||q.z>High)return Bed::Native;
    const double x=std::min(q.x,B-q.x),z=std::min(q.z,B-q.z);
    if(std::abs(x)<=H||std::abs(z)<=H)return Bed::Asphalt;
    if(x<H||z<H)return Shoulder(std::min(std::abs(x),std::abs(z))-H);
    if(std::min(x,z)>Extent)return Bed::Native;
    const double d=-Grid::UrbanCurbDistance(p,body);
    if(d<=0)return Bed::Asphalt;
    if(d<=Grid::Lip)return Bed::Curb;
    return d<=Grid::WalkWidth?Bed::Concrete:Shoulder(std::min(x,z)-H-Grid::WalkWidth);
}
// Paint is not a second material under the tyres.
inline Bed Paint(const Planet& body,P center,Bed bed){
    if(bed!=Bed::Asphalt)return bed;
    const auto road=Canada::At(center-body.center);
    if(!road.Paved()||road.bridge)return bed;
    if(road.Distance()<.085)return Bed::Yellow;
    const double x=center.x-Origin(body).x;
    if(road.Distance()>=4.48&&road.Distance()<4.65&&
       !(road.lateral<0.&&MontrealExit::District(center-body.center)&&x>175.&&x<335.))return Bed::White;
    return bed;
}
// Bounds in local survey coordinates. The planet beyond these four
// streets must not reserve the old infinite grid for building or trees.
inline bool Overlaps(double left,double front,double right,double back){
    if(right<Low||back<Low||left>High||front>High)return false;
    for(double axis:{0.,B}){
        if((right>=axis-H&&left<=axis+H)||(back>=axis-H&&front<=axis+H))return true;
    }
    if(left>H&&right<B-H&&front>H&&back<B-H)
        return std::min({left,front,B-right,B-back})<=C;
    return false;
}
inline bool Near(const Planet& body,P p,double margin){
    const auto q=p-Origin(body);
    const auto road=Canada::At(p-body.center);
    if(road.Distance()<=Canada::halfWidth+margin||road.parking)return true;
    if(std::abs(road.west-73.56981404)<.01){
        if(Canada::Parking(p-body.center,margin))return true;
    }
    if(MontrealExit::District(p-body.center,margin)&&MontrealExit::Exit(body).Contains(q,margin))return true;
    if(!UrbanReception()||p.y<=body.center.y||q.x<Low-margin||q.x>High+margin||
       q.z<Low-margin||q.z>High+margin)return false;
    return std::min(std::abs(std::min(q.x,B-q.x)),std::abs(std::min(q.z,B-q.z)))<=Extent+margin;
}
// Convex subdivision of the support, never a second surface over it.
// Split the transition bands too, so a 50 m source triangle and a deformed
// 10 cm cell agree on the two edges of each bevel.
using Poly=std::vector<P>;
template<class Distance> inline Poly Slice(Poly& poly,Distance distance){
    Poly before,after;
    if(poly.empty())return before;
    auto prev=poly.back();double da=distance(prev);
    for(auto point:poly){
        const double db=distance(point);
        if((da<0.)!=(db<0.)){
            auto intersection=prev+(point-prev)*(da/(da-db));
            before.push_back(intersection);after.push_back(intersection);
        }
        (db<0.?before:after).push_back(point);
        prev=point;da=db;
    }
    poly.swap(after);return before;
}
template<class Emit> bool PartitionGrid(const Planet& body,P a,P b,P c,Emit emit){
    if(!UrbanReception()||std::max({a.y,b.y,c.y})<=body.center.y)return false;
    const auto o=Origin(body);
    a=a-o;b=b-o;c=c-o;
    auto misses=[](double x,double y,double z){
        const double lo=std::min({x,y,z}),hi=std::max({x,y,z});
        return hi< -Extent||lo>B+Extent||(lo>Extent&&hi<B-Extent);
    };
    if((misses(a.x,b.x,c.x)&&misses(a.z,b.z,c.z))||
        std::min({a.x,b.x,c.x})>High||std::max({a.x,b.x,c.x})<Low||
        std::min({a.z,b.z,c.z})>High||std::max({a.z,b.z,c.z})<Low)return false;
    // Most contact triangles fall wholly inside the carriageway or
    // on the flat of a slab. Neither requires polygon allocations.
    const auto inside=[](double x,double y,double z,double lo,double hi){
        return std::min({x,y,z})>=lo&&std::max({x,y,z})<=hi;
    };
    const auto ribbon=[&](double x,double y,double z){
        return inside(x,y,z,-H,H)||inside(x,y,z,B-H,B+H);
    };
    if((ribbon(a.x,b.x,c.x)&&inside(a.z,b.z,c.z,Low,High))||
       (ribbon(a.z,b.z,c.z)&&inside(a.x,b.x,c.x,Low,High))){
        emit(a+o,b+o,c+o,Bed::Asphalt);return true;
    }
    const auto slab=[&](double x,double y,double z){
        return inside(x,y,z,H+Grid::Lip,H+Grid::WalkWidth-Grid::Bevel)||
               inside(x,y,z,B-H-Grid::WalkWidth+Grid::Bevel,B-H-Grid::Lip);
    };
    if((slab(a.x,b.x,c.x)&&inside(a.z,b.z,c.z,C,B-C))||
       (slab(a.z,b.z,c.z)&&inside(a.x,b.x,c.x,C,B-C))){
        const auto delta=o+P{0.,Grid::WalkTop,0.};
        emit(a+delta,b+delta,c+delta,Bed::Concrete);return true;
    }
    const auto fan=[&](const Poly& p,Bed bed){
        for(size_t i=2;i<p.size();++i){
            const auto x=p[i-1]-p[0],y=p[i]-p[0];
            if(std::abs(x.x*y.z-y.x*x.z)<1.e-11)continue;
            const auto lift=[&](P v){
                v=v+o;
                v.y+=Grid::UrbanWalkLift(v,body);
                return v;
            };
            emit(lift(p[0]),lift(p[i-1]),lift(p[i]),bed);
        }
    };
    // After removing carriageways the remaining pieces lie wholly on
    // one side of each axis. Subtract nested strips, including their union
    // at intersections. No second mesh or competing edge heights.
    const auto verge=[&](Poly p,bool block){
        if(p.empty())return;
        const double sx=p.front().x<0.?-1.:1.,sz=p.front().z<0.?-1.:1.;
        const double tx=p.front().x>B?1.:-1.,tz=p.front().z>B?1.:-1.;
        for(size_t i=0;i<Verge.size()&&!p.empty();++i){
            const double w=H+(block?Grid::WalkWidth:0.)+Verge[i];
            fan(Slice(p,[&](P v){return sx*v.x-w;}),Bands[i]);
            fan(Slice(p,[&](P v){return sz*v.z-w;}),Bands[i]);
            fan(Slice(p,[&](P v){return tx*(v.x-B)-w;}),Bands[i]);
            fan(Slice(p,[&](P v){return tz*(v.z-B)-w;}),Bands[i]);
        }
        fan(p,Bed::Native);
    };
    const auto profile=[&](Poly p){
        if(p.empty())return;
        for(double t:{0.,Grid::Bevel,Grid::Lip-Grid::Bevel,Grid::Lip,Grid::WalkWidth-Grid::Bevel,Grid::WalkWidth}){
            auto band=Slice(p,[&](P v){return -Grid::UrbanCurbDistance(v+o,body)-t;});
            fan(band,t==0.?Bed::Asphalt:t<=Grid::Lip?Bed::Curb:Bed::Concrete);
            if(p.empty())return;
        }
        verge(std::move(p),true);
    };
    constexpr double stations[]{Low,-H,H,C,B-C,B-H,B+H,High};
    const auto strips=[&](Poly poly,bool alongX,auto visit){
        for(size_t i=0;!poly.empty()&&i<std::size(stations);++i){
            const double s=stations[i];
            auto before=Slice(poly,[&](P v){return (alongX?v.x:v.z)-s;});
            if(!before.empty())visit(std::move(before),i);
        }
        if(!poly.empty())fan(poly,Bed::Native);
    };
    strips({a,b,c},true,[&](Poly column,size_t x){
        if(!x){fan(column,Bed::Native);return;}
        strips(std::move(column),false,[&](Poly p,size_t z){
            if(!z){fan(p,Bed::Native);return;}
            if(x==2||x==6||z==2||z==6){fan(p,Bed::Asphalt);return;}
            if(x<3||x>5||z<3||z>5){verge(std::move(p),false);return;}
            if(x==4&&z==4){verge(std::move(p),true);return;}
            if(x==4||z==4){profile(std::move(p));return;}
            // One planar face per angular sector of the rounded corner.
            for(size_t j=1;j<Grid::Arc.size()&&!p.empty();++j){
                const auto n=Grid::Arc[j]-Grid::Arc[j-1];
                profile(Slice(p,[&](P v){
                    return (C-(x==3?v.x:B-v.x))*n.x+(C-(z==3?v.z:B-v.z))*n.z;
                }));
            }
            profile(std::move(p));
        });
    });
    return true;
}

template<class Emit> bool Partition(const Planet& body,P a,P b,P c,Emit emit){
    const auto center=(a+b+c)*(1./3.)-body.center;
    const auto road=Canada::At(center);
    const bool district=MontrealExit::District(center);
    if(!district&&(road.Distance()>200.||road.bridge||road.end>150.))
        return PartitionGrid(body,a,b,c,emit);
    const auto o=Origin(body);
    const auto fan=[&](const Poly& p,Bed bed){
        for(size_t i=2;i<p.size();++i){
            const auto u=p[i-1]-p[0],v=p[i]-p[0];
            if(std::abs(u.x*v.z-u.z*v.x)>1.e-11)emit(p[0],p[i-1],p[i],bed);
        }
    };
    const auto outside=[&](Poly p){
        if(p.empty())return;
        if(std::none_of(p.begin(),p.end(),[&](P v){return v.x-o.x>=-6.;})||
           std::none_of(p.begin(),p.end(),[&](P v){return v.x-o.x<=340.;})||
           std::none_of(p.begin(),p.end(),[&](P v){return v.z-o.z>=-135.;})){
            fan(p,Bed::Native);return;
        }
        const auto& sections=MontrealExit::Exit(body).sections;
        const auto station=[&](P v){return (v.z-o.z)-(v.x-o.x);};
        fan(Slice(p,[&](P v){return station(v)-sections.front().station;}),Bed::Native);
        for(size_t i=1;i<sections.size()&&!p.empty();++i){
            const auto l=sections[i-1],r=sections[i];
            auto strip=Slice(p,[&](P v){return station(v)-r.station;});
            if(strip.empty())continue;
            auto at=[&](P v){return MontrealExit::Ramp::Interpolate(l,r,station(v));};
            fan(Slice(strip,[&](P v){return v.x-o.x-at(v).lo;}),Bed::Native);
            fan(Slice(strip,[&](P v){return v.x-o.x-at(v).hi;}),Bed::Asphalt);
            fan(strip,Bed::Native);
        }
        fan(p,Bed::Native);
    };
    const auto range=std::max({(a-body.center-center).Length(),(b-body.center-center).Length(),(c-body.center-center).Length()});
    const bool lot=std::abs(road.west-73.56981404)<.004&&
        Canada::Parking(center,range+1.);
    const auto streets=[&](Poly p){
        if(p.empty())return;
        if(lot){
            for(auto axis:{Canada::ParkingX,Canada::ParkingZ}){
                for(double sign:{-1.,1.})
                    fan(Slice(p,[&](P v){return Canada::parkingHalf+sign*axis(v-body.center);}),Bed::Native);
            }
            fan(p,Bed::Asphalt);return;
        }
        if(!district){fan(p,Bed::Native);return;}
        outside(Slice(p,[&](P v){return v.z-o.z+H;}));
        auto lower=Slice(p,[&](P v){return v.z-o.z-B*.5;});
        outside(Slice(lower,[&](P v){return B+H-v.x+o.x;}));
        for(const auto* part:{&p,&lower})for(size_t i=2;i<part->size();++i){
            auto u=part->front(),v=(*part)[i-1],w=(*part)[i];
            if(!PartitionGrid(body,u,v,w,emit))emit(u,v,w,Bed::Native);
        }
    };
    if(road.Distance()>Canada::halfWidth+range+1.){
        if(lot){streets({a,b,c});return true;}
        if(!district)return false;
        if(center.z+body.center.z-o.z>range-H&&center.x+body.center.x-o.x<B+H-range)
            return PartitionGrid(body,a,b,c,emit);
        streets({a,b,c});return true;
    }
    Poly p{a,b,c};
    const auto lateral=[&](P v){return Canada::At(v-body.center).lateral;};
    streets(Slice(p,[&](P v){return lateral(v)+Canada::halfWidth;}));
    if(road.end>-range-1.)streets(Slice(p,[&](P v){return -Canada::At(v-body.center).end;}));
    const auto line=[&](double limit,Bed material){
        fan(Slice(p,[&](P v){return lateral(v)-limit;}),material);
    };
    // Interrupt the edge stripe at the mouth of the diverging lane.

    line(-4.65,Bed::Asphalt);line(-4.48,Bed::Asphalt);
    line(-.085,Bed::Asphalt);line(.085,Bed::Asphalt);
    line(4.48,Bed::Asphalt);line(4.65,Bed::Asphalt);
    line(Canada::halfWidth,Bed::Asphalt);
    streets(std::move(p));return true;
}
}
