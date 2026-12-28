#pragma once
#include "Terrains.h"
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
constexpr int side=11, inside=81;
using Grid=std::array<float,side*side>;
inline Grid measured(int p){
    Grid a{};
    for(size_t i=0;i<a.size();++i)a[i]=patches[p].mm[i]*.001f;
    return a;
}
inline float sample(const Grid& g,float x,float y){
    x=std::clamp(x,0.f,10.f);y=std::clamp(y,0.f,10.f);
    int l=std::min(int(x),9),t=std::min(int(y),9),i=t*11+l;
    float a=x-l,b=y-t;
    return a+b<=1 ? g[i]+a*(g[i+1]-g[i])+b*(g[i+11]-g[i]):
        g[i+12]+(1-a)*(g[i+11]-g[i+12])+(1-b)*(g[i+1]-g[i+12]);
}
enum Kind {Dictionary,Edges,Same};
enum Reply {Pending,No,Unsure,Yes};
constexpr const char* labels[]={"en attente","non","hésitation","oui"};
constexpr const char* kinds[]={"motif partagé","bords seuls","identique"};
constexpr const char* coverNames[]={"sol nu","herbes","sous-bois"};
constexpr const char* modes[]={"alternance","côte à côte"};
// One fresh measured plot for each of the 24 requested questions.
constexpr int questions=24, covers=3, tracks=2*covers, rounds=questions/tracks;
static_assert(std::size(patches)==questions);
constexpr float distances[]={12,30}, angles[]={16,42};
struct Trial {
    int track{},patch{},view{},preserve{};
    Kind kind=Dictionary;
    bool reverse{},probe{};
    int cover()const{return track%covers;}
    bool side()const{return track>=covers;}
    float distance()const{return distances[side()?1:view%2];}
    float angle()const{return angles[view/2];}
    bool shared()const{return kind!=Same&&!preserve;}
};
struct Pair {
    Grid ref{},alt{};
    int code=-1,gainMm=0;
    double rms{},peak{},normalMax{},normalRms{};
    explicit Pair(const Trial& t):ref(measured(t.patch)),alt(ref){
        if(t.kind==Same)return;
        fit(t.preserve,t.kind==Edges);
        for(int i=0;i<121;++i){
            double e=alt[i]-ref[i];rms+=e*e;peak=std::max(peak,std::abs(e));
        }
        rms=sqrt(rms/121);
        for(int j=0;j<10;++j)for(int i=0;i<10;++i)for(int s:{1,-1}){
            int p=j*11+i+(s<0?12:0);
            double x=ref[p+s]-ref[p],y=ref[p+11*s]-ref[p];
            double u=alt[p+s]-alt[p],v=alt[p+11*s]-alt[p];
            double cosine=(1+x*u+y*v)/sqrt((1+x*x+y*y)*(1+u*u+v*v));
            double a=180/pi*acos(std::clamp(cosine,-1.,1.));
            normalMax=std::max(normalMax,a);normalRms+=a*a;
        }
        normalRms=sqrt(normalRms/200);
    }
    float base()const{
        return std::min(*std::min_element(ref.begin(),ref.end()),*std::min_element(alt.begin(),alt.end()))-.22f;
    }
    static int basis(int c,int i){
        int x=i%9,y=i/9;
        if(c&1)std::swap(x,y);
        if(c&2)x=8-x;
        if(c&4)y=8-y;
        return book[c/8][9*y+x];
    }
    void fit(int preserve,bool edgesOnly){
        // Reconstruct from the four measured edge profiles, subtract the
        // corner bilinear twice-count and fit one rotated learned residual.
        std::array<int,inside> ix{};
        for(int i=0;i<inside;++i){
            int x=i%9+1,y=i/9+1,p=y*11+x;ix[i]=p;
            float a=x/10.f,b=y/10.f;
            alt[p]=ref[x]*(1-b)+ref[110+x]*b+ref[y*11]*(1-a)+ref[y*11+10]*a
                -((1-b)*(ref[0]*(1-a)+ref[10]*a)+b*(ref[110]*(1-a)+ref[120]*a));
        }
        if(edgesOnly)return;
        double best=-1;
        for(int c=0;c<int(std::size(book))*8;++c){
            double dot=0,norm=0;
            for(int i=0;i<inside;++i){
                double v=basis(c,i);dot+=v*(ref[ix[i]]-alt[ix[i]]);norm+=v*v;
            }
            double score=dot*dot/norm;
            if(score>best){best=score;code=c;gainMm=int(std::lround(127000*dot/norm));}
        }
        for(int i=0;i<inside;++i)alt[ix[i]]+=basis(code,i)*gainMm/127000.f;
        std::stable_sort(ix.begin(),ix.end(),[&](int a,int b){
            return std::abs(alt[a]-ref[a])>std::abs(alt[b]-ref[b]);
        });
        for(int i=0;i<preserve;++i)alt[ix[i]]=ref[ix[i]];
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
// A visual cue from local slopes and one from projected vertical displacement.
// Neither determines physical correctness. Both are recorded independently.
struct Cues {
    double tilt{},arcmin{};
    static Cues of(const Trial& t,const Pair& p){
        double a=t.angle()*pi/180;
        return {p.normalRms,atan2(p.rms*cos(a),t.distance())*10800/pi};
    }
    Cues scale(double k)const{return {tilt*k,arcmin*k};}
    double distance(Cues other)const{
        return std::max(std::abs(log(tilt/other.tilt)),std::abs(log(arcmin/other.arcmin)));
    }
};
struct Study {
    unsigned seed;
    std::array<Trial,questions> plan{};
    std::vector<Answer> log;
    explicit Study(unsigned s):seed(s){
        std::mt19937 rng(s);
        // Two presentation methods x three covers in each block. Each
        // angle has a common 30 m view. At 12 m only alternate. Match
        // roughness bands across covers and rotate the three source areas.
        std::array<int,8> bands{0,1,2,3,4,5,6,7};
        std::array<int,4> views{0,1,2,3};
        std::array<int,covers> sites{0,1,2};
        std::shuffle(bands.begin(),bands.end(),rng);
        std::shuffle(views.begin(),views.end(),rng);
        std::shuffle(sites.begin(),sites.end(),rng);
        int firstSide=rng()%2;
        int catchMode=rng()%2;
        std::array<int,covers> catchRound{1,2,3};
        std::shuffle(catchRound.begin(),catchRound.end(),rng);
        for(int r=0;r<rounds;++r){
            int start=r*tracks;
            for(int tr=0;tr<tracks;++tr){
                auto& t=plan[start+tr];t.track=tr;
                int c=t.cover(),m=int(t.side());
                t.patch=8*sites[(c+2*r+m)%covers]+bands[2*r+m];
                t.view=views[(r+m)%rounds];
                t.kind=(m==(c+catchMode)%2&&r==catchRound[c])?Same:Dictionary;
            }
            do{
                std::shuffle(plan.begin()+start,plan.begin()+start+tracks,rng);
            }while(plan[start].side()!=bool(firstSide)||
                (start&&plan[start-1].cover()==plan[start].cover())||
                std::adjacent_find(plan.begin()+start,plan.begin()+start+tracks,
                    [](auto& x,auto& y){return x.cover()==y.cover();})!=plan.begin()+start+tracks);
            firstSide=1-firstSide;
        }
        for(int tr=0;tr<tracks;++tr){
            std::vector<int> live;
            for(int i=0;i<questions;++i)if(plan[i].track==tr&&plan[i].kind!=Same)live.push_back(i);
            // Probe a wholly shared interior even when a previous simplification was visible.
            plan[live[1+rng()%(live.size()-1)]].probe=true;
        }
        // Independently counterbalance the original side/order in each presentation.
        for(bool side:{false,true}){
            std::array<bool,questions/2> reverse{};
            std::fill_n(reverse.begin(),questions/4,true);
            std::shuffle(reverse.begin(),reverse.end(),rng);
            int i=0;
            for(auto& t:plan)if(t.side()==side)t.reverse=reverse[i++];
        }
    }
    Cues target(const Trial& t)const{
        // V1's ambiguous bare reference and the stronger missed grassy case
        // are starting points only. Actual observations take over per track.
        Cues aim=t.cover()?Cues{3.358,atan2(.04034,distances[0])*10800/pi}:
                           Cues{2.530,atan2(.02648,distances[0])*10800/pi};
        if(t.cover())aim=aim.scale(2);
        std::optional<Cues> low,high;
        for(auto& a:log){
            auto& q=a.trial;
            if(q.track!=t.track||q.kind==Same)continue;
            auto v=Cues::of(q,Pair(q));
            if(a.reply==No)low=v;
            if(a.reply==Yes)high=v;
            if(a.reply==Unsure){aim=v;continue;}
            if(low&&high)aim={sqrt(low->tilt*high->tilt),sqrt(low->arcmin*high->arcmin)};
            else aim=v.scale(a.reply==No?2.:.5);
        }
        return aim;
    }
    std::optional<Trial> next()const{
        if(log.size()>=questions)return {};
        auto t=plan[log.size()];
        if(t.kind==Same)return t;
        auto aim=target(t);
        Trial best=t;
        double score=INFINITY;
        // Compare actual reconstructions. Fewer corrections need not cause
        // larger normal errors. Avoid ordering trials by a raw vertical cutoff.
        auto consider=[&](const Trial& option){
            auto cues=Cues::of(option,Pair(option));
            double d=cues.distance(aim);
            if(d<score){score=d;best=option;}
        };
        t.kind=Edges;consider(t);
        t.kind=Dictionary;
        for(int n:{0,2,6,12,24,40,64}){
            if(n&&t.probe)break;
            t.preserve=n;consider(t);
        }
        return best;
    }
    std::string report(bool complete)const;
};
}
