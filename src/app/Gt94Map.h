#pragma once
#include "../core/CanadaRoute.h"
#include "../../tools/gt94/Trip.h"
#include <cstdio>

namespace OASIS::GT94 {
// The cluster and the console sample the same lane, position and effective speed.
struct RoadView {
    WorldPoint car,forward,right;
    double station,speed;
    bool onRoute;
    WorldPoint Lane(double s)const{return RightLane(Canada::Spine(),s).position;}
    double ClusterRange()const{return std::max(150.,speed*12.);}
};
struct Landmark {
    const char* name{};
    WorldPoint p{};
    double station{};
};
struct Navigator {
    enum Group { Follow, Cities, Vehicles, Depots, Snow, Groups };
    struct Catalog {
        std::array<std::vector<Landmark>,Groups> list;
        Catalog(){
            const auto& road=Canada::Spine();
            for(const auto& city:Canada::network.destinations)
                list[Cities].push_back({city.place->name,RightLane(road,city.station,0.).position,city.station});
            for(const auto& l:Canada::Laybys())
                list[l.winter?Snow:Depots].push_back({l.winter?"HALTE BERCOMAC":"DEPOT GRANULATS",l.Stand(),l.station});
            list[Cities].push_back({"QUAI PACIFIQUE",Canada::Dock(),road.back().station});
        }
    };
    static const Catalog& Places(){static const Catalog c;return c;}
    // Stable slots keep the focus on the same vehicle when a service leaves.
    std::array<Landmark,8> live{};
    Group group=Follow;
    int index{};
    double width{};
    std::array<uint32_t,64> screen{};
    static double Distance(WorldPoint a,WorldPoint b){
        const auto chord=(Canada::UnitVector(a)-Canada::UnitVector(b)).Length();
        return 2.*Planet::Radius*std::asin(std::min(1.,chord*.5));
    }
    void Select(int dx,int dy,const RoadView& v){
        const auto& lists=Places().list;
        const auto stepVehicle=[&](int dir){
            const int n=int(live.size());
            for(int i=0;i<n;++i){
                index=(index+n+dir)%n;
                if(live[index].name)return true;
            }
            return false;
        };
        if(group==Vehicles&&!live[index].name&&!stepVehicle(1))group=Follow;
        if(!dx&&!dy)return;
        if(!dy&&group==Vehicles){stepVehicle(dx);return;}
        if(!dy&&group!=Follow){
            const int n=int(lists[group].size());
            index=(index+n+dx)%n;return;
        }
        if(dy){
            do{
                group=Group((int(group)+Groups-dy)%Groups);
                if(group==Follow){index=0;return;}
                if(group==Vehicles){
                    index=0;double best=1.e100;
                    for(int i=0;i<int(live.size());++i)if(live[i].name){
                        const auto d=(live[i].p-v.car).Length();
                        if(d<best){index=i;best=d;}
                    }
                    if(live[index].name)return;
                }
            }while(lists[group].empty());
        }else group=Cities;
        const auto& list=lists[group];
        const auto it=std::lower_bound(list.begin(),list.end(),v.station,
            [](const Landmark& l,double s){return l.station<s;});
        index=int(it-list.begin());
        if(dx>0&&it!=list.end()&&it->station==v.station)++index;
        if(dx<0||(!dx&&index>0&&(it==list.end()||v.station-it[-1].station<it->station-v.station)))--index;
        index=std::clamp(index,0,int(list.size())-1);
    }
    void Text(unsigned row,const char* text){
        for(unsigned i=0;i<16&&text[i];++i)screen[44+row*4+i/4]|=uint32_t(text[i])<<(8*(i%4));
    }
    void DrawOptions(const Console& c){
        screen={};
        if(c.option==Console::Structures){
            screen[42]=512u;
            const auto& network=Canada::network;
            if(c.structure<0||size_t(c.structure)>=network.checks.size()){Text(0,"AUCUN POINT");return;}
            const auto& point=network.checks[size_t(c.structure)];
            const auto& k=network.main[point.index];
            const auto pos=EarthGeo::Geographic(k.p);
            char buf[48]{};
            std::snprintf(buf,sizeof(buf),"%s %d/%d",point.label,c.structure+1,int(network.checks.size()));
            Text(0,buf);
            const auto& towns=network.destinations;
            auto it=std::lower_bound(towns.begin(),towns.end(),k.station,[](const auto& t,double s){return t.station<s;});
            if(it!=towns.begin()&&(it==towns.end()||k.station-it[-1].station<it->station-k.station))--it;
            if(it!=towns.end())Text(1,it->place->name);
            std::snprintf(buf,sizeof(buf),"N %.5f",pos.lat);Text(2,buf);
            std::snprintf(buf,sizeof(buf),"O %.5f",-pos.lon);Text(3,buf);
            Text(4,c.stopped?"G D    A ALLER":"G D    ARRETER");
            return;
        }
        const int first=std::clamp(c.option-2,0,int(Console::OptionCount)-4);
        screen[42]=512u|unsigned(c.option-first);
        for(int row=0;row<4;++row){
            char line[24]{};
            switch(first+row){
            case Console::SeatDepth:std::snprintf(line,sizeof(line),"SIEGE   %3d CM",c.forwardCm);break;
            case Console::EyeHeight:std::snprintf(line,sizeof(line),"HAUTEUR %3d CM",c.heightCm);break;
            case Console::EyeSide:std::snprintf(line,sizeof(line),"TETE GD %3d CM",c.lateralCm);break;
            case Console::ColumnTilt:std::snprintf(line,sizeof(line),"VOLANT  %3d DEG",c.tiltDeg);break;
            case Console::RoadSurface:{
                const auto f=Canada::finish.load();
                Text(row,f==Canada::Finish::Asphalt?"SOL ASPHALTE":f==Canada::Finish::Gravel?"SOL GRAVELLE":
                         f==Canada::Finish::Snow?"SOL NEIGE":"SOL SABLE");
                continue;
            }
            case Console::Navigation:Text(row,"CARTE");continue;
            case Console::Structures:Text(row,"ROADTRIP 1/7");continue;
            case Console::Fog:Text(row,c.fog?"FOG  ON":"FOG  OFF");continue;
            case Console::Transmission:Text(row,!c.wheelPresent?"G27 ABSENT":c.manual?"G27 MANUEL":"G27 AUTO");continue;
            default:Text(row,"RETOUR");continue;
            }
            Text(row,line);
        }
        Text(4,c.option==Console::SeatDepth?"RECUL    AVANCE":
               c.option==Console::EyeSide?"GAUCHE   DROITE":
               c.option==Console::RoadSurface?"G D  A CHANGER":
               c.option==Console::Navigation?"A  OUVRIR":
               c.option==Console::Fog||c.option==Console::Transmission?"A  CHANGER":
               c.option==Console::Return?"A  FERMER":"BAS        HAUT");
    }
    void Draw(const RoadView& v,Console& console,double dt){
        Select(console.mapX,console.mapY,v);
        console.mapX=console.mapY=0;
        const auto& lists=Places().list;
        const Landmark focus=group==Follow?Landmark{"GT94",v.car,v.station}:
            group==Vehicles?live[index]:lists[group][index];
        const auto centre=focus.p;
        const auto coord=EarthGeo::Geographic(centre);
        const auto east=EarthGeo::LongitudeEast(coord.lon);
        const auto north=Canada::Across(east,centre);
        // Smooth zoom in metres across the glass, including accelerated travel.
        const double target=42.+30.*v.speed;
        width=width>0.?std::lerp(width,target,1.-std::exp(-dt*4.)):target;
        const auto xy=[&](WorldPoint p){
            const auto delta=p-centre;
            return std::array<double,2>{96.+192.*EarthGeo::Dot(delta,east)/width,
                                         (console.details?42.:64.)-192.*EarthGeo::Dot(delta,north)/width};
        };
        screen={};
        // 28 signed pixel pairs (quarter-pixel precision), 12 markers,
        // four controls and five 16-character rows. One snapshot for both eyes.
        const auto site=Canada::At(centre);
        if(site.Distance()<width&&site.end<width){
            const auto pack=[](double x){return uint32_t(std::lround(std::clamp(x*4.,-32767.,32767.))+32768);};
            for(int j=0;j<28;++j){
                const double s=std::clamp(site.station+width*(j-13.5)/20.,0.,Canada::Spine().back().station);
                const auto q=xy(v.Lane(s));
                screen[j]=pack(q[0])|(pack(q[1])<<16);
            }
            screen[40]=28;
        }
        const auto mark=[&](WorldPoint p,unsigned kind){
            auto q=xy(p);
            if(screen[41]>=12||q[0]<5||q[0]>187||q[1]<22||q[1]>(console.details?58:106))return;
            screen[28+screen[41]++]=uint32_t(std::lround(q[0]))|(uint32_t(std::lround(q[1]))<<8)|(kind<<16);
        };
        mark(v.car,1);
        for(const auto& l:live)if(l.name)mark(l.p,2);
        for(auto g:{Cities,Depots,Snow}){
            const auto& list=lists[g];
            auto it=std::lower_bound(list.begin(),list.end(),site.station-width,
                [](const Landmark& l,double s){return l.station<s;});
            for(;it!=list.end()&&it->station<=site.station+width;++it){
                // Keep the driver's arrow readable when crossing a stop.
                if(group==Follow&&Distance(it->p,v.car)<width*.06)continue;
                mark(it->p,g==Cities?3:4);
            }
        }
        screen[42]=unsigned(group)|(console.details?256u:0u);
        screen[43]=uint32_t(std::lround(360.+std::atan2(EarthGeo::Dot(v.forward,east),EarthGeo::Dot(v.forward,north))/EarthGeo::Rad));
        constexpr const char* labels[]={"SUIVI","VILLES","VEHICULES","DEPOTS","NEIGE"};
        char buf[48];
        Text(0,labels[group]);
        Text(1,focus.name);
        if(group==Follow){
            const auto& cities=lists[Cities];
            const auto next=std::upper_bound(cities.begin(),cities.end(),v.station,
                [](double s,const Landmark& l){return s<l.station;});
            if(!console.details&&v.onRoute&&next!=cities.end()){
                Text(2,next->name);
                std::snprintf(buf,sizeof buf,"%.1f KM",(next->station-v.station)*.001);
            }else{
                Text(2,"GT94");
                std::snprintf(buf,sizeof buf,"%.0f KM/H",v.speed*3.6);
            }
        }else{
            // A depot is anchored at the road entrance. For moving vehicles or
            // off-road driving, report surface distance and compass bearing.
            const bool along=v.onRoute&&group!=Vehicles;
            const auto dist=along?std::abs(focus.station-v.station):Distance(v.car,centre);
            if(along)Text(2,focus.station>=v.station?"VERS VANCOUVER":"VERS SEPT-ILES");
            else{
                const auto e=EarthGeo::LongitudeEast(EarthGeo::Geographic(v.car).lon);
                const auto n=Canada::Across(e,v.car);
                const auto delta=centre-v.car;
                const double bearing=std::atan2(EarthGeo::Dot(delta,e),EarthGeo::Dot(delta,n));
                constexpr const char* compass[]={"N","NE","E","SE","S","SO","O","NO"};
                const auto sector=(int(std::lround(bearing*4./std::numbers::pi))+8)%8;
                std::snprintf(buf,sizeof buf,"DIRECT %s",compass[sector]);
                Text(2,buf);
            }
            if(dist<1000.)std::snprintf(buf,sizeof buf,"%.0f M",dist);
            else std::snprintf(buf,sizeof buf,"%.1f KM",dist*.001);
        }
        Text(3,buf);
        if(console.details){
            std::snprintf(buf,sizeof buf,"%.3f%c %.3f%c",std::abs(coord.lat),coord.lat<0?'S':'N',
                          std::abs(coord.lon),coord.lon<0?'O':'E');
        }else std::snprintf(buf,sizeof buf,"%.0f M",width*.25);
        Text(4,buf);
    }
};
}
