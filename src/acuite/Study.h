#pragma once
#include "Pivot.h"
#include <array>
#include <algorithm>
#include <cmath>
#include <vector>
#include <string>
#include <random>
#include <numeric>
#include <optional>
#include <sstream>
#include <iomanip>
#include <cstdint>

namespace Relief {
constexpr double pi=3.141592653589793;
constexpr int questions=24,tracks=6,rounds=questions/tracks;
static_assert(std::size(sites)==questions);
constexpr int first=3,last=7; // common 200 m field centred on the actual error
constexpr float step=50, width=(last-first)*step, half=width/2;
using Grid=std::array<float,121>;
enum Reply {Pending,No,Unsure,Yes};
constexpr const char* labels[]={"en attente","invisible","visible sans importance","marquant"};
constexpr const char* coverNames[]={"sans végétation","feuillus MED et herbe moyenne"};
constexpr const char* materials[]={"neige","boue","terre sèche"};
constexpr const char* modes[]={"alternance","côte à côte"};
constexpr const char* bands[]={"identique","1 m","2 m","3 m","4 m","5 m","orientation","erreur répartie","6 m","7 m"};
struct Trial {
    int patch{};
    bool reverse{};
    float range{};
    int track()const{return patch/rounds;}
    int slot()const{return patch%rounds;}
    int band()const{return sites[patch].band;}
    int material()const{return track()%3;}
    int cover()const{return track()/3;}
    bool side()const{return bool(track()%2)!=(slot()>=2);}
    float angle()const{return ((track()==1||track()==2||track()==3)!=(slot()>=2))?42.f:16.f;}
    float distance()const{return range;}
};
inline float sample(const Grid& g,float x,float y){
    x=std::clamp(x,0.f,10.f);y=std::clamp(y,0.f,10.f);
    int l=std::min(int(x),9),t=std::min(int(y),9),i=t*11+l;
    float a=x-l,b=y-t;
    return a+b<=1 ? g[i]+a*(g[i+1]-g[i])+b*(g[i+11]-g[i]):
        g[i+12]+(1-a)*(g[i+11]-g[i+12])+(1-b)*(g[i+1]-g[i+12]);
}
struct Pair {
    Grid ref{},alt{};
    double rms{},peak{},normalMax{},normalRms{},visibleRms{};
    explicit Pair(const Trial& t){
        const Site& p=sites[t.patch];
        for(int y=0;y<=10;++y)for(int x=0;x<=10;++x){
            int i=y*11+x;
            int e=x&&x<10&&y&&y<10?p.delta[(y-1)*9+x-1]:0;
            ref[i]=float(p.z[i]-p.z[60]);alt[i]=ref[i]+e;
            rms+=e*e;peak=std::max(peak,double(std::abs(e)));
            if(x>=first&&x<=last&&y>=first&&y<=last)visibleRms+=e*e;
        }
        rms=std::sqrt(rms/ref.size());
        visibleRms=std::sqrt(visibleRms)/double(last-first+1);
        for(int j=0;j<10;++j)for(int i=0;i<10;++i)for(int s:{1,-1}){
            int k=j*11+i+(s<0?12:0);
            auto dx=[&](const Grid& g,int d){return (g[k+d*s]-g[k])/double(step);};
            double x=dx(ref,1),y=dx(ref,11),u=dx(alt,1),v=dx(alt,11);
            double cosine=(1+x*u+y*v)/std::sqrt((1+x*x+y*y)*(1+u*u+v*v));
            double a=180/pi*std::acos(std::clamp(cosine,-1.,1.));
            normalMax=std::max(normalMax,a);normalRms+=a*a;
        }
        normalRms=std::sqrt(normalRms/200);
    }
    double arc(const Trial& t)const{
        return std::atan2(visibleRms*std::cos(t.angle()*pi/180),t.distance())*10800/pi;
    }
};
struct Answer {
    Trial trial;
    Reply reply=Pending;
    int replays{},restarts{},edits{};
    double seconds{},nearEye=1e9,farEye{},lowAngle=90,highAngle=-90;
    unsigned frames{},gaps{},switches{};
    double decisionSeconds=-1;
    double exposed=-1,exposedError=-1;
};
struct Study {
    unsigned seed;
    std::array<Trial,questions> plan{};
    std::vector<Answer> log;
    explicit Study(unsigned s):seed(s){
        // Preselected terrain, contexts and 4/5 contrasts. Blind only the order and side.
        std::mt19937 rng(s);
        int n=0;
        for(int round=0;round<rounds;++round){
            std::array<int,tracks> order{0,1,2,3,4,5};
            std::shuffle(order.begin(),order.end(),rng);
            if(n&&order.front()==plan[n-1].track())std::swap(order.front(),order.back());
            for(int track:order){
                // Stagger the three controls across blocks.
                int slot=round;
                if(track==0&&round>0)slot=(round==1?3:round-1);
                if(track==4&&round>=2)slot=5-round;
                plan[n++].patch=track*rounds+slot;
            }
        }
        for(bool side:{false,true}){
            std::vector<bool> flip;
            for(int k=0;k<tracks;++k)flip.push_back(bool(rng()%2));
            for(auto& t:plan)if(t.side()==side)t.reverse=flip[t.track()]!=bool(t.slot()%2);
        }
    }
    float farPlane()const{
        // A button can load the next pair after LocateLate in this very frame.
        // Cover the most distant possible cue before any input is processed.
        double maxRms=0;
        for(const auto& t:plan)maxRms=std::max(maxRms,Pair(t).visibleRms);
        return float(std::max(2.*width,maxRms/std::tan(5.929*pi/10800))+2*width);
    }
    std::optional<Trial> next()const{
        if(log.size()>=questions)return {};
        Trial t=plan[log.size()];
        // Protocol 2: naked 5/20/16, woods 18/3/6. Projection targets in arc minutes,
        // not acceptance criteria. Keep both primary probes at the SAME distance.
        const double nearCue=t.cover()?19.136:10.941;
        const double middle=t.cover()?15.888:7.132;
        const double farCue=t.cover()?8.279:5.929;
        const int start=t.track()*rounds;
        double amplitude=(Pair(Trial{start}).visibleRms+Pair(Trial{start+1}).visibleRms)*.5;
        double aim=middle;
        if(t.slot()>=2&&t.band()){
            amplitude=Pair(t).visibleRms;
            int score=0;
            for(auto& a:log)if(a.trial.track()==t.track()&&a.trial.band())
                score+=(a.reply==No)-(a.reply==Yes);
            aim=score>0?nearCue:score<0?farCue:middle;
        }
        // Frame both meshes even before the XR pose is available. Never move the panel.
        double d=amplitude*std::cos(t.angle()*pi/180)/std::tan(aim*pi/10800);
        t.range=float(std::max(d,t.side()?2.*width:width*12./10.));
        return t;
    }
    std::string report(bool complete)const;
};
}
