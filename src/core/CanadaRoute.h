#pragma once
#include "EarthAtlas.h"
#include "CanadaPlaces.h"
#include <algorithm>
#include <atomic>
#include <vector>
#include <string>
#include <unordered_map>

namespace OASIS::Canada {
// Preserve the original grading in the legacy laboratory tests.
inline bool laboratoryFixture=false;
inline constexpr double halfWidth=5.5,degree=Planet::Radius*EarthGeo::Rad;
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
enum Feature : unsigned { Bridge=1, Tunnel=2, Ferry=4, Ramp=8, Motorway=16 };
// Signed transverse elevations at the two edges of the surveyed road.
struct CrossSection { float positive{},negative{},width{}; };
struct Knot {
    WorldPoint p;
    double station{},height{};
    bool water{};
    unsigned flags{},number{},lanes{};
    // Natural centre and side probes (OASIS or CDEM). NRN flags belong
    // to the outgoing edge. Keep the two portal stations on every edge.
    double raw{},left{},right{},start{},finish{},spanWidth{};
    CrossSection survey{};
};
struct Board {
    size_t index;
    std::string legend;
    enum Kind {Shield,Freeway,Guide,Services,Christmas,Advance} kind;
    std::string second{};
};
struct Destination {const Place* place;double station;};
struct Village {
    WorldPoint p{},along{},side{};
    static constexpr double forecourt=21.,depth=36.;
    bool Lot(WorldPoint relative)const{
        const auto r=relative-p;
        const double right=-EarthGeo::Dot(r,side);
        return right>=0.&&right<=depth&&std::abs(EarthGeo::Dot(r,along))<=forecourt;
    }
};
struct Span {size_t first,last;double radius;bool branch;};
struct Checkpoint {
    size_t index;
    double stop,exit;
    const char* label;
    unsigned type;
};
struct Network {
    std::vector<Checkpoint> checks;
    double arrival=-1.e6;
    void Inspection(size_t surveyed){
        if(!surveyed)return;
        arrival=main[surveyed-1].station;
        checks.push_back({0,main[DepartureIndex()].station,0.,"DEPART",0});
        for(size_t i=1;i<surveyed;){
            const auto type=main[i].flags&(Bridge|Tunnel|Ferry);
            if(!type){++i;continue;}
            const auto start=i;
            while(i<surveyed&&(main[i].flags&(Bridge|Tunnel|Ferry))==type)++i;
            const double s=main[start].station;
            const double gap=s-checks.back().exit;
            const double stop=s-std::min(type==Ferry?14.:45.,gap*.5);
            checks.push_back({start,stop,main[i].station,
                type==Ferry?"TRAVERSE":type==Tunnel?"TUNNEL":"PONT",type});
        }
        checks.push_back({surveyed-1,arrival,arrival,"MONTREAL",0});
        boards.push_back({surveyed-1,"MONTREAL",Board::Christmas});
        // Repeater at the eastern approach, since the destination is over the horizon.
        size_t advance=0;double best=1.e9;
        for(size_t i=surveyed-1;i>0&&arrival-main[i].station<45000.;--i){
            const auto ll=EarthGeo::Geographic(main[i].p);
            const double d=std::hypot(ll.lat-45.75,(ll.lon+73.45)*.7);
            if(d<best&&!main[i].spanWidth){best=d;advance=i;}
        }
        if(advance)boards.push_back({advance,"MONTREAL",Board::Advance});
    }
    size_t DepartureIndex()const{
        return size_t(std::lower_bound(main.begin(),main.end(),30.,
            [](const Knot& k,double s){return k.station<s;})-main.begin());
    }
    std::vector<Knot> main,branches;
    struct Bed {float station,raw,positive,negative;};
    std::vector<Bed> beds;
    std::vector<Board> boards;
    std::vector<Destination> destinations;
    Village village{};
    std::vector<size_t> works,ends,portals;
    std::vector<double> branchStations;
    std::vector<std::pair<double,double>> crossings;
    std::unordered_map<int64_t,std::vector<Span>> grid;
    static int64_t Key(int x,int y){return int64_t(x)*100000+y;}
    // Blocks own consecutive edges, not longitude intervals. A single lookup
    // covers the 250 m habitat band even on a switchback or N/S stretch.
    void Index(size_t first,size_t last,bool branch){
        const auto& path=branch?branches:main;
        while(first<last){
            size_t end=first+1;
            while(end<last&&path[end+1].station-path[first].station<=155.)++end;
            const double radius=path[end].station-path[first].station;
            auto c=EarthGeo::Geographic(path[first].p);
            const double dy=(radius+265.)/degree,dx=dy/.57;
            for(int x=int(std::floor((c.lon-dx)*300));x<=int(std::floor((c.lon+dx)*300));++x)
                for(int y=int(std::floor((c.lat-dy)*300));y<=int(std::floor((c.lat+dy)*300));++y)
                    grid[Key(x,y)].push_back({first,end,radius,branch});
            first=end;
        }
    }
    static WorldPoint Position(int32_t x,int32_t y){
        if(x< -1250000000||x> -650000000||y<440000000||y>540000000)
            throw std::runtime_error("NRN coordinate outside corridor");
        return EarthGeo::Direction(double(y)*1.e-7,double(x)*1.e-7)*Planet::Radius;
    }
    // Symmetric envelopes share the adjustment between high and low
    // terrain. Both envelopes are Lipschitz at the requested road grade.
    static void GradePath(std::vector<Knot>& path){
        std::vector<double> hi,lo;
        hi.reserve(path.size());lo.reserve(path.size());
        for(const auto& k:path){hi.push_back(k.height);lo.push_back(k.height);}
        const auto limit=[&](size_t i,size_t j){
            const double rise=.06*std::abs(path[i].station-path[j].station);
            hi[i]=std::max(hi[i],hi[j]-rise);lo[i]=std::min(lo[i],lo[j]+rise);
        };
        for(size_t i=1;i<path.size();++i)limit(i,i-1);
        for(size_t i=path.size()-1;i>0;--i)limit(i-1,i);
        for(size_t i=0;i<path.size();++i)path[i].height=.5*(hi[i]+lo[i]);
        // Distance-weighted smoothing preserves the slope bound on
        // irregularly spaced vertices. Never smooth latitude or longitude.
        for(int pass=0;pass<4;++pass){
            double prev=path.front().height;
            for(size_t i=1;i+1<path.size();++i){
                const double t=(path[i].station-path[i-1].station)/(path[i+1].station-path[i-1].station);
                const double h=path[i].height;
                path[i].height=.5*(h+std::lerp(prev,path[i+1].height,t));prev=h;
            }
        }
    }
    void Guideposts(){
        for(const auto& place:places){
            const auto centre=EarthGeo::Direction(place.latitude,-place.west)*Planet::Radius;
            double best=15000.*15000.,station=-1.;
            for(size_t i=1;i<main.size();++i){
                const auto& a=main[i-1];const auto& b=main[i];
                const auto r=centre-a.p;
                if(EarthGeo::Dot(r,r)>best+800000.)continue;
                const auto d=b.p-a.p;
                const double t=std::clamp(EarthGeo::Dot(r,d)/EarthGeo::Dot(d,d),0.,1.);
                const auto v=r-d*t;
                const double dist=EarthGeo::Dot(v,v);
                if(dist<best){best=dist;station=std::lerp(a.station,b.station,t);}
            }
            if(station>=0.)destinations.push_back({&place,station});
        }
        std::sort(destinations.begin(),destinations.end(),[](auto a,auto b){return a.station<b.station;});
        // Queue confirmations downstream of junctions and towns. Keep a
        // clear interval round regulatory signs, structures and exit warnings.
        std::vector<double> confirmations{220.};
        for(auto& b:boards)if(b.legend.starts_with("SORTIE "))confirmations.push_back(main[b.index].station+600.);
        for(auto& d:destinations)if(d.station>500.)confirmations.push_back(d.station+1500.);
        std::sort(confirmations.begin(),confirmations.end());
        std::vector<double> occupied;
        for(auto& b:boards)occupied.push_back(main[b.index].station);
        std::sort(occupied.begin(),occupied.end());
        size_t next=0,city=0,obstruction=0;
        double last=-30000.;
        for(size_t i=1;i+1<main.size();++i){
            const auto& k=main[i];
            if(k.station<220.||k.station-last<4500.||k.flags&(Bridge|Ferry|Ramp|Tunnel))continue;
            if(k.station-last<30000.&&(next==confirmations.size()||confirmations[next]>k.station))continue;
            while(obstruction<occupied.size()&&occupied[obstruction]<k.station-75.)++obstruction;
            if(obstruction<occupied.size()&&occupied[obstruction]<k.station+75.)continue;
            while(city<destinations.size()&&destinations[city].station<k.station+1000.)++city;
            if(city==destinations.size())break;
            const auto line=[&](size_t j){
                return std::string(destinations[j].place->name)+" "+std::to_string(
                    std::lround((destinations[j].station-k.station)/1000.));
            };
            size_t nextMajorCity=city+1;
            while(nextMajorCity<destinations.size()&&!destinations[nextMajorCity].place->major)++nextMajorCity;
            if(nextMajorCity==destinations.size())nextMajorCity=city+1;
            boards.push_back({i,line(city),Board::Guide,nextMajorCity<destinations.size()?line(nextMajorCity):""});
            last=k.station;
            while(next<confirmations.size()&&confirmations[next]<=last+4500.)++next;
        }
        const auto at=[&](double s){
            return size_t(std::lower_bound(main.begin(),main.end(),s,
                [](const Knot& k,double t){return k.station<t;})-main.begin());
        };
        const size_t i=at(82.);
        const auto d=UnitVector(main[i+1].p-main[i-1].p);
        village={main[i].p,d,Across(d,main[i].p)};
        boards.push_back({at(58.),"SEPT-ILES",Board::Guide});
        boards.push_back({i,"",Board::Services});
    }
    void Load(const std::filesystem::path& file,const std::filesystem::path& profileFile={}){
        // The optional profile belongs to the exact ordered RRN prefix.
        // Keep the original line for the horizontal smoothing and the join.
        std::ifstream profile;
        uint32_t surveyed=0;
        std::vector<double> levels;
        std::vector<unsigned> original;
        if(!profileFile.empty()){
            profile.open(profileFile,std::ios::binary);
            char tag[8];
            if(!profile.read(tag,8)||std::string_view(tag,8)!="OASQCR02"||
               !profile.read(reinterpret_cast<char*>(&surveyed),4)||!surveyed)
                throw std::runtime_error("Missing or invalid RoadTrip94 profile");
        }
        std::ifstream in(file,std::ios::binary);
        auto read=[&](auto& record){
            if(!in.read(reinterpret_cast<char*>(&record),sizeof(record)))
                throw std::runtime_error("Missing or incomplete route.nrn - run Build.ps1");
        };
        char magic[8];uint32_t n,count;
        read(magic);read(n);read(count);
        if(std::string_view(magic,8)!="OASNRN06"||n<2||n>2000000||count>100000)
            throw std::runtime_error("Invalid NRN header");
        if(surveyed>=n)throw std::runtime_error("RoadTrip94 profile exceeds itinerary");
        main.reserve(n);levels.reserve(surveyed);original.reserve(surveyed);
        struct Vertex {int32_t lon,lat;uint16_t number;uint8_t flags,lanes;float h,left,right;};
        static_assert(sizeof(Vertex)==24);
        for(size_t i=0;i<n;++i){
            Vertex v;read(v);
            const auto p=Position(v.lon,v.lat);
            const double d=i?(main.back().p-p).Length():0.;
            if((i&&d<.001)||d>24.5||!std::isfinite(v.h)||!std::isfinite(v.left)||!std::isfinite(v.right))throw std::runtime_error("NRN discontinuity");
            const double h=v.h< -200.?ActiveEarthAtlas->At(p).height:v.h;
            main.push_back({p,i?main.back().station+d:0.,h,(v.flags&(Bridge|Ferry))!=0,v.flags,v.number,v.lanes,
                h,v.left< -200.?h:v.left,v.right< -200.?h:v.right});
            if(i<surveyed){
                struct Station {int32_t lon,lat;uint8_t flags,kind;uint16_t number;};
                static_assert(sizeof(Station)==12);
                Station id;double level;float z[6];
                if(!profile.read(reinterpret_cast<char*>(&id),sizeof(id))||
                   !profile.read(reinterpret_cast<char*>(&level),sizeof(level))||
                   !profile.read(reinterpret_cast<char*>(z),sizeof(z))||
                   id.lon!=v.lon||id.lat!=v.lat||id.flags!=v.flags||id.number!=v.number||
                   (id.kind!=(v.flags&7u)&&!(id.kind==Bridge&&!(v.flags&7u)))||
                   !std::isfinite(level)||!(z[5]>=halfWidth&&z[5]<=9.)||
                   !std::all_of(z,z+6,[](float a){return std::isfinite(a);}))
                    throw std::runtime_error("RoadTrip94 survey does not match route.nrn");
                auto& k=main.back();
                original.push_back(k.flags);levels.push_back(level);
                k.flags=(k.flags&~7u)|id.kind;
                k.water=(k.flags&(Bridge|Ferry))!=0;
                k.raw=z[0];k.left=z[1];k.right=z[2];k.survey={z[3],z[4],z[5]};
            }
        }
        for(size_t i=0;i+1<n;){
            const unsigned kind=main[i].flags&(Bridge|Tunnel|Ferry);
            if(!kind){++i;continue;}
            const auto start=i;
            while(i+1<n&&(main[i].flags&(Bridge|Tunnel|Ferry))==kind)++i;
            const auto& a=main[start];const auto& b=main[i];
            if(kind==Tunnel||kind==Bridge){
                portals.push_back(start);
                if(ends.empty()||ends.back()!=start)ends.push_back(start);
                ends.push_back(i);
                double width=halfWidth;
                for(size_t j=start;j<i;++j)if(main[j].flags&Motorway)
                    width=std::max(width,std::clamp(1.8*main[j].lanes+1.,halfWidth,9.));
                for(size_t j=start;j<i;++j){
                    auto& k=main[j];
                    k.start=a.station;k.finish=b.station;k.spanWidth=width;
                    works.push_back(j);
                }
            }
            if(kind==Ferry){
                crossings.emplace_back(a.station,b.station);
                const auto sign=std::lower_bound(main.begin(),main.end(),a.station-180.,
                    [](const Knot& k,double station){return k.station<station;});
                boards.push_back({size_t(sign-main.begin()),"TRAVERSE",Board::Guide});
            }
            for(size_t j=start+1;j<i;++j)
                main[j].height=std::lerp(a.height,b.height,(main[j].station-a.station)/(b.station-a.station));
        }
        GradePath(main);
        // The survey records one transverse profile every four metres
        // inside a structure, even for channels shorter than one NRN edge.
        for(size_t i:works){
            if(i>=surveyed)break;
            const auto& a=main[i];const auto& b=main[i+1];
            for(double d=2.+4.*std::ceil((a.station-2.)/4.);d<b.station;d+=4.){
                Bed row;
                static_assert(sizeof(row)==16);
                if(!profile.read(reinterpret_cast<char*>(&row),sizeof(row))||
                   row.station!=d||!std::isfinite(row.raw)||!std::isfinite(row.positive)||!std::isfinite(row.negative))
                    throw std::runtime_error("Invalid RoadTrip94 bed survey");
                beds.push_back(row);
            }
        }
        if(surveyed&&profile.peek()!=std::char_traits<char>::eof())
            throw std::runtime_error("Unexpected trailing RoadTrip94 data");
        for(size_t i=0;i<surveyed;++i)main[i].height=levels[i];
        for(size_t i=1;i<=surveyed;++i){
            const auto& a=main[i-1];const auto& b=main[i];
            if(std::abs(b.height-a.height)>.06*(b.station-a.station)+.001)
                throw std::runtime_error("Discontinuous RoadTrip94 elevation");
        }
        std::vector<bool> junction(n);
        unsigned number=0;
        double last=-30000.;
        for(size_t i=1;i<n;++i){
            const auto& k=main[i];
            if(!k.number||k.station<128.||k.flags&(Bridge|Ferry|Ramp|Tunnel))continue;
            if(k.station-last<(k.number==number?20000.:350.))continue;
            boards.push_back({i,std::to_string(k.number),k.flags&Motorway?Board::Freeway:Board::Shield});
            number=k.number;last=k.station;
        }
        for(uint32_t j=0;j<count;++j){
            uint32_t owner,length;char label[8];
            read(owner);read(length);read(label);
            if(owner>=n||length<2||length>100000)throw std::runtime_error("Invalid NRN ramp");
            const size_t first=branches.size();
            junction[owner]=true;
            const auto& origin=main[owner];
            double station=0.;
            for(uint32_t i=0;i<length;++i){
                int32_t x,y;float h;read(x);read(y);read(h);
                const auto p=Position(x,y);
                if(i)station+=(p-branches.back().p).Length();
                if(!std::isfinite(h)||station>1001.)throw std::runtime_error("Invalid NRN ramp length");
                branchStations.push_back(origin.station);
                branches.push_back({p,station,h< -200.?origin.height:h,false,Ramp,0,1});
            }
            Index(first,branches.size()-1,true);
            if((branches[first].p-origin.p).Length()<.1&&label[0]){
                const auto it=std::lower_bound(main.begin(),main.end(),origin.station-160.,
                    [](const Knot& k,double s){return k.station<s;});
                const std::string tag(label,std::find(label,label+8,'\0'));
                boards.push_back({size_t(it-main.begin()),"SORTIE "+tag,Board::Guide});
            }
        }
        if(main.back().station<1000.||main.size()<4)throw std::runtime_error("Incomplete NRN itinerary");
        // Keep surveyed chainage, grade, junctions and structure endpoints fixed.
        auto previous=main.front().p;
        for(size_t i=1;i+1<n;++i){
            auto& k=main[i];
            const auto a=previous,b=main[i+1].p;
            previous=k.p;
            const auto flagsAt=[&](size_t j){return j<surveyed?original[j]:main[j].flags;};
            if(junction[i]||((flagsAt(i)|flagsAt(i-1))&(Ramp|Bridge|Tunnel|Ferry)))continue;
            const double l=k.station-main[i-1].station,r=main[i+1].station-k.station;
            const auto delta=(a-k.p)*(r/(l+r))+(b-k.p)*(l/(l+r));
            const double cap=std::min(.85,.16*std::min(l,r));
            k.p=UnitVector(k.p+delta*std::min(.45,cap/std::max(.001,delta.Length())))*Planet::Radius;
        }
        Index(0,n-1,false);
        Guideposts();
        Inspection(surveyed);
        std::sort(boards.begin(),boards.end(),[](const auto& a,const auto& b){return a.index<b.index;});
        size_t keep=0;
        for(size_t i=0;i<boards.size();++i){
            if(boards[i].kind<Board::Services&&keep&&boards[keep-1].kind<Board::Services&&
               main[boards[i].index].station-main[boards[keep-1].index].station<35.)continue;
            if(keep!=i)boards[keep]=std::move(boards[i]);
            ++keep;
        }
        boards.resize(keep);
        if(in.peek()!=std::char_traits<char>::eof())throw std::runtime_error("Trailing NRN data");
    }
};
inline Network network;
inline bool touring=false;
// One selection for contact, excavation, CRT and native surface shading.
// Values are the existing EarthPaint material IDs.
enum class Finish : unsigned { Asphalt=67, Gravel=19, Snow=22, Sand=20 };
inline std::atomic<Finish> finish{Finish::Asphalt};
inline constexpr float RunningCourse=87.f;
inline constexpr Finish finishes[]{Finish::Asphalt,Finish::Gravel,Finish::Snow,Finish::Sand};
inline const std::vector<Knot>& Spine(){return network.main;}
inline size_t Departure(){
    const auto& path=Spine();
    const auto it=std::lower_bound(path.begin(),path.end(),30.,
        [](const Knot& k,double s){return k.station<s;});
    return std::min(size_t(it-path.begin()),path.size()-2);
}
inline WorldPoint Heading(){
    const size_t i=Departure();
    return UnitVector(Spine()[i+1].p-Spine()[i].p);
}
inline WorldPoint Spawn(double forward=0.,double right=2.75){
    const auto p=Spine()[Departure()].p,d=Heading();
    return UnitVector(p+d*forward-Across(d,p)*right)*Planet::Radius;
}
enum class Zone { Forest, Prairie, Muskeg, Giant, Island };
struct Site {
    double lateral=1.e10,station{},height{},west{},end{};
    const Layby* layby{};
    Bay bay{};
    size_t edge{};
    double width=halfWidth,raw{},left{},right{},start{},finish{};
    CrossSection survey{};
    bool Structure()const{return finish>start;}
    bool Layered()const{return Structure()&&Distance()<=width;}
    double EndDistance()const{return std::max(0.,std::min(station-start,finish-station));}
    unsigned flags{};
    bool bridge{},dock{},island{},parking{},inTown{};
    bool ChristmasLot()const{
        return std::abs(station-network.arrival)<28.&&lateral< -width&&lateral>=-32.&&!(flags&Ramp);
    }
    bool Snow()const{return ChristmasLot()||height>=snowLine&&Distance()<=250.&&end<=0.&&!bridge;}
    double Distance()const{return std::abs(lateral);}
    bool Carriageway()const{return !(flags&Ferry)&&end<=1.e-6&&Distance()<=width;}
    bool Paved()const{return parking||Carriageway();}
    bool Verge()const{return end<=0.&&!parking&&!(flags&Ferry)&&Distance()>width&&Distance()<=halfWidth+100.;}
    Zone Habitat()const{
        if(island)return Zone::Island;
        if(west>122.55)return Zone::Giant;
        if(west>=110.&&west<114.95)return Zone::Muskeg;
        if((west>=95.3&&west<110.)||(west>72.6&&west<76.1))return Zone::Prairie;
        return Zone::Forest;
    }
};
// Build a sparse index off the road profile. Neither arrival order nor
// frame timing changes the locations or the physical surface of a depot.
inline const std::vector<Layby>& Laybys(){
    static const auto sites=[]{
        const auto& path=Spine();
        std::vector<Layby> result;
        for(size_t i=1;i+1<path.size();++i){
            const auto& k=path[i];const auto& a=path[i-1];const auto& b=path[i+1];
            const bool winter=k.height>=snowLine;
            if((k.flags&(Tunnel|Ramp|Motorway))||k.water||a.water||b.water||k.station<3000.||path.back().station-k.station<3000.)continue;
            if(!result.empty()&&k.station-result.back().station<(winter?4000.:16000.))continue;
            if(std::abs(a.height-k.height)>.022*(k.station-a.station)||
               std::abs(b.height-k.height)>.022*(b.station-k.station))continue;
            if(winter&&std::min(a.height,b.height)<snowLine)continue;
            const auto d=UnitVector(b.p-a.p);
            Layby l{k.p,d,Across(d,k.p),k.station,winter};
            if(ActiveEarthAtlas->MontrealIsland(k.p))continue;
            bool land=true;
            for(double x:{-30.,0.,30.})for(double z:{10.,32.,64.}){
                const auto ground=ActiveEarthAtlas->At(l.Point(x,z));
                if(ground.Water()||MarineSurvey::seabed(ground))land=false;
            }
            if(land)result.push_back(l);
        }
        return result;
    }();
    return sites;
}
inline WorldPoint Axis(size_t i){
    const auto& path=Spine();
    return UnitVector(path[std::min(i+1,path.size()-1)].p-path[i?i-1:0].p);
}
inline WorldPoint NormalAt(size_t i){
    const auto& p=Spine()[i].p;
    return Across(Across(p,Axis(i)),p);
}
inline Site At(WorldPoint relative){
    Site s;
    if(laboratoryFixture||!EarthFreeRoam()||Spine().empty())return s;
    const auto c=EarthGeo::Geographic(relative);
    const double w=-c.lon;s.west=w;
    if(w>123.80&&w<128.7&&c.lat>48.28&&c.lat<50.86){
        const double v=c.lat-49.22-.48*(w-124.);
        s.island=std::abs(v)<.92&&w<127.98;
        return s;
    }
    if(w<65.||w>125.||c.lat<44.||c.lat>54.)return s;
    const auto found=network.grid.find(Network::Key(int(std::floor(c.lon*300)),int(std::floor(c.lat*300))));
    if(found==network.grid.end())return s;
    const auto pos=relative*(Planet::Radius/relative.Length());
    // Only the nearest segment of each path contributes a profile. Preserve
    // the search order and the first winner at ties, including at portals.
    struct Match {double distance2=260.*260.,u{};size_t edge=SIZE_MAX;};
    Match best[2];
    Site branch;
    for(const auto& span:found->second){
        const auto& path=span.branch?network.branches:network.main;
        auto& match=best[span.branch];
        const auto delta=pos-path[span.first].p;
        const double radius=std::sqrt(match.distance2)+span.radius;
        if(EarthGeo::Dot(delta,delta)>radius*radius)continue;
        for(size_t j=span.first;j<span.last;++j){
            const auto& a=path[j];const auto& b=path[j+1];
            const auto d=b.p-a.p,r=pos-a.p;
            const double dd=EarthGeo::Dot(d,d);
            if(dd<1.e-8)continue;
            const double u=EarthGeo::Dot(d,r)/dd;
            const double t=std::clamp(u,0.,1.);
            const auto offset=r-d*t;
            const double dist=EarthGeo::Dot(offset,offset);
            if(dist>=match.distance2)continue;
            match={dist,u,j};
        }
    }
    const auto profile=[&](Site& hit,bool ramp){
        const auto& match=best[ramp];
        if(match.edge==SIZE_MAX)return;
        const auto& path=ramp?network.branches:network.main;
        const auto j=match.edge;
        const auto& a=path[j];const auto& b=path[j+1];
        const auto d=b.p-a.p,r=pos-a.p;
        const double u=match.u,t=std::clamp(u,0.,1.);
        const WorldPoint side{d.y*a.p.z-d.z*a.p.y,d.z*a.p.x-d.x*a.p.z,d.x*a.p.y-d.y*a.p.x};
        hit.lateral=std::copysign(std::sqrt(match.distance2),EarthGeo::Dot(side,r));
        hit.station=ramp?network.branchStations[j]:std::lerp(a.station,b.station,t);
        const double along=std::lerp(a.station,b.station,u);
        hit.end=ramp?-1.e6:std::max(-along,along-path.back().station);
        hit.height=std::lerp(a.height,b.height,t);
        hit.edge=j;
        hit.raw=std::lerp(a.raw,b.raw,t);
        hit.left=std::lerp(a.left,b.left,t);hit.right=std::lerp(a.right,b.right,t);
        if(a.survey.width>0.f&&b.survey.width>0.f){
            hit.survey={float(std::lerp(a.survey.positive,b.survey.positive,t)),
                        float(std::lerp(a.survey.negative,b.survey.negative,t)),
                        float(std::lerp(a.survey.width,b.survey.width,t))};
            if(a.spanWidth>0.){
                const auto& beds=network.beds;
                const auto it=std::lower_bound(beds.begin(),beds.end(),hit.station,
                    [](const Network::Bed& row,double s){return row.station<s;});
                const auto* l=it!=beds.begin()&&it[-1].station>a.station?&it[-1]:nullptr;
                const auto* r=it!=beds.end()&&it->station<b.station?&*it:nullptr;
                const double start=l?l->station:a.station,end=r?r->station:b.station;
                const double u=(hit.station-start)/(end-start);
                hit.raw=std::lerp(l?l->raw:a.raw,r?r->raw:b.raw,u);
                hit.survey.positive=float(std::lerp(l?l->positive:a.survey.positive,r?r->positive:b.survey.positive,u));
                hit.survey.negative=float(std::lerp(l?l->negative:a.survey.negative,r?r->negative:b.survey.negative,u));
            }
        }
        hit.start=a.start;hit.finish=a.finish;
        hit.flags=a.flags;
        hit.width=ramp?2.8:(a.flags&Motorway)?std::clamp(1.8*a.lanes+1.,5.5,9.):halfWidth;
        if(a.spanWidth>0.)hit.width=a.spanWidth;
        hit.bridge=(a.flags&Bridge)!=0;
        hit.dock=!ramp&&hit.end> -12.&&j+2==path.size();
    };
    profile(s,false);profile(branch,true);
    // At a bend several points can project onto the same endpoint. Resolve
    // the level with the actual abutment plane used to cut the native mesh.
    if(touring&&s.Distance()<25.&&!network.ends.empty()){
        const auto& path=Spine();
        for(const auto i:{s.edge,s.edge+1}){
            if(!i||i+1>=path.size())continue;
            if(path[i-1].finish!=path[i].station&&path[i].start!=path[i].station)continue;
            const double along=EarthGeo::Dot(pos-path[i].p,NormalAt(i));
            if((s.edge<i)==(along<0.))continue;
            const auto& level=path[along<0.?i-1:i];
            s.start=level.start;s.finish=level.finish;s.flags=level.flags;
            s.bridge=(level.flags&Bridge)!=0;
            s.width=level.spanWidth>0.?level.spanWidth:(level.flags&Motorway)?
                std::clamp(1.8*level.lanes+1.,halfWidth,9.):halfWidth;
        }
    }
    if(!s.ChristmasLot()&&branch.Distance()<s.Distance()&&s.Distance()>s.width&&(!s.Structure()||s.Distance()>s.width+15.)){
        const double blend=std::clamp((s.Distance()-55.)/140.,0.,1.);
        const auto h=std::lerp(s.height,branch.height,blend);
        s.lateral=branch.lateral;s.width=branch.width;s.height=h;
        if(s.station==0.)s.station=branch.station;
        s.survey={};s.end=branch.end;s.flags=Ramp;s.bridge=s.dock=false;s.start=s.finish=0.;
        return s;
    }
    if(touring&&s.station<230.&&s.end<15.&&s.Distance()<50.){
        s.inTown=true;
        s.parking=network.village.Lot(pos);
    }
    if(s.Distance()<200.&&!(s.flags&(Ferry|Tunnel))){
        const auto& stopsHere=Laybys();
        const auto it=std::lower_bound(stopsHere.begin(),stopsHere.end(),s.station-180.,
            [](const Layby& l,double t){return l.station<t;});
        if(it!=stopsHere.end()&&std::abs(it->station-s.station)<=180.){
            s.layby=&*it;
            const auto r=pos-it->p;
            s.bay=it->Cover(EarthGeo::Dot(r,it->along),EarthGeo::Dot(r,it->side));
        }
    }
    return s;
}
// The same section drives terrain vertices, the soil column recipe,
// wheel contact and the second road layer. Elevations are absolute metres.
struct Section {
    double surface{},gravel{};
    bool rock{};
};
inline double Smooth(double t){
    t=std::clamp(t,0.,1.);return t*t*(3.-2.*t);
}
inline bool Formed(const Site& s){
    return touring&&s.Distance()<48.&&s.end<=0.&&!(s.flags&Ferry);
}
inline double Survey(const Site& s){
    const double farHeight=s.lateral>=0.?s.left:s.right;
    const double edge=s.survey.width,d=s.Distance();
    if(edge>0.){
        const double shoulder=s.lateral>=0.?s.survey.positive:s.survey.negative;
        return d<edge?std::lerp(s.raw,shoulder,d/edge):
            std::lerp(shoulder,farHeight,std::min(1.,(d-edge)/(32.-edge)));
    }
    return std::lerp(s.raw,farHeight,std::min(1.,d/32.));
}
inline constexpr double Shoulder=1.6,FillSlope=.56;
inline Section Formation(const Site& s){
    const double d=s.Distance(),out=std::max(0.,d-s.width);
    const double h=s.height;
    if(s.inTown||s.layby||(s.flags&Ramp))return {h};
    const double raw=Survey(s);
    // Leave the surveyed profile wherever it clears the shoulder.
    // Cut the uphill face at 3.85:1 and let loose aggregate run out
    // to its toe on the downhill side (same batters as the workshop).
    const double bank=std::max(0.,out-Shoulder);
    const double top=std::clamp(raw,h-FillSlope*bank,h+3.85*bank);
    const double fade=1.-Smooth((d-32.)/16.);
    const double level=std::lerp(raw,top,fade);
    const double fill=std::max(0.,top-raw)*fade;
    if(s.lateral<0.&&std::abs(s.station-network.arrival)<40.){
        const auto weight=1.-Smooth(std::max((std::abs(s.station-network.arrival)-28.)/12.,(d-32.)/16.));
        if(weight>0.)return {std::lerp(level,h,weight),std::max(0.,std::lerp(level,h,weight)-raw),false};
    }
    return {level,fill,bank>0.&&raw-top>.025&&fade>.01};
}
inline Section Terrain(const Site& s){
    // Surveyed crossings already clear the physical bed or natural roof.
    // Keep the second soil layer at its own elevation under/over the road.
    if(s.survey.width>0.f&&s.Structure())return {Survey(s)};
    auto f=Formation(s);
    if(!s.Structure())return f;
    const double out=std::max(0.,s.Distance()-s.width);
    // Continuous transverse access below the deck and over the bore.
    // Where DEM resolution misses a crossing reserve the trial clearance.
    const double fade=1.-Smooth((out-1.)/13.);
    const double span=s.bridge?std::min(s.height-5.,Survey(s)):
        s.height+8.6+std::max(0.,Survey(s)-s.height-8.6)*Smooth(s.EndDistance()/16.);
    if(fade>0.)return {std::lerp(f.surface,span,fade),0.,false};
    return f;
}
inline bool OnRoadLevel(const Site& s,double altitude){
    return s.Layered()&&(s.bridge?altitude>=s.height-1.45:altitude<Terrain(s).surface-1.6);
}
// A rigid chassis straddles both sides of a portal. Start its road
// chart on the level approach, before the front axle reaches the lip.
inline bool Approach(const Site& s){
    if(!touring||!s.Paved()||s.Structure()||(s.flags&Ramp))return false;
    const auto& ends=network.ends;
    const auto it=std::lower_bound(ends.begin(),ends.end(),s.station-2.5,
        [](size_t i,double station){return Spine()[i].station<station;});
    return it!=ends.end()&&Spine()[*it].station<s.station+2.5;
}
inline WorldPoint Dock(){return Spine().back().p;}
// The raster has a 13 m vertical discontinuity at the landing. Give this
// beach a continuous grade and the intake a progressively shallower bottom.
inline double Landing(WorldPoint p,double fallback,bool bed=false){
    const auto c=EarthGeo::Geographic(p);
    const double x=(-c.lon-123.95)*degree*.653;
    const double z=std::abs(c.lat-49.2176)*degree;
    const double u=std::clamp(std::max((std::abs(x)-160.)/300.,(z-550.)/350.),0.,1.);
    const double h=x>0.?x*.045:bed?std::max(-12.,x*.085):0.;
    return std::lerp(h,fallback,u*u*(3.-2.*u));
}
inline double Grade(WorldPoint p,double h,bool seabed=false){
    auto s=At(p);
    if(s.island&&std::abs(s.west-123.95)<.007)return Landing(p,h,seabed);
    if(s.Distance()>=185.)return h;
    if(s.flags&Ferry){
        // A native 50 m triangle can straddle the slipway. Carry the
        // approach through that triangle and taper under water, no paint.
        for(const auto& [start,end]:network.crossings)if(s.station>=start&&s.station<=end){
            const double t=std::clamp((std::min(s.station-start,end-s.station)-80.)/80.,0.,1.);
            return std::lerp(s.height,h,t*t*(3.-2.*t));
        }
        return h;
    }
    if(touring&&!s.layby&&!s.inTown&&!(s.flags&Ramp)){
        const double blend=s.survey.width>0.f?16.:90.;
        const double t=Smooth(std::max((s.Distance()-32.)/blend,(s.end-16.)/blend));
        return std::lerp(Survey(s),h,t);
    }
    const double t=std::clamp(std::max((s.Distance()-76.)/109.,(s.end-76.)/109.),0.,1.);
    return std::lerp(s.height,h,t*t*(3.-2.*t));
}
}
