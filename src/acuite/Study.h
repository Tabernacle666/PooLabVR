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
enum Kind {Dictionary,Displace,Same,Positive};
enum Reply {Pending,No,Unsure,Yes};
constexpr const char* labels[]={"en attente","non","hésitation","oui"};
constexpr const char* kinds[]={"dictionnaire","déplacement","identique","témoin saillant"};
constexpr const char* coverNames[]={"sol nu","herbes","sous-bois"};
// Experimental stimuli, never thresholds for OASIS terrain.
constexpr int keep[]={64,40,24,12,6,2,0};
constexpr float moves[]={.025f,.05f,.10f,.20f,.40f,.80f,1.60f};
constexpr int grades=std::size(keep);
static_assert(std::size(moves)==grades);
constexpr float distances[]={12,30}, angles[]={16,42};
constexpr int cells=3*std::size(distances)*std::size(angles);
struct Trial {
    int cell{},patch{},level{};
    Kind kind{};
    bool reverse{},motion{};
    int repeatOf=-1;
    int cover()const{return cell%3;}
    float distance()const{return distances[cell/3%2];}
    float angle()const{return angles[cell/6];}
};
struct Pair {
    Grid ref{},alt{};
    int code=-1,gainMm=0;
    double rms{},peak{},normalMax{},normalRms{},displacement{};
    explicit Pair(const Trial& t):ref(measured(t.patch)),alt(ref){
        if(t.kind==Same)return;
        if(t.kind==Dictionary)fit(keep[t.level]);
        else for(int j=1;j<10;++j)for(int i=1;i<10;++i){
            float window=float(sin(pi*i/10)*sin(pi*j/10));
            float d=moves[t.level]*window;
            if(t.kind==Displace){
                alt[11*j+i]=sample(ref,i-.8f*d,j-.6f*d);
                displacement=std::max(displacement,double(d));
            }else alt[11*j+i]+=window*window*1.6f;
        }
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
    void fit(int preserve){
        // Reconstruct from the four measured edge profiles, subtract the
        // corner bilinear twice-count and fit one rotated learned residual.
        std::array<int,inside> ix{};
        for(int i=0;i<inside;++i){
            int x=i%9+1,y=i/9+1,p=y*11+x;ix[i]=p;
            float a=x/10.f,b=y/10.f;
            alt[p]=ref[x]*(1-b)+ref[110+x]*b+ref[y*11]*(1-a)+ref[y*11+10]*a
                -((1-b)*(ref[0]*(1-a)+ref[10]*a)+b*(ref[110]*(1-a)+ref[120]*a));
        }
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
    unsigned frames{},gaps{};
};
// Find two ordered boundaries over the tested set: first doubt or detection,
// then first clear detection. Sentinels at either end mean out of range.
struct Bounds {
    int lo=-1,hi=grades,maybe=-1,clear=grades;
    void add(int i,Reply r){
        if(r==No)lo=std::max(lo,i);else hi=std::min(hi,i);
        if(r==Yes)clear=std::min(clear,i);else maybe=std::max(maybe,i);
    }
    int next()const{
        if(hi>lo+1)return (lo+hi)/2;
        if(clear>maybe+1)return (clear+maybe)/2;
        return -1;
    }
};
struct Study {
    unsigned seed;
    std::vector<Answer> log;
    std::array<int,cells> order{};
    explicit Study(unsigned s):seed(s){
        std::iota(order.begin(),order.end(),0);
        std::shuffle(order.begin(),order.end(),std::mt19937(seed));
    }
    std::optional<Trial> next()const{
        // Replay the short history so that Back really undoes an adaptive step.
        std::array<std::array<Bounds,2>,cells> b{};
        int visits[cells]{},duplicates[cells]{},first[cells]{},seen[cells][4]{};
        int moving[cells]{},transfer[cells]{},strongestNo[cells]{},smallest[cells]{};
        std::fill_n(strongestNo,cells,-1);
        std::fill_n(smallest,cells,-1);
        std::fill_n(first,cells,-1);
        for(size_t i=0;i<log.size();++i){
            const auto& a=log[i];auto t=a.trial;int c=t.cell;
            ++visits[c];
            if(t.repeatOf>=0){
                if(t.motion!=log[t.repeatOf].trial.motion)++moving[c];
                else if(t.patch==log[t.repeatOf].trial.patch)++duplicates[c];
                else ++transfer[c];
                continue;
            }
            if(t.kind==Dictionary){
                int& l=smallest[c];int& h=strongestNo[c];
                if(l<0||t.level<log[l].trial.level)l=int(i);
                if(a.reply==No&&(h<0||t.level>log[h].trial.level))h=int(i);
            }
            ++seen[c][t.kind];
            if(t.kind<Same){
                b[c][t.kind].add(t.level,a.reply);
                if(first[c]<0)first[c]=int(i);
            }
        }
        std::optional<Trial> best;int fewest=int(log.size())+1;
        for(int slot=0;slot<cells;++slot){
            int c=order[slot],v=visits[c];
            if(v>=fewest)continue;
            std::mt19937 rng(seed+unsigned(c)*cells+unsigned(v)*cells*cells);
            Trial t{};
            t.cell=c;t.reverse=((slot+v)%2)!=0;
            const int a=b[c][0].next(),d=b[c][1].next();
            // Interleave controls, distribute the same terrain across the
            // distance x angle x cover grid and counterbalance presentation order.
            bool exhausted=a<0&&d<0;
            if(!seen[c][Same]&&(v==1+slot%4||exhausted))t.kind=Same;
            else if(!seen[c][Positive]&&(v==2+(slot+1)%4||exhausted))t.kind=Positive;
            else if(!duplicates[c]&&first[c]>=0&&(v>=5||exhausted)){
                t=log[first[c]].trial;t.reverse=!t.reverse;t.repeatOf=first[c];
                best=t;fewest=v;continue;
            }else if(!moving[c]&&first[c]>=0&&(v>=7||exhausted)){
                t=log[first[c]].trial;t.motion=!t.motion;t.repeatOf=first[c];
                best=t;fewest=v;continue;
            }else if(!transfer[c]&&a<0&&smallest[c]>=0){
                // Test the most simplified accepted representation (or the
                // mildest tested if all were visible) on another landscape.
                int j=strongestNo[c]>=0?strongestNo[c]:smallest[c];
                t=log[j].trial;t.repeatOf=j;
                t.patch=(t.patch+4+int((seed/12)%4))%int(std::size(patches));
                best=t;fewest=v;continue;
            }else if(exhausted)continue;
            else if(a>=0&&(d<0||seen[c][0]<seen[c][1]||
                    (seen[c][0]==seen[c][1]&&slot%2))){t.kind=Dictionary;t.level=a;}
            else{t.kind=Displace;t.level=d;}
            // Each family has its own held-out landscape. The same animation
            // and plants are used for both intervals and their blind replay.
            t.patch=int((seed%std::size(patches)+unsigned(t.kind==Displace?8:0))%std::size(patches));
            if(t.kind>=Same)t.patch=int(rng()%std::size(patches));
            // Keep the viewpoint path fixed along each staircase. Only the
            // diagnostic controls and one independent paired probe vary it.
            t.motion=t.kind>=Same?bool(rng()%2):bool((seed/48)%2);
            best=t;fewest=v;
        }
        return best;
    }
    std::string report(bool complete)const;
};
}
