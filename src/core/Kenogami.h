#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string_view>
#include <vector>

namespace OASIS {
struct HydroArc {int from,to;double metres;int segments;bool lake,intermittent;};
inline constexpr HydroArc HydroArcs[]={
#include "KenogamiNetwork.inc"
};
// Fixed earth coordinates, independent of the tracking origin and of resident
// soil charts. Bins accelerate queries only. The original vectors cut the bank.
class Kenogami {
    static constexpr int W=1056,H=352,N=W*3+1;
    static constexpr double Step=64.;
    struct Edge { float x,y,u,v,width,kind; };
    static_assert(sizeof(Edge)==24);
    std::vector<int16_t> dem_;
    std::vector<uint8_t> flags_,land_;
    static constexpr int LandW=4440,LandH=1334;
    std::vector<Edge> edges_;
    struct Station {int arc{-1};double start{},step{};};
    std::vector<Station> stations_;
    size_t firstBank_[std::size(HydroArcs)]{};
    void IndexNetwork(){
        stations_.assign(edges_.size(),{});
        size_t cursor=0;
        for(int a=0;a<int(std::size(HydroArcs));++a){
            const auto& arc=HydroArcs[a];
            if(!arc.segments)continue;
            const auto first=cursor;
            firstBank_[a]=first;
            double length=0.;
            for(int n=0;n<arc.segments;++n){
                while(cursor<edges_.size()&&edges_[cursor].kind!=3)++cursor;
                if(cursor==edges_.size())throw std::runtime_error("GRHQ: missing banks");
                const auto& e=edges_[cursor];
                const double step=std::hypot(e.u-e.x,e.v-e.y);
                stations_[cursor++]={a,length,step};
                length+=step;
            }
            if(!(length>0.))throw std::runtime_error("GRHQ: empty reach");
            for(auto i=first;i<cursor;++i){
                stations_[i].start*=arc.metres/length;
                stations_[i].step*=arc.metres/length;
            }
        }
        for(;cursor<edges_.size();++cursor)if(edges_[cursor].kind==3)
            throw std::runtime_error("GRHQ: unindexed banks");
    }
    std::vector<uint32_t> first_,refs_;
    template<class F> void Bins(const Edge& e,F use)const{
        // Extend beyond each bank for soundings and the wet sand strip.
        const auto low=[](float t){return std::max(0,int(std::floor((t-40.)/Step)));};
        const auto high=[](float t){return int(std::floor((t+40.)/Step));};
        for(int y=low(std::min(e.y,e.v));y<=std::min(H-1,high(std::max(e.y,e.v)));++y)
            for(int x=low(std::min(e.x,e.u));x<=std::min(W-1,high(std::max(e.x,e.u)));++x)use(y*W+x);
    }
public:
    static constexpr double West=-72.10,South=48.27,LaunchLat=48.36047,LaunchLon=-71.55620;
    static constexpr double East=West+W*Step/74000.,North=South+H*Step/111200.;
    static bool Inside(double lat,double lon){return lat>South&&lat<North&&lon>West&&lon<East;}
    void Load(const std::filesystem::path& dir,uint64_t& hash){
        std::ifstream f(dir/"kenogami.bin",std::ios::binary);
        char tag[8];uint32_t count{};
        f.read(tag,8);f.read(reinterpret_cast<char*>(&count),4);
        if(!f||std::string_view(tag,8)!="KENO0001"||!count||count>1000000)
            throw std::runtime_error("TERRE: missing/invalid kenogami.bin");
        auto read=[&](auto& v,size_t n){
            v.resize(n);const auto bytes=n*sizeof(v[0]);
            auto p=reinterpret_cast<char*>(v.data());
            if(!f.read(p,std::streamsize(bytes)))throw std::runtime_error("TERRE: truncated Kenogami");
            for(size_t i=0;i<bytes;++i){hash^=uint8_t(p[i]);hash*=1099511628211ull;}
        };
        read(dem_,N*(H*3+1));read(flags_,W*H);read(edges_,count);IndexNetwork();
        f.close();
        f.open(dir/"kenogami-cover.bin",std::ios::binary);
        if(!f.read(tag,8)||std::string_view(tag,8)!="LAND0001")
            throw std::runtime_error("TERRE: missing/invalid kenogami-cover.bin");
        read(land_,LandW*LandH);
        constexpr uint32_t valid=0u
#define COVER(id,name,rgb,bed) | (1u<<id)
#include "EarthCover.inc"
#undef COVER
            ;
        for(auto v:land_)if(!(valid&(1u<<(v&31))))throw std::runtime_error("TERRE: invalid land cover");
        first_.resize(W*H+1);
        for(const auto& e:edges_){
            if(!(std::abs(e.x)<70000&&std::abs(e.u)<70000&&std::abs(e.y)<24000&&std::abs(e.v)<24000&&
                 e.kind>=1&&e.kind<=7&&e.width>=0&&e.width<=64))
                throw std::runtime_error("TERRE: invalid hydrographic edge");
            Bins(e,[&](int i){++first_[i+1];});
        }
        for(size_t i=1;i<first_.size();++i)first_[i]+=first_[i-1];
        refs_.resize(first_.back());auto cursor=first_;
        for(uint32_t j=0;j<count;++j)Bins(edges_[j],[&](int i){refs_[cursor[i]++]=j;});
    }
    // Lower five bits select the cover. Upper three give a lower bound
    // on the distance to a change of class in tens of metres.
    uint8_t Land(double lat,double lon)const{
        const double x=(lon+72.08)*7400.,y=(lat-48.32)*11120.;
        if(x<0.||x>=LandW||y<0.||y>=LandH)return 0;
        return land_[int(y)*LandW+int(x)];
    }
    // The same GRHQ permanent vectors as Query(). Never promote a marsh,
    // a lake polygon or an intermittent ditch to a flowing channel.
    struct Axis {double lat{},lon{},east{},north{},radius{};int arc{-1};double station{};};
    Axis AtStation(int arc,double metres)const{
        if(arc<0||arc>=int(std::size(HydroArcs))||!HydroArcs[arc].segments||metres<0.||metres>HydroArcs[arc].metres)return {};
        for(size_t i=firstBank_[arc];i<stations_.size();++i){
            const auto& s=stations_[i];
            if(s.arc!=arc||!s.step||metres>s.start+s.step+1.e-7)continue;
            const auto& e=edges_[i];
            const double t=std::clamp((metres-s.start)/s.step,0.,1.);
            const double dx=e.u-e.x,dy=e.v-e.y,len=std::hypot(dx,dy);
            return {South+(e.y+t*dy)/111200.,West+(e.x+t*dx)/74000.,dx/len,dy/len,e.width,arc,metres};
        }
        return {};
    }
    Axis Reach(double lat,double lon)const{
        if(!Inside(lat,lon))return {};
        const double x=(lon-West)*74000.,y=(lat-South)*111200.;
        const int bin=int(y/Step)*W+int(x/Step);
        Axis result{};
        double best=7.;
        for(auto k=first_[bin];k<first_[bin+1];++k){
            const auto& e=edges_[refs_[k]];
            if(e.kind!=3)continue;
            const double dx=e.u-e.x,dy=e.v-e.y,len=std::hypot(dx,dy);
            if(len<=0.)continue;
            const double t=std::clamp(((x-e.x)*dx+(y-e.y)*dy)/(len*len),0.,1.);
            const double a=e.x+t*dx,b=e.y+t*dy,d=std::hypot(x-a,y-b);
            if(d>=best)continue;
            const auto& s=stations_[refs_[k]];
            result={South+b/111200.,West+a/74000.,dx/len,dy/len,e.width,s.arc,s.start+t*s.step};
            best=d;
        }
        return result;
    }
    struct Column {
        double elevation,blend,bank,stream,wetland,trail,clearing,launch;
        // Positive into water. The cross section is inferred, not bathymetry.
        double Wet()const{return std::max(bank,stream);}
        double Depth()const{return std::max(std::clamp(.28*bank,0.,11.2),std::clamp(.42*stream,0.,1.5));}
        double Margin()const{return std::min({std::abs(Wet()),std::abs(wetland),std::abs(trail),
            std::abs(clearing),std::abs(bank+4.),std::abs(launch-23.)});}
    };
    Column Query(double lat,double lon)const{
        const double x=(lon-West)*74000.,y=(lat-South)*111200.;
        const int i=std::clamp(int(x/Step),0,W-1),j=std::clamp(int(y/Step),0,H-1),bin=j*W+i;
        const double tx=x*3/Step,ty=y*3/Step;
        const int ix=std::clamp(int(tx),0,N-2),iy=std::clamp(int(ty),0,H*3-1);
        const auto row=[&](int k){return std::lerp(double(dem_[k*N+ix]),double(dem_[k*N+ix+1]),tx-ix);};
        const double elevation=.1*std::lerp(row(iy),row(iy+1),ty-iy);
        const double t=std::clamp(std::min({x,y,W*Step-x,H*Step-y})/900.,0.,1.);
        const double cx=(i+.5)*Step,cy=(j+.5)*Step,rx=x-cx,ry=y-cy;
        int flags=flags_[bin];
        double bank=40.,marsh=40.,river=-40.,ditch=-40.,path=-40.,strip=-40.;
        for(auto k=first_[bin];k<first_[bin+1];++k){
            const auto& e=edges_[refs_[k]];
            const double ax=e.x,ay=e.y,bx=e.u,by=e.v,dx=bx-ax,dy=by-ay;
            const int kind=int(e.kind);
            if(kind<=2){
                // Half-open intersection count along centre -> query point.
                // This also preserves holes and islands inside a single bin.
                const double a=(ay-cy)*rx-(ax-cx)*ry,b=(by-cy)*rx-(bx-cx)*ry;
                if((a>0.)!=(b>0.)){
                    const double u=(cx-ax)*dy-(cy-ay)*dx,v=(x-ax)*dy-(y-ay)*dx;
                    if((u>0.)!=(v>0.))flags^=kind;
                }
            }
            const double d2=dx*dx+dy*dy;
            const double h=d2>0?std::clamp(((x-ax)*dx+(y-ay)*dy)/d2,0.,1.):0.;
            const double ex=x-ax-h*dx,ey=y-ay-h*dy;
            const double dist=std::sqrt(ex*ex+ey*ey);
            if(kind==1)bank=std::min(bank,dist);
            if(kind==2)marsh=std::min(marsh,dist);
            if(kind==3)river=std::max(river,e.width-dist);
            if(kind==4)ditch=std::max(ditch,e.width-dist);
            if(kind>=5)strip=std::max(strip,e.width-dist);
            if(kind==5||kind==7)path=std::max(path,(kind==7?double(e.width):2.1)-dist);
        }
        const double wetland=std::max(ditch,flags&2?marsh:-marsh);
        return {elevation,t*t*(3.-2.*t),flags&1?bank:-bank,river,wetland,path,strip,
                std::hypot((lon-LaunchLon)*74000.,(lat-LaunchLat)*111200.)};
    }
};
}
