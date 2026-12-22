#pragma once
#include "EarthAtlas.h"
#include "MontrealParking.h"
#include <algorithm>
#include <vector>

namespace OASIS::Canada {
// Preserve the original grading in the legacy laboratory tests.
inline bool laboratoryFixture=false;
// A scenic itinerary, not a navigation database. West longitude increases
// monotonically, so a query needs no global closest-segment search.
struct Stop {double west,lat;};
inline constexpr Stop stops[]{
    {66.382,50.219},{66.80,50.02},{67.38,49.63},{68.16,49.22},{69.20,48.69},
    {69.72,48.14},{70.15,47.67},{71.21,46.82},{72.54,46.35},{73.25,45.72},
    {73.55,45.51349729},{73.59,45.51349729},{73.94,45.425},{74.68,45.39},
    {75.70,45.425},{76.67,45.76},{77.12,45.82},{78.10,46.21},{79.46,46.31},
    {81.0,46.49},{82.65,46.20},{84.32,46.52},{84.84,47.49},{85.15,48.31},
    {86.35,48.77},{87.11,48.82},{88.26,49.01},{89.25,48.41},{90.5,48.98},
    {92.84,49.78},{94.49,49.76},{97.14,49.89},{99.95,49.85},{102.49,50.05},
    {104.62,50.45},{105.55,50.39},{107.8,50.29},{110.68,50.04},{112.68,50.56},
    {114.07,51.05},{115.57,51.18},{116.18,51.42},{116.96,51.30},{117.50,51.30},
    {118.20,51.0},{119.29,50.70},{120.33,50.68},{120.80,50.11},{121.44,49.39},
    {122.31,49.05},{122.82,49.18},{123.12,49.22},{123.202,49.22}
};
inline constexpr double halfWidth=5.5,degree=Planet::Radius*EarthGeo::Rad,step=.002;
inline constexpr double snowLine=1400.,activation=100.;
inline WorldPoint UnitVector(WorldPoint v){return v*(1./v.Length());}
inline WorldPoint Across(WorldPoint d,WorldPoint up){
    return UnitVector({d.y*up.z-d.z*up.y,d.z*up.x-d.x*up.z,d.x*up.y-d.y*up.x});
}
enum class Bay { None, Clear, Rock, Gravel, Sand };
struct Layby {
    WorldPoint p,along,side;
    double station;
    bool winter;
    WorldPoint Point(double x,double z)const{return UnitVector(p+along*x+side*z)*Planet::Radius;}
    WorldPoint Stand()const{return Point(0.,18.);}
    Bay Cover(double x,double z)const{
        if(std::abs(x)>28.||z<halfWidth||z>(winter?31.:62.))return Bay::None;
        if(winter)return Bay::Clear;
        if(z<32.)return Bay::Rock;
        return x<0.?Bay::Gravel:Bay::Sand;
    }
};
enum class Zone { Forest, Prairie, Muskeg, Giant, Island };
struct Site {
    double lateral=1.e10,station{},height{},west{},end{};
    const Layby* layby{};
    Bay bay{};
    double toBank{};
    bool bridge{},dock{},island{},parking{};
    bool Snow()const{return height>=snowLine&&Distance()<=250.&&end<=0.&&!bridge;}
    double Distance()const{return std::abs(lateral);}
    bool Paved()const{return parking||(end<=1.e-6&&Distance()<=halfWidth);}
    bool Verge()const{return end<=0.&&!parking&&Distance()>halfWidth&&Distance()<=halfWidth+100.;}
    Zone Habitat()const{
        if(island)return Zone::Island;
        if(west>122.55)return Zone::Giant;
        if(west>=110.&&west<114.95)return Zone::Muskeg;
        if((west>=95.3&&west<110.)||(west>72.6&&west<76.1))return Zone::Prairie;
        return Zone::Forest;
    }
};
struct Knot {WorldPoint p;double station,height;bool water;bool span{};};
inline double Latitude(double west){
    const auto it=std::upper_bound(std::begin(stops)+1,std::end(stops)-1,west,
        [](double w,const Stop& s){return w<s.west;});
    const auto& a=it[-1];const auto& b=*it;
    const auto slope=[](Stop l,Stop m,Stop r){
        const double u=(m.lat-l.lat)/(m.west-l.west),v=(r.lat-m.lat)/(r.west-m.west);
        return u*v<=0.?0.:2.*u*v/(u+v);
    };
    const double w=b.west-a.west,t=std::clamp((west-a.west)/w,0.,1.);
    const double u=&a==stops?0.:slope(it[-2],a,b);
    const double v=it==std::end(stops)-1?0.:slope(a,b,it[1]);
    return std::lerp(a.lat,b.lat,t*t*(3.-2.*t))+w*t*(1.-t)*(u*(1.-t)-v*t);
}
inline const std::vector<Knot>& Spine(){
    static const auto path=[]{
        std::vector<Knot> out;
        const int n=int(std::round((std::end(stops)[-1].west-stops[0].west)/step));
        for(int i=0;i<=n;++i){
            const double w=stops[0].west+i*step;
            const EarthGeo::Coord c{Latitude(w),-w};
            const auto p=EarthGeo::Direction(c.lat,c.lon)*Planet::Radius;
            const auto geo=ActiveEarthAtlas->At(c);
            out.push_back({p,i?out.back().station+(out.back().p-p).Length():0.,
                geo.Water()?4.5:std::max(2.,double(geo.height)),geo.Water()});
        }
        // Drape long crossings between banks. Respect a 6 percent approach
        // in both directions, including at atlas resolution transitions.
        for(int i=1;i<n;++i)if(out[i].water){
            const int start=i-1;
            while(i<n&&out[i].water)++i;
            for(int j=start+1;j<i;++j)out[j].height=std::lerp(out[start].height,out[i].height,
                (out[j].station-out[start].station)/(out[i].station-out[start].station));
        }
        out.back().height=1.05;
        for(int i=n-1;i>=0;--i)out[i].height=std::min(out[i].height,out[i+1].height+.06*(out[i+1].station-out[i].station));
        for(int i=1;i<=n;++i)out[i].height=std::min(out[i].height,out[i-1].height+.06*(out[i].station-out[i-1].station));
        for(int pass=0;pass<3;++pass){
            auto last=out[0].height;
            for(int i=1;i<n;++i){
                auto& h=out[i].height;
                const double before=h;
                h=(last+2.*h+out[i+1].height)*.25;last=before;
            }
        }
        // A deck is a second support above a channel, never an edit to its
        // bed. Survey the two outer edges as well as the centre. Enforce
        // the original 4.5 m road level above the local water (not sea level).
        for(int i=0;i<n;++i){
            auto& a=out[i];auto& b=out[i+1];
            const auto side=Across(b.p-a.p,a.p);
            double water=-INFINITY;
            const int count=int(std::ceil((b.station-a.station)/10.));
            for(int j=0;j<=count;++j){
                const auto p=a.p+(b.p-a.p)*(double(j)/count);
                for(double offset:{-halfWidth,0.,halfWidth}){
                    const auto g=ActiveEarthAtlas->At(p+side*offset);
                    if(g.Water())water=std::max(water,double(g.height));
                }
            }
            if(!std::isfinite(water))continue;
            a.span=true;
            const double top=water+4.5;
            a.height=std::max(a.height,top);
            b.height=std::max(b.height,top);
        }
        // Carry each end onto a dry bank. This gives the native 50 m
        // support triangles a full approach before the first wet cell.
        std::vector<bool> spans;
        for(auto& k:out)spans.push_back(k.span);
        for(int i=0;i<n;++i)out[i].span=spans[i]||(i&&spans[i-1])||spans[i+1];
        // An apparently dry centreline can still share a support triangle
        // with water beside the road. Continue to a dry abutment in that
        // case. Check only candidate ends, never the whole corridor.
        const auto dry=[&](int i){
            const auto east=EarthGeo::LongitudeEast(-stops[0].west-i*step);
            const auto north=Across(east,out[i].p);
            for(int x=-4;x<=4;++x)for(int z=-4;z<=4;++z)
                if(ActiveEarthAtlas->At(out[i].p+east*(20.*x)+north*(20.*z)).Water())return false;
            return true;
        };
        for(int i=1;i<n;++i)if(out[i-1].span&&!out[i].span&&!dry(i))out[i].span=true;
        for(int i=n-1;i>0;--i)if(out[i].span&&!out[i-1].span&&!dry(i))out[i-1].span=true;
        for(int i=1;i<n-1;++i)if(out[i-1].span&&out[i+1].span)out[i].span=true;
        // Approach the higher deck from both banks without exceeding the
        // same six percent grade as the land itinerary.
        for(int i=n-1;i>=0;--i)out[i].height=std::max(out[i].height,out[i+1].height-.06*(out[i+1].station-out[i].station));
        for(int i=1;i<=n;++i)out[i].height=std::max(out[i].height,out[i-1].height-.06*(out[i].station-out[i-1].station));
        // Keep the last land triangle and the first deck on the same
        // longitudinal plane. Moving only the dry boundary knot to its
        // secant cannot steepen the grade of either adjacent segment.
        for(int i=1;i<n;++i)if(out[i].span!=out[i-1].span){
            const auto& a=out[i-1];const auto& b=out[i+1];
            out[i].height=std::lerp(a.height,b.height,(out[i].station-a.station)/(b.station-a.station));
        }
        // The terminal is a berth, not a through span. Keep the surveyed
        // horizontal alignment and a level boarding edge for the last 12 m.
        // Inserting a section only at the very end keeps the longitude
        // index of every earlier segment intact.
        const auto end=out.back();
        const auto prev=out[n-1];
        const double run=end.station-prev.station;
        if(end.water&&prev.span&&run>12.){
            const auto level=double(ActiveEarthAtlas->At(end.p).height)+1.05;
            const double slope=(prev.height-level)/(run-12.);
            if(std::abs(slope)>.06)throw std::runtime_error("Canada dock approach exceeds road grade");
            out.back().height=level;
            const auto at=UnitVector(end.p+(prev.p-end.p)*(12./run))*Planet::Radius;
            out.insert(out.end()-1,Knot{at,end.station-12.,level,true,true});
        }
        return out;
    }();
    return path;
}
// Build a sparse index off the road profile. Neither arrival order nor
// frame timing changes the locations or the physical surface of a depot.
inline const std::vector<Layby>& Laybys(){
    static const auto sites=[]{
        const auto& path=Spine();
        std::vector<Layby> result;
        for(size_t i=1;i+1<path.size();++i){
            const auto& k=path[i];const auto& a=path[i-1];const auto& b=path[i+1];
            const bool winter=k.height>=snowLine;
            if(k.span||a.span||k.water||a.water||b.water||k.station<3000.||path.back().station-k.station<3000.)continue;
            if(!result.empty()&&k.station-result.back().station<(winter?4000.:16000.))continue;
            if(std::abs(a.height-k.height)>.022*(k.station-a.station)||
               std::abs(b.height-k.height)>.022*(b.station-k.station))continue;
            if(winter&&std::min(a.height,b.height)<snowLine)continue;
            const auto d=UnitVector(b.p-a.p);
            Layby l{k.p,d,Across(d,k.p),k.station,winter};
            if(ActiveEarthAtlas->MontrealIsland(k.p))continue;
            bool land=true;
            for(double x:{-30.,0.,30.})for(double z:{10.,32.,64.})
                if(ActiveEarthAtlas->At(l.Point(x,z)).Water())land=false;
            if(land)result.push_back(l);
        }
        return result;
    }();
    return sites;
}
inline constexpr double parkingHalf=50.;
inline double ParkingX(WorldPoint r){return EarthGeo::Dot(r-MontrealParking::Centre(),MontrealParking::East());}
inline double ParkingZ(WorldPoint r){return EarthGeo::Dot(r-MontrealParking::Centre(),MontrealParking::North());}
inline bool Parking(WorldPoint r,double margin=0.){
    return std::max(std::abs(ParkingX(r)),std::abs(ParkingZ(r)))<parkingHalf+margin;
}
inline Site At(WorldPoint relative){
    Site s;
    if(laboratoryFixture||!EarthFreeRoam())return s;
    // Cheap rejection outside the North American route envelope.
    if(relative.y<.69*Planet::Radius||relative.x>700000.||relative.z< -150000.||relative.z>2400000.)return s;
    const auto c=EarthGeo::Geographic(relative);
    const double w=-c.lon;s.west=w;
    if(w>123.80&&w<128.7&&c.lat>48.28&&c.lat<50.86){
        // Rotated island footprint avoids repainting the mainland and strait.
        const double v=c.lat-49.22-.48*(w-124.);
        s.island=std::abs(v)<.92&&w<127.98;
        return s;
    }
    if(w<66.377||w>123.205||c.lat<45.3||c.lat>51.6||std::abs(c.lat-Latitude(w))>.035)return s;
    const auto& road=Spine();
    const auto pos=relative*(Planet::Radius/relative.Length());
    const int last=int(road.size())-2,i=std::clamp(int((w-stops[0].west)/step),0,last);
    double best=1.e12;
    for(int j=std::max(0,i-3);j<=std::min(last,i+3);++j){
        const auto& a=road[j];const auto& b=road[j+1];
        const auto d=b.p-a.p,r=pos-a.p;
        const double u=EarthGeo::Dot(d,r)/EarthGeo::Dot(d,d);
        const double t=std::clamp(u,0.,1.);
        const auto offset=r-d*t;
        const double dist=EarthGeo::Dot(offset,offset);
        if(dist>=best)continue;
        best=dist;
        const WorldPoint side{d.y*a.p.z-d.z*a.p.y,d.z*a.p.x-d.x*a.p.z,d.x*a.p.y-d.y*a.p.x};
        s.lateral=EarthGeo::Dot(side,r)/side.Length();
        s.end=std::max(-a.station-u*(b.station-a.station),a.station+u*(b.station-a.station)-road.back().station);
        s.station=std::lerp(a.station,b.station,t);
        s.height=std::lerp(a.height,b.height,t);
        s.dock=j==last&&u>=0.&&u<=1.;
        s.bridge=a.span;
        s.toBank=std::min(j&&!road[j-1].span?s.station-a.station:1.e6,
                          j<last&&!b.span?b.station-s.station:1.e6);

    }
    if(s.Distance()<200.){
        const auto& stopsHere=Laybys();
        const auto it=std::lower_bound(stopsHere.begin(),stopsHere.end(),s.station-180.,
            [](const Layby& l,double t){return l.station<t;});
        if(it!=stopsHere.end()&&std::abs(it->station-s.station)<=180.){
            s.layby=&*it;
            const auto r=pos-it->p;
            s.bay=it->Cover(EarthGeo::Dot(r,it->along),EarthGeo::Dot(r,it->side));
        }
    }
    s.parking=std::abs(w-73.56981404)<.004&&Parking(relative);;
    return s;
}
inline WorldPoint Dock(){return Spine().back().p;}
inline constexpr double girder=.68;
inline bool Deck(Site s){return s.bridge&&s.end<=1.e-6&&s.Distance()<=halfWidth;}
inline double LandGrade(Site s,double bed,bool water){
    if(water||s.Distance()>=185.||s.end>=68.)return bed;
    // Dry terrain under a bridge can be cut for clearance but cannot
    // be heaped up to the underside of the span.
    const double t=std::clamp(std::max((s.Distance()-76.)/109.,s.end/68.),0.,1.);
    const double release=std::clamp((s.toBank-76.)/45.,0.,1.);
    const double grade=s.bridge?std::lerp(s.height,std::min(bed,s.height-girder),release):s.height;
    return std::lerp(grade,bed,t*t*(3.-2.*t));
}
inline WorldPoint Edge(const std::vector<Knot>& path,size_t i,double offset,double lift=0.){
    const auto& a=path[i];
    const auto tangent=path[std::min(i+1,path.size()-1)].p-path[i?i-1:0].p;
    const auto side=Across(tangent,a.p);
    return UnitVector(a.p+side*offset)*(Planet::Radius+a.height+lift);
}
// Shared ends: consecutive spans use exactly the same cross-section.
// All geometric positions are radial vectors relative to the planet centre.
template<class Emit> void Mesh(size_t i,Emit emit){
    const auto& path=Spine();
    if(!path[i].span)return;
    const auto quad=[&](double x,double y,double z,double w,unsigned material){
        auto a=Edge(path,i,x,y),b=Edge(path,i+1,x,y),c=Edge(path,i+1,z,w),d=Edge(path,i,z,w);
        emit(a,c,b,material);emit(a,d,c,material);
    };
    constexpr double marks[]{-halfWidth,-4.65,-4.48,-.085,.085,4.48,4.65,halfWidth};
    for(int j=0;j<7;++j)quad(marks[j],0.,marks[j+1],0.,j==3?68u:j==1||j==5?69u:60u);
    quad(halfWidth,0.,halfWidth,-girder,61);
    quad(halfWidth,-girder,-halfWidth,-girder,61);
    quad(-halfWidth,-girder,-halfWidth,0.,61);
    if(i+2==path.size()){
        const auto a=Edge(path,i+1,-halfWidth),b=Edge(path,i+1,halfWidth);
        const auto c=Edge(path,i+1,halfWidth,-girder),d=Edge(path,i+1,-halfWidth,-girder);
        emit(a,b,c,61u);emit(a,c,d,61u);
    }
}
}
